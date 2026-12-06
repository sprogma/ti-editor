using namespace CoreApiWrapper

function Init-Repl {
    param(
        [string]$ModuleVersion
    )
    
    $CRc   = $PSStyle.Foreground.BrightCyan
    $CRr   = $PSStyle.Foreground.BrightRed
    $CRb   = $PSStyle.Foreground.BrightBlue
    $CRg  = $PSStyle.Foreground.BrightGreen
    $CRw   = $PSStyle.Foreground.BrightBlack
    $CRz  = $PSStyle.Reset
    $CRn  = ''
    
    $w = ($Host.UI.RawUI.WindowSize.Width) ?? 80
    
    function center ([string]$s) {
        $lp = [math]::Max(0, [math]::Floor(($w - $s.Length) / 2))
        $rp = [math]::Max(0, $w - $s.Length - $lp)
        return (' ' * $lp) + $s + (' ' * $rp)
    }

    $ConfigPath = [System.IO.Path]::GetFullPath("$PSScriptRoot/../config.ps1")
    if (!(Test-Path $ConfigPath)) {
        throw "$ConfigPath does not exists. Editor unable to start without configuration file"
    }

    # create config here to load library BEFORE getting it's version
    $cfg = [CoreConfig]::new()

    $mod = (Get-Process -Id $PID).Modules | ? { $_.ModuleName -match '^(lib)?core\.(dll|so)' }
    Write-Host "$($mod.Count) modules:"
    Write-Host "$mod"
    $CoreVersion = if ($IsWindows) {
        $mod.FileVersionInfo.FileVersion
    } elseif ($mod.FileName -match '\.so\.([\d\.]+)$') {
        $Matches[1]
    }
    $PwshVersion = $PSVersionTable.PSVersion.ToString()
    
    
    $text = "my text"
    $pad  = [math]::Floor(($w + $text.Length) / 2)
    Write-Host "$CRc$('=' * $w)$CRz"
    Write-Host "$CRc$(center '<< repl >>')$CRz"
    Write-Host "$CRn    ReplCore version:     $ModuleVersion $CRz"
    Write-Host "$CRn    Editor Core version:  $CoreVersion   $CRz"
    Write-Host "$CRn    Pwsh version:         $PwshVersion   $CRz"
    Write-Host "$CRn    Config file:          $ConfigPath    $CRz"
    Write-Host "$CRc$('=' * $w)$CRz"

    & {        
        function Add-Str {
            param ([string]$Key, [string[]]$Value)
            foreach ($v in $Value) { $cfg.AddString($Key, $v) }
        }
        function Add-Int {
            param ([string]$Key, [long[]]$Value)
            foreach ($v in $Value) { $cfg.AddInt($Key, $v) }
        }
        function Add-Flt {
            param ([string]$Key, [double[]]$Value)
            foreach ($v in $Value) { $cfg.AddFloat($Key, $v) }
        }

        & $ConfigPath | Out-Null
    }
    
    $initRes = $cfg.InitSystems()
    if ($initRes -ne 0) {
        throw "Init systems failed with code $initRes"
    }
    Write-Host "System configuration succeeded" -Fore green
}
