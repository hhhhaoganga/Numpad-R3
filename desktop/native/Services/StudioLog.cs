using System;
using System.IO;
using System.Text;

// 只记固定阶段、错误类型和版本，不收集序列号、按键、报文、桌宠存档或指标。
internal static class StudioLog
{
    static readonly object gate = new object();
    static string previous;

    public static void Record(string stage, string code)
    {
        lock (gate)
        {
            string item = stage + " " + code;
            if (item == previous)
                return;
            try
            {
                string dir =
                    Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                                 "NumpadStudio3", "logs");
                Directory.CreateDirectory(dir);
                string name = Path.Combine(dir, "studio.log");
                if (File.Exists(name) && new FileInfo(name).Length >= 524288)
                {
                    File.Delete(name + ".1");
                    File.Move(name, name + ".1");
                }
                File.AppendAllText(name, DateTime.UtcNow.ToString("o") + " " + item + Environment.NewLine,
                                   Encoding.UTF8);
                previous = item;
            }
            catch (IOException)
            {
            }
            catch (UnauthorizedAccessException)
            {
            }
        }
    }
}
