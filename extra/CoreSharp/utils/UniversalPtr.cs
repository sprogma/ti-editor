using CoreSharp.Wrappers;
using System;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;

namespace CoreSharp.Utils;

public readonly struct UniversalPtr
{
    private readonly byte* _ptr;

    public UniversalPtr(void* ptr) => _ptr = (byte*)ptr;
    public UniversalPtr(IntPtr ptr) => _ptr = (byte*)ptr;
    public UniversalPtr() => _ptr = null;

    public bool IsNull => _ptr == null;
    public void *Raw => _ptr;

    public UniversalPtr Add(long byteOffset) => new(_ptr + byteOffset);
    public UniversalPtr Offset(long offset = 0) => new(_ptr + offset);

    public ulong AsU64() => (ulong)_ptr;
    public long AsI64() => (long)_ptr;

    public T Get<T>(long offset = 0) where T : unmanaged
        => unsafe(Unsafe.ReadUnaligned<T>(_ptr + offset));

    public byte GetU8(long offset = 0) => Get<byte>(offset);
    public sbyte GetI8(long offset = 0) => Get<sbyte>(offset);
    public short GetI16(long offset = 0) => Get<short>(offset);
    public ushort GetU16(long offset = 0) => Get<ushort>(offset);
    public int GetI32(long offset = 0) => Get<int>(offset);
    public uint GetU32(long offset = 0) => Get<uint>(offset);
    public long GetI64(long offset = 0) => Get<long>(offset);
    public ulong GetU64(long offset = 0) => Get<ulong>(offset);
    public float GetF32(long offset = 0) => Get<float>(offset);
    public double GetF64(long offset = 0) => Get<double>(offset);

    public Operation GetOp(long offset = 0) => Operation.FromId(GetU64(offset));

    public UniversalPtr GetPtr(long offset = 0) => new((void*)Get<nint>(offset));

    public string? GetCString(long offset = 0)
    {
        nint strPtr = Get<nint>(offset);
        return strPtr == 0 ? null : unsafe(Marshal.PtrToStringUTF8(strPtr));
    }

    public byte[] GetBytes(long offset, ulong count)
    {
        if (_ptr == null || count == 0 || count > int.MaxValue) return [];
        return unsafe(new ReadOnlySpan<byte>(_ptr + offset, (int)count).ToArray());
    }

    public long[] GetI64Array(long offset, ulong count)
    {
        if (_ptr == null || count == 0 || count > int.MaxValue) return [];
        return unsafe(new ReadOnlySpan<long>(_ptr + offset, (int)count).ToArray());
    }

    public override string ToString() => $"0x{(ulong)_ptr:X}";
}

