using System.Diagnostics;

/// <summary>
/// RecompLauncher's Easy Setup step (recomplauncher.json "prepare"). It runs without a window and
/// reuses Companion's own setup paths: the SNES ROM import, the X68000 setup from the player's disk
/// ZIP, and the cached X68000 game update. It prints "progress &lt;0..1&gt; &lt;text&gt;" lines; on a
/// failure the reason is printed last, and a wrong file is reported as "wrong-input &lt;id&gt; ...".
/// Every new release runs it again, so editions that are already set up finish at once.
/// </summary>
internal static class RecompLauncherPrepare
{
    internal static int Run(string[] args)
    {
        // A windowed app has no console to set an encoding on; write UTF-8 straight to the pipe.
        Console.SetOut(new StreamWriter(Console.OpenStandardOutput(), new System.Text.UTF8Encoding(false)) { AutoFlush = true });
        string? Value(string name) => args.Where(a => a.StartsWith(name + "=", StringComparison.Ordinal))
            .Select(a => a[(name.Length + 1)..].Trim().Trim('"')).FirstOrDefault(v => v.Length > 0);
        var rom = Value("--rom");
        var disks = Value("--x68000");
        try
        {
            if (rom is null && disks is null && !X68000UpdateState.Read(new X68000Adapter().ProjectRoot).Installed)
                return Fail("Choose your Lagoon (USA) SNES ROM or your Lagoon X68000 disk ZIP.");
            if (rom is not null && Snes(rom) is int snesFailed) return snesFailed;
            if (rom is not null && disks is null) { Report(1, "SNES Enhanced is ready"); return 0; }
            return X68000(disks);
        }
        catch (Exception error) { return Fail(error.Message); }
    }

    private static int? Snes(string rom)
    {
        Report(0.02, "Checking your SNES ROM");
        try { rom = GameAdapter.VerifyRom(rom); }
        catch (InvalidDataException error) { Console.WriteLine("wrong-input game " + error.Message); return 2; }
        new GameAdapter().ImportRomAsync(rom, null, CancellationToken.None).GetAwaiter().GetResult();
        Report(0.1, "SNES Enhanced is ready");
        return null;
    }

    private static int X68000(string? disks)
    {
        var adapter = new X68000Adapter();
        bool Ready() => X68000Setup.RuntimeCurrent(adapter.ProjectRoot) &&
            adapter.CheckReady(adapter.Profiles[0], adapter.ReadSettings(adapter.Profiles[0]).Values).Ready;
        var state = X68000UpdateState.Read(adapter.ProjectRoot);
        if (disks is null && !state.Installed) { Report(1, "Ready"); return 0; }
        if (state.Installed && Ready()) { Report(1, "Already built"); return 0; }
        if (disks is not null && !File.Exists(disks) && !Directory.Exists(disks))
        {
            Console.WriteLine("wrong-input x68000 That file was not found. Choose your Lagoon X68000 disk ZIP or folder.");
            return 2;
        }
        PackageUpdate.CheckGamesClosed(adapter.ProjectRoot);
        if (state.Installed)
        {
            // An installed game from an older release: the same cached rebuild as Update X68000 game.
            try { Build(X68000Setup.CachedPlan(adapter.ProjectRoot), "Updating the X68000 game. Saves and settings stay."); }
            catch (X68000SetupException error) when (error.ExitCode == 3 && disks is not null) { state = state with { Installed = false }; }
        }
        if (!state.Installed)
        {
            if (disks is null) return Fail("Choose your Lagoon X68000 disk ZIP once to update the game.");
            try { Build(X68000Setup.BuildPlan(adapter.ProjectRoot, disks), "Building X68000 Enhanced from your disks. The first time downloads build tools and takes several minutes."); }
            catch (X68000SetupException error) when (WrongDisks.Any(text => error.Message.Contains(text, StringComparison.Ordinal)))
            {
                Console.WriteLine(error.Message);
                Console.WriteLine("wrong-input x68000 These are not the supported Lagoon X68000 disks. Choose the complete four-disk Lagoon ZIP or folder.");
                return 2;
            }
        }
        if (!Ready()) return Fail("X68000 setup finished but the game did not pass its checks. Run setup again.");
        Report(1, "X68000 Enhanced is ready");
        return 0;
    }

    // setup_preview.py's own messages for disks it can't use.
    private static readonly string[] WrongDisks = { "No Lagoon disks were found", "Missing the supported Lagoon disk",
        "no supported System disk was found", "Choose a folder containing the Lagoon disks", "The input ZIP", "Place one valid " };

    private static void Build(Companion.Launcher.Core.LaunchPlan plan, string first)
    {
        Report(0.12, first);
        var clock = Stopwatch.StartNew();
        X68000Setup.RunAsync(plan, line =>
        {
            if (string.IsNullOrWhiteSpace(line)) return;
            var fraction = 0.12 + 0.85 * Math.Min(1.0, clock.Elapsed.TotalMinutes / 15);
            Report(Math.Min(0.97, fraction), line.Length > 110 ? line[..110] + "..." : line);
        }, CancellationToken.None).GetAwaiter().GetResult();
    }

    private static void Report(double fraction, string text) =>
        Console.WriteLine("progress " + fraction.ToString("0.00", System.Globalization.CultureInfo.InvariantCulture) + " " +
                          text.Replace('\r', ' ').Replace('\n', ' '));

    private static int Fail(string message) { Console.WriteLine(message); return 1; }
}
