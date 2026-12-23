using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;

// 画面只能来自内置绘制、用户指定的窗口或本次创建的 R3 显示器。
internal sealed class WindowCapture : IDisposable
{
    internal sealed class Source
    {
        public bool Extend;
        public IntPtr Window;
        public uint Pid;
        public string Name;

        public override string ToString()
        {
            return Name;
        }
    }

    [StructLayout(LayoutKind.Sequential)]
    struct Bounds
    {
        public int X, Y, Right, Bottom;
    }

    delegate bool Visit(IntPtr window, IntPtr arg);
    [DllImport("user32.dll")]
    static extern bool EnumWindows(Visit callback, IntPtr arg);
    [DllImport("user32.dll")]
    static extern bool IsWindowVisible(IntPtr hwnd);
    [DllImport("user32.dll")]
    static extern bool IsIconic(IntPtr hwnd);
    [DllImport("user32.dll")]
    static extern bool GetClientRect(IntPtr hwnd, out Bounds rect);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    static extern int GetWindowText(IntPtr hwnd, StringBuilder text, int length);
    [DllImport("user32.dll")]
    static extern uint GetWindowThreadProcessId(IntPtr hwnd, out uint pid);
    [DllImport("user32.dll")]
    static extern bool PrintWindow(IntPtr hwnd, IntPtr dc, uint flags);
    [DllImport("user32.dll")]
    internal static extern bool SetProcessDPIAware();

    public static Source[] Sources()
    {
        var list = new List<Source>();
        uint owner = (uint)Process.GetCurrentProcess().Id;
        EnumWindows(delegate(IntPtr hwnd, IntPtr unused) {
            uint pid;
            if (IsWindowVisible(hwnd) && GetWindowThreadProcessId(hwnd, out pid) != 0 && pid != owner)
            {
                var title = new StringBuilder(180);
                if (GetWindowText(hwnd, title, title.Capacity) > 0)
                    list.Add(new Source { Window = hwnd, Pid = pid, Name = title.ToString() });
            }
            return true;
        }, IntPtr.Zero);
        return list.ToArray();
    }

    readonly Source source;
    readonly ExtendedDesktop desktop;
    readonly bool crop, landscape;
    Bitmap input;
    readonly Bitmap canvas;
    public readonly Bitmap Frame = new Bitmap(Wire.Width, Wire.Height, PixelFormat.Format32bppArgb);

    public WindowCapture(Source selected, bool fill, bool rotate, ExtendedDesktop extension = null)
    {
        if (selected.Extend != (extension != null))
            throw new IOException("未绑定 R3 扩展屏。");
        desktop = extension;
        source = selected;
        crop = fill;
        landscape = rotate && (selected.Extend || selected.Window != IntPtr.Zero);
        canvas = landscape ? new Bitmap(Wire.Height, Wire.Width) : Frame;
    }

    bool Valid()
    {
        uint pid;
        return GetWindowThreadProcessId(source.Window, out pid) != 0 && pid == source.Pid &&
               IsWindowVisible(source.Window) && !IsIconic(source.Window);
    }

    public void Render(long elapsed)
    {
        if (desktop != null)
        {
            var size = desktop.Screen.Bounds.Size;
            if (input == null)
                input = new Bitmap(size.Width, size.Height, PixelFormat.Format32bppRgb);
            MonitorCapture.Read(desktop, input);
            Compose(size.Width, size.Height);
            return;
        }
        if (source.Window == IntPtr.Zero)
        {
            Demo.Draw(Frame, DateTime.Now, elapsed);
            return;
        }
        Bounds b;
        if (!Valid() || !GetClientRect(source.Window, out b))
            throw new IOException("请先还原窗口，然后重新选择来源。");
        int w = b.Right - b.X, h = b.Bottom - b.Y;
        if (w < 1 || h < 1 || w > 8192 || h > 8192 || (long)w * h > 16777216)
            throw new IOException("请将窗口调整到合适的大小。");
        if (input == null || input.Width != w || input.Height != h)
        {
            if (input != null)
                input.Dispose();
            input = new Bitmap(w, h, PixelFormat.Format32bppRgb);
        }
        using (var g = Graphics.FromImage(input))
        {
            g.Clear(Color.Black);
            var dc = g.GetHdc();
            bool ok;
            try
            {
                ok = PrintWindow(source.Window, dc, 3);
            } // PW_CLIENTONLY | PW_RENDERFULLCONTENT
            finally
            {
                g.ReleaseHdc(dc);
            }
            if (!ok || !Valid())
                throw new IOException("无法获取此窗口的画面，请换一个窗口。");
        }
        Compose(w, h);
    }

    void Compose(int w, int h)
    {
        using (var g = Graphics.FromImage(canvas))
        {
            if (input.Size == canvas.Size)
                g.DrawImageUnscaled(input, 0, 0);
            else
            {
                g.Clear(Color.Black);
                g.InterpolationMode = InterpolationMode.HighQualityBilinear;
                g.PixelOffsetMode = PixelOffsetMode.HighQuality;
                g.DrawImage(input, Fit(w, h, canvas.Width, canvas.Height, crop));
            }
        }
        if (landscape)
            using (var g = Graphics.FromImage(Frame))
            {
                g.TranslateTransform(Frame.Width, 0);
                g.RotateTransform(90);
                g.DrawImageUnscaled(canvas, 0, 0);
            }
    }

    internal static Rectangle Fit(int w, int h, int width, int height, bool crop)
    {
        double x = (double)width / w, y = (double)height / h, scale = crop ? Math.Max(x, y) : Math.Min(x, y);
        int rw = Math.Max(1, (int)Math.Round(w * scale)), rh = Math.Max(1, (int)Math.Round(h * scale));
        return new Rectangle((width - rw) / 2, (height - rh) / 2, rw, rh);
    }

    public void Dispose()
    {
        if (input != null)
            input.Dispose();
        if (landscape)
            canvas.Dispose();
        Frame.Dispose();
    }
}
