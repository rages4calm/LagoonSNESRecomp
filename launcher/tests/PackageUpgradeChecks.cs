using System.Diagnostics;
using System.IO.Compression;
using System.Text.Json;

internal static class PackageUpgradeChecks
{
    internal static void Run(string oldArchive, string newArchive, string work)
    {
        if (Directory.Exists(work)) throw new IOException("Use a fresh upgrade-check folder outside source checkouts.");
        var root = Path.Combine(work, "client");
        ZipFile.ExtractToDirectory(oldArchive, root);
        var save = Path.Combine(root, "local", "saves", "preservation-test.sav");
        Directory.CreateDirectory(Path.GetDirectoryName(save)!);
        File.WriteAllText(save, "private save fixture; must survive");
        var beforeSave = PackageUpdate.Hash(save);
        using var zip = ZipFile.OpenRead(newArchive);
        using var stream = zip.GetEntry(PackageUpdate.ManifestName)!.Open();
        using var manifest = JsonDocument.Parse(stream);
        var version = Version.Parse(manifest.RootElement.GetProperty("version").GetString()!);
        var release = new StableUpdate(version, "v" + version, "", new Uri(PackageUpdate.Repository),
            Path.GetFileName(newArchive), new Uri("https://example.invalid/local-test"), PackageUpdate.Hash(newArchive), new FileInfo(newArchive).Length);
        var current = PackageUpdate.ReadPackage(root);
        if (!current.CanApply) throw new Exception("Fixture is managed or inside a source checkout.");
        var stage = Path.Combine(work, "stage");
        Directory.CreateDirectory(Path.Combine(root, "recompdata"));
        try
        {
            PackageUpdate.PrepareArchive(current, release, newArchive, stage);
            throw new Exception("Store-managed installation accepted a standalone update.");
        }
        catch (InvalidOperationException error) when (error.Message.Contains("RecompLauncher")) { }
        finally { Directory.Delete(Path.Combine(root, "recompdata")); }
        var plan = PackageUpdate.PrepareArchive(current, release, newArchive, stage);
        var ps = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.System), "WindowsPowerShell/v1.0/powershell.exe");
        var info = new ProcessStartInfo(ps) { UseShellExecute = false, CreateNoWindow = true };
        foreach (var arg in new[] { "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", Path.Combine(stage, "apply.ps1"),
                                   "-PlanPath", plan, "-PlanHash", PackageUpdate.Hash(plan), "-Headless" }) info.ArgumentList.Add(arg);
        using var process = Process.Start(info)!;
        if (!process.WaitForExit(120000) || process.ExitCode != 0) throw new Exception("Actual packaged update application failed.");
        var updated = PackageUpdate.ReadPackage(root);
        if (updated.Version != version || PackageUpdate.Hash(save) != beforeSave) throw new Exception("Update version/save preservation failed.");
        foreach (var file in updated.Files)
            if (PackageUpdate.Hash(Path.Combine(root, file.Key)) != file.Value) throw new Exception("Updated payload mismatch: " + file.Key);
        File.WriteAllText(Path.Combine(work, "receipt.json"), JsonSerializer.Serialize(new {
            passed = true, version = version.ToString(), verified_files = updated.Files.Count,
            private_save_preserved = true, store_managed_update_refused = true, actual_PS5_apply = true }));
        Console.WriteLine("PASS actual release-to-release update, all payload hashes, private save and store-managed refusal.");
    }
}
