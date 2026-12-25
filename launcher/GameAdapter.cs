using System.Text.Json;
using System.Security.Cryptography;
using Companion.Launcher.Core;

// Shared UI comes from pinned Companion packages; only Lagoon paths/readiness
// and the native launch contract live here. Native saves/settings keep their paths.
public sealed class GameAdapter : JsonGameAdapterBase
{
    private static string FindProject()
    {
        for (var dir = new DirectoryInfo(AppContext.BaseDirectory); dir != null; dir = dir.Parent)
            if (File.Exists(Path.Combine(dir.FullName, "rom_identity.txt")) || File.Exists(Path.Combine(dir.FullName, "portable-package.json"))) return dir.FullName;
        return AppContext.BaseDirectory;
    }

    private static readonly string Project = FindProject();
    private static readonly bool PortablePackage = File.Exists(Path.Combine(Project, "portable-package.json"));
    private static readonly bool PreviewPackage = PortablePackage || File.Exists(Path.Combine(Project, "windows-preview.json"));
    private static readonly string EngineName = OperatingSystem.IsWindows() ? "LagoonSNESRecomp.exe" : "LagoonSNESRecomp";
    private static readonly string DefaultBuild = Path.Combine(Project, PreviewPackage ? "game" : "build");
    private static readonly GameDefinition Game = new(
        "lagoon", "Lagoon", "100% native game CPU · widescreen and quality of life",
        new[] { new OptionDefinition("engine.path", "Game", "Native executable", OptionKind.Text,
            OptionValue.From(Path.Combine(DefaultBuild, EngineName)),
            PreviewPackage ? "The bundled native Lagoon executable." : "The locally built Lagoon executable."),
            new OptionDefinition("rom.path", "Game", "Original USA ROM", OptionKind.Text,
            OptionValue.From(PreviewPackage ? "" : Path.GetFullPath(Path.Combine(Project, "..", "Lagoon (USA).sfc"))),
            "Choose the actual Lagoon (USA).sfc or .smc file, not its folder or a ZIP. First launch opens a file picker and prepares the game automatically."),
            new OptionDefinition("config.path", "Game", "Native settings file", OptionKind.Text,
            OptionValue.From(Path.Combine(Project, PreviewPackage ? "local/config.ini" : "build/config.ini")),
            "After first setup, native saves and settings stay beside the game.") }.Concat(NativeSettings.Options).ToArray(), HasSetup: PreviewPackage, HasAchievements: true);

    public GameAdapter(string? dataRoot = null) : base(Game, new[] { new ProfileDescriptor("original", "Original", "original") }, dataRoot ??
        Environment.GetEnvironmentVariable("COMPANION_DATA_ROOT") ??
        (PreviewPackage ? Path.Combine(Project, "local", "companion") : CompanionDataPaths.DesktopRoot())) { NativeSettings.PreviewLayout = PreviewPackage; }

    public bool NeedsRomSetup => !CheckReady(Profiles[0], ReadSettings(Profiles[0]).Values).Ready;

    public static string VerifyRom(string path)
    {
        path = path.Trim().Trim('"');
        if (Directory.Exists(path)) throw new InvalidDataException("Choose the ROM file inside this folder, not the folder itself.");
        if (!File.Exists(path)) throw new InvalidDataException("ROM file not found. Choose your Lagoon USA .sfc or .smc file.");
        if (Path.GetExtension(path).Equals(".zip", StringComparison.OrdinalIgnoreCase) || Path.GetExtension(path).Equals(".7z", StringComparison.OrdinalIgnoreCase))
            throw new InvalidDataException("Extract your ROM archive first, then choose the .sfc or .smc file inside it.");
        using var stream = File.OpenRead(path);
        if (stream.Length == 1049088) throw new InvalidDataException("This ROM has a copier header. This release requires the clean, unheadered 1 MiB Lagoon USA ROM.");
        if (stream.Length != 1048576 || !Convert.ToHexString(SHA256.HashData(stream)).Equals("46C811F0CACFFE8F20E1D63072D25D7C47E9BB3FD5124851FD05ACA9884D21FB", StringComparison.Ordinal))
            throw new InvalidDataException("This is not the supported clean Lagoon USA ROM. Use the original unpatched 1 MiB USA release; QoL changes are already built in.");
        return Path.GetFullPath(path);
    }

    // The first-run picker saves only the verified source path. Setup retains
    // the existing package integrity checks and never moves/copies the ROM.
    public async Task ImportRomAsync(string path, IProgress<OperationProgress>? progress, CancellationToken cancellationToken)
    {
        var rom = await Task.Run(() => VerifyRom(path), cancellationToken);
        var profile = Profiles[0];
        var stored = base.ReadSettings(profile);
        stored.Values["rom.path"] = OptionValue.From(rom);
        Store(profile).Write(stored.Values, stored.Revision);
        if (PreviewPackage) await SetupAsync(profile, progress, cancellationToken);
        if (NeedsRomSetup) throw new InvalidDataException("ROM verified, but the game package is incomplete. Extract the complete release into a writable folder.");
    }

    public override AchievementSnapshot ReadAchievements(ProfileDescriptor profile)
    {
        var settings = ReadSettings(profile);
        var executable = settings.Values["engine.path"].GetString() ?? Path.Combine(DefaultBuild, EngineName);
        var engineRoot = Path.GetDirectoryName(executable) ?? DefaultBuild;
        var catalog = Path.Combine(engineRoot, "assets", "achievements", "catalog.json");
        if (!File.Exists(catalog)) catalog = Path.Combine(Project, "assets", "achievements", "catalog.json");
        // Match the actual native --save-root contract. Companion's settings
        // profile is a separate namespace and never receives gameplay progress.
        var saveRoot = PreviewPackage ? Path.Combine(Project, "local", "saves") : Path.Combine(engineRoot, "saves");
        return ReadAchievementFiles(catalog, saveRoot);
    }

    internal static AchievementSnapshot ReadAchievementFiles(string catalog, string saveRoot)
    {
        var progress = Path.Combine(saveRoot, "Achievements", "lagoon", "native-qol", "unseeded", "progress.json");
        var snapshot = AchievementJsonReader.Read(catalog, progress, "lagoon", "native-qol");
        // Schema1 has no hidden flag. The catalog's secret ID namespace keeps
        // its reveal in the game; a locked browser row only offers a gentle hint.
        return snapshot with { Entries = snapshot.Entries.Select(entry =>
            entry.Id.StartsWith("secret.", StringComparison.Ordinal) && entry.UnlockedAt == 0
                ? entry with { Title = "A familiar stranger", Description = "Find a traveler who has taken a wrong turn." }
                : entry).ToArray() };
    }

    public override SettingsSnapshot ReadSettings(ProfileDescriptor profile)
    {
        var paths = base.ReadSettings(profile);
        foreach (var option in Definition.Options.Where(x => !NativeSettings.IsNative(x.Id)))
            paths.Values.TryAdd(option.Id, option.DefaultValue.Clone());
        return NativeSettings.Read(paths);
    }

    public override void ApplySettings(ProfileDescriptor profile, IReadOnlyDictionary<string, JsonElement> values, string expectedRevision)
    {
        var errors = OptionValidation.Validate(Definition, values).Concat(ValidateCustom(profile, values)).ToArray();
        if (errors.Length > 0) throw new SettingsValidationException(errors);
        Directory.CreateDirectory(ProfileDirectory(profile));
        using var gate = new FileStream(Path.Combine(ProfileDirectory(profile), "native-settings.lock"),
            FileMode.OpenOrCreate, FileAccess.ReadWrite, FileShare.None);
        var current = ReadSettings(profile);
        if (current.Revision != expectedRevision) throw new SettingsConflictException();
        var stored = base.ReadSettings(profile);
        if (PreviewPackage && (!File.Exists(current.Values["engine.path"].GetString()) || !File.Exists(current.Values["config.path"].GetString())))
        {
            if (values.Any(x => NativeSettings.IsNative(x.Key) && x.Value.GetRawText() != current.Values[x.Key].GetRawText()))
                throw new InvalidDataException("Select and Apply your ROM, then run Game setup before changing native settings.");
            var setupPaths = stored.Values.Where(x => !NativeSettings.IsNative(x.Key)).ToDictionary(x => x.Key, x => x.Value.Clone(), StringComparer.Ordinal);
            foreach (var pair in values.Where(x => !NativeSettings.IsNative(x.Key))) setupPaths[pair.Key] = pair.Value.Clone();
            Store(profile).Write(setupPaths, stored.Revision);
            return;
        }
        // Changing a source path loads that file on the following refresh. Values
        // from the previous source must never overwrite the newly selected file.
        bool changingSource = new[] { "engine.path", "config.path" }.Any(key =>
            values[key].GetString() != current.Values[key].GetString());
        if (changingSource)
            NativeSettings.ValidateSources(values);
        var paths = stored.Values.Where(x => !NativeSettings.IsNative(x.Key))
            .ToDictionary(x => x.Key, x => x.Value.Clone(), StringComparer.Ordinal);
        foreach (var pair in values.Where(x => !NativeSettings.IsNative(x.Key))) paths[pair.Key] = pair.Value.Clone();
        if (changingSource) Store(profile).Write(paths, stored.Revision);
        else NativeSettings.Apply(current, values, () => {
            if (ReadSettings(profile).Revision != expectedRevision) throw new SettingsConflictException();
        }, () => Store(profile).Write(paths, stored.Revision));
    }

    public override Readiness CheckReady(ProfileDescriptor profile, IReadOnlyDictionary<string, JsonElement> values)
    {
        if (PreviewPackage)
        {
            var marker = Path.Combine(Project, "local", "setup-ready.json");
            if (!File.Exists(marker)) return new(false, "Select your clean USA ROM and Apply, then open Game setup and Run setup.");
            try
            {
                if (PortablePackage) PortablePackageChecks.Validate(Project);
                using var ready = JsonDocument.Parse(File.ReadAllText(marker).TrimStart('\uFEFF'));
                using var contract = JsonDocument.Parse(File.ReadAllText(Path.Combine(Project, PortablePackage ? "portable-package.json" : "windows-preview.json")));
                if (!PortablePackage)
                    ValidateWindowsSetupReceipt(ready.RootElement, contract.RootElement,
                        Path.Combine(Project, "game", EngineName), values["engine.path"].GetString() ?? "");
                else foreach (var field in new[] { "package", "generated_manifest_sha256", "game_sha256" })
                    if (ready.RootElement.GetProperty(field).GetString() != contract.RootElement.GetProperty(field).GetString())
                        return new(false, "Setup belongs to a different game build. Run Game setup with your original ROM.");
            }
            catch (Exception ex) when (ex is IOException or UnauthorizedAccessException or JsonException or KeyNotFoundException or InvalidOperationException)
            { return new(false, "Setup readiness is incomplete. Run Game setup from a fresh extracted preview."); }
            // An updated engine or a moved folder: not ready, so the ROM setup opens instead of an error that ends Companion.
            catch (InvalidDataException ex) { return new(false, ex.Message); }
        }
        var executable = values["engine.path"].GetString() ?? "";
        var rom = values["rom.path"].GetString() ?? "";
        var config = values["config.path"].GetString() ?? "";
        if (!Path.IsPathFullyQualified(executable) || !File.Exists(executable))
            return new(false, PreviewPackage ? "Select your clean USA ROM and Apply, then open Game setup and Run setup." : "Select the locally built Lagoon executable, then Apply.");
        if (!Path.IsPathFullyQualified(rom) || !File.Exists(rom))
            return new(false, "Select your original Lagoon (USA) ROM, then Apply.");
        if (!Path.IsPathFullyQualified(config) || !File.Exists(config))
            return new(false, "Select the existing native config.ini, then Apply.");
        try
        {
            NativeSettings.ValidateSources(values);
            using var stream = File.OpenRead(rom);
            var hash = Convert.ToHexString(SHA256.HashData(stream));
            return hash.Equals("46C811F0CACFFE8F20E1D63072D25D7C47E9BB3FD5124851FD05ACA9884D21FB", StringComparison.Ordinal)
                ? new(true, "Ready · original USA ROM verified. Native CPU execution.")
                : new(false, "ROM revision does not match this build. Select the clean USA ROM.");
        }
        catch (IOException ex) { return new(false, $"Cannot read ROM: {ex.Message}"); }
        catch (UnauthorizedAccessException ex) { return new(false, $"Cannot read ROM: {ex.Message}"); }
    }

    // A launcher-only package update does not invalidate an unchanged native game.
    // Bind setup to the exact qualified engine/generation, not the outer ZIP label.
    internal static void ValidateWindowsSetupReceipt(JsonElement ready, JsonElement contract,
        string packagedExecutable, string selectedExecutable)
    {
        bool PackageName(JsonElement element) => element.TryGetProperty("package", out var name) &&
            System.Text.RegularExpressions.Regex.IsMatch(name.GetString() ?? "", @"^Lagoon-Companion-\d+\.\d+\.\d+-win-x64$");
        if (!PackageName(ready) || !PackageName(contract) || contract.GetProperty("format").GetInt32() != 1 ||
            contract.GetProperty("mode").GetString() != "prebuilt-own-rom" || !contract.GetProperty("playable").GetBoolean() ||
            !contract.GetProperty("native_cpu").GetBoolean() || !contract.GetProperty("native_only_default").GetBoolean() ||
            !ready.GetProperty("native_cpu").GetBoolean() || !ready.GetProperty("native_only_default").GetBoolean())
            throw new InvalidDataException("This setup does not belong to a qualified native Lagoon Windows package.");
        foreach (var field in new[] { "generated_manifest_sha256", "game_sha256" })
        {
            var expected = contract.GetProperty(field).GetString() ?? "";
            if (!System.Text.RegularExpressions.Regex.IsMatch(expected, "^[0-9a-f]{64}$") || ready.GetProperty(field).GetString() != expected)
                throw new InvalidDataException("The native game build changed. Run Game setup with your original ROM; your saves and settings stay in place.");
        }
        if (!Path.IsPathFullyQualified(selectedExecutable) ||
            !Path.GetFullPath(selectedExecutable).Equals(Path.GetFullPath(packagedExecutable), StringComparison.OrdinalIgnoreCase))
            throw new InvalidDataException("Select this package's native Lagoon executable.");
        using var engine = File.OpenRead(packagedExecutable);
        if (!Convert.ToHexString(SHA256.HashData(engine)).Equals(contract.GetProperty("game_sha256").GetString(), StringComparison.OrdinalIgnoreCase))
            throw new InvalidDataException("The native game executable differs from its qualified package. Extract a fresh release.");
    }

    public override LaunchPlan BuildLaunchPlan(ProfileDescriptor profile, IReadOnlyDictionary<string, JsonElement> values, bool resume)
    {
        var executable = values["engine.path"].GetString()!;
        var ready = CheckReady(profile, values);
        if (!ready.Ready) throw new InvalidOperationException("Game content is not ready.");
        if (resume) throw new NotSupportedException("Quick-save resume is not exposed by this adapter yet.");
        var arguments = new List<string> {
            "--no-launcher", "--rom", values["rom.path"].GetString()!,
            "--config", values["config.path"].GetString()! };
        // The guest runtime's save-root buffer is bounded. A relative path also
        // works when the extracted package has a long or non-ASCII parent path.
        if (PreviewPackage) arguments.AddRange(new[] { "--save-root", "saves" });
        return new(executable, PreviewPackage ? Path.Combine(Project, "local") : Path.GetDirectoryName(executable)!, arguments);
    }

    public override async Task SetupAsync(ProfileDescriptor profile, IProgress<OperationProgress>? progress, CancellationToken cancellationToken)
    {
        if (!PreviewPackage) throw new InvalidOperationException("First-run setup is provided by a packaged release. Development checkouts use tools/regen.sh.");
        var storedBefore = base.ReadSettings(profile);
        var before = ReadSettings(profile);
        var rom = before.Values["rom.path"].GetString() ?? "";
        if (!Path.IsPathFullyQualified(rom) || !File.Exists(rom)) throw new InvalidDataException("Select an existing absolute ROM path on Game, then Apply.");
        using (var stream = File.OpenRead(rom))
            if (!Convert.ToHexString(SHA256.HashData(stream)).Equals("46C811F0CACFFE8F20E1D63072D25D7C47E9BB3FD5124851FD05ACA9884D21FB", StringComparison.Ordinal))
                throw new InvalidDataException("Select the clean, unheadered Lagoon USA ROM. Patched and different revisions are unsupported.");
        progress?.Report(new("Verifying your ROM and preparing local settings. No downloads are needed.", 0));
        var setup = PortablePackage
            ? new LaunchPlan(SetupTools.ResolveExecutable("python3"), Project, new[] { Path.Combine(Project, "scripts", "setup_portable.py"), "--root", Project, "--rom", rom })
            : new LaunchPlan(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.System), "WindowsPowerShell", "v1.0", "powershell.exe"), Project, new[] { "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", Path.Combine(Project, "scripts", "setup_windows.ps1"), "-Rom", rom });
        if (PortablePackage) PortablePackageChecks.Validate(Project);
        var result = await SetupProcessRunner.RunAsync(setup, cancellationToken);
        if (result.ExitCode != 0) throw new InvalidOperationException("Setup failed. Existing saves and runtime were preserved.\n" + result.StandardError + "\n" + result.StandardOutput);
        cancellationToken.ThrowIfCancellationRequested();
        var readyPath = Path.Combine(Project, "local", "setup-ready.json");
        if (!File.Exists(readyPath)) throw new InvalidDataException("Setup did not create local/setup-ready.json. Extract the full release into a writable folder and retry.\n" + result.StandardError + "\n" + result.StandardOutput);
        using var ready = JsonDocument.Parse(File.ReadAllText(readyPath).TrimStart('\uFEFF'));
        var executable = ready.RootElement.GetProperty("executable").GetString()!;
        var config = ready.RootElement.GetProperty("config").GetString()!;
        if (!File.Exists(executable) || !File.Exists(config)) throw new InvalidDataException("Setup did not produce a complete playable installation.");
        // Publish paths only after verified setup. Existing native files are never moved.
        if (base.ReadSettings(profile).Revision != storedBefore.Revision) throw new SettingsConflictException();
        var paths = base.ReadSettings(profile);
        paths.Values["engine.path"] = OptionValue.From(executable);
        paths.Values["config.path"] = OptionValue.From(config);
        paths.Values["rom.path"] = OptionValue.From(rom);
        Store(profile).Write(paths.Values, paths.Revision);
        progress?.Report(new("Setup complete. Ready to Play.", 1));
    }
}
