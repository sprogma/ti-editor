using CoreSharp.Wrappers;
using System.Data;
using System.Reflection;

namespace CoreSharp.Common;

[AttributeUsage(AttributeTargets.Class, AllowMultiple = false)]
public sealed class OperationAttribute(ulong moduleId, ulong operationTypeId) : Attribute
{
    public ulong ModuleId { get; } = moduleId;
    public ulong OperationTypeId { get; } = operationTypeId;
}


[AttributeUsage(AttributeTargets.Class, AllowMultiple = false)]
public sealed class StatisticAttribute(ulong moduleId, ulong statisticTypeId) : Attribute
{
    public ulong ModuleId { get; } = moduleId;
    public ulong StatisticTypeId { get; } = statisticTypeId;
}


[AttributeUsage(AttributeTargets.Assembly, AllowMultiple = true)]
public sealed class CoreModuleWrapperAttribute(ulong moduleId, string minVersion, string maxVersion) : Attribute
{
    public ulong ModuleId { get; } = moduleId;
    public Version MinVersion { get; } = Version.Parse(minVersion);
    public Version MaxVersion { get; } = Version.Parse(maxVersion);
}

public record VersionSpan(Version Min, Version Max)
{
    private static Version Normalize(Version v, int missing) => new(
        v.Major,
        v.Minor,
        v.Build == -1 ? missing : v.Build,
        v.Revision == -1 ? missing : v.Revision);

    public bool Supports(Version version) =>
        Normalize(version, 0) >= Normalize(Min, 0) &&
        Normalize(version, 0) <= Normalize(Max, int.MaxValue);
}

public static class ModuleRegistry
{
    public static IReadOnlyDictionary<ulong, VersionSpan> ModuleWrappers { get; } =
        Assembly.GetExecutingAssembly()
            .GetCustomAttributes<CoreModuleWrapperAttribute>()
            .ToDictionary(attr => attr.ModuleId, attr => new VersionSpan(attr.MinVersion, attr.MaxVersion));

    private static readonly ILookup<ulong, Type> ModuleOperations =
        Assembly.GetExecutingAssembly()
            .GetTypes()
            .Where(t => t is { IsClass: true, IsAbstract: false } && t.IsAssignableTo(typeof(Operation)))
            .Select(t => (Type: t, Attr: t.GetCustomAttribute<OperationAttribute>()))
            .Where(x => x.Attr is not null)
            .ToLookup(x => x.Attr!.ModuleId, x => x.Type);

    private static readonly ILookup<ulong, Type> ModuleStatistics =
        Assembly.GetExecutingAssembly()
            .GetTypes()
            .Where(t => t is { IsClass: true, IsAbstract: false } && t.IsAssignableTo(typeof(Statistic)))
            .Select(t => (Type: t, Attr: t.GetCustomAttribute<StatisticAttribute>()))
            .Where(x => x.Attr is not null)
            .ToLookup(x => x.Attr!.ModuleId, x => x.Type);

    public static IEnumerable<CoreModule> GetAvailableModules()
    {
        return ModuleWrappers.Select(x => new CoreModule(x.Key));
    }

    public static IEnumerable<CoreModule> GetSupportedModules()
    {
        foreach (var (id, value) in ModuleWrappers)
        {
            CoreModule mod = new(id);
            var info = mod.Info();
            if (info is not null && value.Supports(info.Version))
            {
                yield return mod;
            }
        }
    }

    public static IEnumerable<Type> GetOperations(CoreModule mod) => ModuleOperations[mod.Id];
    public static IEnumerable<Type> GetStatistics(CoreModule mod) => ModuleStatistics[mod.Id];

    public static IEnumerable<Type> GetAllOperations() => ModuleOperations.SelectMany(g => g);
    public static IEnumerable<Type> GetAllStatistics() => ModuleStatistics.SelectMany(g => g);
}


