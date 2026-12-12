using namespace CoreSharp.Wrappers
using namespace CoreSharp.Common

function Start-Repl {
    param(
        [scriptblock]$Configuration,
        [ValidateSet('Unrestricted', 'Partial', 'Strict', 'Spartan')]
        [string]$DslMode = $null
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

    # create config here to load library BEFORE getting it's version
    $cfg = [Config]::new()

    $ModuleVersion = (Get-Module | ? {$_.Guid -eq "5e62fb67-b98f-4452-aac0-b6ede849c7cb"}).Version
    if ($ModuleVersion.Count -gt 1) {
        $ModuleVersion = $ModuleVersion[0]
    }
    
    $mod = (Get-Process -Id $PID).Modules | Where-Object ModuleName -match '^(lib)?core\.(dll|so)(\.|$)' | Select-Object -First 1
    $CoreVersion = if ($IsWindows) {
        $mod.FileVersionInfo.FileVersion
    } elseif ($mod) {
        $realPath = (Get-Item $mod.FileName).ResolvedTarget ?? $mod.FileName
        if ($realPath -match '\.so\.([\d\.]+)$') { $Matches[1] }
    }
    
    $PwshVersion = $PSVersionTable.PSVersion.ToString()
    
    
    $text = "my text"
    $pad  = [math]::Floor(($w + $text.Length) / 2)
    Write-Host "$CRc$(center '<< CoreRepl Editor >>' '=')$CRz"
    Write-Host "$CRn    CoreRepl version:     $ModuleVersion $CRz"
    Write-Host "$CRn    Editor Core version:  $CoreVersion   $CRz"
    Write-Host "$CRn    Pwsh version:         $PwshVersion   $CRz"
    Write-Host "$CRc$(center '' '=')$CRz"

    # load configuration & init

    & {
        $functionsToInject = @{
            'Add-Str'    = { param ([string]$Key, [string[]]$Value) foreach ($v in $Value) { $cfg.AddString($Key, $v) } }
            'Add-Int'    = { param ([string]$Key, [long[]]$Value) foreach ($v in $Value) { $cfg.AddInt($Key, $v) } }
            'Add-Flt'    = { param ([string]$Key, [double[]]$Value) foreach ($v in $Value) { $cfg.AddFloat($Key, $v) } }
            'Add-Module' = { param ([string]$Path) $cfg.AddString("module.path", $Path) }
        }
        $Configuration.InvokeWithContext($functionsToInject, @()) | Out-Null
    }
    
    $initRes = $cfg.InitSystems()
    if ($initRes -ne 0) {
        Write-Host "${CRr}CoreRepl initialization failed:$CRz"
        Write-Host "${CRr}Init systems call was failed with code $initRes$CRz"
        throw "Init systems failed with code $initRes"
    }

    # check for wrappers
    $supported = [ModuleRegistry]::ModuleWrappers
    $mods = [CoreModule]::List() | % Info
    foreach ($mod in $mods) {
        Write-Host "Using Module [$($mod.Id)] $CRy$($mod.Name)$CRz version $($mod.Version) ${CRd}from $($mod.LoadedPath)$CRz"
    }
    foreach ($mod in $mods) {
        $value = $null
        if ($supported.TryGetValue($mod.Id, [ref]$value)) {
            if (!$value.Supports($mod.Version)) {
                Write-Host "${CRr}Warning:${CRz} ${CRy}Module [$($mod.Id)] has outdated available CoreRepl wrappers: available versions from $($value.Min) to $($value.Max), got $($mod.Version)$CRz"
            }
        } else {
            Write-Host "${CRr}Warning:${CRz} Module [$($mod.Id)] has no available CoreRepl wrappers."
        }
    }

    $info = @{}
    if ($DslMode -ne $null) { $info.DslMode = $DslMode }
    Apply-Constraints @info
    
    Write-Host "System configuration succeeded" -Fore green
}
