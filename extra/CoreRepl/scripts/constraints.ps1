


function Apply-Constraints {
    param(
        [ValidateSet('Unrestricted', 'Partial', 'Strict', 'Spartan')]
        [string]$DslMode = 'Strict'
    )

    if ($DslMode -eq 'Unrestricted') {
        Write-Host "DSL mode: Unrestricted (all standard modules and commands available)" -ForegroundColor Green
        return
    }

    Write-Host "Warning: DSL enabled ($DslMode mode). To change behaviour, see constraints.ps1 file" -ForegroundColor Yellow
    $global:PSModuleAutoLoadingPreference = 'None'

    $allowedModules = @(
        'Microsoft.PowerShell.Core',
        'Microsoft.PowerShell.Management',
        'Microsoft.PowerShell.Utility',
        'PSReadLine',
        'CoreRepl'
    )
    Get-Module | Where-Object { $_.Name -notin $allowedModules } | Remove-Module -Force

    if ($DslMode -eq 'Partial') {
        return
    }

    $engineHooks = @(
        'Out-Default'
        'Out-LineOutput'
        'Format-Default'
        'TabExpansion2'
        'prompt'
        'PSConsoleHostReadLine'
        'Get-FormatData'
        'Select-Xml'
    )
    
    $onlyAlias = @{
        'Strict' = @(
            'Where-Object'      # ? / where
            'ForEach-Object'    # % / foreach
            'Format-Table'      # ft
            'Format-List'       # fl
            'Format-Wide'       # fw
            'Sort-Object'       # sort
            'Group-Object'      # group
            'Measure-Object'    # measure
            'Compare-Object'    # diff / compare
            'Tee-Object'        # tee
            'Out-String'        # oss
            'Get-Content'       # cat / gc
            'Set-Content'       # sc
            'Add-Content'       # ac
            'Clear-Content'     # clc
            'Copy-Item'         # cp / copy / cpi
            'Move-Item'         # mv / move / mi
            'Remove-Item'       # rm / del / ri
            'Rename-Item'       # rni / ren
            'New-Item'          # ni
            'Get-Item'          # gi
            'Push-Location'     # pushd
            'Pop-Location'      # popd
            'Get-Location'      # pwd / gl
            'Get-History'       # h / ghy
            'Invoke-History'    # r / ihy
            'Get-Alias'         # gal
            'Set-Alias'         # sal
        )
        'Spartan' = @(
            'Where-Object'      # ?
            'ForEach-Object'    # %
            'Format-Table'      # ft
            'Format-List'       # fl
            'Sort-Object'       # sort
            'Group-Object'      # group
            'Measure-Object'    # measure
            'Select-Object'     # select
            'Select-String'     # sls
            'Get-Member'        # gm
            'Get-ChildItem'     # ls / dir / gci
            'Get-Item'          # gi
            'Get-Content'       # cat / gc
            'Set-Content'       # sc
            'Get-History'       # h / ghy
            'Remove-Item'       # rm / del
            'Copy-Item'         # cp
            'Move-Item'         # mv
            'New-Item'          # ni
            'Set-Location'      # cd / sl
            'Clear-Host'        # cls / clear
            'Out-Host'          # oh
            'Out-GridView'      # ogv
            'Start-Job'         # sajb
            'Stop-Job'          # spjb
            'Get-Job'           # gjb
            'Wait-Job'          # wjb
            'Receive-Job'       # rcjb
            'Remove-Job'        # rjb
        )
    }[$DslMode]

    $fullyRetaining = @{
        'Strict' = @(
            'Get-Random'
            'Get-Command'
            'Get-Help'
            'Get-Member'
            'Select-Object'
            'Select-String'
            'Get-ChildItem'
            'Set-Location'
            'Out-Host'
            'Out-Null'
            'Clear-Host'
            'Write-Host'
            'Split-Path'
            'Resolve-Path'
            'Test-Path'
            'Write-Output'
            'Get-Variable'
            'Remove-Variable'
            'Test-Path'
            'Join-Path'
            'ConvertTo-Json'
            'ConvertFrom-Json'
            'Start-Job'
            'Stop-Job'
            'Get-Job'
            'Wait-Job'
            'Receive-Job'
            'Remove-Job'
            'Get-Date'
            'Get-Random'
            'Measure-Command'
            'mkdir'
            'l' # common alias for ls, may be realizated as function
        )
        'Spartan' = @(
            'Get-Command'
            'Get-Help'
            'Write-Host'
            'Write-Output'
            'Get-Date'
            'Get-Random'
            'Measure-Command'
            'mkdir'
            'l' # common alias for ls, may be realizated as function
        )
    }[$DslMode]

    $RemoveUserFunctions = ($DslMode -eq 'Spartan')
    
    $notPrivate = $engineHooks + $fullyRetaining
    Get-Command -CommandType Cmdlet, Function | Where-Object {
        $_.Name -notin $notPrivate -and 
        $_.Source -ne 'CoreRepl' -and 
        ($RemoveUserFunctions -or -not [string]::IsNullOrEmpty($_.Source))
    } | ForEach-Object {
        $_.Visibility = 'Private'
    }

    Get-Command -CommandType Alias | Where-Object {
        $target = $_.ResolvedCommand
        $isTargetHidden = (-not $target) -or ($target.Visibility -eq 'Private')

        $isTargetHidden -and ($target.Name -notin $onlyAlias)
    } | ForEach-Object {
        $_.Visibility = 'Private'
    }
}

