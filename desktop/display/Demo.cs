using System;
using System.Drawing;
using System.Drawing.Text;

// 默认来源只使用本地时钟。固定背景、小范围动画和秒跳适合观察局部传输。
internal static class Demo
{
    static void Text(Graphics g, string s, int px, int x, int y, Brush brush)
    {
        using (var format = StringFormat.GenericTypographic) using (
            var font = new Font("Consolas", px, FontStyle.Bold, GraphicsUnit.Pixel))
            g.DrawString(s, font, brush, x, y, format);
    }

    static void Cloud(Graphics g, int x, int y)
    {
        g.FillRectangle(Brushes.Ivory, x, y, 36, 4);
        g.FillRectangle(Brushes.Ivory, x + 6, y - 4, 22, 4);
        g.FillRectangle(Brushes.Ivory, x + 12, y - 8, 10, 4);
    }

    public static void Draw(Bitmap image, DateTime now, long elapsed)
    {
        using (var g = Graphics.FromImage(image)) using (SolidBrush night =
                                                             new SolidBrush(Color.FromArgb(17, 30, 65)),
                                                         amber = new SolidBrush(Color.FromArgb(255, 210, 49)),
                                                         light = new SolidBrush(Color.FromArgb(120, 216, 249)),
                                                         blue = new SolidBrush(Color.FromArgb(40, 104, 219)),
                                                         pale = new SolidBrush(Color.FromArgb(251, 248, 230)))
        {
            g.TextRenderingHint = TextRenderingHint.SingleBitPerPixelGridFit;
            g.Clear(night.Color);
            g.FillRectangle(amber, 12, 12, 39, 20);
            Text(g, "R3", 16, 22, 14, night);
            Text(g, "DISPLAY  /  01", 14, 104, 15, pale);
            Text(g, now.ToString("HH:mm"), 66, 14, 44, pale);
            Text(g, now.ToString("ss"), 20, 199, 83, amber);
            Text(g, now.ToString("yyyy  /  MM  /  dd"), 16, 16, 122, light);
            g.FillRectangle(light, 0, 152, 240, 112);
            for (int y = -36; y < 36; y += 3)
            {
                int dx = 3 * (int)Math.Sqrt(144 - (y / 3) * (y / 3));
                g.FillRectangle(amber, 158 - dx, 202 + y, dx * 2, 3);
            }
            int drift = (int)(elapsed / 160) % 288;
            Cloud(g, drift - 40, 175);
            Cloud(g, (drift + 110) % 288 - 40, 195);
            for (int x = 0; x < 240; x += 4)
            {
                int h = 4 * Math.Max(0, Math.Max(19 - Math.Abs(x - 56) / 4, 12 - Math.Abs(x - 212) / 4));
                g.FillRectangle(blue, x, 256 - h, 4, h);
                int top = 4 * Math.Max(0, 8 - Math.Abs(x - 56) / 4);
                if (top > 0)
                    g.FillRectangle(pale, x, 256 - h, 4, Math.Min(12, top));
                int ridge = 4 * (int)(6 + 3 * Math.Sin(x / 29.0) + Math.Cos(x / 9.0));
                g.FillRectangle(night, x, 264 - ridge, 4, ridge);
            }
            g.FillRectangle(blue, 0, 256, 240, 22);
            for (int i = 0; i < 3; i++)
                g.FillRectangle(amber, 134 + 4 * i + (int)(elapsed / 140 + i) % 5 * 2, 258 + i * 6, 46 - 10 * i,
                                3);
            Text(g, "LOCAL CLOCK", 13, 12, 291, pale);
            for (int i = 0; i < 12; i++)
                g.FillRectangle(i <= elapsed / 160 % 12 ? amber : blue, 124 + 9 * i, 294, 6, 9);
        }
    }
}
