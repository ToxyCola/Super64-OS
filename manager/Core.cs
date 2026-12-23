// Super64 Manager: everything that is not a window.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;

namespace Super64Manager
{
    public enum GameSystem { N64, NES, SNES, GB, GBC, Homebrew }
    public enum ArtKind { Box, Cart }

    /// <summary>A long job's way of reporting back and being stopped.</summary>
    public class Job
    {
        public Action<string, double> OnProgress = delegate { };
        public volatile bool Cancelled;
        public readonly List<string> Problems = new List<string>();
        public void Report(string text, double fraction) { Check(); OnProgress(text, fraction); }
        public void Check() { if (Cancelled) throw new OperationCanceledException(); }
    }

    public static class Crc32
    {
        static readonly uint[] table = Build();
        static uint[] Build()
        {
            var t = new uint[256];
            for (uint i = 0; i < 256; i++)
            {
                uint c = i;
                for (int k = 0; k < 8; k++) c = (c & 1) != 0 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
                t[i] = c;
            }
            return t;
        }
        public static uint Of(byte[] data, int offset, int count)
        {
            uint c = 0xFFFFFFFF;
            for (int i = offset; i < offset + count; i++) c = table[(c ^ data[i]) & 0xFF] ^ (c >> 8);
            return ~c;
        }
    }

    /// <summary>A game file turned into the form the cart likes best.</summary>
    public class Rom
    {
        public GameSystem System;
        public string Name;         // file name without extension
        public byte[] Data;         // .z64 byte order, no copier header
        public string Serial;       // N64 game code such as NSME, or null
        public uint Crc;            // over the game itself, the way No-Intro counts it

        public string Extension { get { return System == GameSystem.NES ? ".nes" : System == GameSystem.SNES ? ".sfc" : System == GameSystem.GB ? ".gb" : System == GameSystem.GBC ? ".gbc" : ".z64"; } }

        public static readonly string[] Extensions = { ".z64", ".n64", ".v64", ".rom", ".bin", ".nes", ".sfc", ".smc", ".gb", ".gbc" };
        public const long MaxSize = 64L * 1024 * 1024;

        public static bool LooksLikeGame(string path)
        {
            return Extensions.Contains(Path.GetExtension(path).ToLowerInvariant());
        }

        /// <summary>Byte order of an N64 ROM: 0 = .z64, 1 = .v64, 3 = .n64, -1 = not an N64 ROM.</summary>
        public static int N64Swap(byte[] h)
        {
            if (h.Length < 0x40) return -1;
            if (h[0] == 0x80) return 0;
            if (h[1] == 0x80) return 1;
            if (h[3] == 0x80) return 3;
            return -1;
        }

        /// <summary>This menu, or the one it is based on. The firmware leaves these out of its lists too.</summary>
        public static bool IsMenu(byte[] h, int swap)
        {
            string title = new string(Enumerable.Range(0x20, 20).Select(i => (char)h[i ^ swap]).ToArray());
            return title.StartsWith("Super64 Menu", StringComparison.OrdinalIgnoreCase) || title.StartsWith("N64FlashcartMenu", StringComparison.OrdinalIgnoreCase);
        }

        /// <summary>Same rules as the firmware's library_classify_n64(), so both agree on the tab.</summary>
        public static GameSystem ClassifyN64(byte[] h, int swap, out string serial)
        {
            var code = new char[4];
            for (int i = 0; i < 4; i++) code[i] = (char)h[(0x3B + i) ^ swap];
            Func<char, bool> upper = c => c >= 'A' && c <= 'Z';
            Func<char, bool> id = c => upper(c) || (c >= '0' && c <= '9');
            bool retail = "NCDEZ".IndexOf(code[0]) >= 0 && id(code[1]) && id(code[2]) && upper(code[3])
                          && !(code[1] == 'E' && code[2] == 'D');
            serial = retail ? new string(code) : null;
            return retail ? GameSystem.N64 : GameSystem.Homebrew;
        }

        /// <summary>The check the console itself makes at power-on; the firmware uses it too.</summary>
        public static bool IsGameBoy(byte[] h)
        {
            if (h.Length < 0x150) return false;
            byte sum = 0;
            for (int i = 0x134; i < 0x14D; i++) sum = unchecked((byte)(sum - h[i] - 1));
            return sum == h[0x14D];
        }

        /// <summary>Returns null when the bytes are not a game this cart can use.</summary>
        public static Rom Read(string fileName, byte[] raw)
        {
            string ext = Path.GetExtension(fileName).ToLowerInvariant();
            var rom = new Rom { Name = Path.GetFileNameWithoutExtension(fileName) };

            if (ext == ".nes")
            {
                if (raw.Length < 16 + 8192 || raw[0] != 'N' || raw[1] != 'E' || raw[2] != 'S' || raw[3] != 0x1A) return null;
                rom.System = GameSystem.NES;
                rom.Data = raw;
                rom.Crc = Crc32.Of(raw, 16, raw.Length - 16);
                return rom;
            }
            if (ext == ".sfc" || ext == ".smc")
            {
                int extra = raw.Length % 1024;
                if (raw.Length < 32768 || (extra != 0 && extra != 512)) return null;
                rom.System = GameSystem.SNES;
                rom.Data = extra == 512 ? raw.Skip(512).ToArray() : raw;
                rom.Crc = Crc32.Of(rom.Data, 0, rom.Data.Length);
                return rom;
            }

            if (ext == ".gb" || ext == ".gbc")
            {
                if (raw.Length < 16384 || !IsGameBoy(raw)) return null;
                rom.System = ext == ".gb" ? GameSystem.GB : GameSystem.GBC;
                rom.Data = raw;
                rom.Crc = Crc32.Of(raw, 0, raw.Length);
                return rom;
            }

            int swap = N64Swap(raw);
            if (swap < 0 || raw.Length < 8192 || IsMenu(raw, swap)) return null;
            rom.System = ClassifyN64(raw, swap, out rom.Serial);
            if (swap != 0)
            {
                int length = (raw.Length + 3) & ~3;
                var fixedUp = new byte[length];
                for (int i = 0; i < raw.Length; i++) fixedUp[i ^ swap] = raw[i];
                raw = fixedUp;
            }
            rom.Data = raw;
            rom.Crc = Crc32.Of(raw, 0, raw.Length);
            return rom;
        }

        /// <summary>Every game in a file: itself, or the ones inside a .zip.</summary>
        public static IEnumerable<Rom> Open(string path)
        {
            if (Path.GetExtension(path).ToLowerInvariant() == ".zip")
            {
                using (var zip = ZipFile.OpenRead(path))
                {
                    foreach (var entry in zip.Entries)
                    {
                        if (!LooksLikeGame(entry.Name) || entry.Length > MaxSize + 512) continue;
                        byte[] data;
                        using (var s = entry.Open())
                        using (var m = new MemoryStream()) { s.CopyTo(m); data = m.ToArray(); }
                        var rom = Read(entry.Name, data);
                        if (rom != null) yield return rom;
                    }
                }
            }
            else if (LooksLikeGame(path) && new FileInfo(path).Length <= MaxSize + 512)
            {
                var rom = Read(Path.GetFileName(path), File.ReadAllBytes(path));
                if (rom != null) yield return rom;
            }
        }
    }

    /// <summary>Downloads, with a copy kept on this PC.</summary>
    public static class Web
    {
        public static readonly string CacheFolder = Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Super64Manager");

        static Web()
        {
            ServicePointManager.SecurityProtocol |= SecurityProtocolType.Tls12;
            ServicePointManager.DefaultConnectionLimit = 6;
        }

        /// <summary>Null when the server says the file does not exist; throws when it cannot be reached.</summary>
        public static byte[] Get(string url)
        {
            for (int attempt = 0; ; attempt++)
            {
                try
                {
                    var request = (HttpWebRequest)WebRequest.Create(url);
                    request.UserAgent = "Super64Manager/1.3.0";
                    request.Timeout = 30000;
                    request.ReadWriteTimeout = 30000;
                    using (var response = request.GetResponse())
                    using (var stream = response.GetResponseStream())
                    using (var memory = new MemoryStream())
                    {
                        stream.CopyTo(memory);
                        return memory.ToArray();
                    }
                }
                catch (WebException e)
                {
                    var http = e.Response as HttpWebResponse;
                    if (http != null && ((int)http.StatusCode == 404 || (int)http.StatusCode == 403)) return null;
                    if (attempt >= 2) throw;
                    Thread.Sleep(800 * (attempt + 1));
                }
            }
        }

        public static byte[] GetCached(string url, string name, int maxDays)
        {
            string path = Path.Combine(CacheFolder, name);
            if (File.Exists(path) && (DateTime.UtcNow - File.GetLastWriteTimeUtc(path)).TotalDays < maxDays)
                return File.ReadAllBytes(path);
            byte[] data = null;
            try { data = Get(url); }
            catch (WebException) { if (!File.Exists(path)) throw; }
            if (data == null) return File.Exists(path) ? File.ReadAllBytes(path) : null;
            Directory.CreateDirectory(CacheFolder);
            File.WriteAllBytes(path + ".part", data);
            if (File.Exists(path)) File.Delete(path);
            File.Move(path + ".part", path);
            return data;
        }
    }

    /// <summary>Game names, from the No-Intro lists that RetroArch publishes.</summary>
    public class NameDatabase
    {
        const string DatUrl = "https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/no-intro/";
        public static string Folder(GameSystem s)
        {
            return s == GameSystem.NES ? "Nintendo - Nintendo Entertainment System"
                 : s == GameSystem.SNES ? "Nintendo - Super Nintendo Entertainment System"
                 : s == GameSystem.GB ? "Nintendo - Game Boy" : s == GameSystem.GBC ? "Nintendo - Game Boy Color" : "Nintendo - Nintendo 64";
        }

        readonly Dictionary<uint, string> byCrc = new Dictionary<uint, string>();
        readonly Dictionary<string, List<string>> bySerial = new Dictionary<string, List<string>>();
        readonly Dictionary<string, List<string>> byTitle = new Dictionary<string, List<string>>();
        static readonly Dictionary<GameSystem, NameDatabase> loaded = new Dictionary<GameSystem, NameDatabase>();

        /// <summary>Null when there is no copy on this PC and it cannot be downloaded.</summary>
        public static NameDatabase For(GameSystem system)
        {
            if (system == GameSystem.Homebrew) system = GameSystem.N64;
            lock (loaded)
            {
                NameDatabase db;
                if (loaded.TryGetValue(system, out db)) return db;
                string file = Folder(system) + ".dat";
                byte[] data;
                try { data = Web.GetCached(DatUrl + Uri.EscapeDataString(file), system + ".dat", 30); }
                catch (WebException) { return null; }
                if (data == null) return null;
                return loaded[system] = new NameDatabase(Encoding.UTF8.GetString(data));
            }
        }

        public NameDatabase(string dat)
        {
            string name = null;
            foreach (string raw in dat.Split('\n'))
            {
                string line = raw.Trim();
                if (line == "game (") { name = null; }
                else if (line.StartsWith("name \"") && name == null && line.EndsWith("\"")) { name = line.Substring(6, line.Length - 7); }
                else if (line.StartsWith("rom (") && name != null)
                {
                    var crc = Regex.Match(line, @" crc ([0-9A-Fa-f]{8})");
                    if (crc.Success)
                    {
                        uint value = Convert.ToUInt32(crc.Groups[1].Value, 16);
                        if (!byCrc.ContainsKey(value)) byCrc[value] = name;
                    }
                    var serial = Regex.Match(line, "serial \"([^\"]+)\"");
                    if (serial.Success) Add(bySerial, serial.Groups[1].Value, name);
                    Add(byTitle, Titles.Key(name), name);
                }
            }
        }

        static void Add(Dictionary<string, List<string>> map, string key, string name)
        {
            if (key.Length == 0) return;
            List<string> list;
            if (!map.TryGetValue(key, out list)) map[key] = list = new List<string>();
            if (!list.Contains(name)) list.Add(name);
        }

        public string ByCrc(uint crc) { string n; return byCrc.TryGetValue(crc, out n) ? n : null; }
        public List<string> BySerial(string s) { List<string> l; return s != null && bySerial.TryGetValue(s, out l) ? l : new List<string>(); }
        public List<string> ByTitle(string name) { List<string> l; return byTitle.TryGetValue(Titles.Key(name), out l) ? l : new List<string>(); }
        public int Count { get { return byCrc.Count; } }
    }

    public static class Titles
    {
        /// <summary>"Legend of Zelda, The - Majora's Mask (USA)" and "The Legend of Zelda: Majora's Mask" give the same key.</summary>
        public static string Key(string name)
        {
            string s = Regex.Replace(name, @"[\(\[].*?[\)\]]", " ");
            s = Regex.Replace(s, @", (The|A|An|Le|La|Les|Die|Der|Das)\b", " ", RegexOptions.IgnoreCase);
            s = Regex.Replace(s.Trim(), @"^(The|A|An)\s+", "", RegexOptions.IgnoreCase);
            s = s.Replace("&", " and ").Normalize(NormalizationForm.FormD).ToLowerInvariant();
            return new string(s.Where(c => (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')).ToArray());
        }

        /// <summary>U, E, J, W or - for unknown, from tags such as (USA) or (E).</summary>
        public static char Region(string name)
        {
            foreach (Match m in Regex.Matches(name, @"\(([^\)]*)\)"))
            {
                string t = m.Groups[1].Value;
                if (Regex.IsMatch(t, @"\b(USA|Canada)\b") || t == "U") return 'U';
                if (Regex.IsMatch(t, @"\b(World)\b") || t == "W" || t == "JU" || t == "JUE" || t == "UE") return 'W';
                if (Regex.IsMatch(t, @"\b(Europe|Germany|France|Italy|Spain|Australia|Netherlands|Sweden|Scandinavia|United Kingdom)\b") || t == "E") return 'E';
                if (Regex.IsMatch(t, @"\b(Japan)\b") || t == "J") return 'J';
            }
            return '-';
        }

        public static string RegionText(char r)
        {
            return r == 'U' ? "USA" : r == 'E' ? "Europe" : r == 'J' ? "Japan" : r == 'W' ? "World" : "";
        }

        /// <summary>Lower is a better match for a game from region <paramref name="want"/>.</summary>
        public static int RegionRank(char have, char want)
        {
            if (have == want) return 0;
            int i = "UWE-OJ".IndexOf(have);
            return i < 0 ? 9 : i + 1;
        }

        public static string SafeFileName(string name)
        {
            foreach (char c in Path.GetInvalidFileNameChars().Union("<>:\"/\\|?*")) name = name.Replace(c, '_');
            name = name.Trim().TrimEnd('.');
            return name.Length > 120 ? name.Substring(0, 120).TrimEnd() : name;
        }
    }

    /// <summary>Finds pictures online and turns them into the firmware's format.</summary>
    public static class Art
    {
        public const int Size = 160;
        static readonly Color Paper = Color.FromArgb(0xF4, 0xF5, 0xF7);  // the menu's background

        class CartEntry { public List<string> Files = new List<string>(); }
        static Dictionary<string, CartEntry> carts;
        static Dictionary<uint, int> labelIndex;
        static byte[] labels;

        static readonly object gate = new object();

        static void LoadCarts()
        {
            lock (gate)
            {
                if (carts != null) return;
                var map = new Dictionary<string, CartEntry>();
                using (var gz = new GZipStream(Resources.Open("carts.gz"), CompressionMode.Decompress))
                using (var reader = new StreamReader(gz, Encoding.UTF8))
                {
                    string line;
                    while ((line = reader.ReadLine()) != null)
                    {
                        var part = line.Split('\t');
                        foreach (string name in part[1].Split('|'))
                        {
                            string key = part[0] + ":" + Titles.Key(name);
                            CartEntry e;
                            if (!map.TryGetValue(key, out e)) map[key] = e = new CartEntry();
                            e.Files.AddRange(part[2].Split('|').Where(f => !e.Files.Contains(f)));
                        }
                    }
                }
                carts = map;
            }
        }

        /// <summary>
        /// Names to look a game up under, best first. The checksum is exact; the title covers
        /// games already on the card; the game code is the last resort for renamed files.
        /// </summary>
        public static List<string> CandidateNames(GameSystem system, string fileName, uint? crc, string serial)
        {
            var names = new List<string>();
            var db = NameDatabase.For(system);
            char region = Titles.Region(fileName);
            if (db != null)
            {
                string exact = crc.HasValue ? db.ByCrc(crc.Value) : null;
                if (exact != null) { names.Add(exact); region = Titles.Region(exact); }
                char want = region == '-' ? 'U' : region;
                names.AddRange(db.ByTitle(exact ?? fileName).OrderBy(n => Titles.RegionRank(Titles.Region(n), want)).ThenBy(n => n.Length));
                if (exact == null && serial != null && names.Count == 0) names.AddRange(db.BySerial(serial).OrderBy(n => n.Length));
                // Same game, other regions: titles found through the code.
                if (names.Count > 0) names.AddRange(db.ByTitle(names[0]));
            }
            if (names.Count == 0 && Shelves(system).Length > 1)
            {
                var other = NameDatabase.For(Shelves(system)[1]);
                string exact = other != null && crc.HasValue ? other.ByCrc(crc.Value) : null;
                if (exact != null) names.Add(exact);
                if (other != null) names.AddRange(other.ByTitle(exact ?? fileName).OrderBy(n => Titles.RegionRank(Titles.Region(n), region == '-' ? 'U' : region)).ThenBy(n => n.Length));
            }
            names.Add(fileName);
            return names.Distinct().ToList();
        }

        static bool IsImage(byte[] d)
        {
            return d != null && d.Length > 100 && ((d[0] == 0x89 && d[1] == 0x50) || (d[0] == 0xFF && d[1] == 0xD8));
        }

        /// <summary>Many games work on both Game Boys and are listed under either one, so look in both.</summary>
        static GameSystem[] Shelves(GameSystem s)
        {
            return s == GameSystem.GB ? new[] { GameSystem.GB, GameSystem.GBC }
                 : s == GameSystem.GBC ? new[] { GameSystem.GBC, GameSystem.GB } : new[] { s };
        }

        static byte[] BoxArt(GameSystem system, IEnumerable<string> names)
        {
            string folder = NameDatabase.Folder(system);
            string repo = "https://raw.githubusercontent.com/libretro-thumbnails/" + folder.Replace(' ', '_') + "/master/Named_Boxarts/";
            foreach (string name in names.Take(8))
            {
                string file = Regex.Replace(name, "[&*/:`<>?\\\\|\"]", "_") + ".png";
                for (int hop = 0; hop < 3; hop++)
                {
                    byte[] data = Web.Get(repo + Uri.EscapeDataString(file));
                    if (IsImage(data)) return data;
                    // Shared pictures are links: the "file" is then just the name of the real one.
                    if (data == null || data.Length == 0 || data.Length > 300) break;
                    file = Path.GetFileName(Encoding.UTF8.GetString(data).Trim());
                    if (!file.EndsWith(".png")) break;
                }
            }
            return null;
        }

        static byte[] CartArt(GameSystem system, IList<string> names)
        {
            LoadCarts();
            string prefix = system == GameSystem.NES ? "nes:" : system == GameSystem.SNES ? "snes:" : system == GameSystem.GB ? "gb:" : system == GameSystem.GBC ? "gbc:" : "n64:";
            char want = Titles.Region(names[0]);
            if (want == '-') want = 'U';
            foreach (string key in names.Select(Titles.Key).Distinct())
            {
                CartEntry entry;
                if (key.Length == 0 || !carts.TryGetValue(prefix + key, out entry)) continue;
                foreach (string f in entry.Files.OrderBy(x => Titles.RegionRank(x[0], want)).Take(4))
                {
                    byte[] data = Web.Get("https://images.launchbox-app.com/" + f.Substring(1));
                    if (IsImage(data)) return data;
                }
            }
            return null;
        }

        /// <summary>N64 only: flat label scans, found by a checksum of the first 8 KiB.</summary>
        static Bitmap N64Label(byte[] first8K)
        {
            lock (gate)
            {
                if (labels == null)
                {
                    labels = Web.GetCached("https://github.com/retrogamecorps/Analogue-3D-Images/releases/download/v1.0/labels.db", "n64labels.db", 3650) ?? new byte[0];
                    labelIndex = new Dictionary<uint, int>();
                    for (int i = 0, o = 0x100; o + 4 <= Math.Min(labels.Length, 0x4100); i++, o += 4)
                    {
                        uint id = BitConverter.ToUInt32(labels, o);
                        if (id == 0xFFFFFFFF) break;
                        labelIndex[id] = i;
                    }
                }
                int slot;
                if (!labelIndex.TryGetValue(Crc32.Of(first8K, 0, 8192), out slot)) return null;
                int start = 0x4100 + slot * 25600;
                if (start + 74 * 86 * 4 > labels.Length) return null;
                var bmp = new Bitmap(74, 86, PixelFormat.Format32bppArgb);
                var bits = bmp.LockBits(new Rectangle(0, 0, 74, 86), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
                for (int y = 0; y < 86; y++) Marshal.Copy(labels, start + y * 74 * 4, bits.Scan0 + y * bits.Stride, 74 * 4);
                bmp.UnlockBits(bits);
                return bmp;
            }
        }

        public static Bitmap Find(ArtKind kind, GameSystem system, IList<string> names, byte[] first8K)
        {
            foreach (var shelf in Shelves(system))
            {
                byte[] data = kind == ArtKind.Box ? BoxArt(shelf, names) : CartArt(shelf, names);
                if (data != null) return Load(data);
            }
            if (kind == ArtKind.Cart && first8K != null && first8K.Length >= 8192) return N64Label(first8K);
            return null;
        }

        public static Bitmap Load(byte[] data)
        {
            using (var m = new MemoryStream(data))
            using (var image = Image.FromStream(m)) return new Bitmap(image);
        }

        /// <summary>The part that is not see-through, so carts fill the space they get.</summary>
        static Rectangle Visible(Bitmap b)
        {
            int left = b.Width, top = b.Height, right = -1, bottom = -1;
            var bits = b.LockBits(new Rectangle(0, 0, b.Width, b.Height), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
            var row = new byte[b.Width * 4];
            for (int y = 0; y < b.Height; y++)
            {
                Marshal.Copy(bits.Scan0 + y * bits.Stride, row, 0, row.Length);
                for (int x = 0; x < b.Width; x++)
                {
                    if (row[x * 4 + 3] < 24) continue;
                    if (x < left) left = x;
                    if (x > right) right = x;
                    if (y < top) top = y;
                    bottom = y;
                }
            }
            b.UnlockBits(bits);
            return right < left ? new Rectangle(0, 0, b.Width, b.Height) : Rectangle.FromLTRB(left, top, right + 1, bottom + 1);
        }

        /// <summary>Shrink to fit and pack as the firmware's S64A picture.</summary>
        public static byte[] Pack(Bitmap source)
        {
            var area = Visible(source);
            double scale = Math.Min((double)Size / area.Width, (double)Size / area.Height);
            int w = Math.Max(4, Math.Min(Size, (int)Math.Round(area.Width * scale / 4) * 4));
            int h = Math.Max(4, Math.Min(Size, (int)Math.Round(area.Height * scale)));

            // Halve big pictures first; one large step skips pixels and looks rough.
            Bitmap work = source;
            while (area.Width > w * 4 && area.Height > h * 4)
            {
                var half = Draw(work, area, area.Width / 2, area.Height / 2, Color.Transparent);
                if (work != source) work.Dispose();
                work = half;
                area = new Rectangle(0, 0, half.Width, half.Height);
            }
            using (var small = Draw(work, area, w, h, Paper))
            {
                if (work != source) work.Dispose();
                var bits = small.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
                var row = new byte[w * 4];
                var result = new byte[16 + w * h * 2];
                Encoding.ASCII.GetBytes("S64A").CopyTo(result, 0);
                result[4] = (byte)(w >> 8); result[5] = (byte)w; result[6] = (byte)(h >> 8); result[7] = (byte)h;
                int o = 16;
                int[] dither = { 0, 4, 1, 5, 6, 2, 7, 3 };
                for (int y = 0; y < h; y++)
                {
                    Marshal.Copy(bits.Scan0 + y * bits.Stride, row, 0, row.Length);
                    for (int x = 0; x < w; x++)
                    {
                        // Leave the background alone so it blends into the menu's own.
                        bool paper = row[x * 4] == Paper.B && row[x * 4 + 1] == Paper.G && row[x * 4 + 2] == Paper.R;
                        int d = paper ? 0 : dither[(x & 3) + (y & 1) * 4];
                        int r = Math.Min(255, row[x * 4 + 2] + d) >> 3, g = Math.Min(255, row[x * 4 + 1] + d) >> 3, b = Math.Min(255, row[x * 4] + d) >> 3;
                        int p = (r << 11) | (g << 6) | (b << 1) | 1;
                        result[o++] = (byte)(p >> 8);
                        result[o++] = (byte)p;
                    }
                }
                small.UnlockBits(bits);
                return result;
            }
        }

        static Bitmap Draw(Bitmap from, Rectangle area, int w, int h, Color back)
        {
            var to = new Bitmap(w, h, PixelFormat.Format32bppArgb);
            using (var g = Graphics.FromImage(to))
            using (var wrap = new ImageAttributes())
            {
                g.Clear(back);
                g.InterpolationMode = InterpolationMode.HighQualityBicubic;
                g.PixelOffsetMode = PixelOffsetMode.HighQuality;
                wrap.SetWrapMode(WrapMode.TileFlipXY);
                g.DrawImage(from, new Rectangle(0, 0, w, h), area.X, area.Y, area.Width, area.Height, GraphicsUnit.Pixel, wrap);
            }
            return to;
        }

        public static Bitmap Unpack(byte[] d)
        {
            if (d.Length < 16 || Encoding.ASCII.GetString(d, 0, 4) != "S64A") return null;
            int w = (d[4] << 8) | d[5], h = (d[6] << 8) | d[7];
            if (w < 1 || h < 1 || w > Size || h > Size || d.Length < 16 + w * h * 2) return null;
            var b = new Bitmap(w, h, PixelFormat.Format24bppRgb);
            for (int y = 0, o = 16; y < h; y++)
                for (int x = 0; x < w; x++, o += 2)
                {
                    int p = (d[o] << 8) | d[o + 1];
                    Func<int, int> up = v => (v << 3) | (v >> 2);
                    b.SetPixel(x, y, Color.FromArgb(up((p >> 11) & 31), up((p >> 6) & 31), up((p >> 1) & 31)));
                }
            return b;
        }
    }

    public static class Resources
    {
        public static Stream Open(string name)
        {
            return Assembly.GetExecutingAssembly().GetManifestResourceStream(name);
        }
    }

    /// <summary>A game that is on the card.</summary>
    public class CardGame
    {
        public string Path;
        public GameSystem System;
        public long Size;
        public string Serial;
        public bool HasBox, HasCart, HasSave;
        public int Cheats;
        public string Name { get { return global::System.IO.Path.GetFileNameWithoutExtension(Path); } }
    }

    public class Card
    {
        public const string FirmwareFile = "ED64P/OS64P.v64";
        public readonly string Root;
        public Card(string root) { Root = root; }

        static readonly string[] skipAtRoot = { "menu", "ED64", "ED64P", "System Volume Information", "$RECYCLE.BIN" };

        string At(params string[] parts) { return parts.Aggregate(Root, Path.Combine); }

        public long FreeSpace
        {
            get
            {
                try { return new DriveInfo(Path.GetPathRoot(Path.GetFullPath(Root))).AvailableFreeSpace; }
                catch (Exception) { return long.MaxValue; }
            }
        }

        // ---- games

        IEnumerable<string> Walk(string folder, int depth)
        {
            string[] files, folders;
            try { files = Directory.GetFiles(folder); folders = Directory.GetDirectories(folder); }
            catch (UnauthorizedAccessException) { yield break; }
            foreach (string f in files) if (!Path.GetFileName(f).StartsWith(".")) yield return f;
            if (depth >= 8) yield break;
            foreach (string d in folders)
            {
                string name = Path.GetFileName(d);
                if (name.StartsWith(".") || name.Equals("saves", StringComparison.OrdinalIgnoreCase)) continue;
                if (depth == 0 && skipAtRoot.Contains(name, StringComparer.OrdinalIgnoreCase)) continue;
                foreach (string f in Walk(d, depth + 1)) yield return f;
            }
        }

        public List<CardGame> Games(Job job)
        {
            var list = new List<CardGame>();
            foreach (string path in Walk(Root, 0))
            {
                job.Check();
                if (!Rom.LooksLikeGame(path)) continue;
                try
                {
                    var g = Describe(path);
                    if (g != null) list.Add(g);
                }
                catch (IOException e) { job.Problems.Add(Path.GetFileName(path) + ": " + e.Message); }
            }
            return list;
        }

        public static byte[] Head(string path, int count)
        {
            using (var f = File.OpenRead(path))
            {
                var b = new byte[(int)Math.Min(count, f.Length)];
                int n = 0, r;
                while (n < b.Length && (r = f.Read(b, n, b.Length - n)) > 0) n += r;
                return b;
            }
        }

        public CardGame Describe(string path)
        {
            var g = new CardGame { Path = path, Size = new FileInfo(path).Length };
            string ext = Path.GetExtension(path).ToLowerInvariant();
            if (ext == ".nes")
            {
                var h = Head(path, 4);
                if (h.Length < 4 || h[0] != 'N' || h[1] != 'E' || h[2] != 'S') return null;
                g.System = GameSystem.NES;
            }
            else if (ext == ".sfc" || ext == ".smc") g.System = GameSystem.SNES;
            else if (ext == ".gb" || ext == ".gbc")
            {
                if (!Rom.IsGameBoy(Head(path, 0x150))) return null;
                g.System = ext == ".gb" ? GameSystem.GB : GameSystem.GBC;
            }
            else
            {
                var h = Head(path, 0x40);
                int swap = Rom.N64Swap(h);
                if (swap < 0 || Rom.IsMenu(h, swap)) return null;
                g.System = Rom.ClassifyN64(h, swap, out g.Serial);
            }
            g.HasBox = File.Exists(ArtPath(path, ArtKind.Box));
            g.HasCart = File.Exists(ArtPath(path, ArtKind.Cart));
            g.HasSave = File.Exists(SavePath(path));
            g.Cheats = CheatFile.Count(path);
            return g;
        }

        public static string SavePath(string game)
        {
            return Path.Combine(Path.GetDirectoryName(game), "saves", Path.GetFileNameWithoutExtension(game) + ".sav");
        }

        /// <summary>Must match hash_name() in the firmware's art.c.</summary>
        public static uint NameHash(string path)
        {
            uint hash = 0x811C9DC5;
            foreach (byte raw in Encoding.UTF8.GetBytes(Path.GetFileName(path)))
            {
                byte b = raw >= 'A' && raw <= 'Z' ? (byte)(raw + 32) : raw;
                hash = unchecked((hash ^ b) * 0x01000193);
            }
            return hash;
        }

        public string ArtPath(string game, ArtKind kind)
        {
            string hash = NameHash(game).ToString("X8");
            return At("menu", "art", kind == ArtKind.Box ? "box" : "cart", hash.Substring(0, 1), hash + ".IMG");
        }

        public static void WriteSafely(string path, byte[] data)
        {
            Directory.CreateDirectory(Path.GetDirectoryName(path));
            string part = path + ".part";
            try
            {
                using (var f = new FileStream(part, FileMode.Create, FileAccess.Write, FileShare.None, 1 << 20))
                {
                    f.Write(data, 0, data.Length);
                    f.Flush(true);
                }
                if (File.Exists(path)) File.Delete(path);
                File.Move(part, path);
            }
            catch
            {
                try { File.Delete(part); } catch (IOException) { }
                throw;
            }
        }

        public void SetArt(string game, ArtKind kind, Bitmap picture) { WriteSafely(ArtPath(game, kind), Art.Pack(picture)); }

        /// <summary>Where a game goes, using its official name when it is a known one.</summary>
        public string Destination(Rom rom, bool officialNames)
        {
            string name = rom.Name;
            if (officialNames)
            {
                var db = NameDatabase.For(rom.System);
                name = (db == null ? null : db.ByCrc(rom.Crc)) ?? name;
            }
            return At(rom.System.ToString(), Titles.SafeFileName(name) + rom.Extension);
        }

        public class AddResult { public int Added, Skipped, Failed; public List<string> Paths = new List<string>(); }

        public AddResult Add(IList<string> files, bool officialNames, bool withArt, bool withCheats, Job job)
        {
            var result = new AddResult();
            for (int i = 0; i < files.Count; i++)
            {
                double at = (double)i / files.Count, step = 1.0 / files.Count;
                string label = Path.GetFileName(files[i]);
                job.Report("Reading " + label, at);
                int found = 0;
                try
                {
                    foreach (var rom in Rom.Open(files[i]))
                    {
                        found++;
                        job.Check();
                        string target = Destination(rom, officialNames);
                        if (File.Exists(target) && new FileInfo(target).Length == rom.Data.Length) result.Skipped++;
                        else
                        {
                            if (FreeSpace < rom.Data.Length + (1 << 20)) throw new IOException("The card is full.");
                            job.Report("Copying " + Path.GetFileNameWithoutExtension(target), at + step * 0.3);
                            WriteSafely(target, rom.Data);
                            result.Added++;
                        }
                        result.Paths.Add(target);
                        if (withArt)
                        {
                            job.Report("Finding art for " + Path.GetFileNameWithoutExtension(target), at + step * 0.7);
                            FetchArt(target, rom.System, rom.Crc, rom.Serial, rom.Data, false, job);
                        }
                        if (withCheats && !File.Exists(CheatFile.PathFor(target)))
                        {
                            job.Report("Finding cheats for " + Path.GetFileNameWithoutExtension(target), at + step * 0.9);
                            try { Cheats.Fetch(Describe(target), job); }
                            catch (WebException e) { job.Problems.Add(Path.GetFileNameWithoutExtension(target) + ": no cheats, no connection (" + e.Message + ")"); }
                        }
                    }
                    if (found == 0)
                    {
                        result.Failed++;
                        job.Problems.Add(label + ": not a game this cart can play");
                    }
                }
                catch (OperationCanceledException) { throw; }
                catch (Exception e)
                {
                    result.Failed++;
                    job.Problems.Add(label + ": " + e.Message);
                    if (e.Message == "The card is full.") break;
                }
            }
            return result;
        }

        /// <summary>Returns how many pictures were added. Games without any online are normal, not errors.</summary>
        public int FetchArt(string game, GameSystem system, uint? crc, string serial, byte[] data, bool replace, Job job)
        {
            int added = 0;
            List<string> names = null;
            foreach (ArtKind kind in new[] { ArtKind.Box, ArtKind.Cart })
            {
                if (!replace && File.Exists(ArtPath(game, kind))) continue;
                job.Check();
                try
                {
                    if (names == null) names = Art.CandidateNames(system, Path.GetFileNameWithoutExtension(game), crc, serial);
                    using (var picture = Art.Find(kind, system, names, system == GameSystem.N64 ? data : null))
                    {
                        if (picture == null) continue;
                        SetArt(game, kind, picture);
                        added++;
                    }
                }
                catch (WebException e) { job.Problems.Add(Path.GetFileNameWithoutExtension(game) + ": no connection (" + e.Message + ")"); return added; }
                catch (ArgumentException) { job.Problems.Add(Path.GetFileNameWithoutExtension(game) + ": the picture was damaged"); }
            }
            return added;
        }

        public int FetchArt(IList<CardGame> games, bool replace, Job job)
        {
            int added = 0;
            for (int i = 0; i < games.Count; i++)
            {
                var g = games[i];
                job.Report("Finding art for " + g.Name, (double)i / games.Count);
                try
                {
                    // Names usually settle it. Only read a whole file off the card when they do not.
                    byte[] head = null;
                    uint? crc = null;
                    var db = NameDatabase.For(g.System);
                    bool known = db != null && db.ByTitle(g.Name).Count > 0;
                    if (g.System == GameSystem.N64 || (!known && g.System != GameSystem.Homebrew))
                    {
                        var rom = Rom.Read(Path.GetFileName(g.Path), known ? Head(g.Path, 8192) : File.ReadAllBytes(g.Path));
                        if (rom != null) { head = rom.Data; if (!known) crc = rom.Crc; }
                    }
                    added += FetchArt(g.Path, g.System, crc, g.Serial, head, replace, job);
                }
                catch (IOException e) { job.Problems.Add(g.Name + ": " + e.Message); }
            }
            return added;
        }

        /// <summary>Deletes games, their art and their cheats. Saves are kept.</summary>
        public void Remove(IEnumerable<CardGame> games)
        {
            foreach (var g in games)
            {
                File.Delete(g.Path);
                File.Delete(CheatFile.PathFor(g.Path));
                foreach (ArtKind kind in new[] { ArtKind.Box, ArtKind.Cart })
                    if (File.Exists(ArtPath(g.Path, kind))) File.Delete(ArtPath(g.Path, kind));
            }
        }

        // ---- firmware

        public string FirmwareVersion()
        {
            string path = At(FirmwareFile.Split('/'));
            if (!File.Exists(path)) return null;
            string title = Encoding.ASCII.GetString(Head(path, 0x40), 0x20, 20).Trim('\0', ' ');
            if (title.StartsWith("Super64 Menu")) return title.Substring(12).Trim();
            if (title.StartsWith("N64FlashcartMenu")) return "0.1";
            return "other";
        }

        /// <summary>Puts the menu and emulators on the card. A different menu is renamed, never deleted.</summary>
        public void InstallFirmware(Job job)
        {
            string target = At(FirmwareFile.Split('/'));
            if (FirmwareVersion() == "other")
            {
                string old = At("ED64P", "OS64P-old.v64");
                for (int n = 2; File.Exists(old); n++) old = At("ED64P", "OS64P-old" + n + ".v64");
                File.Move(target, old);
            }
            using (var zip = new ZipArchive(Resources.Open("firmware.zip"), ZipArchiveMode.Read))
            {
                int i = 0;
                foreach (var entry in zip.Entries)
                {
                    if (entry.Name == "") continue;  // a folder
                    job.Report("Installing " + entry.Name, (double)i++ / zip.Entries.Count);
                    using (var s = entry.Open())
                    using (var m = new MemoryStream()) { s.CopyTo(m); WriteSafely(At(entry.FullName.Split('/')), m.ToArray()); }
                }
            }
        }

        // ---- saves

        public int BackUpSaves(string zipPath, Job job)
        {
            var saves = new List<string>();
            CollectSaves(Root, 0, saves);
            if (saves.Count == 0) return 0;
            using (var file = File.Create(zipPath))
            using (var zip = new ZipArchive(file, ZipArchiveMode.Create))
                for (int i = 0; i < saves.Count; i++)
                {
                    job.Report("Backing up " + Path.GetFileName(saves[i]), (double)i / saves.Count);
                    string name = saves[i].Substring(Root.TrimEnd('/', '\\').Length).TrimStart('/', '\\').Replace('\\', '/');
                    using (var from = File.OpenRead(saves[i]))
                    using (var to = zip.CreateEntry(name).Open()) from.CopyTo(to);
                }
            return saves.Count;
        }

        public static void CollectSaves(string folder, int depth, List<string> found)
        {
            if (depth > 9) return;
            string[] folders;
            try { folders = Directory.GetDirectories(folder); } catch (UnauthorizedAccessException) { return; }
            foreach (string d in folders)
            {
                if (Path.GetFileName(d).Equals("saves", StringComparison.OrdinalIgnoreCase)) found.AddRange(Directory.GetFiles(d));
                else CollectSaves(d, depth + 1, found);
            }
        }
    }
}
