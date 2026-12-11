using System.Management.Automation;
using System.Text;
using CoreRepl;
using CoreSharp.Wrappers;

namespace CoreRepl.Cmdlets;

[Cmdlet(VerbsCommunications.Receive, "Stat")]
public class ReceiveStatCommand : PSCmdlet
{
    [Parameter(Mandatory = true, ValueFromPipeline = true)]
    public Statistic Statistics { get; set; } = null!;

    [Parameter]
    public SwitchParameter NoWait { get; set; }

    [Parameter]
    public SwitchParameter NoEnumerate { get; set; }
    
    protected override void ProcessRecord()
    {
        if (NoWait.IsPresent) {
            WriteObject(Statistics.PollGenericResult(), enumerateCollection: !NoEnumerate.IsPresent);
        } else {
            WriteObject(Statistics.GetGenericResult(), enumerateCollection: !NoEnumerate.IsPresent);
        }
    }
}
