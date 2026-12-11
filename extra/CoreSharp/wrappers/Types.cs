using CoreSharp.Native;
using System.Text;

namespace CoreSharp.Wrappers;

public readonly record struct Anchor(ulong Id)
{
    public Anchor(long id) : this(unchecked((ulong)id)) { }
    
    public override string ToString() => $"Anchor<{Id}>";
}