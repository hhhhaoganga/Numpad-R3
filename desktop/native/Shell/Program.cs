using System;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Media;

partial class Studio
{
    Studio()
    {
        Title = "NUMPAD Studio 3  ·  R3" + (offline ? " · 离线开发" : "");
        Width = Math.Min(1420, SystemParameters.WorkArea.Width * .94);
        Height = Math.Min(945, SystemParameters.WorkArea.Height * .93);
        MinWidth = 940;
        MinHeight = 640;
        WindowStartupLocation = WindowStartupLocation.CenterScreen;
        Background = new SolidColorBrush(Color.FromRgb(247, 246, 239));
        Closing += (o, e) =>
        {
            if (exiting)
                return;
            if (hideOnClose && !offline)
            {
                e.Cancel = true;
                Hide();
            }
            else
            {
                e.Cancel = true;
                Dispatcher.BeginInvoke(new Action(Quit));
            }
        };
        castTimer.Tick += PollCast;
        unloadView.Tick += (o, e) =>
        {
            unloadView.Stop();
            if (!visible && !stop)
                ReleasePresentation();
        };
        IsVisibleChanged += (o, e) => UpdatePresentation();
        StateChanged += (o, e) => UpdatePresentation();
    }

    async void Smoke()
    {
        Report("tray=" + tray.Visible + " visible=" + IsVisible + " lazy=" + (web == null));
        await Task.Delay(2000);
        Quit();
    }

    [STAThread]
    static void Main(string[] args)
    {
        // 提升权限的助手只持有临时显示器，不进入单例、WebView 或 HID 逻辑。
        if (args.Length > 0 && args[0] == "--display-owner")
        {
            Environment.ExitCode = DisplayOwner.Run(args);
            return;
        }
        bool one;
        string suffix = Environment.GetCommandLineArgs().Any(x => x == "--offline" || x == "--preview" ||
                                                                  x == "--tray-test")
                            ? ".QA"
                            : "";
        using (var mutex = new Mutex(true, @"Local\NUMPAD.Studio.R3.v2" + suffix, out one)) using (
            var open = new EventWaitHandle(false, EventResetMode.AutoReset,
                                           @"Local\NUMPAD.Studio.R3.v2.Open" + suffix))
        {
            bool trayOnly = suffix == "" && Environment.GetCommandLineArgs().Contains("--tray");
            if (!one)
            {
                if (!trayOnly)
                    open.Set();
                return;
            }
            // WPF only supplies the host window; the child HWND renders the UI.
            // Don't allocate a second Direct3D device for the blank host.
            RenderOptions.ProcessRenderMode = System.Windows.Interop.RenderMode.SoftwareOnly;
            StudioLog.Record("startup", R3Protocol.Version);
            var app = new Application { ShutdownMode = ShutdownMode.OnExplicitShutdown };
            var w = new Studio();
            app.MainWindow = w;
            w.ReadPrefs();
            if (!w.offline)
                w.CreateTray();
            var handle =
                ThreadPool.RegisterWaitForSingleObject(open,
                                                       (state, timeout) =>
                                                       {
                                                           if (!w.stop)
                                                               w.Dispatcher.BeginInvoke(new Action(w.Restore));
                                                       },
                                                       null, -1, false);
            app.SessionEnding += (o, e) => w.Quit();
            if (!w.smoke)
                new Thread(w.Loop) { IsBackground = true }.Start();
            app.Dispatcher.BeginInvoke(new Action(() =>
                                                  {
                                                      if (w.smoke)
                                                          w.Smoke();
                                                      else if (!trayOnly)
                                                          w.Restore();
                                                  }));
            app.Run();
            handle.Unregister(null);
        }
    }
}
