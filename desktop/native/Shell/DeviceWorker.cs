using System;
using System.Collections.Generic;
using System.Linq;

partial class Studio
{
    void Loop()
    {
        R3 r = null;
        var clock = System.Diagnostics.Stopwatch.StartNew();
        long next = 0, lastSample = -5000;
        int[] m = null;
        string lastPanel = null;
        int sentGeneration = -1;
        bool hadLocal = false;
        // Keep the trend history even with no WebView during a silent startup.
        var samples = new Queue<int[]>(60);
        bool wasVisible = false;
        long lastTick = -5000;
        using (var meter = new Meter())
        try
        {
            while (!stop)
            {
                int generation = viewGeneration;
                bool show = visible && ready, monitor = show || sync, valid = false;
                bool tick = clock.ElapsedMilliseconds >= next || (show && !wasVisible && m == null);
                if (tick)
                    next = clock.ElapsedMilliseconds + (monitor ? 1000 : 3000);
                if (tick && monitor)
                {
                    long now = clock.ElapsedMilliseconds;
                    m = meter.Sample();
                    valid = m.Take(3).All(i => i >= 0);
                    if (now - lastTick > 2500)
                        samples.Clear();
                    lastTick = now;
                    if (samples.Count == 60)
                        samples.Dequeue();
                    samples.Enqueue(m);
                    if (valid)
                    {
                        Screen.Append(m, clock.ElapsedMilliseconds - lastSample > 2500);
                        lastSample = clock.ElapsedMilliseconds;
                    }
                }
                bool firstFrame = show && (!wasVisible || sentGeneration != generation);
                bool refresh = show && (tick || firstFrame);
                wasVisible = show;
                if (!show)
                {
                    lastPanel = null;
                    hadLocal = false;
                    if (!monitor)
                        m = null;
                }
                object device = null;
                string error = "", sentCmd = "";
                int req = -1, mapResult = -1, moduleResult = -1;
                bool enable = false, modeBusy = false;
                // 本地预览只更新性能曲线和模型，连枚举 HID 都跳过。
                if (offline)
                    error = "离线开发";
                else
                    try
                    {
                        bool fresh = r == null;
                        if (fresh)
                        {
#if PERF_FIXTURE
                            r = new R3(new ProtocolTest());
                            r.Serial = "FIXTURE";
                            r.Status(null);
                            ProtocolTest.Input(7);
#else
                            r = new R3();
#endif
                            serial = r.Serial;
                        }
                        enable = sync && serial == paired;
                        if (!fresh)
                        {
                            lock (commands)
                            {
                                if (commands.Count > 0)
                                    sentCmd = commands.Dequeue();
                            }
                            if (sentCmd.StartsWith("modules:"))
                            {
                                moduleResult = r.WriteModules(sentCmd);
                                StudioLog.Record("module-write", moduleResult.ToString());
                            }
                            if (sentCmd.StartsWith("map:"))
                            {
                                mapResult = r.WriteMap(sentCmd);
                                StudioLog.Record("map-write", mapResult.ToString());
                            }
                            if (sentCmd.StartsWith("pet:") && r.HasPet)
                                r.Pet(sentCmd[4] - '0');
                            if (sentCmd.StartsWith("mode:") && r.HasPerf)
                                modeBusy = !r.SetMode(sentCmd[5] - '0');
                            if (sentCmd.StartsWith("fx:"))
                            {
                                req = sentCmd[3] - '0';
                                if (req >= 8 || r.EffectEnabled(req))
                                    r.Effect(req);
                            }
                            if (sentCmd.StartsWith("set:") && r.Modern)
                            {
                                string[] a = sentCmd.Split(':');
                                if (a[1] != "0" || r.PageEnabled(int.Parse(a[2])))
                                    r.Set(int.Parse(a[1]), int.Parse(a[2]));
                            }
                        }
                        int[] sent = null;
                        enable = enable && r.PageEnabled(3);
                        if (!fresh && enable && tick && valid)
                        {
                            r.SendSample(m);
                            sent = m;
                        }
                        if (!enable || tick && !valid)
                            r.Confirmed = false;
                        r.WatchPerf = watchPerf;
                        device = r.Status(sent, show, tick);
                        canCast = r.CanCast;
                        modern = r.Modern;
                        hasPerf = r.HasPerf;
                        hasPet = r.HasPet;
                        hasMap = r.HasMap;
                        hasModules = r.HasModules;
                        if (!connected)
                            StudioLog.Record("device", "connected");
                        connected = true;
                    }
                    catch (Exception e)
                    {
                        StudioLog.Record("device-error", e.GetType().Name);
                        connected = false;
                        canCast = false;
                        hasModules = false;
                        modern = false;
                        hasPerf = false;
                        hasPet = false;
                        hasMap = false;
                        enable = false;
                        lock (commands) commands.Clear();
                        if (r != null)
                            r.Dispose();
                        r = null;
                        error = e is TimeoutException ? "设备应答超时" : e.Message;
                    }
                if (stop)
                    break;
                if (tick)
                    Dispatcher.BeginInvoke(new Action(() =>
                                                      {
                                                          if (!stop)
                                                              RefreshTray();
                                                      }));
                if (show && visible && ready && generation == viewGeneration)
                {
                    // Do not encode a second LCD for a modern, connected device.
                    // A new view always receives a full first frame. Subsequent
                    // messages contain a PNG only when the snapshot changed.
                    bool localNeeded = test || r == null || !r.Modern;
                    bool localChanged = localNeeded && (refresh || !hadLocal);
                    string localImage = localChanged ? Screen.Render(null) : null;
                    hadLocal = localNeeded;
                    string panel = r == null ? null : r.LastImage;
                    bool panelChanged = firstFrame || !Object.ReferenceEquals(panel, lastPanel);
                    lastPanel = panel;
                    sentGeneration = generation;
                    string data = json.Serialize(
                        new { device = device, error = error, metrics = m,
                              history = refresh ? samples.ToArray() : null, sync = enable, request = req,
                              command = sentCmd, mapResult = mapResult, moduleResult = moduleResult,
                              modeBusy = modeBusy, tick = tick, panelChanged = panelChanged,
                              screen = panelChanged ? panel : null, localChanged = localChanged,
                              localImage = localImage,
                              settings = new { startup = autoStart, silent = silent, hide = hideOnClose } });
                    if (test && tick)
                        Report(json.Serialize(new { device = device, metrics = m, error = error }));
                    Dispatcher.BeginInvoke(new Action(() =>
                                                      {
                                                          if (!stop && visible && ready &&
                                                              generation == viewGeneration && web != null)
                                                              web.CoreWebView2.PostWebMessageAsJson(data);
                                                      }));
                }
                int delay = (int)Math.Max(10, next - clock.ElapsedMilliseconds);
                if (show && r != null && modern)
                    delay = Math.Min(delay, r.Remapped ? 42 : r.View == 2 || r.View == 4 ? 110 : 200);
                lock (commands) if (commands.Count > 0) delay = 10;
                wake.WaitOne(delay);
            }
        }
        finally
        {
            if (r != null)
                r.Dispose();
        }
    }
}
