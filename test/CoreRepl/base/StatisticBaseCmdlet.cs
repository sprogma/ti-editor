using System.Management.Automation;

namespace CoreApiWrapper;

public abstract class StatisticBaseCmdlet : PSCmdlet {
    [Parameter(Mandatory = true, ValueFromPipeline = true)]
    public Operation Operations { get; set; } = null!;
        
    [Parameter()]
    [Alias("On")]
    public NetworkNode OnNode { get; set; } = NetworkNode.Self();
}



