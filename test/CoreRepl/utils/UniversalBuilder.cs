using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;

namespace CoreApiWrapper;

public sealed unsafe class UniversalBuilder : IDisposable
{
    private readonly List<byte> _buffer = new();
    private readonly List<UniversalBuilder> _children = new();
    private void* _nativePtr;
    private int _allocatedSize;

    public void* Pointer
    {
        get
        {
            if (_buffer.Count == 0) return null;

            if (_nativePtr == null || _allocatedSize != _buffer.Count)
            {
                if (_nativePtr != null) NativeMemory.Free(_nativePtr);
                _allocatedSize = _buffer.Count;
                _nativePtr = NativeMemory.Alloc((nuint)_allocatedSize);
                CollectionsMarshal.AsSpan(_buffer).CopyTo(new Span<byte>(_nativePtr, _allocatedSize));
            }
            return _nativePtr;
        }
    }

    public ulong Size => (ulong)_buffer.Count;

    public void Align(int alignment)
    {
        int rem = _buffer.Count % alignment;
        if (rem != 0)
        {
            int pad = alignment - rem;
            for (int i = 0; i < pad; i++) _buffer.Add(0);
        }
    }

    public UniversalBuilder AddU8(byte val) { _buffer.Add(val); return this; }
    public UniversalBuilder AddI8(sbyte val) { _buffer.Add((byte)val); return this; }
    public UniversalBuilder AddI16(short val) { Align(2); AddBytes(BitConverter.GetBytes(val)); return this; }
    public UniversalBuilder AddU16(ushort val) { Align(2); AddBytes(BitConverter.GetBytes(val)); return this; }
    public UniversalBuilder AddI32(int val) { Align(4); AddBytes(BitConverter.GetBytes(val)); return this; }
    public UniversalBuilder AddU32(uint val) { Align(4); AddBytes(BitConverter.GetBytes(val)); return this; }
    public UniversalBuilder AddI64(long val) { Align(8); AddBytes(BitConverter.GetBytes(val)); return this; }
    public UniversalBuilder AddU64(ulong val) { Align(8); AddBytes(BitConverter.GetBytes(val)); return this; }
    public UniversalBuilder AddF32(float val) { Align(4); AddBytes(BitConverter.GetBytes(val)); return this; }
    public UniversalBuilder AddF64(double val) { Align(8); AddBytes(BitConverter.GetBytes(val)); return this; }
    
    public UniversalBuilder AddOp(Operation val) { AddU64(val.Handle.Id); return this; }

    public UniversalBuilder AddPtr(UniversalBuilder? child)
    {
        Align(IntPtr.Size);
        if (child == null)
        {
            AddBytes(BitConverter.GetBytes((nuint)0));
            return this;
        }

        _children.Add(child);
        AddBytes(BitConverter.GetBytes((nuint)child.Pointer));
        return this;
    }

    public UniversalBuilder AddBytes(ReadOnlySpan<byte> data)
    {
        foreach (var b in data) _buffer.Add(b);
        return this;
    }

    public UniversalBuilder AddInlineString(string str)
    {
        AddBytes(Encoding.UTF8.GetBytes(str));
        return this;
    }

    public UniversalBuilder AddCString(string? str)
    {
        if (str == null) return AddPtr(null);

        var child = new UniversalBuilder().AddInlineCString(str);
        return AddPtr(child);
    }

    public UniversalBuilder AddInlineCString(string str)
    {
        AddInlineString(str);
        _buffer.Add(0);
        return this;
    }

    private void FreeNative()
    {
        if (_nativePtr != null)
        {
            NativeMemory.Free(_nativePtr);
            _nativePtr = null;
        }
    }

    public void Dispose()
    {
        FreeNative();
        GC.SuppressFinalize(this);
    }

    ~UniversalBuilder()
    {
        FreeNative();
    }
}

public sealed class RequestItem : IDisposable
{
    public ulong RequestType { get; }
    public UniversalBuilder Args { get; }

    public RequestItem(ulong requestType, UniversalBuilder args)
    {
        RequestType = requestType;
        Args = args;
    }

    public void Dispose() => Args.Dispose();
}


