using System;
using System.IO;
using System.Linq;
using HidSharp;

partial class R3 : IDisposable
{
    Stream port;
    byte seq = (byte)Environment.TickCount;
    public string Serial;
    public bool CastFirmware, CanCast;

    static bool Matches(HidDevice d)
    {
        try
        {
            return d.GetMaxInputReportLength() == R3Protocol.UsbReportLength &&
                   d.GetMaxOutputReportLength() == R3Protocol.UsbReportLength &&
                   d.GetProductName() == "Numpad R3" &&
                   d.GetReportDescriptor().DeviceItems.Any(
                       i => i.Usages.GetAllValues().Contains(((uint)R3Protocol.UsbUsagePage << 16) |
                                                             R3Protocol.UsbUsage));
        }
        catch (IOException)
        {
            return false;
        }
    }
#if PROTOCOL_TEST
    readonly string fixtureFile;

    internal R3(Stream fixture, string file = null)
    {
        port = fixture;
        fixtureFile = file;
    }
#endif
    public R3()
    {
        var devices =
            DeviceList.Local.GetHidDevices(R3Protocol.UsbVid, R3Protocol.UsbPid).Where(Matches).ToList();
        if (devices.Count == 0)
            throw new IOException("未检测到 R3");
        if (devices.Count != 1)
            throw new IOException("请仅连接一台 R3");
        var d = devices[0];
        Serial = d.GetSerialNumber();
        CastFirmware = d.ReleaseNumberBcd == Wire.BcdDevice;
        port = d.Open();
        port.WriteTimeout = 400;
        port.ReadTimeout = 450;
    }

    byte[] Ask(byte op, params byte[] payload)
    {
        byte[] tx = new byte[R3Protocol.UsbReportLength], rx = new byte[R3Protocol.UsbReportLength];
        tx[0] = R3Protocol.UsbVendorReport;
        tx[1] = 82;
        tx[2] = 51;
        tx[3] = R3Protocol.UsbVersion;
        tx[4] = op;
        tx[5] = ++seq;
        Array.Copy(payload, 0, tx, 6, payload.Length);
        port.Write(tx, 0, tx.Length);
        for (int i = 0; i < 8; i++)
        {
            if (port.Read(rx, 0, rx.Length) != rx.Length || !tx.Take(6).SequenceEqual(rx.Take(6)))
                continue;
            if ((op == R3Protocol.CmdMode && rx[6] == 2) ||
                ((op == R3Protocol.CmdMap || op == R3Protocol.CmdModules) && rx[6] >= 2 && rx[6] <= 5))
                return rx;
            if (rx[6] != 0)
                throw new IOException("设备拒绝命令：" + rx[6]);
            return rx;
        }
        throw new IOException("未收到匹配的 R3 应答");
    }

    public void Effect(int v)
    {
        if (v < 0 || v > 9 || v < 8 && !EffectEnabled(v))
            throw new ArgumentException();
        Ask(R3Protocol.CmdEffect, new[] { (byte)v }.Concat(R3Protocol.TagEffect).ToArray());
    }

    public void Push(int[] v)
    {
        Ask(R3Protocol.CmdComputer, v.Take(5).Select(x => (byte)x).Concat(R3Protocol.TagComputer).ToArray());
    }
}
