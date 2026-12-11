using System.Runtime.InteropServices;

namespace CoreApiWrapper;

internal static partial class NativeMethods
{
    private const string LibName = "core";

    static NativeMethods()
    {
        string assemblyDir = Path.GetDirectoryName(typeof(NativeMethods).Assembly.Location)!;
        NativeLibrary.Load(Path.Combine(assemblyDir, "msquic.dll"));
    }

    [LibraryImport(LibName)]
    public static safe partial IOperationNative* get_operation_type(ulong type);

    [LibraryImport(LibName)]
    public static safe partial IStatisticNative* get_statistic_type(ulong type);

    [LibraryImport(LibName)]
    public static unsafe partial int get_operation(ulong op_id, OperationNative* @out);

    [LibraryImport(LibName)]
    public static unsafe partial int get_operation_no_load(ulong op_id, OperationNative* @out);

    [LibraryImport(LibName)]
    public static unsafe partial ulong create_operation(ulong type, void* args, ulong args_size);

    [LibraryImport(LibName)]
    public static unsafe partial void deserialize_operation(ulong type, ulong op_id, byte* data, ulong size);

    [LibraryImport(LibName)]
    public static unsafe partial void* task_get_result(NativeTaskId id, int* is_ready);

    [LibraryImport(LibName)]
    public static unsafe partial void task_state(NativeTaskId id, TaskState* state);

    [LibraryImport(LibName)]
    public static safe partial ulong network_get_self();

    [LibraryImport(LibName)]
    public static unsafe partial ulong network_list(ulong* nodes, ulong max_count);

    [LibraryImport(LibName)]
    public static unsafe partial void network_stat(ulong node, NetworkStat* stat);

    [LibraryImport(LibName)]
    public static unsafe partial void network_run(ulong node, NativeTaskId* dest, RequestInfoNative* info, long info_count);

    [LibraryImport(LibName)]
    public static safe partial void network_stop(NativeTaskId id, ulong cancel_code);

    [LibraryImport(LibName)]
    public static unsafe partial long network_open_connection(PeerAddrNative* addr);

    [LibraryImport(LibName)]
    public static safe partial void network_quit();

    [LibraryImport(LibName)]
    public static unsafe partial ulong list_modules(ulong* ids, ulong max_size);

    [LibraryImport(LibName)]
    public static safe partial ModuleNative* get_module(ulong id);

    [LibraryImport(LibName)]
    public static safe partial nint config_start();

    [LibraryImport(LibName, StringMarshalling = StringMarshalling.Utf8)]
    public static unsafe partial void config_add_int(nint cfg, string key, long val);

    [LibraryImport(LibName, StringMarshalling = StringMarshalling.Utf8)]
    public static unsafe partial void config_add_float(nint cfg, string key, double val);

    [LibraryImport(LibName, StringMarshalling = StringMarshalling.Utf8)]
    public static unsafe partial void config_add_str(nint cfg, string key, string val);

    [LibraryImport(LibName)]
    public static unsafe partial long init_systems(nint cfg);
}

