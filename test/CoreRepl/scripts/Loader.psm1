if (-not ('CoreApiWrapper.CoreConfig' -as [type])) {
    throw "Direct import of .psm1 is not working. Import manifest file: Import-Module '$PSScriptRoot\CoreRepl.psd1'"
}


$scripts = Get-ChildItem -Path "$PSScriptRoot" -Filter '*.ps1' -Recurse -ErrorAction SilentlyContinue

foreach ($script in $scripts) {
    try {
        . $script.FullName
    } catch {
        Write-Error "Error while loading module file $($script.FullName): $_"
    }
}

$manifestPath = Join-Path $PSScriptRoot '../CoreRepl.psd1'
$manifest = Import-PowerShellDataFile -Path $manifestPath

$ModuleVersion = $manifest.ModuleVersion

$exportParams = @{}

if ($manifest.FunctionsToExport -and $manifest.FunctionsToExport.Count -gt 0) {
    $exportParams['Function'] = $manifest.FunctionsToExport
}
if ($manifest.VariablesToExport -and $manifest.VariablesToExport.Count -gt 0) {
    $exportParams['Variable'] = $manifest.VariablesToExport
}
if ($manifest.AliasesToExport -and $manifest.AliasesToExport.Count -gt 0) {
    $exportParams['Alias'] = $manifest.AliasesToExport
}

if (Get-Command -Name 'Init-Repl' -ErrorAction SilentlyContinue) {
    Init-Repl -ModuleVersion $ModuleVersion
} else {
    throw "Module initialization failed"
}

if ($exportParams.Count -gt 0) {
    Export-ModuleMember @exportParams
} else {
    Export-ModuleMember
}
