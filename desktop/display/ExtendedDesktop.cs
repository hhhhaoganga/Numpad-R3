using System;
using System.ComponentModel;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Threading;
using System.Windows.Forms;
using Target = DisplayTopology.Target;

// 非提升进程负责桌面生命周期和身份校验。没有与本次启动匹配的新屏幕，就绝不采集。
internal sealed class ExtendedDesktop : IDisposable
{
    readonly Target[] baseline;
    readonly EventWaitHandle stop;
    Process owner;
    Target target;
    internal Target Screen
    {
        get {
            return target;
        }
    }

    internal static void Log(string message)
    {
        try
        {
            string dir = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                                      "NUMPAD", "Display");
            Directory.CreateDirectory(dir);
            string path = Path.Combine(dir, "extension.log");
            if (File.Exists(path) && new FileInfo(path).Length > 256 * 1024)
                File.Delete(path);
            File.AppendAllText(path, DateTime.Now.ToString("s") + " " + message + Environment.NewLine);
        }
        catch (IOException)
        {
        }
        catch (UnauthorizedAccessException)
        {
        }
    }

    internal ExtendedDesktop(Size requested, CancellationToken cancel, Action<string> progress)
    {
        if (DisplayTopology.SetThreadDpiAwarenessContext(new IntPtr(-4)) == IntPtr.Zero)
            throw new IOException("无法启用逐屏 DPI 模式。");
        if (!File.Exists(Path.Combine(Application.StartupPath, "R3SoftwareDevice.dll")))
            throw new IOException("缺少 R3SoftwareDevice.dll，请使用完整程序目录。");
        AwaitHost(cancel, progress);
        progress("正在核验虚拟显示驱动…");
        DriverPackage.Prepare(cancel);
        baseline = DisplayTopology.Active();
        Log("Start: " + baseline.Length + " active, " + requested.ToString());
        string key = Guid.NewGuid().ToString("N");
        stop = new EventWaitHandle(false, EventResetMode.ManualReset, DisplayOwner.Prefix + key);
        try
        {
            cancel.ThrowIfCancellationRequested();
            progress("请在 Windows 管理员提示中确认");
            var args = "--display-owner " + Process.GetCurrentProcess().Id + " " + key;
            var start = new ProcessStartInfo(Application.ExecutablePath,
                                             args) { UseShellExecute = true, Verb = "runas",
                                                     WindowStyle = ProcessWindowStyle.Hidden,
                                                     WorkingDirectory = Environment.SystemDirectory };
            owner = Process.Start(start);
            if (owner == null)
                throw new IOException("无法启动显示设备助手。");
            progress("正在等待 Windows 添加扩展屏…");
            var next = Await(null, 12000, cancel);
            progress("正在配置扩展桌面…");
            Log("New target: " + next);
            DisplayTopology.Arrange(baseline, next, requested);
            target = Await(requested, 6000, cancel);
            Log("Bound: " + target);
        }
        catch (Win32Exception e)
        {
            Dispose();
            if (e.NativeErrorCode == 1223)
                throw new IOException("用户取消了管理员确认，未启动扩展屏。");
            throw;
        }
        catch
        {
            Dispose();
            throw;
        }
    }

    // 关闭窗口后，助手释放设备、Windows 撤销路径和配置目录清理并不同步。
    // 只等旧会话自行结束，不接管已有设备，也不强制清理任何配置。
    static void AwaitHost(CancellationToken cancel, Action<string> progress)
    {
        for (int attempt = 0;; attempt++)
        {
            cancel.ThrowIfCancellationRequested();
            try
            {
                DriverPackage.CheckHost();
                return;
            }
            catch (IOException)
            {
                if (attempt >= 15)
                    throw;
            }
            catch (Win32Exception)
            {
                if (attempt >= 15)
                    throw;
            }
            if (attempt == 0)
                progress("正在等待 Windows 更新显示设备…");
            cancel.WaitHandle.WaitOne(200);
        }
    }

    void CheckOwner()
    {
        if (owner.HasExited)
            throw new IOException("扩展屏助手已退出 (0x" + owner.ExitCode.ToString("X8") +
                                  ")。请检查驱动安装提示。");
    }

    Target Await(Size? desired, int timeout, CancellationToken cancel)
    {
        var clock = Stopwatch.StartNew();
        Target last = null;
        while (clock.ElapsedMilliseconds < timeout)
        {
            cancel.ThrowIfCancellationRequested();
            CheckOwner();
            Target added = null;
            try
            {
                added = DisplayTopology.Added(baseline, DisplayTopology.Active());
            }
            catch (Win32Exception)
            {
            } // 热插拔瞬间可能处于中间态
            catch (IOException)
            {
            }
            if (added != null && added.Same(last) && (!desired.HasValue || added.Bounds.Size == desired.Value))
                return added;
            last = added;
            cancel.WaitHandle.WaitOne(200);
        }
        Log("Timeout: " + String.Join("; ", DisplayTopology.Active().Select(t => t.Device + " " + t.Bounds +
                                                                                 (t.Ours ? " R3" : ""))));
        throw new IOException(desired.HasValue ? "Windows 没有应用所选分辨率，请尝试其他尺寸。"
                                               : "未找到独立的 R3 屏幕，请确认没有复制屏幕或将 R3 设为主屏。");
    }

    internal bool Check()
    {
        CheckOwner();
        var next = DisplayTopology.Added(baseline, DisplayTopology.Active());
        if (target.Same(next))
            return true;
        if (next == null || next.Adapter != target.Adapter || next.Id != target.Id ||
            next.Device != target.Device || next.Bounds.Size != target.Bounds.Size ||
            next.Rotation != target.Rotation)
            throw new IOException("扩展屏已断开、被复制或改变分辨率。请重新启动扩展屏。");
        target = next;
        Log("Moved: " + target);
        return false;
    }

    public void Dispose()
    {
        stop.Set();
        if (owner != null)
        {
            try
            {
                if (!owner.WaitForExit(3000))
                    Log("Waiting for owner to finish");
            }
            catch (Win32Exception e)
            {
                Log(e.Message);
            }
            owner.Dispose();
        }
        stop.Dispose();
        Log("Release requested");
    }
}
