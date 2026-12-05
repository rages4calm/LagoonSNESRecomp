using System.Text.Json;

internal static class GameUpdateStateChecks
{
    internal static void Run(string root)
    {
        if (Directory.Exists(root)) throw new IOException("Fresh test directory required.");
        var game = Path.Combine(root, "local-x68000", "retrorecomp-expedition");
        Directory.CreateDirectory(game);
        Directory.CreateDirectory(Path.Combine(root, "x68000"));
        var marker = Path.Combine(root, "x68000", "runtime-version.json");
        var note = Path.Combine(game, "lagoon-atlas-install.json");
        string V(string rev, int view) => JsonSerializer.Serialize(new { runtime_revision = rev, presentation_version = view });
        File.WriteAllText(marker, V("0.6.6", 8));
        var state = X68000UpdateState.Read(root);
        if (state.Installed || state.NeedsUpdate) throw new Exception("Fresh SNES-only install requested a game rebuild.");
        File.WriteAllText(Path.Combine(game, "Lagoon - Atlas.exe"), "fixture only");
        File.WriteAllText(note, V("0.6.5", 7));
        state = X68000UpdateState.Read(root);
        if (!state.NeedsUpdate || !state.Summary.Contains("UPDATE NEEDED") || !state.GameVersion.Contains("0.6.5"))
            throw new Exception("Old X68000 game was presented as current.");
        File.WriteAllText(note, V("0.6.6", 8));
        if (X68000UpdateState.Read(root).NeedsUpdate) throw new Exception("Current game requested a rebuild.");
        File.WriteAllText(note, V("0.6.6", 7));
        if (!X68000UpdateState.Read(root).NeedsUpdate) throw new Exception("Wrong view version was ignored.");
        File.WriteAllText(note, "broken");
        if (!X68000UpdateState.Read(root).NeedsUpdate) throw new Exception("Malformed receipt was presented as current.");
        File.Delete(note);
        if (!X68000UpdateState.Read(root).NeedsUpdate) throw new Exception("Unverified game was presented as current.");
        Console.WriteLine("PASS game-update status: fresh, old, current, mismatched, malformed and absent receipts.");
    }
}
