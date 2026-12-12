param(
    [parameter(Mandatory=$true)]
    [int]$Port,
    [switch]$Spartan
)

Import-Module "$PSScriptRoot/CoreRepl.psd1"

$info = @{
    Configuration = {
        Add-Module "$PSScriptRoot/../../../../native/native.dll"
        Add-Int net.idle_timeout 60000
        Add-Int net.port $Port
        Add-Int network.run 1
        Add-Flt random.parameter 1.42, 0.83, 0.123
    }
    DslMode = ($Spartan ? 'Spartan' : $null)
}

Start-Repl @info
