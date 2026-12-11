using System.Management.Automation;
using CoreRepl;
using CoreSharp.Wrappers;

namespace CoreRepl.Cmdlets;

public abstract class RootOperationBaseCmdlet : PSCmdlet {
}

public abstract class AddOperationBaseCmdlet : PSCmdlet {
    [Parameter(Mandatory = true, ValueFromPipeline = true)]
    public Operation Operations { get; set; } = null!;
}
