using System;
using System.Windows.Forms;
using System.Diagnostics;
using System.Threading;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;

internal static class CastTests
{
    const int N = Wire.Width * Wire.Height;
    const ushort Id = 0x1234;
    static int count;
    static readonly byte[] decoded = new byte[N * 2];
    [DllImport("CastBridge.dll", CallingConvention = CallingConvention.Cdecl)]
    static extern void Begin(ushort session);
    [DllImport("CastBridge.dll", CallingConvention = CallingConvention.Cdecl)]
    static extern int Feed(byte[] data, int size, int fragment);
    [DllImport("CastBridge.dll", CallingConvention = CallingConvention.Cdecl)]
    static extern void CopyScreen([Out] byte[] data);

    static void Check(bool ok, string reason)
    {
        if (!ok)
            throw new Exception(reason);
    }

    static void Refused(Action invalid)
    {
        try
        {
            invalid();
        }
        catch (InvalidOperationException)
        {
            return;
        }
        throw new Exception("Sender accepted incorrect ACK or raced a frame");
    }

    static Encoder565 Fresh()
    {
        Begin(Id);
        return new Encoder565(Id);
    }

    static void Verify(Encoder565 enc, ushort[] expected, int chunk)
    {
        int frame = Feed(enc.Bytes, enc.Size, chunk);
        Check(frame == enc.Sequence, "frame not accepted");
        if (enc.Size != 0)
            enc.Commit((uint)frame);
        CopyScreen(decoded);
        for (int i = 0; i < expected.Length; i++)
        {
            if (expected[i] != decoded[2 * i] * 256 + decoded[2 * i + 1])
                throw new Exception("pixel mismatch: " + i);
        }
        ++count;
    }

    static void Diff()
    {
        var p = new ushort[N];
        var enc = Fresh();
        enc.PreparePixels(p);
        Check(enc.Size == 332 && enc.Regions == 40 && enc.Bytes[15] == Wire.Fill, "first frame");
        Refused(delegate { enc.PreparePixels(p); });
        Refused(delegate { enc.Commit(2); });
        Verify(enc, p, 64);
        enc.PreparePixels(p);
        Check(enc.Size == 0 && enc.Sequence == 1, "static");
        Verify(enc, p, 64);
        p[N - 1] = 0xffff;
        enc.PreparePixels(p);
        Check(enc.Regions == 1 && enc.Bytes[12] == 29 && enc.Bytes[13] == 39 && enc.Bytes[14] == 1,
              "last pixel");
        Console.WriteLine("Static = 0 B, last pixel = {0} B, one 8x8 window", enc.Size);
        Verify(enc, p, 1);
        p[0] = p[8] = p[239] = p[N - 240] = p[N - 1] = 0xfeed;
        enc.PreparePixels(p);
        Check(enc.Regions == 4 && enc.Bytes[14] == 2, "corner merge");
        Verify(enc, p, 7);
        var rand = new Random(17);
        for (int i = 0; i < 100; i++)
        {
            for (int j = 0; j < (i % 7 == 0 ? N : 215); ++j)
                p[rand.Next(N)] = (ushort)rand.Next(65536);
            enc.PreparePixels(p);
            Verify(enc, p, 1 + rand.Next(128));
        }
    }

    static void Modes()
    {
        foreach (int colors in new[] { 1, 2, 3, 4, 5, 16, 17, 256, -1 })
        {
            var p = new ushort[N];
            for (int i = 0; i < N; i++)
                p[i] = (ushort)(colors < 0 ? (i / 320) % 20 : i % colors);
            foreach (int chunk in new[] { 1, 7, 63, 64, 239, 2048 })
            {
                var enc = Fresh();
                enc.PreparePixels(p);
                int expected = colors == 1    ? Wire.Fill
                               : colors < 0   ? Wire.Rle
                               : colors <= 16 ? Wire.Indexed
                                              : Wire.Raw;
                Check(enc.Bytes[15] == expected, "codec " + colors);
                Verify(enc, p, chunk);
            }
        }
    }

    static void Motion()
    {
        foreach (var quality in new[] { ImageQuality.Game, ImageQuality.Balanced })
        {
            var e = Fresh();
            var p = new ushort[N];
            CastHardware.Gradient(p, 0);
            e.PreparePixels(p, ImageQuality.Exact, 0);
            Verify(e, p, 64);
            e.PreparePixels(p, quality, 25);
            Check(e.Size == 0, "quality change needlessly quantized a stationary frame");
            Verify(e, p, 64);
            e = Fresh();
            e.PreparePixels(p, quality, 0);
            Check(e.Regions == 40, "full-width first frame");
            Verify(e, p, 64);
            for (int k = 1; k <= 8; k++)
            {
                CastHardware.Gradient(p, k);
                e.PreparePixels(p, quality, k * 50);
                Check(e.Size > 0 && e.Size < (quality == ImageQuality.Game ? 24000 : 44000),
                      "compression budget");
                Check(!e.PreparedPixels.SequenceEqual(p), "motion not quantized");
                Refused(delegate { e.Commit(e.Sequence + 1); });
                Verify(e, e.PreparedPixels, 7);
            }
            e.PreparePixels(p, quality, 490);
            Check(e.Size == 0, "compressed static frame repeated");
            Verify(e, e.PreparedPixels, 63);
            p[0] ^= 0xffff;
            e.PreparePixels(p, quality, 510);
            Check(e.Size > 0 && e.Size < 2000, "small edit should not force full refresh");
            Verify(e, e.PreparedPixels, 64);
            e.PreparePixels(p, quality, 850);
            Check(e.Size != 0, "missing refinement");
            Verify(e, p, 64);
            e.PreparePixels(p, quality, 950);
            Check(e.Size == 0, "refinement repeated");
            CastHardware.Gradient(p, 11);
            e.PreparePixels(p, quality, 1050);
            Verify(e, e.PreparedPixels, 64);
            e.PreparePixels(p, ImageQuality.Exact, 1060);
            Verify(e, p, 7);
        }
        Console.WriteLine("PASS: motion palette, actual decoded pixels, idle refinement and quality switch");
    }

    static void Reject(byte[] bad)
    {
        Begin(Id);
        Check(Feed(bad, bad.Length, 7) == -1 && Feed(bad, bad.Length, 64) == -1, "invalid frame accepted");
    }

    static void Invalid()
    {
        var p = new ushort[N];
        var enc = Fresh();
        enc.PreparePixels(p);
        var valid = enc.Bytes.Take(enc.Size).ToArray();
        foreach (var i in new[] { 0, 4, 5, 6, 7, 10, 11, 12, 13, 14, 15, 16, 17, 21 })
        {
            var b = (byte[])valid.Clone();
            b[i] = 0xff;
            Reject(b);
        }
        var repeated = (byte[])valid.Clone();
        repeated[21] = 0;
        Reject(repeated);
        Begin(Id);
        Check(Feed(valid, valid.Length - 1, 1) == 0, "early ACK");
        Begin(Id);
        Check(Feed(valid, valid.Length, 64) == 1 && Feed(valid, valid.Length, 64) < 0, "duplicate frame");
        for (int i = 0; i < N; i++)
            p[i] = (ushort)(i % 3);
        enc = Fresh();
        enc.PreparePixels(p);
        var indexed = enc.Bytes.Take(enc.Size).ToArray();
        indexed[25] = 255;
        Reject(indexed);
        for (int i = 0; i < N; i++)
            p[i] = (ushort)(i / 320);
        enc = Fresh();
        enc.PreparePixels(p);
        var rle = enc.Bytes.Take(enc.Size).ToArray();
        rle[18] = 0;
        Reject(rle);
        enc = Fresh();
        enc.PreparePixels(p);
        Verify(enc, p, 3);
        p[0]++;
        p[20]++;
        enc.PreparePixels(p);
        int second = 18 + BitConverter.ToUInt16(enc.Bytes, 16);
        enc.Bytes[second] = 0;
        Check(Feed(enc.Bytes, enc.Size, 64) < 0, "overlapping delta");
    }

    static void Screens()
    {
        var p = new ushort[N];
        var enc = Fresh();
        foreach (string name in new[] { "home", "wave", "ripple", "calc_start", "calc", "pc", "pc-idle",
                                        "pc-v2", "pet", "badge" })
        {
            var raw = File.ReadAllBytes("build/host/build/" + name + ".raw");
            Check(raw.Length == 2 * N, "fixture");
            for (int i = 0; i < N; i++)
                p[i] = (ushort)(raw[i * 2] * 256 + raw[i * 2 + 1]);
            enc.PreparePixels(p);
            Verify(enc, p, 64);
            Console.WriteLine("{0,-12} {1,6} B / {2} regions", name, enc.Size, enc.Regions);
        }
    }

    static void Clock()
    {
        Check(WindowCapture.Fit(800, 600, 240, 320, false) == new Rectangle(0, 70, 240, 180), "fit");
        Check(WindowCapture.Fit(800, 600, 240, 320, true) == new Rectangle(-93, 0, 427, 320), "crop");
        var e = Fresh();
        var p = new ushort[N];
        int total = 0, first = 0;
        var time = new DateTime(2026, 1, 2, 9, 10, 11);
        using (var img = new Bitmap(240, 320))
        {
            for (int j = 0; j <= 20; j++)
            {
                Demo.Draw(img, time.AddMilliseconds(j * 160), j * 160);
                e.Prepare(img);
                if (j == 0)
                    first = e.Size;
                else
                    total += e.Size;
                for (int i = 0; i < N; i++)
                {
                    Color c = img.GetPixel(i % 240, i / 240);
                    p[i] = (ushort)((c.R / 8) * 2048 + (c.G / 4) * 32 + c.B / 8);
                }
                Verify(e, p, 64);
            }
        }
        Console.WriteLine("Clock first = {0} B, average delta = {1:0.0} B over 20 updates", first,
                          total / 20.0);
    }

    // 只在交互式 Windows 会话显式运行；不枚举、不采集用户窗口，也不打开 USB。
    static void WindowTest()
    {
        WindowCapture.SetProcessDPIAware();
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        using (var form = new DisplayLab())
        {
            form.StartPosition = FormStartPosition.Manual;
            form.Location = new Point(-6400, -6400);
            form.ShowInTaskbar = false;
            form.Show();
            var clock = Stopwatch.StartNew();
            while (clock.ElapsedMilliseconds < 4000 &&
                   !form.Controls.Cast<Control>().Any(c => c.Text.Contains("KiB/s")))
            {
                Application.DoEvents();
                Thread.Sleep(10);
            }
            Check(form.Controls.Cast<Control>().Any(c => c.Text.Contains("KiB/s")), "no preview");
            using (var bmp = new Bitmap(form.Width, form.Height))
            {
                form.DrawToBitmap(bmp, new Rectangle(Point.Empty, form.Size));
                bmp.Save("build/tests/display-preview.png", System.Drawing.Imaging.ImageFormat.Png);
            }
            var picker = form.Controls.OfType<ComboBox>().Single(c => c.Items[0] is WindowCapture.Source);
            var quality = form.Controls.OfType<ComboBox>().Single(c => c.Items.Contains("游戏流畅"));
            Check(!quality.Visible, "clock has no lossy quality option");
            picker.SelectedIndex = 1;
            var start = form.Controls.OfType<Button>().Single(c => c.Text.Contains("启动扩展屏"));
            clock.Restart();
            while (!start.Enabled && clock.ElapsedMilliseconds < 2000)
            {
                Application.DoEvents();
                Thread.Sleep(10);
            }
            Check(start.Enabled &&
                      form.Controls.OfType<ComboBox>().Any(c => c.Visible && c.Text == "240 × 320 原生"),
                  "extension selection");
            Check(quality.Visible && quality.Text == "游戏流畅", "default motion quality");
            quality.SelectedIndex = 1;
            Check(form.Controls.OfType<Label>().Any(c => c.Visible && c.Text.Contains("16 色")),
                  "balanced quality hint");
            form.Controls.OfType<CheckBox>().Single().Checked = true;
            Check(form.Controls.OfType<ComboBox>().Any(c => c.Visible && c.Text == "320 × 240 原生"),
                  "landscape selection");
            form.Close();
        }
        using (var f = new Form())
        {
            f.BackColor = Color.Red;
            f.ClientSize = new Size(640, 480);
            f.StartPosition = FormStartPosition.Manual;
            f.Location = new Point(-6400, -6400);
            f.ShowInTaskbar = false;
            f.Controls.Add(new Panel { Left = 0, Top = 0, Width = 320, Height = 240, BackColor = Color.Blue });
            f.Show();
            Application.DoEvents();
            var src =
                new WindowCapture.Source { Window = f.Handle, Pid = (uint)Process.GetCurrentProcess().Id };
            using (var cap = new WindowCapture(src, false, false))
            {
                cap.Render(0);
                Check(cap.Frame.GetPixel(10, 75).B > 220 && cap.Frame.GetPixel(200, 180).R > 220 &&
                          cap.Frame.GetPixel(10, 0).R == 0,
                      "capture fit");
            }
            using (var cap = new WindowCapture(src, true, true))
            {
                cap.Render(0);
                Check(cap.Frame.GetPixel(210, 20).B > 220 && cap.Frame.GetPixel(10, 20).R > 220,
                      "capture rotate");
                f.Hide();
                bool hidden = false;
                try
                {
                    cap.Render(0);
                }
                catch (IOException)
                {
                    hidden = true;
                }
                Check(hidden, "hidden source");
            }
            f.Close();
        }
        Console.WriteLine("PASS: WinForms demo, capture test window, fit, rotate, hidden source");
    }

    [STAThread]
    static void Main(string[] args)
    {
        if (args.Length == 1 && args[0] == "--window")
        {
            WindowTest();
            return;
        }
        if (args.Length == 1 && (args[0] == "--hardware" || args[0] == "--motion-usb"))
        {
            try
            {
                if (args[0] == "--motion-usb")
                    CastHardware.RunMotion();
                else
                    CastHardware.RunDevice();
            }
            catch (Exception ex)
            {
                Console.Error.WriteLine("USB test stopped: " + ex.Message);
                Environment.ExitCode = 1;
            }
            return;
        }
        if (args.Length == 1 && (args[0] == "--extension" || args[0] == "--extension-motion"))
        {
            try
            {
                ExtensionTests.Running(args[0] == "--extension-motion");
            }
            catch (Exception e)
            {
                Console.Error.WriteLine(e.Message);
                Environment.ExitCode = 1;
            }
            return;
        }
        Check(args.Length == 0,
              "Usage: CastTests [--window | --hardware | --motion-usb | --extension | --extension-motion]");
        ExtensionTests.Offline();
        Diff();
        Modes();
        Motion();
        Invalid();
        Screens();
        Clock();
        Console.WriteLine("PASS: {0} pixel-exact R3D1 frames, 4 codecs, malformed frames, recovery, ACK gating",
                          count);
    }
}
