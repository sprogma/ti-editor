using System.Reflection;

namespace CoreApiWrapper;

[AttributeUsage(AttributeTargets.Assembly, AllowMultiple = true)]
public sealed class ModuleWrapperAttribute(ulong moduleId, string minVersion, string maxVersion) : Attribute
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

public static class ModuleWrappersRegistry
{
    public static IReadOnlyDictionary<ulong, VersionSpan> SupportedModules { get; } =
        Assembly.GetExecutingAssembly()
            .GetCustomAttributes<ModuleWrapperAttribute>()
            .ToDictionary(attr => attr.ModuleId, attr => new VersionSpan(attr.MinVersion, attr.MaxVersion));
}


