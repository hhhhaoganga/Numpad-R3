using System;
using System.IO;
using System.Linq;
using System.Web.Script.Serialization;
using System.Collections.Generic;
using System.Runtime.InteropServices;

class ProtocolTest : MemoryStream
{
    [DllImport("TestBridge.dll", CallingConvention = CallingConvention.Cdecl)]
    static extern int Bridge(byte[] tx, [Out] byte[] rx);
    [DllImport("TestBridge.dll", CallingConvention = CallingConvention.Cdecl)]
    static extern int CheckRgb(int expected);
    [DllImport("TestBridge.dll", CallingConvention = CallingConvention.Cdecl)]
    internal static extern void Input(int n);
    [DllImport("TestBridge.dll", CallingConvention = CallingConvention.Cdecl)]
    static extern void Reference([Out] byte[] frame);

    static void VerifyScreen(string data)
    {
        var expected = new byte[240 * 320 * 2];
        Reference(expected);
        using (var src = new MemoryStream(Convert.FromBase64String(data.Split(',')[1]))) using (
            var bmp = new System.Drawing.Bitmap(src))
        {
            Check(bmp.Width == 240 && bmp.Height == 320);
            int j = 0;
            for (int y = 0; y < 320; y++)
                for (int x = 0; x < 240; x++)
                {
                    int rgb = expected[j++] * 256 + expected[j++];
                    var c = bmp.GetPixel(x, y);
                    Check(c.R == (rgb >> 11) * 255 / 31 && c.G == ((rgb >> 5) & 63) * 255 / 63 &&
                          c.B == (rgb & 31) * 255 / 31);
                }
        }
    }

    byte[] request, lastPet;
    bool stale = true;
    public int writes;

    static void Check(bool v)
    {
        if (!v)
            throw new Exception("Unexpected report");
    }

    public override void Write(byte[] b, int off, int n)
    {
        Check(n == 32 && off == 0);
        writes++;
        if (request != null)
            Check(b[5] == (byte)(request[5] + 1));
        request = (byte[])b.Clone();
    }

    public override int Read(byte[] b, int off, int n)
    {
        Array.Clear(b, 0, n);
        if (stale)
        {
            stale = false;
            return 32;
        }
        Check(Bridge(request, b) == 1);
        if (request[4] == 0x4c)
            lastPet = b.Skip(7).Take(10).ToArray();
        return 32;
    }

    static void CheckPetFile()
    {
        string file = Path.GetTempFileName(); // Isolated test; no reads/writes to the user's save directory.
        try
        {
            Input(8);
            var first = new ProtocolTest();
            using (var pad = new R3(first, file))
            {
                pad.Status(null, false, true);
                Check(File.ReadAllBytes(file).Length == 10);
                foreach (int cmd in new[] { 7, 8, 1, 2 })
                {
                    pad.Pet(cmd);
                    pad.Status(null, false, false);
                }
            }
            byte[] saved = File.ReadAllBytes(file);
            Check(saved.SequenceEqual(first.lastPet) && saved[0] == 3 && saved[5] == 1 && saved[3] >= 70);
            Check(!File.Exists(file + ".new"));
            Input(8);
            var second = new ProtocolTest();
            using (var pad = new R3(second, file))
            {
                pad.Status(null, false, true);
                Check(second.lastPet[0] == 3 && second.lastPet[5] == 1);
                Check(second.lastPet[3] == saved[3] && second.lastPet[4] == saved[4]);
                Check(second.lastPet.SequenceEqual(File.ReadAllBytes(file)));
            }
            Console.WriteLine("PASS: temporary 10-byte archive, background save, atomic replacement, " +
                              "simulated panel reset and host reconnect");
        }
        finally
        {
            File.Delete(file);
            File.Delete(file + ".new");
        }
    }

    // 不访问窗口、驱动或设备。只让像素时钟跑过真实的采集、编码和预览生命周期。
    static void CheckStudioCast()
    {
        var windows = new Dictionary<string, WindowCapture.Source>();
        string id = Guid.NewGuid().ToString("N");
        windows[id] = new WindowCapture.Source { Window = new IntPtr(7), Pid = 3 };
        WindowCapture.Source target;
        string choose = "cast:start:window:1:2:1:30:0:" + id;
        var request = CastOptions.Parse(choose, windows, out target);
        Check(request.send && request.landscape && request.crop && target == windows[id]);
        windows.Clear();
        foreach (var bad in new[] { choose, "cast:start:window:0:0:0:20:1:7",
                                    "cast:preview:extend:1:0:0:30:1:-", "cast:start:extend:0:3:0:20:1:-",
                                    "cast:start:clock:0:0:0:31:2:-", "cast:start:extend:0:0:0:30:3:-",
                                    "cast:start:extend:0:0:0:30:1:-\n" })
            Check(CastOptions.Parse(bad, windows, out target) == null);
        request = CastOptions.Parse("cast:start:extend:1:2:0:20:1:-", windows, out target);
        Check(request.send && target.Extend &&
              MonitorModes.SizeAt(request.landscape, request.slot).Width == 800);
        request = CastOptions.Parse("cast:preview:clock:1:1:1:15:0:-", windows, out target);
        Check(!request.send && !request.landscape && !request.crop && request.quality == 2 &&
              target.Window == IntPtr.Zero);
        var worker = request.Start(target);
        string metrics, result = null;
        bool seen = false;
        for (int i = 0; i < 200 && result == null; ++i)
        {
            System.Threading.Thread.Sleep(20);
            using (var image = worker.Read(out metrics, out result)) if (image != null)
            {
                Check(image.Width == 240 && image.Height == 320);
                seen = true;
                worker.Stop();
            }
        }
        worker.Stop();
        Check(seen && result == "预览已停止");
        Console.WriteLine(
            "PASS: Studio cast source tokens, strict mode validation and clock preview lifecycle");
    }

    static void Main()
    {
        CheckStudioCast();
        CheckPetFile();
        var sim = new ProtocolTest();
        var json = new JavaScriptSerializer();
        using (var board = new R3(sim))
        {
            var sample = new int[] { 37, 6, 72, 9, 15, 42, 26, 12, 19, 34224, 144 };
            board.Push(sample);
            board.Status(null);
            Check(board.Modern && board.HasPet);
            for (int i = 0; i < 10; i++)
            {
                board.Effect(i);
                var v = json.Deserialize<Dictionary<string, object>>(json.Serialize(board.Status(null)));
                Check((i >= 8 || (int)v["fx"] == i) && (bool)v["demo"] == (i == 8) &&
                      (bool)v["on"] == (i != 9));
            }
            try
            {
                board.Effect(10);
                throw new Exception("Mode bound failed");
            }
            catch (ArgumentException)
            {
            }
            board.Effect(0);
            board.Set(1, 15);
            Check(CheckRgb(64) == 1);
            board.Set(1, 30);
            Check(CheckRgb(255) == 1);
            Check((int)json.Deserialize<Dictionary<string, object>>(
                      json.Serialize(board.Status(null)))["limit"] == 30);
            Console.WriteLine("PASS: Studio 50% -> 64, 100% -> 255 across 17 lamps and 8 subframes");
            board.Effect(5);
            board.Set(1, 21);
            board.Set(2, 165);
            board.Set(3, 5);
            for (int i = 0; i < 6; i++)
            {
                board.Set(0, i);
                if (i == 1)
                    Input(0);
                if (i == 2)
                    Input(1);
                if (i == 4)
                    Input(2);
                board.SendSample(sample);
                var v = json.Deserialize<Dictionary<string, object>>(json.Serialize(board.Status(sample)));
                Check((bool)v["confirmed"] && (int)v["view"] == i && (int)v["limit"] == 21 &&
                      (int)v["rate"] == 165 && (int)v["color"] == 5 && board.LastImage != null);
                if (i == 1)
                    Check(((System.Collections.ArrayList)v["waves"]).Count == 256);
                VerifyScreen(board.LastImage);
            }
            board.Set(0, 4);
            for (int i = 1; i <= 8; ++i)
            {
                board.Pet(i);
                board.Status(null, true, false);
                VerifyScreen(board.LastImage);
            }
            Console.WriteLine("PASS: 8 pet commands, frozen snapshots match panel pixels");
            Input(3);
            board.Status(null);
            Check(board.View == 0);
            VerifyScreen(board.LastImage);
            Check(board.HasMap && board.KeyMap[7] == 87 && board.KeyMap[14] == 88 && board.MapVersion == 0);
            string oldMap = string.Concat(board.KeyMap.Select(i => i.ToString("X2")));
            string edit = "map:0:04E0EC" + oldMap.Substring(6);
            Input(5);
            Check(board.WriteMap(edit) == 2);
            Input(6);
            Check(board.WriteMap("map:0:FF" + oldMap.Substring(2)) == 3);
            Check(board.WriteMap(edit) == 0 && board.KeyMap[0] == 4 && board.KeyMap[1] == 224 &&
                  board.KeyMap[2] == 236);
            Input(9);
            board.Status(null);
            Check(board.MapVersion == 1 && board.Remapped && board.WriteMap(edit) == 5);
            Input(10);
            board.Status(null, true, false);
            Check(board.MapHeld == 0 && board.MapPressed == 65537 && board.MapPeak == 1);
            board.Status(null, true, false);
            Check(board.MapPressed == 0 && board.MapPeak == 0);
            Check(board.WriteMap("map:1:" + oldMap) == 0 && !board.Remapped && board.MapVersion == 2);
            Console.WriteLine("PASS: native remapping, busy/invalid/stale safeguards, readback, simulated " +
                              "reboot and defaults");
            Check(board.HasPerf);
            board.WatchPerf = true;
            Input(4);
            var result = json.Deserialize<Dictionary<string, object>>(json.Serialize(board.Status(null)));
            Check((bool)result["nkro"] && (bool)result["hasPerf"]);
            var stats = (Dictionary<string, object>)result["timing"];
            Check((int)stats["hz"] == 4000 && (int)stats["count"] == 1 && (int)stats["avg"] == 1900);
            Input(5);
            Check(!board.SetMode(2));
            Input(6);
            foreach (int mode in new[] { 0, 2, 1, 3 })
            {
                Check(board.SetMode(mode));
                board.Status(null, true, false);
                stats = json.Deserialize<Dictionary<string, object>>(json.Serialize(board.Timing));
                Check((int)stats["mode"] == (mode == 3 ? 1 : mode));
            }
            Check((int)stats["count"] == 0);
            board.WatchPerf = false;
            board.Status(null);
            Check(board.Timing == null);
            Check(board.HasModules && board.Enabled == 4095 && board.ModuleVersion == 2);
            Check(board.WriteModules("modules:2:0") == 3 && board.WriteModules("modules:1:1") == 5);
            board.Set(0, 4);
            Check(board.WriteModules("modules:2:2050") == 0);
            board.Status(null);
            Check(board.View == 0 && board.Enabled == 2050 && !board.HasPet && !board.PageEnabled(3));
            VerifyScreen(board.LastImage);
            board.Set(0, 1);
            board.Status(null);
            Check(board.View == 1);
            VerifyScreen(board.LastImage);
            Check(board.WriteModules("modules:3:4095") == 0);
            board.Status(null);
            Check(board.HasPet && board.MapVersion == 4);
            Console.WriteLine(
                "PASS: module enable, disable, home fallback, snapshot and shared config version");
            Console.WriteLine("PASS: 3 profiles, busy guard, 5-part timing snapshot, reset and idle polling");
            Console.WriteLine(
                "PASS: desktop -> compiled panel logic -> readback; effects, settings, 128 ripples, 6 " +
                "pixel-matched LCD views + touch return, telemetry echo + Wi-Fi, generation, stale seq (" +
                sim.writes + " reports)");
        }
    }
}