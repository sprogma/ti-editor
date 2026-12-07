using System.Runtime.InteropServices;

namespace CoreApiWrapper;

// Export for powershell
public enum TaskStateType : int
{
    RunningLocal = 0,
    StartingRemote = 1,
    RunningRemote = 2,
    Finished = 3,
    Consumed = 4
}

internal enum PeerAddrType : int
{
    DirectIp = 0,
    NatPunch = 1
}

[StructLayout(LayoutKind.Sequential)]
internal unsafe struct OperationNative
{
    public ulong type;
    public void* self;
}

[StructLayout(LayoutKind.Sequential)]
internal unsafe struct IOperationNative
{
    public ulong module;
    public void* resolve_anchor;
    public void* decompose;
    public void* unref;
    public delegate* unmanaged[Cdecl]<void*, ulong*, ulong, ulong> get_deps;
    public delegate* unmanaged[Cdecl]<void*, byte*, ulong, ulong> serialize;
    public void* deserialize;
    public delegate* unmanaged[Cdecl]<OperationNative*, void*, ulong, void> create;
    public delegate* unmanaged[Cdecl]<void*, void> destroy;
    public void* global_state;
}

[StructLayout(LayoutKind.Sequential)]
internal unsafe struct IStatisticNative
{
    public ulong module;
    public void* calc;
    public delegate* unmanaged[Cdecl]<void**, ulong, void> unref;
    public delegate* unmanaged[Cdecl]<void*, byte*, ulong, ulong> serialize;
    public delegate* unmanaged[Cdecl]<byte*, ulong, void*> deserialize;
    public void* global_state;
}

[StructLayout(LayoutKind.Sequential)]
internal struct NativeTaskId
{
    public ulong node;
    public ulong id;

    public bool IsValid => node != ulong.MaxValue || id != ulong.MaxValue;
    public static NativeTaskId Invalid => new() { node = ulong.MaxValue, id = ulong.MaxValue };
    public override string ToString() => IsValid ? $"Task({node}:{id})" : "Task(Invalid)";
}

[StructLayout(LayoutKind.Explicit)]
internal unsafe struct RequestInfoNative
{
    [FieldOffset(0)] public ulong request_type;
    [FieldOffset(8)] public ulong args_size;
    [FieldOffset(16)] public void* args_ptr;
    [FieldOffset(16)] public long args_offset;
}

[StructLayout(LayoutKind.Sequential)]
internal struct TaskState
{
    public TaskStateType state;
    public long priority;
    public long start_time;
    public long execution_self;
    public long execution_wait;
}

[StructLayout(LayoutKind.Sequential)]
internal struct NetworkStat
{
    public double idle_power;
    public long ping;
    public long bandwidth;
    public long free_ram;
    public long free_disk;
}

[StructLayout(LayoutKind.Explicit, Size = 96)]
internal unsafe struct PeerAddrNative
{
    [FieldOffset(0)] public PeerAddrType type;

    [FieldOffset(8)] public fixed byte direct_ip[64];
    [FieldOffset(72)] public ushort direct_port;

    [FieldOffset(8)] public ulong nat_session_id;
    [FieldOffset(16)] public fixed byte nat_ext_ip[64];
    [FieldOffset(80)] public ushort nat_ext_port;
    [FieldOffset(82)] public ushort nat_local_port;
}

[StructLayout(LayoutKind.Sequential)]
internal unsafe struct NativeVersion
{
    public int Major;
    public int Minor;
    public int Build;
    public int Revision;

    public Version ToVersion() {
        return new(Major, Minor, Build, Revision);
    }
}

[StructLayout(LayoutKind.Sequential)]
internal unsafe struct ModuleNative
{
    public ulong id;
    public byte* name;
    public byte* loaded_path;
    public NativeVersion version;
}

