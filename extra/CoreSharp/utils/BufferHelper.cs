using System.Runtime.InteropServices;

namespace CoreApiWrapper;

public static class BufferHelper
{
    public delegate ulong NativeReadDelegate<T>(T* buffer, ulong capacity) where T : unmanaged;

    public static T[] ReadArray<T>(NativeReadDelegate<T> read, ulong initialCap = 8) where T : unmanaged
    {
        if (initialCap == 0)
            initialCap = 1;

        T[] buffer = new T[initialCap];
        ulong actual;

        fixed (T* ptr = buffer)
        {
            actual = read(ptr, initialCap);
        }

        if (actual == 0)
            return Array.Empty<T>();

        if (actual <= initialCap)
            return actual == initialCap ? buffer : buffer[..checked((int)actual)];

        buffer = new T[checked((int)actual)];
        fixed (T* ptr = buffer)
        {
            actual = read(ptr, actual);
        }

        return actual == (ulong)buffer.Length ? buffer : buffer[..checked((int)actual)];
    }
}

