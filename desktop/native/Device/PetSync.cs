using System;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;

partial class R3
{
    byte[] savedPet;
    bool petLoaded, petDiskOk = true;
    int pendingPet;

    public void Pet(int command)
    {
        if (!HasPet || command < 1 || command > 8)
            throw new ArgumentOutOfRangeException();
        pendingPet = command;
    }

    static bool ValidPet(byte[] v)
    {
        return v != null && v.Length == 10 && v[0] < 4 && v[1] <= 100 && v[2] <= 100 && Word(v, 3) <= 700 &&
               v[5] <= 1 && Dword(v, 6) > 0 && Dword(v, 6) <= 200000000;
    }

    void SyncPet()
    {
        string file = null;
#if PROTOCOL_TEST
        file = fixtureFile;
#else
        if (Serial != null && Regex.IsMatch(Serial, @"^[a-zA-Z0-9_-]{1,64}$"))
            file = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                                "NumpadStudio3", "pet-" + Serial + ".bin");
        else
            petDiskOk = false;
#endif
        if (!petLoaded)
        {
            try
            {
                if (file != null && File.Exists(file))
                {
                    var b = File.ReadAllBytes(file);
                    if (ValidPet(b))
                        savedPet = b;
                }
            }
            catch (IOException)
            {
                petDiskOk = false;
            }
            catch (UnauthorizedAccessException)
            {
                petDiskOk = false;
            }
        }
        var now = DateTimeOffset.Now;
        byte[] q = new byte[24];
        Array.Copy(R3Protocol.TagPet, q, 6);
        q[6] = (byte)pendingPet;
        uint stamp = (uint)((now.UtcTicks - 621355968000000000L) / TimeSpan.TicksPerMinute);
        Array.Copy(BitConverter.GetBytes(stamp), 0, q, 7, 4);
        Array.Copy(BitConverter.GetBytes((ushort)(now.Hour * 60 + now.Minute)), 0, q, 11, 2);
        q[13] = (byte)now.Second;
        if (savedPet != null)
        {
            q[6] |= 128;
            Array.Copy(savedPet, 0, q, 14, 10);
        }
        var reply = Ask(R3Protocol.CmdPet, q).Skip(7).Take(10).ToArray();
        if (!ValidPet(reply))
            throw new IOException("桌宠存档数据无效");
        petLoaded = true;
        pendingPet = 0;
        if (savedPet != null && reply.Take(6).SequenceEqual(savedPet.Take(6)) && petDiskOk)
            return;
        savedPet = reply;
        if (file == null)
            return;
        try
        {
            Directory.CreateDirectory(Path.GetDirectoryName(file));
            string tmp = file + ".new";
            File.WriteAllBytes(tmp, reply);
            if (File.Exists(file))
                File.Replace(tmp, file, null);
            else
                File.Move(tmp, file);
            petDiskOk = true;
        }
        catch (IOException)
        {
            petDiskOk = false;
        }
        catch (UnauthorizedAccessException)
        {
            petDiskOk = false;
        }
    }
}
