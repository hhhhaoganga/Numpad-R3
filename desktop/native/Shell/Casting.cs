using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Threading.Tasks;
using System.Web.Script.Serialization;
using System.Windows.Threading;
using Forms = System.Windows.Forms;

partial class Studio
{
    // 会话属于 Studio 而非 WebView。只有 HID 线程写入 canCast，其他字段由 Dispatcher 独占。
    volatile bool canCast;
    readonly DispatcherTimer castTimer = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(100) };
    readonly JavaScriptSerializer castJson = new JavaScriptSerializer();
    readonly Dictionary<string, WindowCapture.Source> castSources =
        new Dictionary<string, WindowCapture.Source>();
    Forms.ToolStripMenuItem trayCast;
    CastOptions castOptions;
    CastWorker castWorker;
    bool castStopping, castLive, encodingFrame, frameSent;
    Bitmap pendingFrame;
    string castImage, lastCastStatus, castError, castProgress;

    bool Casting
    {
        get {
            return castOptions != null && castOptions.send;
        }
    }
    string CastLabel
    {
        get {
            return castStopping ? "正在停止" : !Casting ? "本地预览" : !castLive ? "正在连接" : "投屏中";
        }
    }

    void PostCast(bool force = false)
    {
        if (!visible || !ready || stop || web == null)
            return;
        var data =
            castJson.Serialize(new { cast = new { phase = castWorker == null ? "idle"
                                                          : castStopping     ? "stopping"
                                                          : castLive         ? "live"
                                                                             : "starting",
                                                  offline = offline || smoke, options = castOptions,
                                                  rates = castWorker == null ? null : castWorker.Rates,
                                                  location = castWorker == null ? null : castWorker.Location,
                                                  error = castError, progress = castProgress } });
        if (force || lastCastStatus != data)
            web.CoreWebView2.PostWebMessageAsJson(data);
        lastCastStatus = data;
    }

    void RestoreCast()
    {
        PostCast(true);
        frameSent = false;
        if (castImage != null && !castStopping && pendingFrame == null)
            SendFrame();
    }

    void SendFrame()
    {
        if (!visible || !ready || stop || web == null)
            return;
        web.CoreWebView2.PostWebMessageAsString("cast-frame:" + castImage);
        frameSent = true;
    }

    void HandleCast(string command)
    {
        if (command == "cast:next")
        {
            frameSent = false;
            return;
        }
        if (command == "cast:stop")
        {
            StopCast();
            return;
        }
        if (!visible || !ready)
            return;
        try
        {
            if (command == "cast:settings")
            {
                System.Diagnostics.Process.Start("ms-settings:display");
                return;
            }
            if (castWorker != null)
            {
                if (!castStopping && castOptions.kind != "clock" && command.Length == 14 &&
                    command.StartsWith("cast:quality:", StringComparison.Ordinal) && command[13] >= '0' &&
                    command[13] <= '2')
                {
                    castOptions.quality = command[13] - '0';
                    castWorker.Quality = (ImageQuality)castOptions.quality;
                }
                PostCast(true);
                return;
            }
            if (command == "cast:windows")
            {
                castSources.Clear();
                var items = new List<object>();
                foreach (var source in WindowCapture.Sources())
                {
                    string token = Guid.NewGuid().ToString("N");
                    castSources.Add(token, source);
                    items.Add(new { token, title = source.Name });
                }
                web.CoreWebView2.PostWebMessageAsJson(castJson.Serialize(new { castWindows = items }));
                return;
            }
            WindowCapture.Source selected;
            var options = CastOptions.Parse(command, castSources, out selected);
            if (options == null)
                throw new InvalidOperationException("投屏选项已失效，请重新选择来源。");
            if (options.send && (!connected || !canCast))
                throw new InvalidOperationException("请检查投屏固件、触控校准和计算器状态。");
            castWorker = options.Start(selected);
            castOptions = options;
            castError = castProgress = null;
            StudioLog.Record(options.send ? "cast-start" : "cast-preview", options.kind);
            castTimer.Start();
            RefreshTray();
            PostCast(true);
        }
        catch (Exception ex)
        {
            StudioLog.Record("cast-error", ex.GetType().Name);
            castError = ex.Message;
            PostCast(true);
        }
    }

    void StopCast()
    {
        if (castWorker == null || castStopping)
            return;
        castStopping = true;
        castWorker.Stop();
        RefreshTray();
        PostCast();
    }

    void ShutdownCast(bool quitting = false)
    {
        castTimer.Stop();
        if (castWorker != null)
        {
            castWorker.Stop();
            StudioLog.Record("cast-end", castOptions.kind);
            if (quitting)
                castWorker.WaitForClose();
        }
        castWorker = null;
        castOptions = null;
        castLive = castStopping = frameSent = false;
        castImage = castProgress = null;
        if (pendingFrame != null)
            pendingFrame.Dispose();
        pendingFrame = null;
    }

    // 只保留最近确认的一帧。编码在后台执行，前端解码完成后才交下一帧；托盘不做 PNG 编码。
    async void PollCast(object sender, EventArgs e)
    {
        var worker = castWorker;
        if (worker == null)
            return;
        string metrics, message;
        var frame = worker.Read(out metrics, out message);
        if (frame != null)
        {
            if (pendingFrame != null)
                pendingFrame.Dispose();
            pendingFrame = frame;
        }
        if (message != null)
        {
            castError = castStopping ? null : message;
            ShutdownCast();
            RefreshTray();
            PostCast(true);
            return;
        }
        if (!castLive && pendingFrame != null)
        {
            castLive = true;
            StudioLog.Record(Casting ? "cast-ack" : "preview-frame", castOptions.kind);
            RefreshTray();
        }
        castProgress = castLive ? null : metrics;
        PostCast();
        if (pendingFrame == null || !visible || !ready || castStopping || encodingFrame || frameSent)
            return;
        var image = pendingFrame;
        pendingFrame = null;
        encodingFrame = true;
        try
        {
            var encoded = await Task.Run(() =>
                                         {
                                             using (image) using (var output = new MemoryStream())
                                             {
                                                 image.Save(output, ImageFormat.Png);
                                                 return "data:image/png;base64," +
                                                        Convert.ToBase64String(output.ToArray());
                                             }
                                         });
            if (worker == castWorker && !castStopping)
            {
                castImage = encoded;
                SendFrame();
            }
        }
        catch (Exception ex)
        {
            StudioLog.Record("cast-preview", ex.GetType().Name);
        }
        finally
        {
            encodingFrame = false;
        }
    }
}
