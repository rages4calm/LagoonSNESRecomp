using System.Text.Json;

// Package and locally compiled game have separate identities. Never infer one
// from the other or treat a supported older game as the latest recipe.
internal sealed record X68000UpdateState(bool Installed, bool NeedsUpdate, string GameVersion, string IncludedVersion)
{
    internal string Summary => !Installed ? "X68000 game: not set up" :
        $"X68000 game: {GameVersion} · {(NeedsUpdate ? "UPDATE NEEDED" : "up to date")}";

    internal static X68000UpdateState Read(string root)
    {
        var folder = Path.Combine(root, "local-x68000", "retrorecomp-expedition");
        bool installed = File.Exists(Path.Combine(folder, "Lagoon - Atlas.exe"));
        static string VersionAt(string path)
        {
            if (!File.Exists(path) || new FileInfo(path).Length > 16384) return "unknown";
            try
            {
                using var json = JsonDocument.Parse(File.ReadAllBytes(path));
                var r = json.RootElement;
                return Version.TryParse(r.GetProperty("runtime_revision").GetString(), out var v)
                    ? $"{v} / view {r.GetProperty("presentation_version").GetInt32()}" : "unknown";
            }
            catch (Exception e) when (e is JsonException or InvalidOperationException or KeyNotFoundException or FormatException or IOException)
            { return "unknown"; }
        }
        var actual = VersionAt(Path.Combine(folder, "lagoon-atlas-install.json"));
        var included = VersionAt(Path.Combine(root, "x68000", "runtime-version.json"));
        // Compare the full internal pair, but show the game build version to
        // players rather than the presentation-format implementation number.
        return new(installed, installed && (actual == "unknown" || included == "unknown" || actual != included),
            actual.Split(" / ")[0], included.Split(" / ")[0]);
    }
}
