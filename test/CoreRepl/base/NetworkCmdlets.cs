using System.Management.Automation;
using System.Text;
using System.Net;
using CoreApiWrapper;

namespace CoreApiWrapper.Network;


[Cmdlet(VerbsCommunications.Connect, "Node", DefaultParameterSetName = "Direct")]
[OutputType(typeof(NetworkNode))]
public class ConnectNodeCommand : OperationBaseCmdlet
{
    [Parameter(Mandatory = true, Position = 0, ParameterSetName = "Direct", ValueFromPipeline = true)]
    public IPEndPoint Address { get; set; } = null!;
    
    protected override void ProcessRecord()
    {
        if (ParameterSetName == "Direct")
        {
            WriteObject(new NetworkNode(CoreNetwork.ConnectDirect(
                Address.Address.ToString(), 
                (ushort)Address.Port)));
        }
        else
        {
            // TODO: add nat variant
        }
    }
}

[Cmdlet(VerbsCommon.Get, "Node")]
[OutputType(typeof(NetworkNode))]
public class GetNodeCommand : OperationBaseCmdlet
{    
    protected override void EndProcessing()
    {
        foreach (var node in CoreNetwork.ListNode()) {
            WriteObject(new NetworkNode(node));
        }
    }
}


