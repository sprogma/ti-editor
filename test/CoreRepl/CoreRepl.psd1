@{
    RootModule        = 'scripts/Loader.psm1'
    
    ModuleVersion     = '1.0.0'
    
    GUID              = '5e62fb67-b98f-4452-aac0-b6ede849c7cb'
    
    Author            = 'sprogma@github.com'
    Description       = 'REPL editor frontend for ti-editor project'
    
    PowerShellVersion = '7.5'

    NestedModules     = @(
        'CoreRepl.dll'
    )

    RequiredAssemblies = @()

    FunctionsToExport = @(
        'Test-Core'
    )
    CmdletsToExport   = @(
        'New-Aboba'
        'New-Text'
        
        'Get-Text'
        'Get-Offset'
    )
    VariablesToExport = @(
    )
    AliasesToExport   = @(
    )
}

