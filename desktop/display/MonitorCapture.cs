using System;
using System.ComponentModel;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Runtime.InteropServices;

// 通过指定显示设备的 DC 读取局部坐标，不使用虚拟桌面截图，不回退到主屏。
internal static class MonitorCapture
{
    [StructLayout(LayoutKind.Sequential)]
    struct CursorInfo
    {
        internal int Size, Flags;
        internal IntPtr Handle;
        internal Point Position;
    }

    [StructLayout(LayoutKind.Sequential)]
    struct IconInfo
    {
        internal int Icon, X, Y;
        internal IntPtr Mask, Color;
    }

    [DllImport("gdi32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern IntPtr CreateDC(string driver, string device, string output, IntPtr mode);
    [DllImport("gdi32.dll")]
    static extern bool DeleteDC(IntPtr dc);
    [DllImport("gdi32.dll")]
    static extern bool DeleteObject(IntPtr obj);
    [DllImport("gdi32.dll")]
    static extern int GetDeviceCaps(IntPtr dc, int index);
    [DllImport("gdi32.dll", SetLastError = true)]
    static extern bool BitBlt(IntPtr dest, int x, int y, int w, int h, IntPtr source, int sx, int sy, uint op);
    [DllImport("user32.dll")]
    static extern bool GetCursorInfo(ref CursorInfo info);
    [DllImport("user32.dll")]
    static extern bool GetIconInfo(IntPtr cursor, out IconInfo icon);
    [DllImport("user32.dll")]
    static extern bool DrawIconEx(IntPtr dc, int x, int y, IntPtr icon, int w, int h, int step, IntPtr brush,
                                  int flags);

    static void Cursor(IntPtr dest, Rectangle bounds)
    {
        var c = new CursorInfo { Size = Marshal.SizeOf(typeof(CursorInfo)) };
        IconInfo icon;
        if (!GetCursorInfo(ref c) || c.Flags != 1 || !bounds.Contains(c.Position) ||
            !GetIconInfo(c.Handle, out icon))
            return;
        try
        {
            DrawIconEx(dest, c.Position.X - bounds.X - icon.X, c.Position.Y - bounds.Y - icon.Y, c.Handle, 0, 0,
                       0, IntPtr.Zero, 3);
        }
        finally
        {
            if (icon.Mask != IntPtr.Zero)
                DeleteObject(icon.Mask);
            if (icon.Color != IntPtr.Zero)
                DeleteObject(icon.Color);
        }
    }

    internal static void Read(ExtendedDesktop desktop, Bitmap image)
    {
        desktop.Check();
        for (int attempt = 0; attempt < 3; attempt++)
        {
            ReadDevice(desktop.Screen, image);
            if (desktop.Check())
                return; // 移动时丢弃本帧并重采，目标丢失或镜像时直接停止。
        }
        throw new IOException("扩展屏位置持续变化，请稍后重试。");
    }

    internal static void ReadDevice(DisplayTopology.Target screen, Bitmap image)
    {
        if (!screen.Ours || screen.Bounds.Size != image.Size || image.PixelFormat != PixelFormat.Format32bppRgb)
            throw new IOException("无效的扩展屏采集范围。");
        IntPtr source = CreateDC(screen.Device, screen.Device, null, IntPtr.Zero);
        if (source == IntPtr.Zero)
            throw new Win32Exception();
        try
        {
            if (GetDeviceCaps(source, 8) != image.Width || GetDeviceCaps(source, 10) != image.Height)
                throw new IOException("扩展屏实际尺寸已变化。");
            using (var g = Graphics.FromImage(image))
            {
                IntPtr dest = g.GetHdc();
                try
                {
                    if (!BitBlt(dest, 0, 0, image.Width, image.Height, source, 0, 0, 0x40cc0020))
                        throw new Win32Exception(); // SRCCOPY | CAPTUREBLT
                    Cursor(dest, screen.Bounds);
                }
                finally
                {
                    g.ReleaseHdc(dest);
                }
            }
        }
        finally
        {
            DeleteDC(source);
        }
    }
}
