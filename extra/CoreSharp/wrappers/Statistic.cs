using CoreSharp.Native;
using CoreSharp.Utils;
using System.Diagnostics;

namespace CoreSharp.Wrappers;

public class TaskStats
{
    public TaskStateType State { get; }
    public long Priority { get; }
    // TODO: extract base time offset from app and make this DateTime
    // public DateTime start_time { get; }
    public TimeSpan ExecutionSelf { get; }
    public TimeSpan ExecutionWait { get; }

    internal TaskStats(in TaskState native)
    {
        State = native.state;
        Priority = native.priority;
        ExecutionSelf = TimeSpan.FromTicks(native.execution_self / 100);
        ExecutionWait = TimeSpan.FromTicks(native.execution_wait / 100);
    }
}

public readonly record struct TaskId(ulong Node, ulong Id)
{
    internal TaskId(NativeTaskId native) : this(native.node, native.id) { }

    public override string ToString() => IsValid ? $"Task<{Node}:{Id}>" : "Task<Invalid>";

    public bool IsValid => Node != ulong.MaxValue || Id != ulong.MaxValue;
    public static TaskId Invalid => new() { Node = ulong.MaxValue, Id = ulong.MaxValue };
}

internal sealed class TaskSource : IStatisticSource
{
    private readonly Lock Sync = new();
    private UniversalPtr Result;
    private bool ResultFetched;
    private bool _disposed;
    private readonly NativeTaskId NativeId;
    public ulong TypeId { get; }
    public TaskId TaskId => new(NativeId);

    public TaskSource(ulong statisticId, NativeTaskId id)
    {
        TypeId = statisticId;
        NativeId = id;
    }

    public TaskState GetState()
    {
        ObjectDisposedException.ThrowIf(_disposed, this);

        unsafe
        {
            TaskState st;
            NativeMethods.task_state(NativeId, &st);
            return st;
        }
    }

    public void Stop(ulong cancelCode = 0)
    {
        ObjectDisposedException.ThrowIf(_disposed, this);

        NativeMethods.network_stop(NativeId, cancelCode);
    }

    public bool TryGetResult(out UniversalPtr result)
    {
        lock (Sync)
        {
            if (ResultFetched)
            {
                result = Result;
                return true;
            }

            int isReady = 0;
            void* ptr = unsafe (NativeMethods.task_get_result(NativeId, &isReady));
            if (isReady == 0)
            {
                result = default;
                return false;
            }

            result = Result = new(ptr);
            ResultFetched = true;
        }
        return true;
    }

    public bool Wait(TimeSpan? timeout = null, CancellationToken cancellationToken = default)
    {
        long startTimestamp = Stopwatch.GetTimestamp();

        while (true)
        {
            cancellationToken.ThrowIfCancellationRequested();

            if (IsTaskCompleted())
                return true;

            if (timeout.HasValue && Stopwatch.GetElapsedTime(startTimestamp) >= timeout.Value)
                return false;

            Thread.Sleep(15);
        }
    }

    public async Task WaitAsync(CancellationToken cancellationToken = default)
    {
        while (true)
        {
            cancellationToken.ThrowIfCancellationRequested();

            if (IsTaskCompleted())
                return;

            await Task.Delay(15, cancellationToken).ConfigureAwait(false);
        }
    }

    private bool IsTaskCompleted()
    {
        return TryGetResult(out var _);
    }

    public void Dispose()
    {
        Dispose(disposing: true);
        GC.SuppressFinalize(this);
    }

    ~TaskSource()
    {
        Dispose(disposing: false);
    }

    private void Dispose(bool disposing)
    {
        if (_disposed) return;
        _disposed = true;

        if (ResultFetched && Result.Raw is not null)
        {
            unsafe
            {
                var vtable = NativeMethods.get_statistic_type(TypeId);

                if (vtable is not null && vtable->unref is not null)
                {
                    void* localPtr = Result.Raw;
                    vtable->unref(&localPtr, 1);
                }
                else if (disposing)
                {
                    throw new InvalidOperationException($"Unknown StatisticId {TypeId}");
                }

                Result = new(null);
            }
        }
    }
}

public interface IStatisticSource : IDisposable
{
    ulong TypeId { get; }
    bool TryGetResult(out UniversalPtr result);
}

public class DeserializedSource : IStatisticSource
{
    public ulong TypeId { get; }
    protected UniversalPtr Result;

    internal DeserializedSource(ulong typeId, UniversalPtr result)
    {
        TypeId = typeId;
        Result = result;
    }

    public bool TryGetResult(out UniversalPtr result)
    {
        result = Result;
        return true;
    }

    public void Dispose()
    {
        Dispose(disposing: true);
        GC.SuppressFinalize(this);
    }

    public virtual void Dispose(bool disposing)
    {
    }
}

public interface IStatisticFactory<TSelf> where TSelf : Statistic<TSelf>, IStatisticFactory<TSelf>
{
    static abstract ulong StaticTypeId { get; }
    static abstract TSelf CreateFromSource(IStatisticSource source);
}

public abstract class Statistic : IDisposable
{
    public IStatisticSource Source { get; }
    private bool _disposed;
    public ulong TypeId => Source.TypeId;

    protected Statistic(IStatisticSource source) => Source = source;

    private protected static IStatisticSource CreateDeserializedSource(ulong typeId, byte[] bytes)
    {
        UniversalPtr result;
        unsafe
        {
            var vtable = NativeMethods.get_statistic_type(typeId);
            if (vtable is null) throw new InvalidOperationException($"Unknown StatisticId {typeId}");
            Debug.Assert(vtable->deserialize is not null);

            fixed (byte* bytesPtr = bytes)
            {
                result = new(vtable->deserialize(bytesPtr, (ulong)bytes.Length));
            }
        }
        return new DeserializedSource(typeId, result);
    }

    private protected static IStatisticSource CreateTaskSource(NetworkNode node, ulong typeId, RequestItem request)
    {
        var res = CoreNetwork.RunOne(node.Id, request);
        return new TaskSource(typeId, res);
    }

    public byte[] Serialize()
    {
        UniversalPtr result = GetRawResult();
        unsafe
        {
            var vtable = NativeMethods.get_statistic_type(TypeId);
            if (vtable is null) throw new InvalidOperationException($"Unknown StatisticId {TypeId}");
            Debug.Assert(vtable->serialize is not null);

            return BufferHelper.ReadArray<byte>(
                (ptr, cap) => vtable->serialize(result.Raw, ptr, cap),
                initialCap: 64
            );
        }
    }

    public UniversalPtr GetRawResult()
    {
        UniversalPtr result;
        while (!Source.TryGetResult(out result))
        {
            Thread.Sleep(10);
        }
        return result;
    }

    public UniversalPtr? PollRawResult()
    {
        if (Source.TryGetResult(out var result))
        {
            return result;
        }
        return null;
    }
    public abstract object GetGenericResult();
    public abstract object? PollGenericResult();

    public void Dispose()
    {
        Dispose(true);
        GC.SuppressFinalize(this);
    }

    protected virtual void Dispose(bool disposing)
    {
        if (_disposed) return;
        if (disposing) Source?.Dispose();
        _disposed = true;
    }
}

public abstract class Statistic<TSelf> : Statistic
    where TSelf : Statistic<TSelf>, IStatisticFactory<TSelf>
{
    protected Statistic(IStatisticSource source) : base(source) { }

    protected static TSelf Start(NetworkNode node, RequestItem request)
    {
        var source = CreateTaskSource(node, TSelf.StaticTypeId, request);
        return TSelf.CreateFromSource(source);
    }

    public static TSelf Deserialize(byte[] bytes)
    {
        var source = CreateDeserializedSource(TSelf.StaticTypeId, bytes);
        return TSelf.CreateFromSource(source);
    }
}

public abstract class RefStatistic<TSelf, TResult> : Statistic<TSelf>
    where TSelf : RefStatistic<TSelf, TResult>, IStatisticFactory<TSelf>
    where TResult : class
{
    protected RefStatistic(IStatisticSource source) : base(source) { }

    public TResult GetResult() => ParseResult(GetRawResult());
    public TResult? PollResult() => PollRawResult() is { } res ? ParseResult(res) : null;

    public override object GetGenericResult() => GetResult();
    public override object? PollGenericResult() => PollResult();

    protected abstract TResult ParseResult(UniversalPtr ptr);
}

public abstract class ValStatistic<TSelf, TResult> : Statistic<TSelf>
    where TSelf : ValStatistic<TSelf, TResult>, IStatisticFactory<TSelf>
    where TResult : struct
{
    protected ValStatistic(IStatisticSource source) : base(source) { }

    public TResult GetResult() => ParseResult(GetRawResult());
    public TResult? PollResult() => PollRawResult() is { } res ? ParseResult(res) : null;

    public override object GetGenericResult() => GetResult();
    public override object? PollGenericResult() => PollResult();

    protected abstract TResult ParseResult(UniversalPtr ptr);
}
