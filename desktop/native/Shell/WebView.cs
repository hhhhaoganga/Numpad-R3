using System;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using System.Text.RegularExpressions;
using System.Windows;
using Microsoft.Web.WebView2.Core;
using Microsoft.Web.WebView2.Wpf;

partial class Studio
{
    void UpdatePresentation()
    {
        if (stop)
            return;
        bool active = IsVisible && WindowState != WindowState.Minimized;
        unloadView.Stop();
        if (active != visible)
        {
            visible = active;
            viewGeneration++;
            wake.Set();
        }
        if (active)
        {
            if (web == null)
            {
                web = new WebView2();
                Content = web;
                Boot(web);
            }
            else if (ready)
                RestoreCast();
        }
        else if (web != null && !test)
        {
            if (ready)
                web.CoreWebView2.PostWebMessageAsJson("{\"park\":true}");
            // Keep brief minimize/restore transitions instant. Closing to tray is faster.
            unloadView.Interval = TimeSpan.FromMilliseconds(IsVisible ? 5000 : 1200);
            unloadView.Start();
        }
    }

    void ReleasePresentation()
    {
        unloadView.Stop();
        if (web == null)
            return;
        ready = false;
        castSources.Clear();
        watchPerf = false;
        viewGeneration++;
        var old = web;
        web = null;
        Content = null;
        old.Dispose();
        wake.Set();
    }

    void Quit()
    {
        if (stop)
            return;
        exiting = true;
        ShutdownCast(true);
        stop = true;
        wake.Set();
        if (tray != null)
        {
            tray.Visible = false;
            tray.ContextMenuStrip.Dispose();
            tray.Dispose();
            tray = null;
            icon.Dispose();
        }
        ReleasePresentation();
        Application.Current.Shutdown();
    }

    void Report(string msg)
    {
        if (test || smoke)
            File.AppendAllText(Path.Combine(home, "preview.log"), msg + "\r\n");
    }

    async void Boot(WebView2 view)
    {
        try
        {
            // Rasterize the flat controls without a GPU tile cache. WebGL and
            // compositing stay hardware accelerated in the WebView process.
            var options = new CoreWebView2EnvironmentOptions("--disable-gpu-rasterization");
            var env = await CoreWebView2Environment.CreateAsync(
                null, Path.Combine(local, offline ? "WebView-dev" : "WebView"), options);
            if (stop || web != view)
                return;
            await view.EnsureCoreWebView2Async(env);
            if (stop || web != view)
                return;
            var core = view.CoreWebView2;
            core.SetVirtualHostNameToFolderMapping("studio.local", Path.Combine(home, "ui"),
                                                   CoreWebView2HostResourceAccessKind.DenyCors);
            core.Settings.AreDefaultContextMenusEnabled = false;
            core.Settings.AreDevToolsEnabled = offline;
            core.Settings.IsZoomControlEnabled = false;
            core.Settings.AreBrowserAcceleratorKeysEnabled = offline;
            core.Settings.IsStatusBarEnabled = false;
            core.NavigationStarting += (o, e) =>
            {
                if (e.Uri != url)
                    e.Cancel = true;
            };
            core.NewWindowRequested += (o, e) => e.Handled = true;
            core.WebMessageReceived += (o, e) =>
            {
                if (stop || web != view || e.Source != url)
                    return;
                string cmd = e.TryGetWebMessageAsString();
                if (cmd == "ready")
                {
                    if (bookmark != null)
                        core.PostWebMessageAsString(bookmark);
                    ready = true;
                    RestoreCast();
                    wake.Set();
                    if (test)
                        Capture();
                    return;
                }
                if (cmd.StartsWith("bookmark:") && cmd.Length <= 2048)
                {
                    bookmark = cmd;
                    return;
                }
                if (cmd.StartsWith("log:"))
                {
                    Report(cmd);
                    return;
                }
                if (cmd == "watch:on" || cmd == "watch:off")
                {
                    watchPerf = cmd == "watch:on";
                    wake.Set();
                    return;
                }
                if (offline || smoke)
                {
                    if (cmd == "quit")
                        Quit();
                    return;
                }
                if (Regex.IsMatch(cmd, @"^(startup|silent|hide|sync):(on|off)$"))
                {
                    Save(cmd.Split(':')[0], cmd.EndsWith(":on"));
                    return;
                }
                if (cmd == "tray")
                {
                    Hide();
                    return;
                }
                if (cmd == "quit")
                {
                    Quit();
                    return;
                }
                if (cmd == "retry")
                {
                    wake.Set();
                    return;
                }
                if (cmd.StartsWith("cast:", StringComparison.Ordinal))
                {
                    HandleCast(cmd);
                    return;
                }
                if (!connected || (Casting && (cmd.StartsWith("set:0:") || cmd.StartsWith("pet:"))))
                    return;
                if (hasModules && R3.IsModuleCommand(cmd))
                {
                    lock (commands) commands.Enqueue(cmd);
                    wake.Set();
                    return;
                }
                if (hasMap && Regex.IsMatch(cmd, @"^map:[0-9]{1,5}:[0-9A-F]{34}\z"))
                {
                    lock (commands) commands.Enqueue(cmd);
                    wake.Set();
                    return;
                }
                if (hasPet && Regex.IsMatch(cmd, @"^pet:[1-8]$") ||
                    hasPerf && Regex.IsMatch(cmd, @"^mode:[0-3]$") || Regex.IsMatch(cmd, @"^fx:[0-9]$") ||
                    modern && Regex.IsMatch(cmd, @"^set:[0-3]:[0-9]{1,3}$"))
                {
                    lock (commands)
                    {
                        if (commands.Count < 24)
                            commands.Enqueue(cmd);
                    }
                    wake.Set();
                }
            };
            core.Navigate(url);
        }
        catch (Exception ex)
        {
            if (stop || web != view)
                return;
            StudioLog.Record("webview", ex.GetType().Name);
            Report(ex.ToString());
            if (!test)
                MessageBox.Show("启动失败，请检查 WebView2 运行时。\n" + ex.Message);
            Quit();
        }
    }

    async void Capture()
    {
        try
        {
            await Task.Delay(Environment.GetCommandLineArgs().Contains("--history") ? 62000 : 4100);
#if PERF_FIXTURE
            foreach (var tab in new[] { "performance" })
#else
            foreach (var tab in new[] { "overview", "lighting", "display", "cast", "monitor", "performance",
                                        "exploded", "settings" })
#endif
            {
                Report(await web.CoreWebView2.ExecuteScriptAsync("window.previewTab('" + tab + "')"));
                await Task.Delay(1280);
                using (var file = File.Create(Path.Combine(home, tab + ".png")))
                    await web.CoreWebView2.CapturePreviewAsync(CoreWebView2CapturePreviewImageFormat.Png, file);
            }
        }
        catch (Exception e)
        {
            Report(e.ToString());
        }
        finally
        {
            Quit();
        }
    }
}
