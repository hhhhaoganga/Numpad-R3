using System;
using System.IO;
using System.Linq;

partial class R3
{
    public bool Modern;
    public bool Confirmed;
    public int View;
    public string LastImage;
    byte[] previousSnapshot;
    int petStyle, petClose;
    int lastPage = -1, chartRev = -1, waveRev = -1;
    int[] rings;
    byte[] basic;
    byte[] lastStyle;

    public void Set(int field, int n)
    {
        if (field == 0 && !PageEnabled(n))
            throw new ArgumentException();
        if (!Modern || field < 0 || field > 3 || n < new[] { 0, 1, 25, 1 }[field] ||
            n > new[] { 5, R3Protocol.BrightnessMax, 200, 6 }[field])
            throw new ArgumentOutOfRangeException();
        Ask(R3Protocol.CmdSet, new[] { (byte)field, (byte)n }.Concat(R3Protocol.TagSet).ToArray());
    }

    public void SendSample(int[] v)
    {
        if (!Modern)
        {
            Push(v);
            return;
        }
        var data = Screen.Packet(v);
        var reply = Ask(R3Protocol.CmdMetrics, data.Concat(R3Protocol.TagMetrics).ToArray());
        Confirmed = reply.Skip(7).Take(13).SequenceEqual(data);
    }

    byte[] Chunks(byte op)
    {
        var first = Ask(op, 0, 0);
        int count = first[8];
        if (count < 1 || count > (op == R3Protocol.CmdWaves ? 12 : 20))
            throw new IOException("屏幕分包无效");
        var buffer = new byte[count * 23];
        Array.Copy(first, 9, buffer, 0, 23);
        for (int i = 1; i < count; i++)
        {
            var b = Ask(op, (byte)i, first[7]);
            if (b[7] != first[7] || b[8] != count)
                throw new IOException("快照已过期");
            Array.Copy(b, 9, buffer, 23 * i, 23);
        }
        return buffer;
    }

    // One local 10-byte checkpoint per keypad. Device RAM wins if it has already been
    // synchronized; the restore bit is acted on only once after power-on.
}
