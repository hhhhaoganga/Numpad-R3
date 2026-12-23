using System;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Security.Principal;
using System.Threading;
using System.Windows.Forms;

// 辅助进程以管理员权限持有软件设备句柄，不接触桌面图像和 USB。
// 正常停止、父进程崩溃、辅助进程退出都会结束设备寿命，不创建常驻服务。
internal static class DisplayOwner
{
    [DllImport("R3SoftwareDevice.dll", ExactSpelling = true)]
    [DefaultDllImportSearchPaths(DllImportSearchPath.AssemblyDirectory | DllImportSearchPath.System32)]
    static extern int StartMonitor(out IntPtr device);
    [DllImport("cfgmgr32.dll")]
    static extern void SwDeviceClose(IntPtr device);

    internal const string Prefix = @"Local\NumpadR3Display-";

    internal static int Run(string[] args)
    {
        int pid;
        Guid token;
        if (args.Length != 3 || !int.TryParse(args[1], out pid) ||
            !Guid.TryParseExact(args[2], "N", out token) ||
            !new WindowsPrincipal(WindowsIdentity.GetCurrent()).IsInRole(WindowsBuiltInRole.Administrator))
            return 5;
        try
        {
            using (Process parent = Process.GetProcessById(pid)) using (
                var stop = EventWaitHandle.OpenExisting(Prefix + token.ToString("N")))
            {
                if (parent.HasExited ||
                    !String.Equals(parent.MainModule.FileName, Application.ExecutablePath,
                                   StringComparison.OrdinalIgnoreCase) ||
                    stop.WaitOne(0))
                    return 995;
                DriverPackage.CheckHost();
                DriverPackage.Stage();
                if (parent.HasExited || stop.WaitOne(0))
                    return 995;
                using (var modes = new MonitorModes())
                {
                    IntPtr device;
                    int hr = StartMonitor(out device);
                    if (hr != 0)
                        return hr;
                    try
                    {
                        while (!parent.HasExited && !stop.WaitOne(300))
                        {
                        }
                        return 0;
                    }
                    finally
                    {
                        if (device != IntPtr.Zero)
                            SwDeviceClose(device);
                    }
                }
            }
        }
        catch (Win32Exception e)
        {
            return e.NativeErrorCode;
        }
        catch (Exception e)
        {
            return e.HResult;
        }
    }
}
