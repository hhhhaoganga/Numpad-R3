using System;
using System.IO;
using System.Linq;

partial class R3
{
    public object Status(int[] sent)
    {
        return Status(sent, true, true);
    }

    public object Status(int[] sent, bool visible, bool tick)
    {
        byte[] s = Ask(R3Protocol.CmdPanel, R3Protocol.TagPanel);
        if (s[30] != 83 || s[31] != 1)
            throw new IOException("固件不支持 Studio");
        if (s[7] > 5 || s[8] > 7)
            throw new IOException("页面或灯效编号无效");
        HasModules = s[26] == R3Protocol.CapModules;
        HasMap = HasModules || s[26] == R3Protocol.CapMap;
        bool petCapable = HasMap || s[26] == R3Protocol.CapPet;
        bool nkro = petCapable || s[26] == R3Protocol.CapNkro;
        HasPerf = nkro || s[26] == R3Protocol.CapPerformance;
        Modern = HasPerf || s[26] == R3Protocol.CapStudio;
        if (HasModules && (Available == 0 || tick))
            ReadModules();
        HasPet = petCapable && PageEnabled(4);
        if (!HasPet)
            pendingPet = 0;
        MapPressed = MapPeak = 0;
        if (HasMap && (KeyMap == null || tick || visible && Remapped))
            ReadMap(visible && Remapped);
        if (HasPet && (tick || !petLoaded || pendingPet != 0))
            SyncPet();
        if (!HasPerf || !visible || !WatchPerf)
            Timing = null;
        else if (tick || Timing == null)
            Timing = ReadTiming();
        View = s[7];
        CanCast = CastFirmware && s[12] == 3 && View != 2;
        if (basic == null || tick)
            basic = Ask(R3Protocol.CmdStatus);
        byte[] b = basic;
        var pc = s.Skip(19).Take(5).Select(x => (int)x).ToArray();
        if (sent != null)
            Confirmed = (!Modern || Confirmed) && pc.SequenceEqual(sent.Take(5));
        if (visible && Modern)
        {
            var style = s.Skip(7).Take(8).Concat(s.Skip(24).Take(4)).ToArray();
            bool changed = lastStyle == null || !lastStyle.SequenceEqual(style);
            if (lastPage != View || View == 2 || View == 4 || changed || (View == 3 && chartRev != s[28]))
            {
                var bytes = Chunks(R3Protocol.CmdSnapshot);
                if (bytes[0] == View)
                {
                    if (HasPet && View == 4 && bytes.Length >= 28)
                    {
                        petStyle = bytes[16];
                        petClose = bytes[27];
                    }
                    Array.Clear(bytes, 10, 4); // only used by lighting, never by LCD
                    if (previousSnapshot == null || !previousSnapshot.SequenceEqual(bytes))
                        LastImage = Screen.Render(bytes, !petCapable && (View == 4 || View == 0));
                    previousSnapshot = bytes;
                    lastPage = View;
                    lastStyle = style;
                    chartRev = bytes[15];
                }
                else
                {
                    lastPage = -1;
                    LastImage = null;
                    previousSnapshot = null;
                }
            }
            if (s[8] == 5 && s[9] != 0 && s[29] != waveRev)
            {
                var w = Chunks(R3Protocol.CmdWaves);
                if (w[0] > 128 || 1 + w[0] * 2 > w.Length)
                    throw new IOException("涟漪数据无效");
                rings = w.Skip(1).Take(w[0] * 2).Select(t => (int)t).ToArray();
                waveRev = s[29];
            }
        }
        else
        {
            lastPage = -1;
            waveRev = -1;
            previousSnapshot = null;
            LastImage = null;
            rings = null;
        }
        return new { serial = Serial,
                     castFirmware = CastFirmware,
                     hasModules = HasModules,
                     availableMask = Available,
                     moduleMask = Enabled,
                     moduleVersion = ModuleVersion,
                     hasMap = HasMap,
                     keyMap = KeyMap,
                     mapVersion = MapVersion,
                     mapHeld = MapHeld,
                     mapPressed = MapPressed,
                     mapPeak = MapPeak,
                     remapped = Remapped,
                     modern = Modern,
                     nkro = nkro,
                     hasPet = HasPet,
                     petStyle = petStyle,
                     petClose = petClose,
                     petDiskOk = petDiskOk,
                     hasPerf = HasPerf,
                     timing = Timing,
                     view = View,
                     fx = (int)s[8],
                     on = s[9] != 0,
                     demo = s[10] != 0,
                     cal = s[11] != 0,
                     points = (int)s[12],
                     speed = (int)s[13],
                     limit = (int)s[14],
                     sent = BitConverter.ToUInt32(s, 15),
                     pc = pc,
                     confirmed = Confirmed,
                     origin = (int)s[24],
                     color = (int)s[25],
                     rate = Modern ? (int)s[27] : 50 << s[13],
                     waves = rings,
                     rev = waveRev,
                     locks = (int)b[7],
                     lcd = BitConverter.ToUInt16(b, 10),
                     spi = b[12] != 0,
                     rgb = b[13] != 0,
                     mhz = (int)b[14],
                     ms = BitConverter.ToUInt32(b, 16),
                     errors = BitConverter.ToUInt32(b, 28) };
    }

    public void Dispose()
    {
        if (port != null)
            port.Dispose();
    }
}
