using System.Management.Automation;

namespace CoreApiWrapper;

public readonly record struct Anchor(ulong Id)
{
    public Anchor(long id) : this(unchecked((ulong)id)) { }
    
    public override string ToString() => $"Anchor<{Id}>";
}


public readonly record struct TaskId(ulong Node, ulong Id)
{
    internal TaskId(in NativeTaskId native) : this(native.node, native.id) { }
    
    public override string ToString() => IsValid ? $"Task<{Node}:{Id}>" : "Task<Invalid>";

    public bool IsValid => Node != ulong.MaxValue || Id != ulong.MaxValue;
    public static TaskId Invalid => new() { Node = ulong.MaxValue, Id = ulong.MaxValue };
   
}

public readonly record struct NetworkNode(ulong Id)
{
    public NetworkNode(long id) : this(unchecked((ulong)id)) { }
    
    public static NetworkNode Self() => new(CoreNetwork.GetSelfNode());

    // public IPEndPoint Address() => new(CoreNetwork.GetAddress(Id));

    public NetworkNodeStats GetStats() => new(CoreNetwork.GetNodeStat(Id));

    public override string ToString() => $"NetworkNode<{Id}>";
}

public readonly record struct Module(ulong Id)
{
    public Module(long id) : this(unchecked((ulong)id)) { }
    
    public static Module[] List() => CoreModules.ListModules().Select(x => new Module(x)).ToArray();

    public ModuleInfo? Info() => CoreModules.GetModule(Id);
    
    public override string ToString() => $"Module<{Id}>";
}

public class Operation {
    internal OperationHandle Handle;

    internal Operation(OperationHandle handle) { Handle = handle; }

    public ulong Id => Handle.Id;
    public ulong TypeId => Handle.GetTypeId();
}

public abstract class Statistic : IDisposable
{
    internal TaskHandle Task;
    private bool _disposed;

    internal Statistic(TaskHandle task) => Task = task;

    public TaskId TaskId => new(Task.Id);
    public ulong TypeId => Task.StatisticId;
    public TaskStats State() => new(Task.GetState());

    public UniversalPtr GetRawResult()
    {
        UniversalPtr result;
        while (!Task.TryGetResult(out result)) {
            Thread.Sleep(10);
        }
        return result;
    }
    
    public UniversalPtr? PollRawResult()
    {
        if (Task.TryGetResult(out var result)) {
            return result;
        }
        return null;
    }
    
    public abstract object GetGenericResult();
    public abstract object? PollGenericResult();

    public void Dispose()
    {
        if (_disposed) return;
        Task?.Dispose();
        _disposed = true;
        GC.SuppressFinalize(this);
    }
}

public abstract class RefStatistic<TResult> : Statistic where TResult : class
{
    internal RefStatistic(TaskHandle task) : base(task) { }

    public TResult GetResult() => ParseResult(GetRawResult());
    public TResult? PollResult()
    {
        var res = PollRawResult();
        return res.HasValue ? ParseResult(res.Value) : null;
    }

    public override object GetGenericResult() => GetResult();
    public override object? PollGenericResult() => PollResult();

    protected abstract TResult ParseResult(UniversalPtr ptr);
}

public abstract class ValStatistic<TResult> : Statistic where TResult : struct
{
    internal ValStatistic(TaskHandle task) : base(task) { }

    public TResult GetResult() => ParseResult(GetRawResult());
    public TResult? PollResult()
    {
        var res = PollRawResult();
        return res.HasValue ? ParseResult(res.Value) : null;
    }

    public override object GetGenericResult() => GetResult();
    public override object? PollGenericResult() => PollResult();

    protected abstract TResult ParseResult(UniversalPtr ptr);
}



public class NetworkNodeStats
{
    public double IdlePower { get; }
    public TimeSpan Ping { get; }
    public long Bandwidth { get; }
    public long FreeRam { get; }
    public long FreeDisk { get; }

    internal NetworkNodeStats(in NetworkStat native) {
        IdlePower = native.idle_power;
        Ping = TimeSpan.FromTicks(native.ping / 100);
        Bandwidth = native.bandwidth;
        FreeRam = native.free_ram;
        FreeDisk = native.free_disk;
    }
}

public class TaskStats
{
    public TaskStateType State { get; }
    public long Priority { get; }
    // TODO: extract base time offset from app and make this DateTime
    // public DateTime start_time { get; }
    public TimeSpan ExecutionSelf { get; }
    public TimeSpan ExecutionWait { get; }
    
    internal TaskStats(in TaskState native) {
        State = native.state;
        Priority = native.priority;
        ExecutionSelf = TimeSpan.FromTicks(native.execution_self / 100);
        ExecutionWait = TimeSpan.FromTicks(native.execution_wait / 100);
    }
}

public record ModuleInfo (
    ulong Id,
    string Name,
    string LoadedPath,
    Version Version
);

public class Config
{
    private readonly nint _cfg = NativeMethods.config_start();
    private static int isInitStarted = 0;
    public static bool TryBeginInit() => Interlocked.Exchange(ref isInitStarted, 1) == 0;


    public void AddInt(string key, long val) { NativeMethods.config_add_int(_cfg, key, val); }
    public void AddFloat(string key, double val) { NativeMethods.config_add_float(_cfg, key, val); }
    public void AddString(string key, string val) { NativeMethods.config_add_str(_cfg, key, val); }
    public long InitSystems() {
        return NativeMethods.init_systems(_cfg);
    }
}
