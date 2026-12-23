using System;
using System.Diagnostics;
using System.IO;
using System.Drawing;
using System.Windows.Forms;
using System.Collections.Generic;
using System.Threading;

// 仅显式 --hardware 或 --motion-usb 才启用。使用内置图和自建曲线窗口，不读取其他窗口或用户文档。
// 这是测试程序，不进入正式发送端；所有速率均按最后一条 DMA 完成后的设备 ACK 统计。
internal static class CastHardware
{
    static readonly Stopwatch all = Stopwatch.StartNew();

    static void Push(CastLink link, Encoder565 enc)
    {
        link.Send(enc, CancellationToken.None);
    }

    static void Run(string name, int duration, double maxHz, CastLink link, Encoder565 enc,
                    Action<int, long> draw, bool expectChanges = true)
    {
        var samples = new List<double>();
        long sent = 0, writeTicks = 0, totalTicks = 0;
        int regions = 0, n = 0;
        var watch = Stopwatch.StartNew();
        while (watch.ElapsedMilliseconds < duration)
        {
            draw(n, watch.ElapsedMilliseconds);
            var t = Stopwatch.StartNew();
            Push(link, enc);
            t.Stop();
            if (enc.Size > 0)
            {
                writeTicks += link.LastWriteTicks;
                totalTicks += t.ElapsedTicks;
                sent += enc.Size;
                regions += enc.Regions;
                samples.Add(t.Elapsed.TotalMilliseconds);
            }
            ++n;
            if (maxHz > 0)
            {
                double delay = n * 1000 / maxHz - watch.Elapsed.TotalMilliseconds;
                if (delay >= 1)
                    Thread.Sleep((int)delay);
            }
        }
        if (expectChanges && samples.Count == 0)
            throw new InvalidOperationException("No updates");
        double sec = watch.Elapsed.TotalSeconds;
        samples.Sort();
        Console.WriteLine("{0,6:F2}s {1}: {2} updates of {3} in {4:F2}s | {5:F2} fps | {6:f1} KiB/s | {7:f1} " +
                              "B/update | {8:f1} regions/update | ACK median {9:f2} ms",
                          all.Elapsed.TotalSeconds, name, samples.Count, n, sec, samples.Count / sec,
                          sent / sec / 1024.0, (double)sent / Math.Max(1, samples.Count),
                          (double)regions / Math.Max(1, samples.Count),
                          samples.Count == 0 ? 0 : samples[samples.Count / 2]);
        if (samples.Count > 0)
        {
            double factor = 1000.0 / Stopwatch.Frequency / samples.Count;
            Console.WriteLine("  Mean Bulk incl. backpressure: {0:f2} ms, tail to ACK: {1:f2} ms",
                              writeTicks * factor, (totalTicks - writeTicks) * factor);
        }
    }

    class Chart : Control
    {
        public int frame;

        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            g.Clear(Color.FromArgb(17, 30, 65));
            g.DrawString("R3   /   USB  DISPLAY", titleFont, Brushes.Ivory, 10, 9);
            for (int i = 0; i < 3; i++)
            {
                int y = 36 + i * 92;
                var pen = i == 0 ? Pens.Gold : i == 1 ? Pens.SkyBlue : Pens.LightGreen;
                g.DrawRectangle(Pens.SteelBlue, 10, y, 219, 78);
                for (int j = 1; j <= 4; j++)
                    g.DrawLine(Pens.DarkSlateBlue, 11, y + 15 * j, 228, y + 15 * j);
                Point[] v = new Point[217];
                for (int x = 0; x < 217; x++)
                {
                    double a = (x + frame * 2) * (i + 1.5) * .044;
                    v[x] = new Point(
                        12 + x,
                        y + 39 + (int)(19 * Math.Sin(a) + 11 * Math.Cos(a * .6 + i) + 5 * Math.Sin(a * 2.47)));
                }
                g.DrawLines(pen, v);
            }
        }

        Font titleFont = new Font("Consolas", 16, FontStyle.Bold, GraphicsUnit.Pixel);

        protected override void Dispose(bool d)
        {
            if (d)
                titleFont.Dispose();
            base.Dispose(d);
        }
    }

    // 用相同的全屏滚动渐变比较三种模式。没有屏幕采集，不等同于实际游戏帧率。
    internal static void Gradient(ushort[] p, int n)
    {
        for (int y = 0; y < Wire.Height; y++)
            for (int x = 0; x < Wire.Width; x++)
            {
                int u = x + n * 17 + ((x * y * 77 + x * x + 127 * y + n * 17) % 23);
                p[y * Wire.Width + x] = (ushort)(((u + y) / 3 % 32 << 11) | (((y * 3 + u) / 3 % 64) << 5) |
                                                 ((u + 2 * y + n * 2) / 3 % 32));
            }
    }

    internal static void RunMotion()
    {
        var p = new ushort[Wire.Width * Wire.Height];
        using (var link = new CastLink())
        {
            var enc = new Encoder565(link.Session);
            enc.PreparePixels(p);
            Push(link, enc);
            foreach (var quality in new[] { ImageQuality.Exact, ImageQuality.Balanced, ImageQuality.Game })
            {
                Run(quality.ToString(), 3200, 0, link, enc, delegate(int n, long ms) {
                    Gradient(p, n);
                    enc.PreparePixels(p, quality, all.ElapsedMilliseconds);
                });
            }
            Thread.Sleep(450);
            enc.PreparePixels(p, ImageQuality.Game, all.ElapsedMilliseconds);
            Push(link, enc);
            if (enc.Size == 0)
                throw new Exception("no idle refresh");
            enc.PreparePixels(p, ImageQuality.Game, all.ElapsedMilliseconds);
            if (enc.Size != 0)
                throw new Exception("duplicate idle refresh");
            Console.WriteLine("PASS: refined and acknowledged; next frame 0 bytes");
            // 转换为低亮度纯色，测量相同的整屏 SPI 负载，几乎不占用 USB 带宽。
            Run("full fill", 2100, 0, link, enc, delegate(int n, long ms) {
                ushort c = (ushort)(0x1084 + (n % 8));
                for (int i = 0; i < p.Length; ++i)
                    p[i] = c;
                enc.PreparePixels(p);
            });
        }
    }

    internal static void RunDevice()
    {
        WindowCapture.SetProcessDPIAware();
        using (var image = new Bitmap(240, 320))
        {
            using (var link = new CastLink())
            {
                Console.WriteLine("WinUSB: protocol OK, session active");
                var enc = new Encoder565(link.Session);
                Demo.Draw(image, DateTime.Now, 0);
                enc.Prepare(image);
                var start = Stopwatch.StartNew();
                Push(link, enc);
                Console.WriteLine("First clock: {0} B / {1} windows acknowledged in {2:f2}ms", enc.Size,
                                  enc.Regions, start.Elapsed.TotalMilliseconds);
                Run("clock", 4200, 20, link, enc, delegate(int n, long ms) {
                    Demo.Draw(image, DateTime.Now, ms);
                    enc.Prepare(image);
                });
                Run("static+heartbeat", 2600, 15, link, enc, delegate(int n, long ms) {
                    enc.Prepare(image);
                    if (enc.Size != 0)
                        throw new InvalidOperationException("not static");
                }, false);
                using (var f = new Form())
                {
                    f.ClientSize = new Size(240, 320);
                    f.FormBorderStyle = FormBorderStyle.None;
                    f.StartPosition = FormStartPosition.Manual;
                    f.Location = new Point(-6400, -6400);
                    f.ShowInTaskbar = false;
                    var chart = new Chart { Dock = DockStyle.Fill };
                    f.Controls.Add(chart);
                    f.Show();
                    Application.DoEvents();
                    var src = new WindowCapture.Source { Window = f.Handle,
                                                         Pid = (uint)Process.GetCurrentProcess().Id };
                    using (var cap = new WindowCapture(src, false, false))
                    {
                        Run("PrintWindow charts", 5500, 30, link, enc, delegate(int n, long ms) {
                            chart.frame = n;
                            chart.Refresh();
                            Application.DoEvents();
                            cap.Render(ms);
                            if (cap.Frame.GetPixel(1, 1).B != 65)
                                throw new InvalidOperationException("chart capture");
                            enc.Prepare(cap.Frame);
                        });
                    }
                    f.Close();
                }
                var p = new ushort[240 * 320];
                Run("full RGB565", 4500, 0, link, enc, delegate(int n, long ms) {
                    for (int y = 0; y < 320; y++)
                        for (int x = 0; x < 240; x++)
                        {
                            p[y * 240 + x] =
                                (ushort)((1 + x / 24) << 11 | ((18 + y / 11 + (x + n * 4) % 32 / 8) << 5) |
                                         (16 + (x + y + n) % 16));
                        }
                    enc.PreparePixels(p);
                    if (enc.Size !=
                        Wire.Header + Wire.Height / Wire.Tile * Wire.Record + Wire.Width * Wire.Height * 2)
                        throw new InvalidOperationException("Expected full raw image; got " + enc.Size);
                });
                Demo.Draw(image, DateTime.Now, 0);
                enc.Prepare(image);
                Push(link, enc);
                Console.WriteLine("Timeout test: no display traffic for 2.6 seconds.");
                Thread.Sleep(2600);
                enc.Prepare(image);
                bool timeout = false;
                try
                {
                    Push(link, enc);
                }
                catch (IOException)
                {
                    timeout = link.TimedOut;
                }
                if (!timeout)
                    throw new InvalidOperationException("No timeout");
                Console.WriteLine("Timeout code verified");
            }
            Thread.Sleep(500);
            using (var link = new CastLink())
            {
                var enc = new Encoder565(link.Session);
                Run("reconnect clock", 2600, 15, link, enc, delegate(int n, long ms) {
                    Demo.Draw(image, DateTime.Now, ms);
                    enc.Prepare(image);
                });
            }
        }
        Console.WriteLine("PASS: real WinUSB Bulk + ACK + heartbeat + timeout + reconnect");
    }
}
