using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;

// 单线程复用工作区。先量化到 RGB565 再比较，避免向屏幕发送显示不出来的细微色差。
internal sealed class Encoder565
{
    const int W = Wire.Width, H = Wire.Height, T = Wire.Tile;
    readonly int[] argb = new int[W * H];
    readonly ushort[] committed = new ushort[W * H];
    readonly ushort[] current = new ushort[W * H];
    readonly ushort[] block = new ushort[W * T];
    readonly ushort[] palette = new ushort[16];
    readonly byte[] index = new byte[W * T];
    readonly ushort session;
    MotionPalette motion;
    internal ushort[] PreparedPixels
    {
        get {
            return current;
        }
    }

    // 预览使用实际量化结果，避免电脑上的画面比键盘清晰。
    internal Bitmap Preview()
    {
        var image = new Bitmap(W, H, PixelFormat.Format32bppArgb);
        for (int i = 0; i < current.Length; i++)
        {
            int c = current[i];
            argb[i] = unchecked((int)0xff000000) | ((c >> 11) * 255 / 31 << 16) |
                      (((c >> 5) & 63) * 255 / 63 << 8) | (c & 31) * 255 / 31;
        }
        var data =
            image.LockBits(new Rectangle(0, 0, W, H), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
        try
        {
            Marshal.Copy(argb, 0, data.Scan0, argb.Length);
        }
        finally
        {
            image.UnlockBits(data);
        }
        return image;
    }

    bool pending;
    public readonly byte[] Bytes = new byte[Wire.Header + W * H * 2 + (W / T) * (H / T) * Wire.Record];
    public int Size { get; private set; }
    public int Regions { get; private set; }
    public uint Sequence { get; private set; }

    public Encoder565(ushort id)
    {
        if (id == 0)
            throw new ArgumentOutOfRangeException("id");
        session = id;
    }

    static void LE(byte[] b, int at, int value)
    {
        b[at] = (byte)value;
        b[at + 1] = (byte)(value >> 8);
    }

    void Pixel(ushort rgb)
    {
        Bytes[Size++] = (byte)(rgb >> 8);
        Bytes[Size++] = (byte)rgb;
    }

    bool Changed(int x, int y)
    {
        if (Sequence == 0)
            return true;
        for (int row = 0; row < T; row++)
        {
            int pos = (y + row) * W + x;
            for (int i = pos; i < pos + T; i++)
                if (current[i] != committed[i])
                    return true;
        }
        return false;
    }

    // 矩形先以原始长度为上限，精确比较调色板、游程和原始编码开销。
    void Region(int left, int y, int width)
    {
        int n = width * T, colors = 0, runs = 0, run = 0;
        for (int i = 0; i < T; ++i)
            Array.Copy(current, (y + i) * W + left, block, i * width, width);
        for (int i = 0; i < n; i++)
        {
            ushort value = block[i];
            if (i == 0 || value != block[i - 1] || run == 255)
            {
                ++runs;
                run = 0;
            }
            ++run;
            if (colors > 16)
                continue;
            int k = 0;
            while (k < colors && palette[k] != value)
                ++k;
            if (k == colors)
            {
                if (k < 16)
                    palette[k] = value;
                ++colors;
            }
            index[i] = (byte)k;
        }
        int bits = colors <= 2 ? 1 : colors <= 4 ? 2 : 4;
        int palSize = colors > 16 ? int.MaxValue : 1 + colors * 2 + n * bits / 8;
        int mode = colors == 1                              ? Wire.Fill
                   : palSize < 2 * n && palSize <= 3 * runs ? Wire.Indexed
                   : 3 * runs < 2 * n                       ? Wire.Rle
                                                            : Wire.Raw;
        int start = Size;
        Bytes[Size++] = (byte)(left / T);
        Bytes[Size++] = (byte)(y / T);
        Bytes[Size++] = (byte)(width / T);
        Bytes[Size++] = (byte)mode;
        Size += 2;
        switch (mode)
        {
        case Wire.Fill:
            Pixel(block[0]);
            break;
        case Wire.Rle:
            for (int i = 0; i < n;)
            {
                int end = i + 1;
                while (end < n && end - i < 255 && block[end] == block[i])
                    ++end;
                Bytes[Size++] = (byte)(end - i);
                Pixel(block[i]);
                i = end;
            }
            break;
        case Wire.Indexed:
            Bytes[Size++] = (byte)colors;
            for (int i = 0; i < colors; i++)
                Pixel(palette[i]);
            for (int i = 0; i < n;)
            {
                int word = 0;
                for (int j = 0; j < 8; j += bits)
                    word = (word << bits) | index[i++];
                Bytes[Size++] = (byte)word;
            }
            break;
        default:
            for (int i = 0; i < n; i++)
                Pixel(block[i]);
            break;
        }
        LE(Bytes, start + 4, Size - start - Wire.Record);
        ++Regions;
    }

    public void Prepare(Bitmap source, ImageQuality quality = ImageQuality.Exact, long ms = 0)
    {
        if (pending || source.Width != W || source.Height != H)
            throw new InvalidOperationException("Invalid frame");
        var data =
            source.LockBits(new Rectangle(0, 0, W, H), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
        try
        {
            for (int y = 0; y < H; y++)
                Marshal.Copy(IntPtr.Add(data.Scan0, y * data.Stride), argb, y * W, W);
        }
        finally
        {
            source.UnlockBits(data);
        }
        for (int i = 0; i < current.Length; i++)
        {
            int c = argb[i];
            current[i] = (ushort)(((c >> 8) & 0xf800) | ((c >> 5) & 0x7e0) | ((c >> 3) & 31));
        }
        Encode(quality, ms);
    }

    internal void PreparePixels(ushort[] input, ImageQuality quality = ImageQuality.Exact, long ms = 0)
    {
        if (pending || input.Length != current.Length)
            throw new InvalidOperationException("Invalid frame");
        Array.Copy(input, current, current.Length);
        Encode(quality, ms);
    }

    void Encode(ImageQuality quality, long ms)
    {
        int band = W;
        if (quality != ImageQuality.Exact || motion != null)
        {
            if (motion == null)
                motion = new MotionPalette();
            band = motion.Apply(current, committed, quality, ms, Sequence == 0);
        }
        Size = Wire.Header;
        Regions = 0;
        for (int y = 0; y < H; y += T)
        {
            for (int x = 0; x < W;)
            {
                if (!Changed(x, y))
                {
                    x += T;
                    continue;
                }
                int start = x;
                do
                {
                    x += T;
                } while (x < W && x % band != 0 && Changed(x, y));
                Region(start, y, x - start);
            }
        }
        if (Regions == 0)
        {
            Size = 0;
            return;
        }
        Bytes[0] = 82;
        Bytes[1] = 51;
        Bytes[2] = 68;
        Bytes[3] = 49;
        LE(Bytes, 4, session);
        Sequence = checked(Sequence + 1);
        LE(Bytes, 6, (int)Sequence);
        LE(Bytes, 8, (int)(Sequence >> 16));
        LE(Bytes, 10, Regions);
        pending = true;
    }

    public void Commit(uint acknowledged)
    {
        if (!pending || acknowledged != Sequence)
            throw new InvalidOperationException("画面确认序号不符");
        Array.Copy(current, committed, current.Length);
        pending = false;
    }
}
