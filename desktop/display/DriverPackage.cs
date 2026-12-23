using System;
using System.ComponentModel;
using System.IO;
using System.IO.Compression;
using System.Net;
using System.Linq;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Threading;
using Microsoft.Win32;

// 只接受上游固定版本的原始 ZIP。普通进程联网；提升权限的子进程只重新验包并调用系统安装 API。
internal static class DriverPackage
{
    const string Url = "https://github.com/VirtualDrivers/Virtual-Display-Driver/releases/download/26.12.3/" +
                       "VirtualDisplayDriver-x64.Driver.Only.zip";
    const string Hash = "9238068C6288E05445381E7BFB111D71E1A554D44F5F9293D5156D181C83C066";
    const int Length = 189381;
    static readonly string[] Files = { "MttVDD.cat", "MttVDD.dll", "MttVDD.inf" };
    static readonly string Cache =
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "NUMPAD",
                     "Display", "VDD-26.12.3-x64.zip");

    [DllImport("setupapi.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool SetupCopyOEMInf(string source, string media, uint type, uint flags, IntPtr destination,
                                       uint capacity, IntPtr required, IntPtr component);

    internal static void CheckHost()
    {
        // 拒绝共享外部配置，不改用户已有的 VDD。
        if (IntPtr.Size != 8 || Environment.GetEnvironmentVariable("PROCESSOR_ARCHITECTURE") != "AMD64")
            throw new IOException("扩展模式目前只支持 x64 Windows。");
        var screens = DisplayTopology.Active();
        if (screens.Any(t => t.Ours))
            throw new IOException("已有 R3 扩展屏正在使用，请先停止。");
        using (var key = Registry.LocalMachine.OpenSubKey(@"SOFTWARE\MikeTheTech\VirtualDisplayDriver"))
        {
            if (key != null || Directory.Exists(MonitorModes.Folder) || screens.Length == 0)
                throw new IOException("检测到现有 VDD 配置或桌面不可用，未更改系统。");
        }
    }

    internal static void Verify(byte[] data)
    {
        using (var sha = SHA256.Create())
        {
            if (data.Length != Length || BitConverter.ToString(sha.ComputeHash(data)).Replace("-", "") != Hash)
                throw new InvalidDataException("驱动包校验失败，已取消安装。");
        }
    }

    static byte[] Read(Stream stream)
    {
        var data = new byte[Length];
        int n = 0;
        while (n < Length)
        {
            int read = stream.Read(data, n, Length - n);
            if (read == 0)
                break;
            n += read;
        }
        if (n != Length || stream.ReadByte() != -1)
            throw new InvalidDataException("驱动包长度错误。");
        Verify(data);
        return data;
    }

    internal static void Prepare(CancellationToken token)
    {
        if (File.Exists(Cache))
        {
            using (var stream = File.OpenRead(Cache)) Read(stream);
            return;
        }
        var request = (HttpWebRequest)WebRequest.Create(Url);
        request.UserAgent = "Numpad-R3-Display";
        request.Timeout = request.ReadWriteTimeout = 30000;
        using (token.Register(request.Abort)) using (var response = request.GetResponse()) using (
            var stream = response.GetResponseStream())
        {
            byte[] bytes = Read(stream);
            token.ThrowIfCancellationRequested();
            Directory.CreateDirectory(Path.GetDirectoryName(Cache));
            var temp = Cache + "." + Guid.NewGuid().ToString("N");
            try
            {
                File.WriteAllBytes(temp, bytes);
                File.Move(temp, Cache);
            }
            finally
            {
                File.Delete(temp);
            }
        }
    }

    // 安装源不接受命令行路径。仅从已校验的内存副本取三个指定文件，目录不由普通用户控制。
    internal static void Stage()
    {
        byte[] zip;
        using (var stream = File.OpenRead(Cache)) zip = Read(stream);
        string dir = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles),
                                  "NUMPAD-VDD-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(dir);
        try
        {
            using (var archive = new ZipArchive(new MemoryStream(zip), ZipArchiveMode.Read))
            {
                foreach (string name in Files)
                {
                    using (var input = archive.GetEntry(name).Open()) using (
                        var output =
                            new FileStream(Path.Combine(dir, name), FileMode.CreateNew, FileAccess.Write))
                    {
                        input.CopyTo(output);
                    }
                }
            }
            // 仅预置到驱动程序存储；由 Windows 校验目录签名，不替换键盘或其他设备的驱动。
            if (!SetupCopyOEMInf(Path.Combine(dir, "MttVDD.inf"), null, 1, 0, IntPtr.Zero, 0, IntPtr.Zero,
                                 IntPtr.Zero))
                throw new Win32Exception();
        }
        finally
        {
            foreach (string name in Files)
                File.Delete(Path.Combine(dir, name));
            Directory.Delete(dir);
        }
    }
}
