using System;
using System.ComponentModel;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;

// CCD 返回物理像素。DISPLAY 序号是临时的，必须同时核对目标适配器、目标 ID 和桌面矩形。
internal static class DisplayTopology
{
    const string DevicePrefix = @"\\?\SWD#NUMPADR3#LCD#{";

    [StructLayout(LayoutKind.Explicit, Size = 72)]
    struct PathInfo
    {
        [FieldOffset(0)]
        public long SourceAdapter;
        [FieldOffset(8)]
        public uint SourceId;
        [FieldOffset(12)]
        public uint SourceMode;
        [FieldOffset(20)]
        public long TargetAdapter;
        [FieldOffset(28)]
        public uint TargetId;
        [FieldOffset(40)]
        public int Rotation;
    }

    [StructLayout(LayoutKind.Explicit, Size = 64)]
    struct Mode
    {
        [FieldOffset(0)]
        public int Type;
        [FieldOffset(4)]
        public uint Id;
        [FieldOffset(8)]
        public long Adapter;
        [FieldOffset(16)]
        public int Width;
        [FieldOffset(20)]
        public int Height;
        [FieldOffset(28)]
        public int X;
        [FieldOffset(32)]
        public int Y;
    }

    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode, Pack = 4)]
    struct NameInfo
    {
        public uint Type, Size;
        public long Adapter;
        public uint Id;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
        public string Name;
    }

    [StructLayout(LayoutKind.Explicit, Size = 220)]
    struct DevMode
    {
        [FieldOffset(68)]
        public ushort Size;
        [FieldOffset(72)]
        public uint Fields;
        [FieldOffset(76)]
        public int X;
        [FieldOffset(80)]
        public int Y;
        [FieldOffset(84)]
        public int Orientation;
        [FieldOffset(172)]
        public int Width;
        [FieldOffset(176)]
        public int Height;
        [FieldOffset(184)]
        public int Rate;
    }

    [DllImport("user32.dll")]
    static extern int GetDisplayConfigBufferSizes(uint flags, out uint paths, out uint modes);
    [DllImport("user32.dll")]
    static extern int QueryDisplayConfig(uint flags, ref uint paths, [Out] PathInfo[] pathInfo, ref uint modes,
                                         [Out] Mode[] modeInfo, IntPtr topology);
    [DllImport("user32.dll")]
    static extern int DisplayConfigGetDeviceInfo(ref NameInfo info);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    static extern int ChangeDisplaySettingsEx(string device, ref DevMode mode, IntPtr window, uint flags,
                                              IntPtr data);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    static extern bool EnumDisplaySettings(string device, int index, ref DevMode mode);
    [DllImport("user32.dll")]
    internal static extern IntPtr SetThreadDpiAwarenessContext(IntPtr context);

    internal sealed class Target
    {
        internal string Device, Adapter;
        internal uint Id;
        internal Rectangle Bounds;
        internal int Rotation;
        internal bool Ours
        {
            get {
                return Adapter.StartsWith(DevicePrefix, StringComparison.OrdinalIgnoreCase);
            }
        }

        internal bool Same(Target t)
        {
            return t != null && Adapter == t.Adapter && Id == t.Id && Device == t.Device &&
                   Bounds == t.Bounds && Rotation == t.Rotation;
        }

        public override string ToString()
        {
            return String.Format("{0} {1} rot={2} id={3} {4}", Device, Bounds, Rotation, Id, Adapter);
        }
    }

    static string Name(long adapter, uint id, bool source)
    {
        // DISPLAYCONFIG_SOURCE_DEVICE_NAME (32 WCHAR) / DISPLAYCONFIG_ADAPTER_NAME (128 WCHAR)
        var request =
            new NameInfo { Type = source ? 1u : 4u, Size = source ? 84u : 276u, Adapter = adapter, Id = id };
        int code = DisplayConfigGetDeviceInfo(ref request);
        if (code != 0)
            throw new Win32Exception(code);
        if (String.IsNullOrEmpty(request.Name))
            throw new IOException("显示设备标识为空。");
        return request.Name;
    }

    internal static Target[] Active()
    {
        const uint activeOnly = 2;
        for (int attempt = 0; attempt < 4; ++attempt)
        {
            uint n, m;
            int code = GetDisplayConfigBufferSizes(activeOnly, out n, out m);
            if (code != 0)
                throw new Win32Exception(code);
            var paths = new PathInfo[n];
            var modes = new Mode[m];
            code = QueryDisplayConfig(activeOnly, ref n, paths, ref m, modes, IntPtr.Zero);
            if (code == 122)
                continue; // 热插拔期间，数量可能在两次调用之间变化
            if (code != 0)
                throw new Win32Exception(code);
            var result = new Target[n];
            for (int i = 0; i < n; ++i)
            {
                PathInfo p = paths[i];
                if (p.SourceMode >= m)
                    throw new IOException("显示路径正在变化。");
                Mode s = modes[p.SourceMode];
                if (s.Type != 1 || s.Id != p.SourceId || s.Adapter != p.SourceAdapter || s.Width <= 0 ||
                    s.Height <= 0)
                    throw new IOException("未能核对显示源模式。");
                result[i] =
                    new Target { Device = Name(p.SourceAdapter, p.SourceId, true),
                                 Adapter = Name(p.TargetAdapter, 0, false), Id = p.TargetId,
                                 Rotation = p.Rotation, Bounds = new Rectangle(s.X, s.Y, s.Width, s.Height) };
            }
            return result;
        }
        throw new IOException("显示设备正在重新枚举，请稍后重试。");
    }

    // 必须仅多出一条独立路径。拒绝主屏、镜像、重复设备及与原桌面相交的区域。
    internal static Target Added(Target[] before, Target[] after)
    {
        if (before.Length == 0 || before.Any(t => t.Ours) || after.Length != before.Length + 1 ||
            !before.All(b => after.Count(b.Same) == 1))
            return null;
        Target added = after.FirstOrDefault(t => t.Ours);
        if (added == null || !added.Device.StartsWith(@"\\.\DISPLAY", StringComparison.OrdinalIgnoreCase) ||
            added.Bounds.Contains(0, 0) ||
            before.Any(b => b.Device == added.Device || b.Bounds.IntersectsWith(added.Bounds)))
            return null;
        return added;
    }

    internal static Rectangle Placement(Target[] before, bool landscape)
    {
        var edge = before.OrderByDescending(t => t.Bounds.Right).First().Bounds;
        return new Rectangle(edge.Right, edge.Top, landscape ? 800 : 720, landscape ? 600 : 960);
    }

    internal static void Arrange(Target[] before, Target expected, bool landscape)
    {
        if (!expected.Ours || !expected.Same(Added(before, Active())))
            throw new IOException("扩展屏身份已变化。");
        var wanted = Placement(before, landscape);
        if (expected.Bounds == wanted)
            return;
        var mode = new DevMode { Size = 220 };
        if (!EnumDisplaySettings(expected.Device, -1, ref mode))
            throw new IOException("无法读取扩展屏模式。");
        mode.Fields = 0x20 | 0x80 | 0x80000 | 0x100000 | 0x400000; // 位置、旋转、宽高、刷新率
        mode.X = wanted.X;
        mode.Y = wanted.Y;
        mode.Orientation = 0;
        mode.Width = wanted.Width;
        mode.Height = wanted.Height;
        mode.Rate = 60;
        // 仅修改新目标，不写注册表，不切系统投影模式，不更改主屏。
        int code = ChangeDisplaySettingsEx(expected.Device, ref mode, IntPtr.Zero, 2, IntPtr.Zero); // CDS_TEST
        if (!expected.Same(Added(before, Active())))
            throw new IOException("扩展屏身份已变化。");
        if (code == 0)
            code = ChangeDisplaySettingsEx(expected.Device, ref mode, IntPtr.Zero, 0, IntPtr.Zero);
        if (code != 0)
            throw new IOException("Windows 拒绝此扩展屏模式 (" + code + ")。可尝试横屏 90°。");
    }
}
