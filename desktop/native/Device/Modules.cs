using System;
using System.IO;
using System.Text.RegularExpressions;

partial class R3
{
    public bool HasModules { get; private set; }
    public int Available { get; private set; }
    public int Enabled { get; private set; }
    public int ModuleVersion { get; private set; }

    public bool PageEnabled(int page)
    {
        return page >= 0 && page <= 5 && (!HasModules || page < 2 || (Enabled & (1 << (page + 6))) != 0);
    }

    public bool EffectEnabled(int id)
    {
        return id >= 0 && id < 8 && (!HasModules || (Enabled & (1 << id)) != 0);
    }

    public static bool IsModuleCommand(string command)
    {
        return Regex.IsMatch(command, @"^modules:[0-9]{1,5}:[0-9]{1,4}\z");
    }

    static int Mask(byte[] reply, int offset)
    {
        return reply[offset] | (reply[offset + 1] << 8) | (reply[offset + 2] << 16);
    }

    // 每秒读一次能力和配置，修改后立即回读；变动时重新获取首页快照。
    void ReadModules()
    {
        var b = Ask(R3Protocol.CmdModules, R3Protocol.TagModules);
        int available = Mask(b, R3Protocol.FieldModuleAvailable),
            enabled = Mask(b, R3Protocol.FieldModuleEnabled);
        if (b[6] != 0 || available > 4095 || (enabled & 255) == 0 || (enabled & ~available) != 0)
            throw new IOException("模块配置无效");
        if (Enabled != enabled)
            lastPage = -1;
        Available = available;
        Enabled = enabled;
        ModuleVersion = Word(b, R3Protocol.FieldModuleRevision);
    }

    public int WriteModules(string command)
    {
        if (!HasModules || !IsModuleCommand(command))
            return 3;
        var fields = command.Split(':');
        int rev = int.Parse(fields[1]), value = int.Parse(fields[2]);
        if (rev != ModuleVersion)
            return 5;
        if ((value & 255) == 0 || (value & ~Available) != 0)
            return 3;
        var q = new byte[12];
        Array.Copy(R3Protocol.TagModules, q, 6);
        q[6] = 1;
        q[7] = (byte)value;
        q[8] = (byte)(value >> 8);
        q[10] = (byte)rev;
        q[11] = (byte)(rev >> 8);
        int prior = port.CanTimeout ? port.ReadTimeout : 0;
        byte[] result;
        try
        {
            if (port.CanTimeout)
                port.ReadTimeout = 2500;
            result = Ask(R3Protocol.CmdModules, q);
        }
        finally
        {
            if (port.CanTimeout)
                port.ReadTimeout = prior;
        }
        ReadModules();
        ReadMap(false);
        if (result[6] != 0)
            return result[6];
        return Enabled == value && ModuleVersion == Word(result, R3Protocol.FieldModuleRevision) ? 0 : 4;
    }
}
