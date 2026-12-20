using System;
using System.IO;
using System.Linq;

partial class R3
{
    public bool HasPerf, WatchPerf, HasPet;
    public object Timing;

    public bool SetMode(int n)
    {
        if (!HasPerf || n < 0 || n > 3)
            throw new ArgumentOutOfRangeException();
        byte[] r = Ask(R3Protocol.CmdMode, new[] { (byte)n }.Concat(R3Protocol.TagMode).ToArray());
        Timing = null;
        return r[6] == 0;
    }

    static int Word(byte[] b, int i)
    {
        return BitConverter.ToUInt16(b, i);
    }

    static uint Dword(byte[] b, int i)
    {
        return BitConverter.ToUInt32(b, i);
    }

    object ReadTiming()
    {
        byte[] t = Chunks(R3Protocol.CmdPerformance);
        if (t.Length != 115 || t[0] > 2 || Word(t, 15) > 256)
            throw new IOException("按键统计数据无效");
        var bins = Enumerable.Range(0, 12).Select(i => Word(t, 41 + 2 * i)).ToArray();
        if (bins.Sum() != Word(t, 15))
            throw new IOException("样本数量不符");
        return new { mode = (int)t[0],
                     hz = Word(t, 1),
                     jitter = Word(t, 3),
                     cost = Word(t, 5),
                     missed = Dword(t, 7),
                     overflows = Dword(t, 11),
                     count = Word(t, 15),
                     avg = Dword(t, 17),
                     p95 = Dword(t, 21),
                     peak = Dword(t, 25),
                     debounce = Dword(t, 29),
                     queue = Dword(t, 33),
                     usb = Dword(t, 37),
                     bins = bins,
                     modes = Enumerable.Range(0, 3)
                                 .Select(i => new { count = Word(t, 65 + 10 * i), avg = Dword(t, 67 + 10 * i),
                                                    p95 = Dword(t, 71 + 10 * i) })
                                 .ToArray() };
    }
}
