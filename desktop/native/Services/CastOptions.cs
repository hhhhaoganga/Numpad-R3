using System;
using System.Collections.Generic;
using System.Text.RegularExpressions;

// WebView 不传窗口句柄或进程 ID。令牌只对本次窗口枚举有效，采集前还要校验 PID。
internal sealed class CastOptions
{
    public string kind;
    public bool send, landscape, crop;
    public int slot, hz, quality;

    internal static CastOptions Parse(string command, IDictionary<string, WindowCapture.Source> sources,
                                      out WindowCapture.Source source)
    {
        source = null;
        if (command.Length > 96 ||
            !Regex.IsMatch(command, @"\Acast:(start|preview):(extend|window|clock):[01]:[0-2]:[01]:(5|10|15|" +
                                        @"20|30):[0-2]:(-|[a-f0-9]{32})\z"))
            return null;
        var p = command.Split(':');
        var options = new CastOptions { send = p[1] == "start", kind = p[2],        landscape = p[3] == "1",
                                        slot = p[4][0] - '0',   crop = p[5] == "1", hz = int.Parse(p[6]),
                                        quality = p[7][0] - '0' };
        if (options.kind == "window")
        {
            if (!sources.TryGetValue(p[8], out source) || source.Window == IntPtr.Zero || source.Extend)
                return null;
        }
        else
        {
            if (p[8] != "-" || (options.kind == "extend" && !options.send))
                return null;
            source = new WindowCapture.Source { Extend = options.kind == "extend" };
        }
        if (options.kind != "extend")
            options.slot = 0;
        if (options.kind != "window")
            options.crop = false;
        if (options.kind == "clock")
        {
            options.landscape = false;
            options.quality = (int)ImageQuality.Exact;
        }
        return options;
    }

    internal CastWorker Start(WindowCapture.Source source)
    {
        return new CastWorker(source, crop, landscape, send, hz, MonitorModes.SizeAt(landscape, slot),
                              (ImageQuality)quality);
    }
}
