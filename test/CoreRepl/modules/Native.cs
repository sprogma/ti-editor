using System.Management.Automation;
using System.Text;
using CoreApiWrapper;

[assembly: ModuleWrapper(0xAB0BA, "2.0", "3.0")]

namespace CoreApiWrapper.Native;

[Cmdlet(VerbsCommon.New, "Aboba")]
[OutputType(typeof(Operation))]
public class NewAbobaCommand : RootOperationBaseCmdlet
{
    protected override void EndProcessing()
    {
        WriteObject(new Operation(OperationHandle.Create(0xAB0BA, null)));
    }
}

[Cmdlet(VerbsCommon.New, "Text")]
[OutputType(typeof(Operation))]
public class NewTextCommand : RootOperationBaseCmdlet
{
    [Parameter(Mandatory = true, Position = 0)]
    public string Text { get; set; } = null!;
    
    protected override void EndProcessing()
    {
        UniversalBuilder args = new();
        args.AddInlineString(Text);
        WriteObject(new Operation(OperationHandle.Create(179, args)));
    }
}

[Cmdlet(VerbsCommon.Add, "Anchor")]
[OutputType(typeof(Operation))]
public class AddAnchorCommand : AddOperationBaseCmdlet
{
    [Parameter(Mandatory = true, Position = 0)]
    public Anchor NewAnchor { get; set; }
    
    [Parameter(Mandatory = true, Position = 1)]
    public Anchor BaseAnchor { get; set; }
    
    [Parameter(Mandatory = true, Position = 2)]
    public long Offset { get; set; }
    
    protected override void ProcessRecord()
    {
        UniversalBuilder args = new();
        args.AddOp(Operations);
        args.AddU64(BaseAnchor.Id);
        args.AddI64(Offset);
        args.AddU64(NewAnchor.Id);
        WriteObject(new Operation(OperationHandle.Create(57, args)));
    }
}

[Cmdlet(VerbsCommon.Add, "Text")]
[OutputType(typeof(Operation))]
public class AddTextCommand : AddOperationBaseCmdlet
{
    [Parameter(Mandatory = true, Position = 0)]
    public string Text { get; set; } = null!;
    
    [Parameter(Mandatory = true, Position = 1)]
    public Anchor BaseAnchor { get; set; }
    
    [Parameter(Mandatory = true, Position = 2)]
    public long Offset { get; set; }
    
    protected override void ProcessRecord()
    {
        UniversalBuilder args = new();
        args.AddOp(Operations);
        args.AddU64(BaseAnchor.Id);
        args.AddI64(Offset);
        args.AddInlineString(Text);
        WriteObject(new Operation(OperationHandle.Create(58, args)));
    }
}

public sealed class GetTextStatistic : RefStatistic<string>
{
    internal GetTextStatistic(TaskHandle task) : base(task) { }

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

[Cmdlet(VerbsCommon.Get, "Text", DefaultParameterSetName = "FullRange")]
[OutputType(typeof(GetTextStatistic))]
public class GetTextCommand : StatisticBaseCmdlet
{    
    [Parameter(Mandatory = true, Position = 0, ParameterSetName = "OneAnchorRange")]
    public Anchor Anchor { get; set; }

    [Parameter(Mandatory = true, Position = 1, ParameterSetName = "OneAnchorRange")]
    public long Left { get; set; }

    [Parameter(Mandatory = true, Position = 2, ParameterSetName = "OneAnchorRange")]
    public long Right { get; set; }
    
    [Parameter(Mandatory = true, Position = 0, ParameterSetName = "TwoAnchorsRange")]
    public Anchor LeftAnchor { get; set; }

    [Parameter(Mandatory = true, Position = 1, ParameterSetName = "TwoAnchorsRange")]
    public long LeftOffset { get; set; }

    [Parameter(Mandatory = true, Position = 2, ParameterSetName = "TwoAnchorsRange")]
    public Anchor RightAnchor { get; set; }

    [Parameter(Mandatory = true, Position = 3, ParameterSetName = "TwoAnchorsRange")]
    public long RightOffset { get; set; }

    [Parameter(ParameterSetName = "FullRange")]
    public SwitchParameter FullRange { get; set; }

    protected override void ProcessRecord()
    {
        if (ParameterSetName == "FullRange")
        {
            LeftAnchor = new(1);
            LeftOffset = 0;
            RightAnchor = new(2);
            RightOffset = 0;
        }
        else if (ParameterSetName == "OneAnchorRange") 
        {
            LeftAnchor = Anchor;
            LeftOffset = Left;
            RightAnchor = Anchor;
            RightOffset = Right;
        }

        UniversalBuilder args = new();
        args.AddOp(Operations);
        args.AddU64(LeftAnchor.Id);
        args.AddI64(LeftOffset);
        args.AddU64(RightAnchor.Id);
        args.AddI64(RightOffset);

        RequestItem req = new(0xBAD, args);
        foreach (var task in CoreNetwork.Run(OnNode.Id, req)) 
        {
            WriteObject(new GetTextStatistic(task));
        }
    }
}

public class GetOffsetStatistic : ValStatistic<long> {
    internal GetOffsetStatistic(TaskHandle task) : base(task) { }

    protected override long ParseResult(UniversalPtr ptr) {
        return ptr.AsI64();
    }
}

[Cmdlet(VerbsCommon.Get, "Offset")]
[OutputType(typeof(GetOffsetStatistic))]
public class GetOffsetCommand : StatisticBaseCmdlet
{
    [Parameter(Mandatory = true, Position = 0)]
    public Anchor RelativeTo { get; set; }

    [Parameter(Mandatory = true, Position = 1)]
    public Anchor Anchor { get; set; }

    protected override void ProcessRecord()
    {
        UniversalBuilder args = new();
        args.AddOp(Operations);
        args.AddU64(RelativeTo.Id);
        args.AddU64(Anchor.Id);

        RequestItem req = new(0xF00D, args);
        foreach (var task in CoreNetwork.Run(OnNode.Id, req)) 
        {
            WriteObject(new GetOffsetStatistic(task));
        }
    }
}
