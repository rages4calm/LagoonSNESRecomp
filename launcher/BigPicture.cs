using System.Text.Json;
using Companion.Launcher.Core;

/// <summary>
/// RecompLauncher's Big Picture mode (RECOMPLAUNCHER_MODE=bigpicture): Play goes straight into the
/// chosen edition, full screen, instead of Companion's own window, which needs a mouse. A player
/// whose setting is windowed gets full screen for that run only. Both games save their own
/// settings file when they close, so the window mode is put back afterwards; if Companion is
/// stopped before the game closes, the next Companion start puts it back.
/// </summary>
internal static class BigPicture
{
    internal static bool Active => Environment.GetEnvironmentVariable("RECOMPLAUNCHER_MODE") == "bigpicture";

    private sealed record Forced(string Path, string Section, string Key, string? Original, string Value);

    private static string MarkerPath => Path.Combine(
        Environment.GetEnvironmentVariable("COMPANION_DATA_ROOT") ?? CompanionDataPaths.DesktopRoot(),
        "lagoon", "bigpicture-window-mode.json");

    /// <summary>Plays the edition and returns its exit code, or null when it isn't set up yet.</summary>
    internal static int? Play(IGameAdapter adapter)
    {
        RestorePending();
        var controller = new LauncherController(adapter);
        if (!controller.GetReadiness().Ready) return null;
        var plan = controller.BuildLaunchPlan();
        bool forced = false;
        // Full screen is a nicety: if the settings file can't be changed, the game still starts.
        try
        {
            forced = adapter is X68000Adapter
                ? Force(Path.Combine(Path.GetDirectoryName(plan.Executable)!, "datas", "Retro-Recomp.ini"), "X68000", "display_mode", "0", "2")
                : Force(controller.Snapshot.Values["config.path"].GetString()!, "Graphics", "Fullscreen", "0", "1");
        }
        catch (Exception) { }
        try
        {
            using var game = ProcessGameRuntime.Start(plan);
            game.WaitForExitAsync().GetAwaiter().GetResult();
            return game.ExitCode;
        }
        finally { if (forced) RestorePending(); }
    }

    // Sets the window mode to full screen when it is windowed, remembering the player's value first.
    private static bool Force(string path, string section, string key, string windowed, string full)
    {
        if (!File.Exists(path)) return false;
        var document = NativeSettings.Document.Read(path, acceptMixedLineEndings: true);
        var original = document.IniValue(section, key);
        if ((original ?? windowed) != windowed) return false;
        Directory.CreateDirectory(Path.GetDirectoryName(MarkerPath)!);
        File.WriteAllText(MarkerPath, JsonSerializer.Serialize(new Forced(Path.GetFullPath(path), section, key, original, full)));
        document.SetIni(section, key, full);
        document.Commit();
        return true;
    }

    /// <summary>Puts back a window mode that a Big Picture run changed. Never throws.</summary>
    internal static void RestorePending()
    {
        try
        {
            if (!File.Exists(MarkerPath)) return;
            var forced = JsonSerializer.Deserialize<Forced>(File.ReadAllText(MarkerPath));
            if (forced is not null && File.Exists(forced.Path))
            {
                var document = NativeSettings.Document.Read(forced.Path, acceptMixedLineEndings: true);
                // A mode the player picked in the game itself is theirs to keep.
                if (document.IniValue(forced.Section, forced.Key) == forced.Value)
                {
                    if (forced.Original is null) document.RemoveIni(forced.Section, forced.Key);
                    else document.SetIni(forced.Section, forced.Key, forced.Original);
                    document.Commit();
                }
            }
            File.Delete(MarkerPath);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or JsonException or InvalidDataException) { }
    }
}
