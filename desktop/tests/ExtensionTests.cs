using System;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Linq;
using System.Threading;
using System.Windows.Forms;
using Target = DisplayTopology.Target;

internal static class ExtensionTests
{
    static void Check(bool condition, string reason)
    {
        if (!condition)
            throw new InvalidOperationException(reason);
    }

    // 仅以合成拓扑做默认回归，不枚举硬件、不联网、不弹 UAC。
    internal static void Offline()
    {
        var primary = new Target { Device = @"\\.\DISPLAY2", Adapter = "GPU", Id = 1,
                                   Bounds = new Rectangle(0, 0, 2880, 1800) };
        var left = new Target { Device = @"\\.\DISPLAY1", Adapter = "GPU", Id = 2,
                                Bounds = new Rectangle(-1920, 720, 1920, 1080) };
        var before = new[] { primary, left };
        var r3 = new Target { Device = @"\\.\DISPLAY27", Adapter = @"\\?\SWD#NUMPADR3#LCD#{guid}",
                              Bounds = new Rectangle(2880, 0, 720, 960) };
        var after = new[] { left, r3, primary };
        Check(DisplayTopology.Added(before, after) == r3, "new R3 path");
        Check(MonitorModes.SizeAt(false, 0) == new Size(240, 320) &&
                  MonitorModes.SizeAt(true, 0) == new Size(320, 240),
              "native modes");
        Check(DisplayTopology.Added(before, before) == null && DisplayTopology.Added(after, after) == null,
              "no new monitor");
        r3.Adapter = @"\\?\ROOT#DISPLAY#0000#{guid}";
        Check(DisplayTopology.Added(before, after) == null, "unrelated virtual adapter");
        r3.Adapter = @"\\?\swd#numpadr3#lcd#{guid}";
        r3.Device = left.Device;
        Check(DisplayTopology.Added(before, after) == null, "cloned source");
        r3.Device = @"\\.\DISPLAY16";
        r3.Bounds = primary.Bounds;
        Check(DisplayTopology.Added(before, after) == null, "copied primary");
        r3.Bounds = new Rectangle(2879, 0, 720, 960);
        Check(DisplayTopology.Added(before, after) == null, "partial overlap");
        r3.Bounds = new Rectangle(2880, 0, 720, 960);
        after[0] = new Target { Device = left.Device, Adapter = left.Adapter, Id = left.Id,
                                Bounds = new Rectangle(-1920, 0, 1920, 1080) };
        r3.Bounds = new Rectangle(-720, 1080, 720, 960);
        Check(DisplayTopology.Added(before, after) == r3, "restored 3-screen layout");
        r3.Bounds = new Rectangle(-720, 1079, 720, 960);
        Check(DisplayTopology.Added(before, after) == null, "overlap after layout restore");
        r3.Bounds = new Rectangle(-720, 1080, 720, 960);
        after[0].Id = 999;
        Check(DisplayTopology.Added(before, after) == null, "replaced adapter path");
        bool bad = false;
        try
        {
            DriverPackage.Verify(new byte[189381]);
        }
        catch (InvalidDataException)
        {
            bad = true;
        }
        Check(bad, "untrusted driver");
        Console.WriteLine("PASS: R3 target identity, new/clone/overlap/rearranged screens, package rejection");
    }

    sealed class Pattern : Form
    {
        internal int Step;
        internal Bitmap Texture;
        protected override bool ShowWithoutActivation
        {
            get {
                return true;
            }
        }

        internal Pattern(Rectangle bounds)
        {
            FormBorderStyle = FormBorderStyle.None;
            StartPosition = FormStartPosition.Manual;
            AutoScaleMode = AutoScaleMode.None;
            ShowInTaskbar = false;
            DoubleBuffered = true;
            Bounds = bounds;
            Text = "NUMPAD R3 / Monitor Test";
        }

        protected override void OnPaint(PaintEventArgs e)
        {
            var g = e.Graphics;
            if (Texture != null)
            {
                int shift = Step % Width;
                g.DrawImageUnscaled(Texture, -shift, 0);
                g.DrawImageUnscaled(Texture, Width - shift, 0);
                return;
            }
            g.ScaleTransform(Width / 720f, Height / 960f);
            g.Clear(Color.FromArgb(18, 31, 57));
            g.FillRectangle(Brushes.Gold, 0, 0, 720, 100);
            using (var h = new Font("Consolas", 64, FontStyle.Bold, GraphicsUnit.Pixel)) using (
                var k = new Font("Consolas", 36, FontStyle.Bold, GraphicsUnit.Pixel))
            {
                g.DrawString("NUMPAD  /  R3", h, Brushes.Black, 30, 14);
                g.DrawString("EXTENDED DESKTOP", h, Brushes.Ivory, 30, 320);
                g.DrawString(Width + " x " + Height + "   /   WINDOWS", k, Brushes.DeepSkyBlue, 34, 320 + 92);
            }
            g.FillRectangle(Brushes.CornflowerBlue, 0, 850, 720, 110);
            g.FillRectangle(Brushes.Gold, 30 + (Step % 40) * 15, 872, 52, 66);
            g.FillRectangle(Step % 2 == 0 ? Brushes.Red : Brushes.Lime, 608, 16, 64, 64);
        }
    }

    // 必须先从 Display 启动 R3 扩展屏。仅检查本测试窗口的色块，不写入屏幕截图。
    internal static void Running(bool motion)
    {
        DisplayTopology.SetThreadDpiAwarenessContext(new IntPtr(-4));
        var paths = DisplayTopology.Active();
        var baseline = paths.Where(t => !t.Ours).ToArray();
        var screen = DisplayTopology.Added(baseline, paths);
        Check(screen != null, "start the R3 extended desktop first");
        var b = screen.Bounds;
        using (var pattern =
                   new Pattern(b)) using (var image = new Bitmap(b.Width, b.Height, PixelFormat.Format32bppRgb))
        {
            if (motion)
            {
                Scroll(pattern, screen, baseline);
                return;
            }
            pattern.Show();
            var watch = Stopwatch.StartNew();
            int matches = 0;
            for (int i = 0; i < 60; i++)
            {
                pattern.Step = i;
                pattern.Refresh();
                Application.DoEvents();
                Thread.Sleep(100);
                Check(pattern.Bounds == b &&
                          screen.Same(DisplayTopology.Added(baseline, DisplayTopology.Active())),
                      "display moved");
                MonitorCapture.ReadDevice(screen, image);
                Check(screen.Same(DisplayTopology.Added(baseline, DisplayTopology.Active())), "display lost");
                Color c = image.GetPixel(b.Width * 640 / 720, b.Height * 48 / 960);
                if (i % 2 == 0 ? c.R > 220 && c.G < 30 : c.G > 220 && c.R < 30)
                    ++matches;
            }
            pattern.Close();
            Console.WriteLine("{0}: {1}x{2}, {3}/60 expected color samples in {4:0.00}s", screen.Device,
                              b.Width, b.Height, matches, watch.Elapsed.TotalSeconds);
            Check(matches >= 50, "monitor capture did not follow the test window");
        }
    }

    // 只在已有原生 R3 扩展屏上滚动一幅测试纹理，不占 USB。实际 ACK 速率看 Display 日志或 HID 计数，
    // 不能用窗口重绘次数代替。限时 24 秒，屏幕被移走或会话退出时立即结束。
    static void Scroll(Pattern pattern, Target screen, Target[] baseline)
    {
        int w = screen.Bounds.Width, h = screen.Bounds.Height;
        Check(w == Wire.Width && h == Wire.Height, "select the native portrait mode");
        using (var texture = new Bitmap(w, h))
        {
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                {
                    double u = 2 * Math.PI * x / w;
                    int r = 124 + (int)(94 * Math.Sin(3 * u + y * .09));
                    int g = 120 + (int)(78 * Math.Cos(2 * u - y * .11));
                    int b = 144 + (int)(98 * Math.Sin(5 * u + y * .06));
                    texture.SetPixel(x, y, Color.FromArgb(r, g, b));
                }
            pattern.Texture = texture;
            pattern.Show();
            var watch = Stopwatch.StartNew();
            Console.WriteLine("R3 scroll started: {0}", screen.Device);
            while (watch.ElapsedMilliseconds < 24000)
            {
                Check(!pattern.IsDisposed && pattern.Bounds == screen.Bounds &&
                          screen.Same(DisplayTopology.Added(baseline, DisplayTopology.Active())),
                      "test window closed or display changed");
                pattern.Step = (int)(watch.ElapsedMilliseconds / 10);
                pattern.Refresh();
                Application.DoEvents();
                Thread.Sleep(20);
            }
            pattern.Close();
            Console.WriteLine("R3 scroll stopped; check the sender's acknowledged frame rate.");
        }
    }
}
