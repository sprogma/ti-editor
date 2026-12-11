using Microsoft.CodeAnalysis;
using System;
using System.Collections.Generic;
using System.Collections.Immutable;
using System.Linq;
using System.Text;

namespace CoreRepl.Generators;

[Generator]
public sealed class CmdletGenerator : IIncrementalGenerator
{
    private const string OperationAttrName = "CoreSharp.Common.OperationAttribute";
    private const string StatisticAttrName = "CoreSharp.Common.StatisticAttribute";
    private const string OperationBaseTypeName = "CoreSharp.Wrappers.Operation";
    public void Initialize(IncrementalGeneratorInitializationContext context)
    {
        var modelsProvider = context.CompilationProvider.Select(static (compilation, _) =>
        {
            var opAttrSymbol = compilation.GetTypeByMetadataName(OperationAttrName);
            var statAttrSymbol = compilation.GetTypeByMetadataName(StatisticAttrName);

            if (opAttrSymbol is null && statAttrSymbol is null)
                return ImmutableArray<ExtractionResult>.Empty;

            var result = new List<ExtractionResult>();

            foreach (var reference in compilation.References)
            {
                if (compilation.GetAssemblyOrModuleSymbol(reference) is not IAssemblySymbol asm)
                    continue;

                if (asm.Name.StartsWith("System", StringComparison.Ordinal) ||
                    asm.Name.StartsWith("Microsoft", StringComparison.Ordinal) ||
                    asm.Name == "netstandard" ||
                    asm.Name == "mscorlib")
                {
                    continue;
                }

                foreach (var type in GetAllTypes(asm.GlobalNamespace))
                {
                    if (type.TypeKind != TypeKind.Class ||
                        type.IsAbstract ||
                        type.DeclaredAccessibility != Accessibility.Public)
                    {
                        continue;
                    }

                    if (opAttrSymbol is not null && HasAttribute(type, opAttrSymbol))
                    {
                        if (ExtractModel(type, isStatistic: false) is { } extraction)
                            result.Add(extraction);
                    }
                    else if (statAttrSymbol is not null && HasAttribute(type, statAttrSymbol))
                    {
                        if (ExtractModel(type, isStatistic: true) is { } extraction)
                            result.Add(extraction);
                    }
                }
            }

            return result.ToImmutableArray();
        });

        context.RegisterSourceOutput(modelsProvider, static (spc, extractions) =>
        {
            foreach (var extraction in extractions)
            {
                GenerateCmdlet(spc, extraction);
            }
        });
    }

    private static IEnumerable<INamedTypeSymbol> GetAllTypes(INamespaceSymbol root)
    {
        foreach (var member in root.GetMembers())
        {
            if (member is INamespaceSymbol childNs)
            {
                foreach (var nested in GetAllTypes(childNs))
                    yield return nested;
            }
            else if (member is INamedTypeSymbol type)
            {
                yield return type;
            }
        }
    }

    private static bool HasAttribute(INamedTypeSymbol type, INamedTypeSymbol attrSymbol)
    {
        return type.GetAttributes()
            .Any(a => SymbolEqualityComparer.Default.Equals(a.AttributeClass, attrSymbol));
    }


    private static readonly DiagnosticDescriptor TypeConflictRule = new(
        id: "CMD001",
        title: "Parameter type conflict across overloads",
        messageFormat: "Cannot generate cmdlet for '{0}': parameter '{1}' has conflicting types ('{2}' vs '{3}') across overloads",
        category: "CmdletGenerator",
        defaultSeverity: DiagnosticSeverity.Warning,
        isEnabledByDefault: true);
    private static ExtractionResult? ExtractModel(INamedTypeSymbol classSymbol, bool isStatistic)
    {
        string factoryMethodName = isStatistic ? "Start" : "Create";

        // set0 = minimal argument count
        var overloads = classSymbol.GetMembers(factoryMethodName)
            .OfType<IMethodSymbol>()
            .Where(m => m.IsStatic && m.DeclaredAccessibility == Accessibility.Public)
            .OrderBy(m => m.Parameters.Length)
            .ToList();

        if (overloads.Count == 0)
            return null;

        string rawName = TrimSuffix(classSymbol.Name, isStatistic ? "Statistic" : "Operation");
        var (verb, noun) = SplitPascalCaseVerbNoun(rawName);
        bool isAddOperation = !isStatistic && verb.Equals("Add", StringComparison.Ordinal);

        bool useParameterSets = overloads.Count > 1;
        var propertyMap = new Dictionary<string, PropertyModel>(StringComparer.Ordinal);
        var setModels = new List<ParameterSetModel>(overloads.Count);

        for (int i = 0; i < overloads.Count; i++)
        {
            var method = overloads[i];
            string setName = $"Set{i}";
            var callArgs = new List<string>(method.Parameters.Length);
            int position = 0;

            for (int pIndex = 0; pIndex < method.Parameters.Length; pIndex++)
            {
                var param = method.Parameters[pIndex];
                string paramTypeFullName = param.Type.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat);

                // skip parent arg in Add* Ops or Statistics
                if (pIndex == 0 &&
                    (isStatistic || isAddOperation) &&
                    paramTypeFullName == $"global::{OperationBaseTypeName}")
                {
                    callArgs.Add("Operations");
                    continue;
                }

                // skip OnNode argument in statistics
                if (isStatistic &&
                    param.Name.Equals("onNode", StringComparison.OrdinalIgnoreCase) &&
                    (
                        param.Type.Name == "NetworkNode" ||
                        (
                            param.Type is INamedTypeSymbol namedType &&
                            namedType.OriginalDefinition.SpecialType == SpecialType.System_Nullable_T &&
                            namedType.TypeArguments[0].Name == "NetworkNode"
                        )
                    ) &&
                    param.HasExplicitDefaultValue)
                {
                    callArgs.Add("OnNode");
                    continue;
                }

                // process other args
                bool isBool = param.Type.SpecialType == SpecialType.System_Boolean;
                string propTypeFullName = isBool
                    ? "global::System.Management.Automation.SwitchParameter"
                    : paramTypeFullName;

                string propName = char.ToUpperInvariant(param.Name[0]) + param.Name.Substring(1);
                bool isOptional = isBool ||
                                  param.HasExplicitDefaultValue ||
                                  param.NullableAnnotation == NullableAnnotation.Annotated;

                if (propertyMap.TryGetValue(propName, out var existingProp))
                {
                    if (existingProp.TypeFullName != propTypeFullName)
                    {
                        var diag = Diagnostic.Create(
                            TypeConflictRule,
                            classSymbol.Locations.FirstOrDefault(),
                            classSymbol.Name,
                            propName,
                            existingProp.TypeFullName,
                            propTypeFullName);

                        return new ExtractionResult(null, diag);
                    }
                }
                else
                {
                    existingProp = new PropertyModel(
                        PropertyName: propName,
                        TypeFullName: propTypeFullName,
                        IsSwitch: isBool,
                        IsOptional: isOptional,
                        DefaultValueLiteral: isBool ? null : FormatDefaultValue(param),
                        Usages: []
                    );
                    propertyMap[propName] = existingProp;
                }

                existingProp.Usages.Add(new ParameterUsage(
                    ParameterSetName: useParameterSets ? setName : null,
                    Position: isBool ? -1 : position++,
                    IsMandatory: !isOptional
                ));

                callArgs.Add(isBool ? $"{propName}.IsPresent" : propName);
            }

            setModels.Add(new ParameterSetModel(
                SetName: setName,
                CallArguments: callArgs.ToImmutableArray()
            ));
        }

        string baseCmdletFullName = isStatistic
            ? "global::CoreRepl.Cmdlets.StatisticBaseCmdlet"
            : (isAddOperation
                ? "global::CoreRepl.Cmdlets.AddOperationBaseCmdlet"
                : "global::CoreRepl.Cmdlets.RootOperationBaseCmdlet");

        string classFullName = classSymbol.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat);
        string outputTypeFullName = isStatistic
            ? classFullName
            : $"global::{OperationBaseTypeName}";

        var model = new CmdletModel(
            ClassFullName: classFullName,
            CommandClassName: $"{verb}{noun}Command",
            Verb: verb,
            Noun: noun,
            BaseCmdletFullName: baseCmdletFullName,
            OutputTypeFullName: outputTypeFullName,
            FactoryMethodName: factoryMethodName,
            DefaultParameterSetName: useParameterSets ? setModels[0].SetName : null,
            Properties: propertyMap.Values.ToImmutableArray(),
            ParameterSets: setModels.ToImmutableArray()
        );

        return new ExtractionResult(model, null);
    }

    private static string TrimSuffix(string value, string suffix)
    {
        return value.EndsWith(suffix, StringComparison.Ordinal)
            ? value.Substring(0, value.Length - suffix.Length)
            : value;
    }


    private static void GenerateCmdlet(SourceProductionContext spc, ExtractionResult extraction)
    {
        if (extraction.Diagnostic is { } diagnostic)
        {
            spc.ReportDiagnostic(diagnostic);
            return;
        }

        if (extraction.Model is not { } model)
            return;

        var sb = new StringBuilder();
        sb.AppendLine("// <auto-generated/>");
        sb.AppendLine("#nullable enable");
        sb.AppendLine("using System.Management.Automation;");
        sb.AppendLine();
        sb.AppendLine("namespace CoreRepl.Cmdlets.Generated;");
        sb.AppendLine();

        if (model.DefaultParameterSetName is not null)
        {
            sb.AppendLine($"[Cmdlet(\"{model.Verb}\", \"{model.Noun}\", DefaultParameterSetName = \"{model.DefaultParameterSetName}\")]");
        }
        else
        {
            sb.AppendLine($"[Cmdlet(\"{model.Verb}\", \"{model.Noun}\")]");
        }

        sb.AppendLine($"[OutputType(typeof({model.OutputTypeFullName}))]");
        sb.AppendLine($"public sealed class {model.CommandClassName} : {model.BaseCmdletFullName}");
        sb.AppendLine("{");

        foreach (var prop in model.Properties)
        {
            foreach (var usage in prop.Usages)
            {
                var attrArgs = new List<string>();

                if (!prop.IsSwitch)
                {
                    attrArgs.Add($"Mandatory = {(usage.IsMandatory ? "true" : "false")}");
                    if (usage.Position >= 0)
                        attrArgs.Add($"Position = {usage.Position}");
                }

                if (usage.ParameterSetName is not null)
                    attrArgs.Add($"ParameterSetName = \"{usage.ParameterSetName}\"");

                sb.AppendLine($"    [Parameter({string.Join(", ", attrArgs)})]");
            }

            string defaultAssign = prop.DefaultValueLiteral is not null
                ? $" = {prop.DefaultValueLiteral};"
                : (prop.IsOptional ? string.Empty : " = default!;");

            sb.AppendLine($"    public {prop.TypeFullName} {prop.PropertyName} {{ get; set; }}{defaultAssign}");
            sb.AppendLine();
        }

        sb.AppendLine("    protected override void ProcessRecord()");
        sb.AppendLine("    {");

        if (model.ParameterSets.Length == 1)
        {
            string args = string.Join(", ", model.ParameterSets[0].CallArguments);
            sb.AppendLine($"        WriteObject({model.ClassFullName}.{model.FactoryMethodName}({args}));");
        }
        else
        {
            for (int i = 0; i < model.ParameterSets.Length; i++)
            {
                var set = model.ParameterSets[i];
                string args = string.Join(", ", set.CallArguments);
                string keyword = i == 0 ? "if" : "else if";

                sb.AppendLine($"        {keyword} (ParameterSetName == \"{set.SetName}\")");
                sb.AppendLine("        {");
                sb.AppendLine($"            WriteObject({model.ClassFullName}.{model.FactoryMethodName}({args}));");
                sb.AppendLine("        }");
            }
            sb.AppendLine("        else");
            sb.AppendLine("        {");
            sb.AppendLine("            throw new PSArgumentException($\"Unknown ParameterSetName: {ParameterSetName}\");");
            sb.AppendLine("        }");
        }

        sb.AppendLine("    }");
        sb.AppendLine("}");
        spc.AddSource($"{model.CommandClassName}.g.cs", sb.ToString());
    }
    private static (string Verb, string Noun) SplitPascalCaseVerbNoun(string name)
    {
        for (int i = 1; i < name.Length; i++)
        {
            if (char.IsUpper(name[i]))
                return (name.Substring(0, i), name.Substring(i));
        }
        return ("Invoke", name);
    }
    private static string? FormatDefaultValue(IParameterSymbol param)
    {
        if (!param.HasExplicitDefaultValue)
            return null;
        return param.ExplicitDefaultValue switch
        {
            null => "null",
            string s => $"""{ s.Replace("\\", "\\\\").Replace("\"", "\\\"") }""",
            char c => $"'{c}'",
            bool b => b ? "true" : "false",
            float f => $"{f}f",
            double d => $"{d}d",
            decimal m => $"{m}m",
            _ => param.ExplicitDefaultValue.ToString()
        };
    }


    private sealed record ExtractionResult(
        CmdletModel? Model,
        Diagnostic? Diagnostic);

    private sealed record CmdletModel(
        string ClassFullName,
        string CommandClassName,
        string Verb,
        string Noun,
        string BaseCmdletFullName,
        string OutputTypeFullName,
        string FactoryMethodName,
        string? DefaultParameterSetName,
        ImmutableArray<PropertyModel> Properties,
        ImmutableArray<ParameterSetModel> ParameterSets);

    private sealed record PropertyModel(
        string PropertyName,
        string TypeFullName,
        bool IsSwitch,
        bool IsOptional,
        string? DefaultValueLiteral,
        List<ParameterUsage> Usages);

    private sealed record ParameterUsage(
        string? ParameterSetName,
        int Position,
        bool IsMandatory);

    private sealed record ParameterSetModel(
        string SetName,
        ImmutableArray<string> CallArguments);

}