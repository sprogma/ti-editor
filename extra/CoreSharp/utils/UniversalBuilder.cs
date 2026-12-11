using CoreSharp.Wrappers;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Text;

namespace CoreSharp.Utils;

public sealed class UniversalBuilder : IDisposable
{
    private readonly List<byte> _buffer = [];
    private readonly List<UniversalBuilder> _children = [];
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
                unsafe
                {
                    CollectionsMarshal.AsSpan(_buffer).CopyTo(new Span<byte>(_nativePtr, _allocatedSize));
                }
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

    private UniversalBuilder AddPrimitive<T>(T value) where T : unmanaged
    {
        Align(Unsafe.SizeOf<T>());
        Span<byte> bytes = stackalloc byte[Unsafe.SizeOf<T>()];
        unsafe
        {
            MemoryMarshal.Write(bytes, in value);
        }
        _buffer.AddRange(bytes);
        return this;
    }

    public UniversalBuilder AddU8(byte val) { _buffer.Add(val); return this; }
    public UniversalBuilder AddI8(sbyte val) { _buffer.Add((byte)val); return this; }
    public UniversalBuilder AddI16(short val) => AddPrimitive(val);
    public UniversalBuilder AddU16(ushort val) => AddPrimitive(val);
    public UniversalBuilder AddI32(int val) => AddPrimitive(val);
    public UniversalBuilder AddU32(uint val) => AddPrimitive(val);
    public UniversalBuilder AddI64(long val) => AddPrimitive(val);
    public UniversalBuilder AddU64(ulong val) => AddPrimitive(val);
    public UniversalBuilder AddF32(float val) => AddPrimitive(val);
    public UniversalBuilder AddF64(double val) => AddPrimitive(val);

    public UniversalBuilder AddOp(Operation val) => AddU64(val.Id);

    public UniversalBuilder AddPtr(UniversalBuilder? child)
    {
        if (child == null) return AddPrimitive((nuint)0);

        _children.Add(child);
        return AddPrimitive((nuint)child.Pointer);
    }

    public UniversalBuilder AddBytes(ReadOnlySpan<byte> data)
    {
        _buffer.AddRange(data);
        return this;
    }

    public UniversalBuilder AddInlineString(string str)
    {
        int maxByteCount = Encoding.UTF8.GetMaxByteCount(str.Length);
        Span<byte> temp = maxByteCount <= 256 ? stackalloc byte[maxByteCount] : new byte[maxByteCount];
        int written = Encoding.UTF8.GetBytes(str, temp);
        _buffer.AddRange(temp[..written]);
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
            _allocatedSize = 0;
        }
    }

    public void Dispose()
    {
        FreeNative();
        GC.SuppressFinalize(this);
    }

    ~UniversalBuilder() => FreeNative();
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

