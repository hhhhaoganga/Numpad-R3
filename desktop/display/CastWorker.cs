using System;
using System.Diagnostics;
using System.Drawing;
using System.Threading;

// 采集和 USB 都在同一个后台线程：最多一帧在途，不堆积过时的画面。
internal sealed class CastWorker
{
    readonly CancellationTokenSource stop = new CancellationTokenSource();
    readonly object sync = new object();
    readonly Thread thread;
    readonly bool transmit;
    internal volatile ImageQuality Quality;
    internal volatile string Location;

    // 结构化统计供 Studio 使用，避免从独立工具本地化后的文案反向解析数字。
    internal sealed class Metrics
    {
        public double fps, kib;
        public int regions;
    }

    internal volatile Metrics Rates;
    Bitmap latest;
    string stats = "", result;

    void Progress(string text)
    {
        lock (sync) stats = text;
    }

    public CastWorker(WindowCapture.Source source, bool crop, bool rotate, bool send, int hz, Size requested,
                      ImageQuality quality)
    {
        transmit = send;
        Quality = quality;
        thread = new Thread(new ThreadStart(delegate() { Run(source, crop, rotate, hz, requested); }));
        thread.IsBackground = true;
        thread.Name = "R3 LCD sender";
        thread.Start();
    }

    public void Stop()
    {
        lock (sync)
        {
            if (result == null)
                stop.Cancel();
            if (latest != null)
                latest.Dispose();
            latest = null;
        }
    }

    // 只用于退出进程，给 USB 释放会话留出时间；不无限等待卡住的来源或 UAC。
    internal void WaitForClose()
    {
        thread.Join(600);
    }

    // UI 定时取最新一帧；如果 PrintWindow 卡在目标程序，UI 仍然可以关闭。
    public Bitmap Read(out string metrics, out string message)
    {
        lock (sync)
        {
            var next = latest;
            latest = null;
            metrics = stats;
            message = result;
            return next;
        }
    }

    void Run(WindowCapture.Source source, bool crop, bool rotate, int hz, Size requested)
    {
        string message = transmit ? "投屏已停止" : "预览已停止";
        try
        {
            var token = stop.Token;
            if (source.Extend)
            {
                if (!transmit)
                    throw new InvalidOperationException("扩展屏需要连接 R3。");
                CastLink.UniqueDevice(); // 没有 R3 不下载驱动、不申请管理员权限
            }
            using (var desktop = source.Extend ? new ExtendedDesktop(requested, token, Progress) : null) using (
                var cap = new WindowCapture(source, crop, rotate, desktop))
            {
                if (source.Extend)
                    Progress("等待首帧确认…");
                var clock = Stopwatch.StartNew();
                cap.Render(0); // 先确认来源可用，再占用键盘屏幕
                token.ThrowIfCancellationRequested();
                using (var link = transmit ? new CastLink() : null)
                {
                    var encoder = new Encoder565(transmit ? link.Session : (ushort)1);
                    long last = clock.ElapsedMilliseconds;
                    int frames = 0, bytes = 0, rects = 0;
                    long logAt = 0;
                    Rectangle lastBounds = Rectangle.Empty;
                    while (!token.IsCancellationRequested)
                    {
                        long begin = clock.ElapsedMilliseconds;
                        var quality = Quality;
                        encoder.Prepare(cap.Frame, quality, begin);
                        if (transmit)
                        {
                            link.Send(encoder, token);
                            if (source.Extend && encoder.Sequence == 1 && encoder.Size > 0)
                                ExtendedDesktop.Log("First LCD frame acknowledged: " + encoder.Size + " bytes");
                        }
                        else if (encoder.Size > 0)
                            encoder.Commit(encoder.Sequence);
                        if (desktop != null && lastBounds != desktop.Screen.Bounds)
                        {
                            lastBounds = desktop.Screen.Bounds;
                            Location = String.Format("{0} × {1}   /   桌面位置 ({2}, {3})", lastBounds.Width,
                                                     lastBounds.Height, lastBounds.X, lastBounds.Y);
                        }
                        if (encoder.Size > 0)
                        {
                            ++frames;
                            bytes += encoder.Size;
                            rects += encoder.Regions;
                        }
                        long now = clock.ElapsedMilliseconds;
                        string logEntry = null;
                        lock (sync)
                        {
                            if (token.IsCancellationRequested)
                                break;
                            if (encoder.Size > 0)
                            {
                                if (latest != null)
                                    latest.Dispose();
                                latest = encoder.Preview();
                            }
                            if (now - last >= 1000)
                            {
                                double dt = (now - last) / 1000.0;
                                Rates = new Metrics {
                                    fps = Math.Round(frames / dt, 1), kib = Math.Round(bytes / 1024.0 / dt, 1),
                                    regions = frames == 0 ? 0 : (int)Math.Round((double)rects / frames)
                                };
                                stats = String.Format("{0:0.0} fps   /   {1:0.0} KiB/s   /   {2:0} 区/帧",
                                                      frames / dt, bytes / 1024.0 / dt,
                                                      frames == 0 ? 0 : (double)rects / frames);
                                if (desktop != null && now >= logAt && frames > 0)
                                {
                                    logEntry = quality + " " + stats;
                                    logAt = now + 10000;
                                }
                                last = now;
                                bytes = frames = rects = 0;
                            }
                        }
                        if (logEntry != null)
                            ExtendedDesktop.Log(logEntry);
                        int delay =
                            (int)Math.Max(0, Math.Ceiling(1000.0 / hz) - (clock.ElapsedMilliseconds - begin));
                        if (token.WaitHandle.WaitOne(delay))
                            break;
                        cap.Render(clock.ElapsedMilliseconds);
                        token.ThrowIfCancellationRequested();
                    }
                }
            }
        }
        catch (OperationCanceledException)
        {
        }
        catch (Exception ex)
        {
            message = ex.Message;
            if (source.Extend)
                ExtendedDesktop.Log(ex.GetType().Name + ": " + message);
        }
        finally
        {
            lock (sync)
            {
                result = message;
                stop.Dispose();
            }
        }
    }
}
