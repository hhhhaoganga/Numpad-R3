// 有损只在发送端：先把运动区域量化，再复用固件已有的 2/4 bit 索引编码。
// 第一帧仍要求 40 条全宽记录；静止后补回准确 RGB565，确认基准始终是 MCU 真正收到的颜色。
internal enum ImageQuality
{
    Game,
    Balanced,
    Exact
}

internal sealed class MotionPalette
{
    const int W = Wire.Width, T = Wire.Tile, Count = Wire.Width * Wire.Height;
    readonly ushort[] previousSource = new ushort[Count];
    readonly int[] positions = new int[W * T];
    readonly ushort[] distinct = new ushort[16];
    long refineAt;
    bool compressed;

    // 返回切片的最大宽度。局部变化（光标、时钟等）仍然逐像素保真。
    internal int Apply(ushort[] pixels, ushort[] committed, ImageQuality quality, long ms, bool first)
    {
        // 从原色切到游戏时，静帧不能被当成从黑屏开始的运动。
        var reference = compressed ? previousSource : committed;
        int changed = 0;
        for (int i = 0; i < Count; i++)
            if (pixels[i] != reference[i])
                ++changed;
        bool motion = !first && quality != ImageQuality.Exact && changed >= Count / 40;
        if (motion)
        {
            if (!compressed)
                System.Array.Copy(committed, previousSource, Count);
            compressed = true;
            refineAt = ms + 400;
        }
        if (quality == ImageQuality.Exact || ms >= refineAt)
            compressed = false;
        // 太多小矩形会拖慢 MCU 的开窗与 DMA。用 3 或 2 块覆盖一行，不逐像素传输。
        int width = quality == ImageQuality.Game ? 80 : 120;
        if (compressed)
        {
            for (int y = 0; y < Wire.Height; y += T)
                for (int x = 0; x < W; x += width)
                {
                    int start = y * W + x;
                    int n = 0, edits = 0;
                    for (int row = 0; row < T; row++)
                    {
                        int end = start + row * W + width;
                        for (int i = end - width; i < end; i++)
                        {
                            if (pixels[i] != previousSource[i])
                                ++edits;
                            positions[n++] = i;
                        }
                    }
                    if (edits == 0)
                    {
                        for (int j = 0; j < n; j++)
                            pixels[positions[j]] = committed[positions[j]];
                        continue;
                    }
                    for (int j = 0; j < n; j++)
                        previousSource[positions[j]] = pixels[positions[j]];
                    if (motion && edits >= T)
                    {
                        int bits = quality == ImageQuality.Game ? 2 : 4;
                        if (!Fits(pixels, n, 1 << bits))
                            Split(pixels, 0, n, bits);
                    }
                }
            return width;
        }
        return W;
    }

    bool Fits(ushort[] pixels, int n, int limit)
    {
        int colors = 0;
        for (int j = 0; j < n; j++)
        {
            ushort c = pixels[positions[j]];
            int k = 0;
            while (k < colors && distinct[k] != c)
                ++k;
            if (k == colors)
            {
                if (colors == limit)
                    return false;
                distinct[colors++] = c;
            }
        }
        return true;
    }

    // 沿方差最大的颜色通道按均值二分；RGB565 绿色多一位，换算到相同量程后再比较。
    void Split(ushort[] pixels, int lo, int hi, int depth)
    {
        int n = hi - lo;
        if (n <= 1)
            return;
        int sr = 0, sg = 0, sb = 0, rr = 0, gg = 0, bb = 0;
        for (int j = lo; j < hi; j++)
        {
            int c = pixels[positions[j]], r = c >> 11, g = (c >> 5) & 63, b = c & 31;
            sr += r;
            sg += g;
            sb += b;
            rr += r * r;
            gg += g * g;
            bb += b * b;
        }
        if (depth == 0)
        {
            int half = n / 2;
            ushort c = (ushort)(((sr + half) / n << 11) | ((sg + half) / n << 5) | ((sb + half) / n));
            for (int j = lo; j < hi; j++)
                pixels[positions[j]] = c;
            return;
        }
        long vr = 4L * ((long)rr * n - (long)sr * sr), vg = (long)gg * n - (long)sg * sg,
             vb = 4L * ((long)bb * n - (long)sb * sb);
        if (vr + vg + vb == 0)
            return;
        int shift = vg >= vr && vg >= vb ? 5 : vr >= vb ? 11 : 0;
        int mask = shift == 5 ? 63 : 31;
        int mean = (shift == 5 ? sg : shift == 11 ? sr : sb) / n;
        int mid = lo;
        for (int j = lo; j < hi; j++)
        {
            int pos = positions[j];
            if (((pixels[pos] >> shift) & mask) > mean)
                continue;
            positions[j] = positions[mid];
            positions[mid++] = pos;
        }
        Split(pixels, lo, mid, depth - 1);
        Split(pixels, mid, hi, depth - 1);
    }
}
