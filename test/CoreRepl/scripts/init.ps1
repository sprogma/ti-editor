using namespace CoreApiWrapper

function Init-Repl {
    param(
        [string]$ModuleVersion
    )
    
    $CRc = $PSStyle.Foreground.BrightCyan
    $CRr = $PSStyle.Foreground.BrightRed
    $CRb = $PSStyle.Foreground.BrightBlue
    $CRg = $PSStyle.Foreground.BrightGreen
    $CRd = $PSStyle.Foreground.BrightBlack
    $CRy = $PSStyle.Foreground.BrightYellow
    $CRz = $PSStyle.Reset
    $CRn = ''
    
    $w = ($Host.UI.RawUI.WindowSize.Width) ?? 80
    
    function center ([string]$s, [string]$fill = ' ') {
        $lp = [math]::Max(0, [math]::Floor(($w - $s.Length) / 2))
        $rp = [math]::Max(0, $w - $s.Length - $lp)
        return ($fill * $lp) + $s + ($fill * $rp)
    }

    $ConfigPath = [System.IO.Path]::GetFullPath("$PSScriptRoot/../config.ps1")
    if (!(Test-Path $ConfigPath)) {
        throw "$ConfigPath does not exists. Editor unable to start without configuration file"
    }

    # create config here to load library BEFORE getting it's version
    $cfg = [Config]::new()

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
    Write-Host "$CRc$(center '<< ReplCore Editor >>' '=')$CRz"
    Write-Host "$CRn    ReplCore version:     $ModuleVersion $CRz"
    Write-Host "$CRn    Editor Core version:  $CoreVersion   $CRz"
    Write-Host "$CRn    Pwsh version:         $PwshVersion   $CRz"
    Write-Host "$CRn    Config file:          $ConfigPath    $CRz"
    Write-Host "$CRc$(center '' '=')$CRz"

    # load configuration & init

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
        function Add-Module {
            param ([string]$Path)
            Add-Str module.path $Path
        }

        & $ConfigPath | Out-Null
    }
    
    $initRes = $cfg.InitSystems()
    if ($initRes -ne 0) {
        Write-Host "${CRr}ReplCore initialization failed:$CRz"
        Write-Host "${CRr}Init systems call was failed with code $initRes$CRz"
        throw "Init systems failed with code $initRes"
    }

    # check for wrappers
    $supported = [ModuleWrappersRegistry]::SupportedModules
    $mods = [Module]::List() | % Info
    foreach ($mod in $mods) {
        Write-Host "Using Module [$($mod.Id)] $CRy$($mod.Name)$CRz version $($mod.Version) ${CRd}from $($mod.LoadedPath)$CRz"
    }
    foreach ($mod in $mods) {
        $value = $null
        if ($supported.TryGetValue($mod.Id, [ref]$value)) {
            if (!$value.Supports($mod.Version)) {
                Write-Host "${CRr}Warning:${CRz} ${CRy}Module [$($mod.Id)] has outdated available ReplCore wrappers: available versions from $($value.Min) to $($value.Max), got $($mod.Version)$CRz"
            }
        } else {
            Write-Host "${CRr}Warning:${CRz} Module [$($mod.Id)] has no available ReplCore wrappers."
        }
    }
    
    Write-Host "System configuration succeeded" -Fore green
}
