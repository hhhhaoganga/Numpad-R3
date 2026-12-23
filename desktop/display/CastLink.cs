using System;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using Microsoft.Win32.SafeHandles;
using System.Threading;

// 仅枚举本项目 GUID 下的 MI_01；绝不打开键盘接口，也不安装或更换系统驱动。
internal sealed class CastLink : IDisposable
{
    [StructLayout(LayoutKind.Sequential)]
    struct InterfaceData
    {
        public int Size;
        public Guid Id;
        public uint Flags;
        public UIntPtr Reserved;
    }

    [StructLayout(LayoutKind.Sequential, Pack = 1)]
    struct Setup
    {
        public byte Type, Request;
        public ushort Value, Index, Length;
    }

    [DllImport("setupapi.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern IntPtr SetupDiGetClassDevs(ref Guid id, string enumerator, IntPtr hwnd, uint flags);
    [DllImport("setupapi.dll", SetLastError = true)]
    static extern bool SetupDiEnumDeviceInterfaces(IntPtr devices, IntPtr dev, ref Guid id, uint index,
                                                   ref InterfaceData info);
    [DllImport("setupapi.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool SetupDiGetDeviceInterfaceDetail(IntPtr devices, ref InterfaceData info, IntPtr detail,
                                                       int length, out int required, IntPtr dev);
    [DllImport("setupapi.dll")]
    static extern bool SetupDiDestroyDeviceInfoList(IntPtr devices);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern SafeFileHandle CreateFile(string path, uint access, uint share, IntPtr sa, uint create,
                                            uint flags, IntPtr tmpl);
    [DllImport("winusb.dll", SetLastError = true)]
    static extern bool WinUsb_Initialize(SafeFileHandle f, out IntPtr h);
    [DllImport("winusb.dll")]
    static extern bool WinUsb_Free(IntPtr h);
    [DllImport("winusb.dll", SetLastError = true)]
    static extern bool WinUsb_ControlTransfer(IntPtr h, Setup setup, [Out] byte[] data, int count,
                                              out int actual, IntPtr ov);
    [DllImport("winusb.dll", SetLastError = true)]
    static extern bool WinUsb_WritePipe(IntPtr h, byte endpoint, [In] byte[] data, int count, out int actual,
                                        IntPtr ov);
    [DllImport("winusb.dll", SetLastError = true)]
    static extern bool WinUsb_SetPipePolicy(IntPtr h, byte endpoint, uint type, int length, ref uint timeout);

    internal static string UniqueDevice()
    {
        var guid = new Guid(Wire.Guid);
        var list = SetupDiGetClassDevs(ref guid, null, IntPtr.Zero, 0x12);
        if (list == new IntPtr(-1))
            throw new Win32Exception();
        string found = null;
        try
        {
            for (uint i = 0;; i++)
            {
                var info = new InterfaceData { Size = Marshal.SizeOf(typeof(InterfaceData)) };
                if (!SetupDiEnumDeviceInterfaces(list, IntPtr.Zero, ref guid, i, ref info))
                {
                    if (Marshal.GetLastWin32Error() == 259)
                        break;
                    throw new Win32Exception();
                }
                int n;
                SetupDiGetDeviceInterfaceDetail(list, ref info, IntPtr.Zero, 0, out n, IntPtr.Zero);
                if (n < 8 || n > 65536)
                    throw new IOException("USB 接口路径无效");
                var detail = Marshal.AllocHGlobal(n);
                try
                {
                    Marshal.WriteInt32(detail, IntPtr.Size == 8 ? 8 : 6);
                    int used;
                    if (!SetupDiGetDeviceInterfaceDetail(list, ref info, detail, n, out used, IntPtr.Zero))
                        throw new Win32Exception();
                    string path = Marshal.PtrToStringUni(IntPtr.Add(detail, 4));
                    string prefix = String.Format(@"\\?\usb#vid_{0:x4}&pid_{1:x4}&mi_{2:x2}#",
                                                  R3Protocol.UsbVid, R3Protocol.UsbPid, Wire.Interface);
                    if (!path.StartsWith(prefix, StringComparison.OrdinalIgnoreCase))
                        continue;
                    if (found != null)
                        throw new IOException("请只连接一台支持投屏的 R3");
                    found = path;
                }
                finally
                {
                    Marshal.FreeHGlobal(detail);
                }
            }
        }
        finally
        {
            SetupDiDestroyDeviceInfoList(list);
        }
        if (found == null)
            throw new IOException("未找到投屏接口。请连接带投屏实验固件的 R3。");
        return found;
    }

    SafeFileHandle file;
    IntPtr port;
    readonly byte[] status = new byte[16];
    public ushort Session { get; private set; }
    internal bool TimedOut
    {
        get {
            return status[6] == 3;
        }
    }
    readonly Stopwatch keepAlive = Stopwatch.StartNew();

    void Control(bool read, ushort id)
    {
        var request = new Setup { Type = (byte)(read ? 0xc1 : 0x41),
                                  Request = (byte)(read ? Wire.GetStatus : Wire.SetSession), Value = id,
                                  Index = Wire.Interface, Length = (ushort)(read ? 16 : 0) };
        int n;
        if (!WinUsb_ControlTransfer(port, request, read ? status : null, request.Length, out n, IntPtr.Zero))
            throw new Win32Exception();
        if (n != request.Length)
            throw new IOException("USB 控制报文长度错误");
    }

    uint CheckStatus()
    {
        Control(true, Session);
        if (BitConverter.ToUInt32(status, 0) != 0x31443352 || status[7] != Wire.Tile ||
            BitConverter.ToUInt16(status, 12) != Wire.Width || BitConverter.ToUInt16(status, 14) != Wire.Height)
            throw new IOException("R3 投屏协议版本不匹配");
        if (Session != 0 && (BitConverter.ToUInt16(status, 4) != Session || status[6] != 1))
        {
            string[] reasons = { "键盘已停止投屏。",
                                 "会话已更换。",
                                 "图像格式错误，请重新投屏。",
                                 "数据超时，键盘已返回本地界面。",
                                 "已在键盘端退出。请先返回首页再投屏。",
                                 "屏幕传输失败，请检查屏幕连接。" };
            throw new IOException(status[6] < reasons.Length ? reasons[status[6]]
                                                             : "投屏已中断，状态码 " + status[6]);
        }
        keepAlive.Restart();
        return BitConverter.ToUInt32(status, 8);
    }

    public CastLink()
    {
        try
        {
            file = CreateFile(UniqueDevice(), 0xc0000000, 0, IntPtr.Zero, 3, 0x40000000, IntPtr.Zero);
            if (file.IsInvalid)
            {
                int code = Marshal.GetLastWin32Error();
                if (code == 32)
                    throw new IOException("投屏接口被占用，请先停止其他投屏程序。");
                throw new Win32Exception(code);
            }
            if (!WinUsb_Initialize(file, out port))
                throw new Win32Exception();
            CheckStatus();
            uint timeout = 900;
            if (!WinUsb_SetPipePolicy(port, Wire.Endpoint, 3, 4, ref timeout))
                throw new Win32Exception();
            Session = (ushort) new Random().Next(1, 65536);
            Control(false, Session);
            if (CheckStatus() != 0)
                throw new IOException("投屏会话未复位");
        }
        catch
        {
            Dispose();
            throw;
        }
    }

    // 同步写入包含设备队列反压；返回后仍要等待最后一次 LCD DMA 的确认。
    internal long LastWriteTicks { get; private set; }

    public void Send(Encoder565 frame, CancellationToken cancel)
    {
        if (frame.Size == 0)
        {
            if (keepAlive.ElapsedMilliseconds > 350 && CheckStatus() != frame.Sequence)
                throw new IOException("显示端已复位");
            return;
        }
        int n;
        long begin = Stopwatch.GetTimestamp();
        if (!WinUsb_WritePipe(port, Wire.Endpoint, frame.Bytes, frame.Size, out n, IntPtr.Zero))
            throw new Win32Exception();
        LastWriteTicks = Stopwatch.GetTimestamp() - begin;
        if (n != frame.Size)
            throw new IOException("图像未完整发送");
        var timer = Stopwatch.StartNew();
        for (int poll = 0;; ++poll)
        {
            cancel.ThrowIfCancellationRequested();
            uint ack = CheckStatus();
            if (ack == frame.Sequence)
            {
                frame.Commit(ack);
                return;
            }
            if (ack + 1 != frame.Sequence || timer.ElapsedMilliseconds > 800)
                throw new IOException("屏幕没有确认这一帧，请重新开始");
            // CheckStatus 是同步 USB 往返。短帧无需再等一整个 Windows 调度周期；
            // 连续 12 次仍未完成或超过 80 ms 时降频，保留总超时和取消检查。
            if (poll < 11 && timer.ElapsedMilliseconds < 80)
                Thread.Yield();
            else
                Thread.Sleep(1);
        }
    }

    public void Dispose()
    {
        if (port != IntPtr.Zero)
        {
            if (Session != 0)
            {
                try
                {
                    Control(false, 0);
                }
                catch (Win32Exception)
                {
                } // 设备拔出时由设备超时/重置回收
                catch (IOException)
                {
                }
            }
            WinUsb_Free(port);
            port = IntPtr.Zero;
        }
        if (file != null)
            file.Dispose();
    }
}
