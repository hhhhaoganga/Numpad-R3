using System;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using Gdi = System.Drawing;

class Screen
{
    [DllImport("R3Screen.dll", CallingConvention = CallingConvention.Cdecl)]
    static extern int Paint(byte[] b, int n, IntPtr pixels);
    [DllImport("R3Screen.dll", CallingConvention = CallingConvention.Cdecl)]
    static extern void LocalSample(byte[] b, int reset);
    [DllImport("R3Legacy.dll", EntryPoint = "Paint", CallingConvention = CallingConvention.Cdecl)]
    static extern int PaintLegacy(byte[] b, int n, IntPtr pixels);

    static ushort Encode(int kbps)
    {
        if (kbps < 0)
            return 65535;
        int exponent = 0;
        while (kbps > 4095 && exponent < 15)
        {
            kbps = (kbps + 1) >> 1;
            exponent++;
        }
        return (ushort)Math.Min(65534, exponent * 4096 + kbps);
    }

    public static byte[] Packet(int[] a)
    {
        var b = new byte[13];
        for (int i = 0; i < 9; i++)
            b[i] = (byte)a[i];
        for (int i = 0; i < 2; i++)
        {
            ushort code = Encode(a[i + 9]);
            b[9 + 2 * i] = (byte)code;
            b[10 + 2 * i] = (byte)(code >> 8);
        }
        return b;
    }

    public static void Append(int[] a, bool reset)
    {
        LocalSample(Packet(a), reset ? 1 : 0);
    }

    public static string Render(byte[] data, bool legacy = false)
    {
        using (var bmp = new Gdi.Bitmap(240, 320, Gdi.Imaging.PixelFormat.Format32bppArgb)) using (
            var output = new MemoryStream())
        {
            var pixels = bmp.LockBits(new Gdi.Rectangle(0, 0, 240, 320), Gdi.Imaging.ImageLockMode.WriteOnly,
                                      bmp.PixelFormat);
            try
            {
                if (pixels.Stride != 960 ||
                    (legacy ? PaintLegacy(data, data.Length, pixels.Scan0)
                            : Paint(data, data == null ? 0 : data.Length, pixels.Scan0)) == 0)
                    return null;
            }
            finally
            {
                bmp.UnlockBits(pixels);
            }
            bmp.Save(output, Gdi.Imaging.ImageFormat.Png);
            return "data:image/png;base64," + Convert.ToBase64String(output.ToArray());
        }
    }
}
