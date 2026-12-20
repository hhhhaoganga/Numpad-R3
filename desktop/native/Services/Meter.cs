using System;
using System.Collections.Generic;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text.RegularExpressions;
using System.Net.NetworkInformation;

class Meter : IDisposable
{
    [StructLayout(LayoutKind.Sequential)]
    struct Memory
    {
        public uint size, load;
        public ulong total, free, page, freePage, virt, freeVirt, extended;
    }

    [StructLayout(LayoutKind.Sequential)]
    struct Item
    {
        public IntPtr name;
        public uint status;
        public double value;
    }

    [DllImport("kernel32.dll")]
    static extern bool GetSystemTimes(out long idle, out long kernel, out long user);
    [DllImport("kernel32.dll")]
    static extern bool GlobalMemoryStatusEx(ref Memory m);
    [DllImport("pdh.dll")]
    static extern uint PdhOpenQueryW(IntPtr path, IntPtr data, out IntPtr q);
    [DllImport("pdh.dll", CharSet = CharSet.Unicode, ExactSpelling = true)]
    static extern uint PdhAddEnglishCounterW(IntPtr q, string path, IntPtr data, out IntPtr counter);
    [DllImport("pdh.dll")]
    static extern uint PdhCollectQueryData(IntPtr q);
    [DllImport("pdh.dll")]
    static extern uint PdhGetFormattedCounterArrayW(IntPtr counter, uint type, ref uint size, ref uint count,
                                                    IntPtr data);
    [DllImport("pdh.dll")]
    static extern uint PdhCloseQuery(IntPtr q);
    IntPtr query, counter;
    long oldIdle, oldTotal;
    static readonly Regex Engine = new Regex(@"luid_\w+?_phys_\d+_eng_\d+", RegexOptions.IgnoreCase);

    public Meter()
    {
        if (PdhOpenQueryW(IntPtr.Zero, IntPtr.Zero, out query) == 0 &&
            PdhAddEnglishCounterW(query, @"\GPU Engine(*)\Utilization Percentage", IntPtr.Zero, out counter) !=
                0)
            counter = IntPtr.Zero;
    }

    int Gpu()
    {
        if (counter == IntPtr.Zero || PdhCollectQueryData(query) != 0)
            return -1;
        uint bytes = 0, count = 0;
        if (PdhGetFormattedCounterArrayW(counter, 0x200, ref bytes, ref count, IntPtr.Zero) != 0x800007d2 ||
            bytes == 0 || bytes > 33554432)
            return -1;
        var ptr = Marshal.AllocHGlobal((int)bytes);
        try
        {
            int step = Marshal.SizeOf(typeof(Item));
            uint length = bytes;
            if (PdhGetFormattedCounterArrayW(counter, 0x200, ref bytes, ref count, ptr) != 0 ||
                count > length / step)
                return -1;
            var totals = new Dictionary<string, double>(StringComparer.OrdinalIgnoreCase);
            bool idle = false;
            for (int i = 0; i < count; i++)
            {
                var item = (Item)Marshal.PtrToStructure(IntPtr.Add(ptr, step * i), typeof(Item));
                if (item.status > 1 || !(item.value >= 0) || double.IsInfinity(item.value) ||
                    item.name == IntPtr.Zero)
                    continue;
                // Most GPU counters are idle. Avoid allocating a name and regex
                // match per process and engine on every background sample.
                if (item.value == 0)
                {
                    idle = true;
                    continue;
                }
                var match = Engine.Match(Marshal.PtrToStringUni(item.name));
                if (!match.Success)
                    continue;
                double last;
                totals.TryGetValue(match.Value, out last);
                totals[match.Value] = last + item.value;
            }
            return totals.Count == 0 ? (idle ? 0 : -1) : Percent(totals.Values.Max());
        }
        finally
        {
            Marshal.FreeHGlobal(ptr);
        }
    }

    static int Percent(double x)
    {
        return (int)Math.Round(Math.Max(0, Math.Min(100, x)));
    }

    long oldRx, oldTx, previous;
    string lastNic;
    readonly System.Diagnostics.Stopwatch watch = System.Diagnostics.Stopwatch.StartNew();

    void Wifi(out int down, out int up)
    {
        down = up = -1;
        long rx = 0, tx = 0;
        string id = "";
        try
        {
            foreach (var nic in NetworkInterface.GetAllNetworkInterfaces()
                         .Where(n => n.NetworkInterfaceType == NetworkInterfaceType.Wireless80211 &&
                                     n.OperationalStatus == OperationalStatus.Up)
                         .OrderBy(n => n.Id))
            {
                var stats = nic.GetIPStatistics();
                rx += stats.BytesReceived;
                tx += stats.BytesSent;
                id += nic.Id;
            }
            long now = watch.ElapsedMilliseconds, dt = now - previous;
            if (id.Length > 0 && id == lastNic && dt > 0 && dt < 5000 && rx >= oldRx && tx >= oldTx)
            {
                down = (int)Math.Min(100000000, Math.Round((rx - oldRx) * 8.0 / dt));
                up = (int)Math.Min(100000000, Math.Round((tx - oldTx) * 8.0 / dt));
            }
            oldRx = rx;
            oldTx = tx;
            lastNic = id;
            previous = now;
        }
        catch (NetworkInformationException)
        {
            lastNic = null;
        }
    }

    public int[] Sample()
    {
        long idle, k, u;
        int cpu = -1, gpu = -1, ram = -1;
        if (GetSystemTimes(out idle, out k, out u))
        {
            if (oldTotal > 0 && k + u > oldTotal)
                cpu = Percent(100.0 * (1.0 - (double)(idle - oldIdle) / (k + u - oldTotal)));
            oldIdle = idle;
            oldTotal = k + u;
        }
        Memory m = new Memory();
        m.size = (uint)Marshal.SizeOf(typeof(Memory));
        if (GlobalMemoryStatusEx(ref m) && m.total > 0)
            ram = Percent(100.0 * (m.total - m.free) / m.total);
        try
        {
            gpu = Gpu();
        }
        catch (ExternalException)
        {
        }
        int down, up;
        Wifi(out down, out up);
        var t = DateTime.Now;
        return new int[] { cpu, gpu, ram, t.Hour, t.Minute, t.Second, t.Year % 100, t.Month, t.Day, down, up };
    }

    public void Dispose()
    {
        if (query != IntPtr.Zero)
            PdhCloseQuery(query);
    }
}

// Only the R3 vendor application collection, never the system keyboard collection.
