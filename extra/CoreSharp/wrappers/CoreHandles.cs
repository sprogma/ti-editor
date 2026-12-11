using System.Runtime.InteropServices;
using System.Text;

namespace CoreApiWrapper;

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
    public const ulong InvalidTypeId = 0;

    private ulong _typeId;
    public ulong Id { get; }

    public Operation(ulong typeId, ulong id)
    {
        if (typeId == InvalidTypeId)
            throw new ArgumentException("TypeId cannot be InvalidOperationType (0).", nameof(typeId));

        _typeId = typeId;
        Id = id;
    }

    private Operation(ulong id) => Id = id;

    public static Operation FromId(ulong typeId, ulong id) => new(typeId, id);

    public static Operation FromId(ulong id) => new(id);

    public static Operation StartNew(ulong typeId, UniversalBuilder? args = null)
    {
        ulong id = NativeMethods.create_operation(typeId, args?.Pointer, args?.Size ?? 0);
        return new(typeId, id);
    }

    public static Operation FromBytes(ulong typeId, ulong opId, byte[] data)
    {
        fixed (byte* ptr = data)
        {
            NativeMethods.deserialize_operation(typeId, opId, ptr, (ulong)data.Length);
        }
        return new(typeId, opId);
    }

    public bool TryGetTypeId(out ulong typeId, bool noLoad = false)
    {
        ulong cached = Volatile.Read(ref _typeId);
        if (cached != InvalidTypeId)
        {
            typeId = cached;
            return true;
        }

        if (!TryGetNativeOp(out var op, noLoad))
        {
            typeId = InvalidTypeId;
            return false;
        }

        typeId = op.type;
        return true;
    }

    public ulong GetTypeId(bool noLoad = false) =>
        TryGetTypeId(out var typeId, noLoad)
            ? typeId
            : throw new OperationRetryException(Id);

    public ulong[] GetDeps()
    {
        Resolve(out var op, out var vtable);
        if (vtable->get_deps == null)
            return Array.Empty<ulong>();

        return BufferHelper.ReadArray<ulong>((ptr, cap) => vtable->get_deps(op.self, ptr, cap));
    }

    public byte[] Serialize()
    {
        Resolve(out var op, out var vtable);
        if (vtable->serialize == null)
            return Array.Empty<byte>();

        return BufferHelper.ReadArray<byte>(
            (ptr, cap) => unsafe(vtable->serialize(op.self, ptr, cap)),
            initialCap: 64);
    }

    public void Destroy()
    {
        Resolve(out var op, out var vtable, noLoad: true);
        if (vtable->destroy != null)
            vtable->destroy(op.self);
    }

    private bool TryGetNativeOp(out OperationNative op, bool noLoad)
    {
        OperationNative localOp;
        int res = noLoad
            ? NativeMethods.get_operation_no_load(Id, &localOp)
            : NativeMethods.get_operation(Id, &localOp);

        if (res == 1)
        {
            op = default;
            return false;
        }

        if (res != 0)
            throw new OperationNotFoundException(Id);

        if (localOp.type != InvalidTypeId)
            Volatile.Write(ref _typeId, localOp.type);

        op = localOp;
        return true;
    }

    private OperationNative GetNativeOp(bool noLoad) =>
        TryGetNativeOp(out var op, noLoad)
            ? op
            : throw new OperationRetryException(Id);

    private void Resolve(out OperationNative op, out IOperationNative* vtable, bool noLoad = false)
    {
        op = GetNativeOp(noLoad);

        var localVtable = NativeMethods.get_operation_type(op.type);
        if (localVtable == null)
            throw new InvalidOperationException($"Unknown OperationTypeId {op.type}");

        vtable = localVtable;
    }
}


internal sealed class TaskHandle : IDisposable
{
    private void* _statPtr;
    private bool _resultFetched;
    private bool _disposed;

    public NativeTaskId Id { get; }
    public ulong StatisticId { get; }

    public TaskHandle(NativeTaskId id, ulong statisticId)
    {
        Id = id;
        StatisticId = statisticId;
    }

    public TaskState GetState()
    {
        ObjectDisposedException.ThrowIf(_disposed, this);
        TaskState st;
        unsafe { NativeMethods.task_state(Id, &st); }
        return st;
    }

    public void Stop(ulong cancelCode = 0) { unsafe { NativeMethods.network_stop(Id, cancelCode); } }

    public bool TryGetResult(out UniversalPtr result)
    {
        ObjectDisposedException.ThrowIf(_disposed, this);

        if (_resultFetched)
        {
            result = new UniversalPtr(_statPtr);
            return true;
        }

        int isReady = 0;
        void* ptr = unsafe(NativeMethods.task_get_result(Id, &isReady));
        if (isReady == 0)
        {
            result = default;
            return false;
        }

        _statPtr = ptr;
        _resultFetched = true;
        result = new UniversalPtr(_statPtr);
        return true;
    }

    public byte[]? SerializeResult()
    {
        ObjectDisposedException.ThrowIf(_disposed, this);
        
        if (!TryGetResult(out var ptr)) return null;
        if (ptr.IsNull) return Array.Empty<byte>();

        var vtable = NativeMethods.get_statistic_type(StatisticId);
        if (vtable == null) throw new InvalidOperationException($"Unknown StatisticId {StatisticId}");
        if (vtable->serialize == null) return Array.Empty<byte>();

        const ulong initialCap = 64;
        byte[] buffer = new byte[initialCap];
        ulong actual;

        fixed (byte* outPtr = buffer)
        {
            actual = vtable->serialize((void*)ptr.Raw, outPtr, initialCap);
        }

        if (actual <= initialCap) return buffer[..(int)actual];

        buffer = new byte[actual];
        fixed (byte* outPtr = buffer)
        {
            actual = vtable->serialize((void*)ptr.Raw, outPtr, actual);
        }
        return buffer[..(int)actual];
    }

    public void Dispose()
    {
        if (_disposed) return;
        _disposed = true;

        if (_resultFetched && _statPtr != null)
        {
            var vtable = NativeMethods.get_statistic_type(StatisticId);
            if (vtable != null && vtable->unref != null)
            {
                void* localPtr = _statPtr;
                vtable->unref(&localPtr, 1);
            }
            _statPtr = null;
        }
    }
}

internal static class CoreNetwork
{
    public static ulong GetSelfNode() => NativeMethods.network_get_self();

    public static ulong[] ListNode()
    {
        const ulong initialCap = 8;
        ulong[] nodes = new ulong[initialCap];
        ulong actual;

        fixed (ulong* ptr = nodes)
        {
            actual = NativeMethods.network_list(ptr, initialCap);
        }

        if (actual <= initialCap) return nodes[..(int)actual];

        nodes = new ulong[actual];
        fixed (ulong* ptr = nodes)
        {
            actual = NativeMethods.network_list(ptr, actual);
        }
        return nodes[..(int)actual];
    }

    public static NetworkStat GetNodeStat(ulong node)
    {
        NetworkStat stat;
        NativeMethods.network_stat(node, &stat);
        return stat;
    }

    public static long ConnectDirect(string ip, ushort port)
    {
        PeerAddrNative addr = new() { type = PeerAddrType.DirectIp, direct_port = port };
        byte[] ipBytes = Encoding.ASCII.GetBytes(ip);
        int len = Math.Min(ipBytes.Length, 63);
        for (int i = 0; i < len; i++) addr.direct_ip[i] = ipBytes[i];

        return NativeMethods.network_open_connection(&addr);
    }

    public static long ConnectNat(ulong sessionId, string extIp, ushort extPort, ushort localPort)
    {
        PeerAddrNative addr = new()
        {
            type = PeerAddrType.NatPunch,
            nat_session_id = sessionId,
            nat_ext_port = extPort,
            nat_local_port = localPort
        };
        byte[] ipBytes = Encoding.ASCII.GetBytes(extIp);
        int len = Math.Min(ipBytes.Length, 63);
        for (int i = 0; i < len; i++) addr.nat_ext_ip[i] = ipBytes[i];

        return NativeMethods.network_open_connection(&addr);
    }

    public static TaskHandle[] Run(ulong node, params RequestItem[] requests)
    {
        int count = requests.Length;
        var nativeReqs = new RequestInfoNative[count];
        var destIds = new NativeTaskId[count];

        try
        {
            for (int i = 0; i < count; i++)
            {
                nativeReqs[i] = new RequestInfoNative
                {
                    request_type = requests[i].RequestType,
                    args_size = requests[i].Args.Size,
                    args_ptr = requests[i].Args.Pointer
                };
            }

            fixed (RequestInfoNative* reqPtr = nativeReqs)
            fixed (NativeTaskId* destPtr = destIds)
            {
                NativeMethods.network_run(node, destPtr, reqPtr, count);
            }

            var handles = new TaskHandle[count];
            for (int i = 0; i < count; i++)
            {
                handles[i] = new TaskHandle(destIds[i], requests[i].RequestType);
            }
            return handles;
        }
        finally
        {
            for (int i = 0; i < count; i++)
            {
                requests[i].Dispose();
            }
        }
    }

    public static void Quit() => NativeMethods.network_quit();
}

public sealed class CoreModules {
    public static ulong[] ListModules()
    {
        const ulong initialCap = 8;
        ulong[] nodes = new ulong[initialCap];
        ulong actual;

        fixed (ulong* ptr = nodes)
        {
            actual = NativeMethods.list_modules(ptr, initialCap);
        }

        if (actual <= initialCap) return nodes[..(int)actual];

        nodes = new ulong[actual];
        fixed (ulong* ptr = nodes)
        {
            actual = NativeMethods.list_modules(ptr, actual);
        }
        return nodes[..(int)actual];
    }

    public static ModuleInfo? GetModule(ulong id)
    {
        ModuleNative* mod = NativeMethods.get_module(id);
        if (mod == null) return null;

        return new ModuleInfo(
            mod->id,
            Marshal.PtrToStringUTF8((IntPtr)mod->name) ?? string.Empty,
            Marshal.PtrToStringUTF8((IntPtr)mod->loaded_path) ?? string.Empty,  
            mod->version.ToVersion()
        );
    }
}
