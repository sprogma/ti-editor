using CoreSharp.Native;
using CoreSharp.Utils;
using System.Runtime.InteropServices;

namespace CoreSharp.Wrappers;

public record ModuleInfo(
    ulong Id,
    string Name,
    string LoadedPath,
    Version Version
);

public readonly record struct CoreModule(ulong Id)
{
    public CoreModule(long id) : this(unchecked((ulong)id)) { }

    public static CoreModule[] List() => [.. CoreModules.ListModules().Select(x => new CoreModule(x))];

    public ModuleInfo? Info() => CoreModules.GetModule(Id);

    public override string ToString() => $"Module<{Id}>";
}

internal sealed class CoreModules
{
    public static ulong[] ListModules()
    {
        return BufferHelper.ReadArray<ulong>(
            (ptr, cap) => unsafe (NativeMethods.list_modules(ptr, cap)), 
            initialCap: 32);
    }

    public static ModuleInfo? GetModule(ulong id)
    {
        ModuleNative* mod = NativeMethods.get_module(id);
        if (mod == null) return null;

        return unsafe (new ModuleInfo(
            mod->id,
            Marshal.PtrToStringUTF8((nint)mod->name) ?? string.Empty,
            Marshal.PtrToStringUTF8((nint)mod->loaded_path) ?? string.Empty,
            mod->version.ToVersion()
        ));
    }
}