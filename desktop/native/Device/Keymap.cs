using System;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;

partial class R3
{
    // 17 positions in Studio / top-view order. IDs E8..EF use Consumer Control.
    static readonly int[] Defaults = R3Protocol.Defaults;
    public bool HasMap, Remapped;
    public int[] KeyMap;
    public int MapVersion, MapHeld, MapPressed, MapPeak;

    static bool ValidCode(int v)
    {
        return R3Protocol.ValidUsage(v);
    }

    void ReadMap(bool poll)
    {
        var b = Ask(R3Protocol.CmdMap, R3Protocol.TagMap.Concat(new[] { (byte)(poll ? 2 : 0) }).ToArray());
        if (b[6] != 0)
            throw new IOException("键位回读失败");
        var values = b.Skip(7).Take(17).Select(i => (int)i).ToArray();
        if (!values.All(ValidCode))
            throw new IOException("键位数据无效");
        KeyMap = values;
        MapVersion = Word(b, 24);
        Remapped = !KeyMap.SequenceEqual(Defaults);
        MapHeld = (int)(Dword(b, 26) & 0x1ffff);
        MapPressed = b[29] + (b[30] << 8) + ((b[31] & 1) << 16);
        MapPeak = (b[31] >> 1) & 31;
    }

    public int WriteMap(string cmd)
    {
        if (!HasMap || !Regex.IsMatch(cmd, @"^map:[0-9]{1,5}:[0-9A-F]{34}\z"))
            return 3;
        var fields = cmd.Split(':');
        int version = int.Parse(fields[1]);
        if (version != MapVersion)
            return 5;
        var map =
            Enumerable.Range(0, 17).Select(i => Convert.ToInt32(fields[2].Substring(i * 2, 2), 16)).ToArray();
        if (!map.All(ValidCode))
            return 3;
        var q = new byte[26];
        Array.Copy(R3Protocol.TagMap, q, 6);
        q[6] = 1;
        for (int i = 0; i < 17; i++)
            q[i + 7] = (byte)map[i];
        q[24] = (byte)version;
        q[25] = (byte)(version >> 8);
        // 写入可能已成功。丢回复时只重新连接并回读，不自动重试。
        int prior = port.CanTimeout ? port.ReadTimeout : 0;
        byte[] result;
        try
        {
            if (port.CanTimeout)
                port.ReadTimeout = 2500;
            result = Ask(R3Protocol.CmdMap, q);
        }
        finally
        {
            if (port.CanTimeout)
                port.ReadTimeout = prior;
        }
        ReadMap(false);
        // 键位与模块共用一条配置记录，不等下次轮询才更新版本。
        if (HasModules)
            ReadModules();
        if (result[6] != 0)
            return result[6];
        return KeyMap.SequenceEqual(map) && MapVersion == Word(result, 24) ? 0 : 4;
    }
}
