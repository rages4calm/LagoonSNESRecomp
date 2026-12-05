internal sealed class X68000UpdateForm : Form
{
    internal bool AutoStart { get; set; }
    internal bool CloseWhenComplete { get; set; }
    internal bool VisualCheck { get; set; }
    protected override bool ShowWithoutActivation => VisualCheck || base.ShowWithoutActivation;
    private readonly X68000Adapter adapter;
    private readonly TextBox log = new() { Multiline = true, ReadOnly = true, ScrollBars = ScrollBars.Vertical, Dock = DockStyle.Fill };
    private readonly Button update = new() { Text = "Update game", AutoSize = true };
    private readonly Label status = new() { Dock = DockStyle.Top, Height = 105 };
    private readonly Button close = new() { Text = "Close", AutoSize = true };
    private readonly CancellationTokenSource cancellation = new();
    private bool busy;
    private bool completed;
    internal X68000UpdateForm(X68000Adapter adapter)
    {
        this.adapter = adapter;
        Text = "Update X68000 game"; ClientSize = new Size(650, 420); Padding = new Padding(20); Font = new Font("Segoe UI", 10);
        StartPosition = FormStartPosition.CenterParent;
        var state = X68000UpdateState.Read(adapter.ProjectRoot);
        status.Text = state.Summary +
            $"\nIncluded game update: {state.IncludedVersion}\nCached inputs are reused; saves and settings stay in place.\nClose both games before updating. You can close this window to update later.";
        var buttons = new FlowLayoutPanel { Dock = DockStyle.Bottom, Height = 44 };
        close.Click += (_, _) => { if (busy) cancellation.Cancel(); else Close(); };
        buttons.Controls.AddRange(new Control[] { update, close }); Controls.Add(log); Controls.Add(status); Controls.Add(buttons);
        update.Click += async (_, _) => await Run();
        Shown += async (_, _) => { if (AutoStart && !VisualCheck) await Run(); };
        FormClosing += (_, e) => { if (busy) { cancellation.Cancel(); e.Cancel = true; } };
    }
    private async Task Run()
    {
        if (busy) return; busy = true; update.Enabled = false;
        try
        {
            if (X68000Setup.RuntimeCurrent(adapter.ProjectRoot) && adapter.CheckReady(adapter.Profiles[0], adapter.ReadSettings(adapter.Profiles[0]).Values).Ready)
            {
                log.AppendText("Already up to date. No rebuild is needed.\r\n"); Complete(); return;
            }
            PackageUpdate.CheckGamesClosed(adapter.ProjectRoot);
            await X68000Setup.RunAsync(X68000Setup.CachedPlan(adapter.ProjectRoot), line => {
                if (!IsDisposed) BeginInvoke(() => log.AppendText(line + Environment.NewLine));
            }, cancellation.Token);
            if (!X68000Setup.RuntimeCurrent(adapter.ProjectRoot) ||
                !adapter.CheckReady(adapter.Profiles[0], adapter.ReadSettings(adapter.Profiles[0]).Values).Ready)
                throw new InvalidOperationException("The game update did not finish verification. Your previous game and saves remain available; retry the update.");
            log.AppendText("X68000 game update complete. It now matches this Companion package.\r\n"); Complete();
        }
        catch (X68000SetupException error) when (error.ExitCode == 3)
        {
            log.AppendText("The earlier installation did not retain reusable inputs. Choose your disk ZIP once to update.\r\n");
            using var setup = new X68000SetupForm(adapter) { Icon = Icon };
            if (setup.ShowDialog(this) == DialogResult.OK && X68000Setup.RuntimeCurrent(adapter.ProjectRoot)) Complete();
        }
        catch (OperationCanceledException) { log.AppendText("Update cancelled.\r\n"); }
        catch (Exception error) { log.AppendText(error.Message + "\r\n"); }
        finally { busy = false; if (!IsDisposed) update.Enabled = !completed && !cancellation.IsCancellationRequested; }
    }
    private void Complete()
    {
        completed = true; busy = false;
        if (CloseWhenComplete) { DialogResult = DialogResult.OK; Close(); return; }
        var state = X68000UpdateState.Read(adapter.ProjectRoot);
        Text = "X68000 game is up to date";
        status.Text = state.Summary + $"\nIncluded game update: {state.IncludedVersion}\nAll included X68000 game fixes are installed.\nYour saves and settings are unchanged.";
        update.Text = "Up to date"; update.Enabled = false; close.Focus();
    }
    protected override void Dispose(bool disposing) { if (disposing) cancellation.Dispose(); base.Dispose(disposing); }
}
