using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading;
using System.Web.Script.Serialization;
using System.Windows;
using Microsoft.Web.WebView2.Wpf;
using Forms = System.Windows.Forms;
using Gdi = System.Drawing;

partial class Studio : Window
{
    static readonly string home = AppDomain.CurrentDomain.BaseDirectory,
                           local = Path.Combine(
                               Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                               "NumpadStudio3");
    static readonly string exe = System.Reflection.Assembly.GetExecutingAssembly().Location;
    const string url = "https://studio.local/index.html";
    const string appKey = @"Software\NumpadStudio\R3",
                 runKey = @"Software\Microsoft\Windows\CurrentVersion\Run", entry = "NUMPAD Studio";
    WebView2 web;
    JavaScriptSerializer json = new JavaScriptSerializer();
    AutoResetEvent wake = new AutoResetEvent(false);
    volatile bool stop, sync, connected, visible, ready, modern, hasPerf, watchPerf, hasPet, hasMap, hasModules;
    bool exiting, silent = true, hideOnClose = true, autoStart;
    string paired = "";
    // The tray and USB thread own no browser objects. Retain only a small,
    // in-memory view bookmark when the WPF window goes out of use.
    readonly System.Windows.Threading.DispatcherTimer unloadView =
        new System.Windows.Threading.DispatcherTimer();
    string bookmark = null;
    volatile int viewGeneration;
    Forms.NotifyIcon tray;
    Forms.ToolStripMenuItem traySync, autoItem, quietItem;
    Gdi.Icon icon;
    // 离线调试采用独立的浏览器存储区，不打开 HID，不修改普通版首选项。
    readonly bool offline = Environment.GetCommandLineArgs().Any(a => a == "--offline" || a == "--preview");
    readonly bool test = Environment.GetCommandLineArgs().Contains("--preview");
    readonly bool smoke = Environment.GetCommandLineArgs().Contains("--tray-test");
    readonly Queue<string> commands = new Queue<string>();
}
