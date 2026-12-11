using CoreSharp.Common;
using CoreSharp.Wrappers;
using CoreSharp.Utils;
using System.Text;

[assembly: CoreModuleWrapper(0xAB0BA, "2.0", "3.0.1")]

namespace CoreSharp.Common;

[Operation(0xAB0BA, 0xAB0BA)]
public static class NewAbobaOperation
{
    public static Operation Create() => Operation.CreateNew(0xAB0BA, null);
}

[Operation(0xAB0BA, 179)]
public static class NewTextOperation
{
    public static Operation Create(string text)
    {
        UniversalBuilder args = new();
        args.AddInlineString(text);
        return Operation.CreateNew(179, args);
    }
}

[Operation(0xAB0BA, 57)]
public static class AddAnchorOperation
{
    public static Operation Create(Operation Op, Anchor NewAnchor, Anchor BaseAnchor, long Offset)
    {
        UniversalBuilder args = new();
        args.AddOp(Op);
        args.AddU64(BaseAnchor.Id);
        args.AddI64(Offset);
        args.AddU64(NewAnchor.Id);
        return Operation.CreateNew(57, args);
    }

    extension(Operation op)
    {
        public Operation AddAnchor(Anchor NewAnchor, Anchor BaseAnchor, long Offset) =>
            Create(op, NewAnchor, BaseAnchor, Offset);
    }
}

[Operation(0xAB0BA, 58)]
public static class AddTextOperation
{
    public static Operation Create(Operation Op, string Text, Anchor BaseAnchor, long Offset)
    {
        UniversalBuilder args = new();
        args.AddOp(Op);
        args.AddU64(BaseAnchor.Id);
        args.AddI64(Offset);
        args.AddInlineString(Text);
        return Operation.CreateNew(58, args);
    }

    extension(Operation op)
    {
        public Operation AddText(string Text, Anchor BaseAnchor, long Offset) =>
            Create(op, Text, BaseAnchor, Offset);
    }
}

[Statistic(0xAB0BA, 0xBAD)]
public sealed class GetTextStatistic : RefStatistic<GetTextStatistic, string>, IStatisticFactory<GetTextStatistic>
{
    public static ulong StaticTypeId => 0xBAD;
    private GetTextStatistic(IStatisticSource source) : base(source) {}
    static GetTextStatistic IStatisticFactory<GetTextStatistic>.CreateFromSource(IStatisticSource source) => new(source);

    public static GetTextStatistic Start(Operation Op, NetworkNode? OnNode = null) =>
        Start(Op, new(1), 0, new(2), 0, OnNode);

    public static GetTextStatistic Start(Operation Op, Anchor Anchor, long LeftOffset, long RightOffset, NetworkNode? OnNode = null) =>
        Start(Op, Anchor, LeftOffset, Anchor, RightOffset, OnNode);

    public static GetTextStatistic Start(Operation Op, Anchor LeftAnchor, long LeftOffset, Anchor RightAnchor, long RightOffset, NetworkNode? OnNode = null)
    {
        UniversalBuilder args = new();
        args.AddOp(Op);
        args.AddU64(LeftAnchor.Id);
        args.AddI64(LeftOffset);
        args.AddU64(RightAnchor.Id);
        args.AddI64(RightOffset);
        return Start(OnNode ?? NetworkNode.Self(), new(0xBAD, args));
    }

    protected override string ParseResult(UniversalPtr ptr)
    {
        var count = ptr.GetI64(0);
        var data = ptr.Offset(8);
        StringBuilder answer = new();
        for (long i = 0; i < count; ++i)
        {
            var segData = data.GetPtr(24 * i + 8);
            var segSize = data.GetU64(24 * i + 16);
            var bytes = segData.GetBytes(0, segSize);
            answer.Append(Encoding.UTF8.GetString(bytes));
        }
        return answer.ToString();
    }
}

[Statistic(0xAB0BA, 0xF00D)]
public sealed class GetOffsetStatistic : ValStatistic<GetOffsetStatistic, long>, IStatisticFactory<GetOffsetStatistic>
{
    public static ulong StaticTypeId => 0xBAD;
    private GetOffsetStatistic(IStatisticSource source) : base(source) {}
    static GetOffsetStatistic IStatisticFactory<GetOffsetStatistic>.CreateFromSource(IStatisticSource source) => new(source);

    public static GetOffsetStatistic Start(Operation Op, Anchor RelativeTo, Anchor Anchor, NetworkNode? OnNode = null)
    {
        UniversalBuilder args = new();
        args.AddOp(Op);
        args.AddU64(RelativeTo.Id);
        args.AddU64(Anchor.Id);
        return Start(OnNode ?? NetworkNode.Self(), new(0xF00D, args));
    }

    protected override long ParseResult(UniversalPtr ptr)
    {
        return ptr.AsI64();
    }
}
