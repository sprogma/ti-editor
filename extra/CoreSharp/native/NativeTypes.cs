using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;

namespace CoreApiWrapper;


public enum TaskStateType : int
{
    RunningLocal = 0,
    StartingRemote = 1,
    RunningRemote = 2,
    Finished = 3,
    Consumed = 4
}

public enum PeerAddrType : int
{
    DirectIp = 0,
    NatPunch = 1
}

[StructLayout(LayoutKind.Sequential)]
public struct OperationNative
{
    public ulong type;
    public unsafe void* self;
}

[StructLayout(LayoutKind.Sequential)]
public struct IOperationNative
{
    public ulong module;
    public unsafe void* resolve_anchor;
    public unsafe void* decompose;
    public unsafe void* unref;
    public unsafe delegate* unmanaged<void*, ulong*, ulong, ulong> get_deps;
    public unsafe delegate* unmanaged<void*, byte*, ulong, ulong> serialize;
    public unsafe void* deserialize;
    public unsafe delegate* unmanaged<OperationNative*, void*, ulong, void> create;
    public unsafe delegate* unmanaged<void*, void> destroy;
    public unsafe void* global_state;
}

[StructLayout(LayoutKind.Sequential)]
public struct IStatisticNative
{
    public ulong module;
    public unsafe void* calc;
    public unsafe delegate* unmanaged<void**, ulong, void> unref;
    public unsafe delegate* unmanaged<void*, byte*, ulong, ulong> serialize;
    public unsafe delegate* unmanaged<byte*, ulong, void*> deserialize;
    public unsafe void* global_state;
}

[StructLayout(LayoutKind.Sequential)]
public struct NativeTaskId
{
    public ulong node;
    public ulong id;

    public bool IsValid => node != ulong.MaxValue || id != ulong.MaxValue;
    public static NativeTaskId Invalid => new() { node = ulong.MaxValue, id = ulong.MaxValue };
    public override string ToString() => IsValid ? $"Task({node}:{id})" : "Task(Invalid)";
}

[StructLayout(LayoutKind.Explicit)]
public struct RequestInfoNative
{
    [FieldOffset(0)] public safe ulong request_type;
    [FieldOffset(8)] public safe ulong args_size;
    [FieldOffset(16)] public unsafe void* args_ptr;
    [FieldOffset(16)] public unsafe long args_offset;
}

[StructLayout(LayoutKind.Sequential)]
public struct TaskState
{
    public TaskStateType state;
    public long priority;
    public long start_time;
    public long execution_self;
    public long execution_wait;
}

[StructLayout(LayoutKind.Sequential)]
public struct NetworkStat
{
    public double idle_power;
    public long ping;
    public long bandwidth;
    public long free_ram;
    public long free_disk;
}

[InlineArray(64)]
public struct ByteBuffer64
{
    private byte _element0;
}

[StructLayout(LayoutKind.Explicit, Size = 96)]
public struct PeerAddrNative
{
    [FieldOffset(0)] public safe PeerAddrType type;

    [FieldOffset(8)] public safe ByteBuffer64 direct_ip;
    [FieldOffset(72)] public safe ushort direct_port;

    [FieldOffset(8)] public safe ulong nat_session_id;
    [FieldOffset(16)] public safe ByteBuffer64 nat_ext_ip;
    [FieldOffset(80)] public safe ushort nat_ext_port;
    [FieldOffset(82)] public safe ushort nat_local_port;
}

[StructLayout(LayoutKind.Sequential)]
public struct NativeVersion
{
    public int Major;
    public int Minor;
    public int Build;
    public int Revision;

    public Version ToVersion() => new(Major, Minor, Build, Revision);
}

[StructLayout(LayoutKind.Sequential)]
public struct ModuleNative
{
    public ulong id;
    public unsafe byte* name;
    public unsafe byte* loaded_path;
    public NativeVersion version;
}

