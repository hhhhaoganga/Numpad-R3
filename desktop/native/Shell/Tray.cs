using System;
using System.Windows;
using Forms = System.Windows.Forms;
using Gdi = System.Drawing;
using Microsoft.Win32;

partial class Studio
{
    string LaunchLine()
    {
        return "\"" + exe + "\"" + (silent ? " --tray" : "");
    }

    void ReadPrefs()
    {
        if (offline || smoke)
            return;
        using (var k = Registry.CurrentUser.OpenSubKey(appKey)) if (k != null)
        {
            silent = (int)k.GetValue("Silent", 1) != 0;
            hideOnClose = (int)k.GetValue("HideOnClose", 1) != 0;
            paired = k.GetValue("SyncSerial", "") as string ?? "";
            sync = paired.Length != 0;
        }
        using (var k = Registry.CurrentUser.OpenSubKey(runKey)) autoStart =
            k != null &&
            String.Equals(k.GetValue(entry, "") as string, LaunchLine(), StringComparison.OrdinalIgnoreCase);
    }

    // A user-facing login option, off by default. No machine-wide registration.
    void Save(string option, bool enabled)
    {
        if (offline || smoke)
            return;
        try
        {
            if (option == "startup")
                autoStart = enabled;
            if (option == "silent")
                silent = enabled;
            if (option == "hide")
                hideOnClose = enabled;
            if (option == "sync")
            {
                if (enabled && !connected)
                    return;
                paired = enabled ? serial : "";
                sync = enabled;
            }
            using (var k = Registry.CurrentUser.CreateSubKey(appKey))
            {
                k.SetValue("Silent", silent ? 1 : 0);
                k.SetValue("HideOnClose", hideOnClose ? 1 : 0);
                k.SetValue("SyncSerial", paired);
            }
            if (option == "startup" || option == "silent" && autoStart)
            {
                using (var k = Registry.CurrentUser.CreateSubKey(runKey))
                {
                    if (autoStart)
                        k.SetValue(entry, LaunchLine());
                    else
                        k.DeleteValue(entry, false);
                }
            }
        }
        catch (Exception ex)
        {
            ReadPrefs();
            MessageBox.Show("未能保存设置：" + ex.Message);
        }
        RefreshTray();
        wake.Set();
    }

    volatile string serial = "";

    void RefreshTray()
    {
        if (tray == null)
            return;
        autoItem.Checked = autoStart;
        quietItem.Checked = silent;
        quietItem.Enabled = autoStart;
        traySync.Checked = sync;
        traySync.Enabled = connected || sync;
        trayCast.Visible = castWorker != null;
        trayCast.Enabled = !castStopping;
        trayCast.Text = castOptions != null && !castOptions.send ? "停止本地预览" : "停止投屏";
        tray.Text = "NUMPAD Studio · " + (castWorker != null         ? CastLabel
                                          : !connected               ? "未连接"
                                          : sync && paired == serial ? "电脑状态同步中"
                                                                     : "R3 已连接");
    }

    void CreateTray()
    {
        icon = Gdi.Icon.ExtractAssociatedIcon(exe);
        var menu = new Forms.ContextMenuStrip();
        menu.Items.Add("打开 NUMPAD Studio", null, (o, e) => Restore());
        menu.Items.Add(new Forms.ToolStripSeparator());
        traySync = new Forms.ToolStripMenuItem("同步电脑状态", null, (o, e) => Save("sync", !sync));
        menu.Items.Add(traySync);
        trayCast = new Forms.ToolStripMenuItem("停止投屏", null, (o, e) => StopCast());
        menu.Items.Add(trayCast);
        autoItem =
            new Forms.ToolStripMenuItem("登录 Windows 时启动", null, (o, e) => Save("startup", !autoStart));
        menu.Items.Add(autoItem);
        quietItem = new Forms.ToolStripMenuItem("登录后静默启动", null, (o, e) => Save("silent", !silent));
        menu.Items.Add(quietItem);
        menu.Items.Add(new Forms.ToolStripSeparator());
        menu.Items.Add("退出 NUMPAD Studio", null, (o, e) => Quit());
        tray = new Forms.NotifyIcon { Icon = icon, ContextMenuStrip = menu, Visible = true };
        tray.MouseDoubleClick += (o, e) =>
        {
            if (e.Button == Forms.MouseButtons.Left)
                Restore();
        };
        RefreshTray();
    }

    void Restore()
    {
        if (stop)
            return;
        Show();
        if (WindowState == WindowState.Minimized)
            WindowState = WindowState.Normal;
        Activate();
        UpdatePresentation();
    }
}
