using System.Drawing.Imaging;
using Companion.Launcher.Core;
using Companion.Launcher.Windows;

// Explicit hidden-desktop regression check. Uses a caller-selected installation;
// separate launcher profiles keep the owner's settings unchanged.
internal static class GameUpdateDialogChecks
{
    internal static void Run(string output, string project)
    {
        if (Directory.Exists(output)) throw new IOException("Use a fresh updater-check directory.");
        Directory.CreateDirectory(output);
        var adapter = new X68000Adapter(project, Path.Combine(output, "profile"));
        if (!X68000Setup.RuntimeCurrent(project)) throw new InvalidOperationException("Select an already-current test installation.");
        using var form = new X68000UpdateForm(adapter) { AutoStart = true, ShowInTaskbar = false,
            StartPosition = FormStartPosition.Manual, Location = new Point(-30000, -30000) };
        using var timer = new System.Windows.Forms.Timer { Interval = 400 };
        bool remainedOpen = false, readableStatus = false;
        timer.Tick += (_, _) => {
            timer.Stop(); remainedOpen = form.Visible;
            readableStatus = form.Text == "X68000 game is up to date" &&
                form.Controls.OfType<Label>().Any(x => x.Text.Contains("All included X68000 game fixes are installed."));
            using var bitmap = new Bitmap(form.Width, form.Height);
            form.DrawToBitmap(bitmap, new Rectangle(Point.Empty, bitmap.Size));
            bitmap.Save(Path.Combine(output, "manual-current.png"), ImageFormat.Png);
            form.Close();
        };
        form.Shown += (_, _) => timer.Start();
        form.ShowDialog(); timer.Stop();
        if (!remainedOpen) throw new InvalidOperationException("Manual game updater closed before its status could be read.");
        if (!readableStatus) throw new InvalidOperationException("Manual game updater did not show the verified current status.");
        using var automatic = new X68000UpdateForm(adapter) { AutoStart = true, CloseWhenComplete = true, ShowInTaskbar = false,
            StartPosition = FormStartPosition.Manual, Location = new Point(-30000, -30000) };
        using var watchdog = new System.Windows.Forms.Timer { Interval = 2000 };
        bool stuck = false;
        watchdog.Tick += (_, _) => { watchdog.Stop(); stuck = true; automatic.Close(); };
        automatic.Shown += (_, _) => watchdog.Start();
        var result = automatic.ShowDialog(); watchdog.Stop();
        if (stuck || result != DialogResult.OK) throw new InvalidOperationException("Automatic update completion did not return to the launcher.");
        var controller = new LauncherController(adapter);
        using var launcher = new LauncherForm(controller) { ShowInTaskbar = false,
            StartPosition = FormStartPosition.Manual, Location = new Point(-30000, -30000) };
        Program.AddEditionTools(launcher, adapter, () => {}, controller);
        var rail = (FlowLayoutPanel)launcher.Controls.OfType<TableLayoutPanel>().First().GetControlFromPosition(0, 0)!;
        var button = rail.Controls.OfType<Button>().Single(x => x.Text == "Update X68000 game");
        using var clickTimer = new System.Windows.Forms.Timer { Interval = 400 };
        bool buttonStayedOpen = false;
        clickTimer.Tick += (_, _) => {
            clickTimer.Stop();
            var opened = Application.OpenForms.OfType<X68000UpdateForm>().FirstOrDefault();
            buttonStayedOpen = opened is { Visible: true, Text: "X68000 game is up to date" };
            opened?.Close();
        };
        launcher.Shown += (_, _) => { clickTimer.Start(); button.PerformClick(); launcher.Close(); };
        launcher.ShowDialog(); clickTimer.Stop();
        if (!buttonStayedOpen) throw new InvalidOperationException("The launcher button did not retain the readable updater window.");
        File.WriteAllText(Path.Combine(output, "receipt.json"), "{\"passed\":true,\"manual_status_stays_open\":true,\"automatic_completion_closes\":true,\"actual_launcher_button_passed\":true}");
        Console.WriteLine("PASS: readable manual status and actual launcher button stay open; automatic completion returns normally.");
    }
}
