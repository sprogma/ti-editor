using System.Management.Automation;

namespace CoreApiWrapper;

public abstract class RootOperationBaseCmdlet : PSCmdlet {
}

public abstract class AddOperationBaseCmdlet : PSCmdlet {
    [Parameter(Mandatory = true, ValueFromPipeline = true)]
    public Operation Operations { get; set; } = null!;
}
