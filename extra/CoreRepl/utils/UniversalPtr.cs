using System;
using System.Runtime.InteropServices;

namespace CoreApiWrapper;

public readonly unsafe struct UniversalPtr
{
    private readonly byte* _ptr;

    public UniversalPtr(void* ptr) => _ptr = (byte*)ptr;
    public UniversalPtr(IntPtr ptr) => _ptr = (byte*)ptr;
    public UniversalPtr() => _ptr = null;

    public bool IsNull => _ptr == null;
    public IntPtr Raw => (IntPtr)_ptr;

    public UniversalPtr Add(long byteOffset) => new(_ptr + byteOffset);

    public byte GetU8(long offset = 0) => *(_ptr + offset);
    public sbyte GetI8(long offset = 0) => *(sbyte*)(_ptr + offset);
    public short GetI16(long offset = 0) => *(short*)(_ptr + offset);
    public ushort GetU16(long offset = 0) => *(ushort*)(_ptr + offset);
    public int GetI32(long offset = 0) => *(int*)(_ptr + offset);
    public uint GetU32(long offset = 0) => *(uint*)(_ptr + offset);
    public long GetI64(long offset = 0) => *(long*)(_ptr + offset);
    public ulong GetU64(long offset = 0) => *(ulong*)(_ptr + offset);
    public float GetF32(long offset = 0) => *(float*)(_ptr + offset);
    public double GetF64(long offset = 0) => *(double*)(_ptr + offset);

    public Operation GetOp(long offset = 0) => new(new OperationHandle(GetU64()));

    public UniversalPtr GetPtr(long offset = 0) => new(*(void**)(_ptr + offset));
    public UniversalPtr Offset(long offset = 0) => new((void*)(_ptr + offset));
    
    public ulong AsU64() => (ulong)_ptr;
    public long AsI64() => (long)_ptr;

    public string? GetCString(long offset = 0)
    {
        byte* strPtr = *(byte**)(_ptr + offset);
        return strPtr == null ? null : Marshal.PtrToStringUTF8((IntPtr)strPtr);
    }

    public byte[] GetBytes(long offset, ulong count)
    {
        if (_ptr == null || count > int.MaxValue) return Array.Empty<byte>();
        var res = new byte[count];
        new ReadOnlySpan<byte>(_ptr + offset, (int)count).CopyTo(res);
        return res;
    }

    public long[] GetI64Array(long offset, ulong count)
    {
        if (_ptr == null || count > int.MaxValue) return Array.Empty<long>();
        var res = new long[count];
        new ReadOnlySpan<long>(_ptr + offset, (int)count).CopyTo(res);
        return res;
    }

    public override string ToString() => $"0x{(ulong)_ptr:X}";
}

