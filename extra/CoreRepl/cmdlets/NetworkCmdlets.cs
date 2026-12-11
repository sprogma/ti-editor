using System.Management.Automation;
using System.Text;
using System.Net;
using CoreRepl;
using CoreSharp.Wrappers;

namespace CoreRepl.Cmdlets;


[Cmdlet(VerbsCommunications.Connect, "Node", DefaultParameterSetName = "Direct")]
[OutputType(typeof(NetworkNode))]
public class ConnectNodeCommand : PSCmdlet
{
    [Parameter(Mandatory = true, Position = 0, ParameterSetName = "Direct", ValueFromPipeline = true)]
    public IPEndPoint Address { get; set; } = null!;
    
    protected override void ProcessRecord()
    {
        if (ParameterSetName == "Direct")
        {
            // TODO: make it return new peer
            NetworkNode.Connect(Address.Address.ToString(), (ushort)Address.Port);
            WriteInformation(new InformationRecord("Peer is connecting...", "ConnectNodeCommand"));
        }
        else
        {
            // TODO: add nat variant
        }
    }
}

[Cmdlet(VerbsCommon.Get, "Node")]
[OutputType(typeof(NetworkNode))]
public class GetNodeCommand : PSCmdlet
{
    [Parameter(Mandatory = false)]
    public SwitchParameter Self { get; set; }

    protected override void EndProcessing()
    {
        if (Self.IsPresent) {
            WriteObject(NetworkNode.Self());
        } else {
            WriteObject(NetworkNode.List(), enumerateCollection: true);
        }
    }
}


[Cmdlet(VerbsCommon.Get, "NodeStats")]
[OutputType(typeof(NetworkNodeStats))]
public class GetNodeStatsCommand : PSCmdlet
{
    [Parameter(Mandatory = true, Position = 0, ValueFromPipeline = true)]
    public NetworkNode Nodes { get; set; }
    
    protected override void ProcessRecord()
    {
        WriteObject(Nodes.GetStats());
    }
}
