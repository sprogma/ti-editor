@{
    RootModule        = 'scripts/Loader.psm1'
    
    ModuleVersion     = '2.0.0'
    
    GUID              = '5e62fb67-b98f-4452-aac0-b6ede849c7cb'
    
    Author            = 'sprogma@github.com'
    Description       = 'REPL editor frontend for ti-editor project'
    
    PowerShellVersion = '7.5'
    
    RequiredAssemblies = @(
        'CoreSharp.dll'
        'CoreSharp.Common.dll'
    )
    NestedModules     = @(
        'CoreRepl.dll'
    )

    FunctionsToExport = @(
        'Start-Repl'
    )
    CmdletsToExport   = @( '*' ) # because them are source-generating TODO: generate psd automatically
    VariablesToExport = @(
    )
    AliasesToExport   = @(
    )
}

