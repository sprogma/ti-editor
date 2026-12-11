using CoreSharp.Native;
using CoreSharp.Utils;
using System.Diagnostics;

namespace CoreSharp.Wrappers;

public sealed class OperationRetryException : Exception
{
    public ulong OperationId { get; }
    public OperationRetryException(ulong opId) : base($"Operation {opId} is still downloading (RETRY).") => OperationId = opId;
}

public sealed class OperationNotFoundException : Exception
{
    public ulong OperationId { get; }
    public OperationNotFoundException(ulong opId) : base($"Operation {opId} is invalid or not found (ERROR).") => OperationId = opId;
}

public sealed class Operation
{
    private const ulong InvalidTypeId = 0;
    private ulong TypeId;
    public ulong Id { get; }

    private Operation(ulong? typeId, ulong id)
    {
        TypeId = typeId ?? InvalidTypeId;
        Id = id;
    }

    public static Operation FromTypeAndId(ulong typeId, ulong id) {
        if (typeId == InvalidTypeId)
            throw new ArgumentException("TypeId cannot be InvalidOperationType (0).", nameof(typeId));

        return new(typeId, id);
    }

    public static Operation FromId(ulong id) => new(null, id);

    public static Operation CreateNew(ulong typeId, UniversalBuilder? args = null)
    {
        return new(typeId, unsafe (NativeMethods.create_operation(typeId, args?.Pointer, args?.Size ?? 0)));
    }

    public static Operation FromBytes(ulong typeId, ulong opId, byte[] data)
    {
        fixed (byte* ptr = data)
        {
            unsafe
            {
                NativeMethods.deserialize_operation(typeId, opId, ptr, (ulong)data.Length);
            }
        }
        return new(typeId, opId);
    }

    public bool TryGetTypeId(out ulong typeId)
    {
        ulong cached = Volatile.Read(ref TypeId);
        if (cached != InvalidTypeId)
        {
            typeId = cached;
            return true;
        }

        if (!TryGetNativeOp(out var op))
        {
            typeId = InvalidTypeId;
            return false;
        }

        typeId = op.type;
        return true;
    }

    public ulong GetTypeId() =>
        TryGetTypeId(out var typeId) ? typeId : throw new OperationRetryException(Id);

    public ulong[] GetDeps()
    {
        Resolve(out var op, out var vtable);
        unsafe
        {
            if (vtable->get_deps == null)
                return [];

            return BufferHelper.ReadArray<ulong>((ptr, cap) => vtable->get_deps(op.self, ptr, cap));
        }
    }

    public byte[] Serialize()
    {
        Resolve(out var op, out var vtable);
        unsafe
        {
            if (vtable->serialize == null)
                return [];

            return BufferHelper.ReadArray<byte>(
                (ptr, cap) => vtable->serialize(op.self, ptr, cap),
                initialCap: 64);
        }
    }

    public bool Load(TimeSpan? timeout = null, CancellationToken cancellationToken = default)
    {
        long startTimestamp = Stopwatch.GetTimestamp();

        while (true)
        {
            cancellationToken.ThrowIfCancellationRequested();

            if (IsOperationLoaded(loadIfNot: true))
                return true;

            if (timeout is not null && Stopwatch.GetElapsedTime(startTimestamp) >= timeout.Value)
                return false;

            Thread.Sleep(15);
        }
    }

    public async Task LoadAsync(CancellationToken cancellationToken = default)
    {
        while (true)
        {
            cancellationToken.ThrowIfCancellationRequested();

            if (IsOperationLoaded(loadIfNot: true))
                return;

            await Task.Delay(15, cancellationToken).ConfigureAwait(false);
        }
    }

    public bool IsOperationLoaded(bool loadIfNot = false)
    {
        OperationNative localOp;
        return unsafe(loadIfNot
                        ? NativeMethods.get_operation(Id, &localOp)
                        : NativeMethods.get_operation_no_load(Id, &localOp)) == 0;
    }

    private bool TryGetNativeOp(out OperationNative op)
    {
        OperationNative localOp;
        int res = unsafe (NativeMethods.get_operation(Id, &localOp));

        if (res == 1)
        {
            op = default;
            return false;
        }

        if (res != 0)
            throw new OperationNotFoundException(Id);

        if (localOp.type != InvalidTypeId)
            Volatile.Write(ref TypeId, localOp.type);

        op = localOp;
        return true;
    }

    private OperationNative GetNativeOp() =>
        TryGetNativeOp(out var op) ? op : throw new OperationRetryException(Id);

    private void Resolve(out OperationNative op, out IOperationNative* vtable)
    {
        op = GetNativeOp();
        var localVtable = NativeMethods.get_operation_type(op.type);
        if (localVtable == null)
            throw new InvalidOperationException($"Unknown OperationTypeId {op.type}");

        vtable = localVtable;
    }
}
