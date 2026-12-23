using System;
using System.ComponentModel;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;

// 驱动读取默认目录下的 option.txt，第一项为首选模式。独占新目录；不接管既有配置。
internal sealed class MonitorModes : IDisposable
{
    internal const string Folder = @"C:\VirtualDisplayDriver";
    const string FileName = Folder + @"\option.txt";
    const string Modes = "1\r\n720,960,60\r\n960,1280,60\r\n800,600,60\r\n";

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool CreateDirectory(string path, IntPtr security);

    internal MonitorModes()
    {
        if (!CreateDirectory(Folder, IntPtr.Zero))
            throw new Win32Exception();
        try
        {
            using (var stream = new FileStream(FileName, FileMode.CreateNew, FileAccess.Write, FileShare.None))
            {
                byte[] bytes = Encoding.ASCII.GetBytes(Modes);
                stream.Write(bytes, 0, bytes.Length);
            }
        }
        catch
        {
            Dispose();
            throw;
        }
    }

    public void Dispose()
    {
        // 不递归，不跟随重解析点；内容变化或有外部文件时保留现场。
        try
        {
            if ((File.GetAttributes(Folder) & FileAttributes.ReparsePoint) != 0)
                return;
            if (File.Exists(FileName))
            {
                var file = new FileInfo(FileName);
                if ((file.Attributes & FileAttributes.ReparsePoint) != 0 || file.Length != Modes.Length ||
                    File.ReadAllText(FileName) != Modes)
                    return;
                File.Delete(FileName);
            }
            Directory.Delete(Folder, false);
        }
        catch (IOException)
        {
        }
        catch (UnauthorizedAccessException)
        {
        }
    }
}
