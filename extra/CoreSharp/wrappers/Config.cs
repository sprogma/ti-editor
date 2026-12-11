using CoreSharp.Native;

namespace CoreSharp.Wrappers;

public class Config
{
    private readonly nint _cfg = NativeMethods.config_start();
    private static int isInitStarted = 0;
    public static bool TryBeginInit() => Interlocked.Exchange(ref isInitStarted, 1) == 0;

    public void AddInt(string key, long val) { unsafe { NativeMethods.config_add_int(_cfg, key, val); } }
    public void AddFloat(string key, double val) { unsafe { NativeMethods.config_add_float(_cfg, key, val); } }
    public void AddString(string key, string val) { unsafe { NativeMethods.config_add_str(_cfg, key, val); } }
    public long InitSystems()
    {
        return unsafe (NativeMethods.init_systems(_cfg));
    }
}
