// Super64 Manager: saves. Downloaded saves come in many shapes, and each emulator on the
// cart wants its own, so everything is converted on the way in and on the way out.
using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace Super64Manager
{
    public enum ByteOrder { Console, Emulator }
    public enum ExportStyle { Emulator, RetroArch, Flashcart }

    /// <summary>A reason the person can act on, not a bug.</summary>
    public class SaveException : Exception { public SaveException(string text) : base(text) { } }

    public class SaveFile
    {
        public string Name;     // file name with extension
        public byte[] Data;

        public static readonly string[] Extensions = { ".sav", ".srm", ".sra", ".fla", ".eep", ".mpk", ".pak", ".n64" };
        const int MaxSize = 1 << 20;

        /// <summary>.n64 is also a ROM extension; saves with it are small.</summary>
        public static bool LooksLikeSave(string path)
        {
            string ext = Path.GetExtension(path).ToLowerInvariant();
            if (!Extensions.Contains(ext)) return false;
            try { return new FileInfo(path).Length <= (ext == ".n64" ? 40000 : MaxSize); } catch (IOException) { return false; }
        }

        public static List<SaveFile> Open(string path)
        {
            var list = new List<SaveFile>();
            if (Path.GetExtension(path).ToLowerInvariant() == ".zip")
            {
                using (var zip = ZipFile.OpenRead(path))
                    foreach (var e in zip.Entries)
                    {
                        if (!Extensions.Contains(Path.GetExtension(e.Name).ToLowerInvariant()) || e.Length > MaxSize) continue;
                        using (var s = e.Open())
                        using (var m = new MemoryStream()) { s.CopyTo(m); list.Add(new SaveFile { Name = e.Name, Data = m.ToArray() }); }
                    }
            }
            else if (new FileInfo(path).Length <= MaxSize) list.Add(new SaveFile { Name = Path.GetFileName(path), Data = File.ReadAllBytes(path) });
            return list;
        }
    }

    /// <summary>What a game on the card needs from a save.</summary>
    public class SaveTarget
    {
        public GameSystem System;
        public int N64Type;         // the firmware's rom_save_type_t
        public int RamSize;         // NES, SNES and GB: bytes the game itself uses
        public int Banks;           // GB: 8 KiB banks the emulator reads

        static readonly int[] n64Sizes = { 0, 512, 2048, 32768, 98304, 131072, 131072, 131072 };
        static readonly string[] n64Names = { "", "EEPROM", "EEPROM", "SRAM", "SRAM", "SRAM", "FlashRAM", "FlashRAM" };

        public bool HasSave { get { return IsN64 ? N64Type > 0 : RamSize > 0; } }
        public bool IsN64 { get { return System == GameSystem.N64 || System == GameSystem.Homebrew; } }
        public int N64Size { get { return n64Sizes[N64Type]; } }
        public bool IsEeprom { get { return N64Type == 1 || N64Type == 2; } }
        public bool IsFlash { get { return N64Type >= 6; } }
        /// <summary>EEPROM is stored the same way everywhere. The others are not.</summary>
        public bool OrderMatters { get { return IsN64 && N64Type >= 3; } }
        public string Describe()
        {
            if (!HasSave) return "None";
            return IsN64 ? n64Names[N64Type] + " " + SizeText(N64Size) : "Battery " + SizeText(RamSize);
        }
        public static string SizeText(int bytes) { return bytes < 1024 ? bytes + " bytes" : bytes / 1024 + " KB"; }

        static List<string[]> rules;

        static int LookUp(byte[] h, string gamePath)
        {
            string ini = Path.ChangeExtension(gamePath, ".ini");
            if (File.Exists(ini))
            {
                bool section = false;
                foreach (string raw in File.ReadAllLines(ini))
                {
                    string line = raw.Trim();
                    if (line.StartsWith("[")) section = line.Equals("[custom_boot]", StringComparison.OrdinalIgnoreCase);
                    var m = Regex.Match(line, @"^save_type\s*=\s*([0-7])\s*$");
                    if (section && m.Success) return int.Parse(m.Groups[1].Value);
                }
            }
            if (rules == null)
                using (var r = new StreamReader(Resources.Open("savetypes.txt")))
                    rules = r.ReadToEnd().Split(new[] { '\n' }, StringSplitOptions.RemoveEmptyEntries).Select(l => l.Trim().Split(' ')).ToList();

            string id = Encoding.ASCII.GetString(h, 0x3B, 4), check = BitConverter.ToString(h, 0x10, 8).Replace("-", "");
            /* Homebrew says what it needs in the version byte. */
            if (id.Substring(1, 2) == "ED") return new[] { 0, 1, 2, 3, 4, 6, 5 }.ElementAtOrDefault(h[0x3F] >> 4);
            foreach (var r in rules)
            {
                bool hit = r[0] == "C" ? r[1] == check : r[0] == "I" ? id.StartsWith(r[1]) : r[0] == "R" ? id == r[1] : r[1] == id + h[0x3F];
                if (hit) return int.Parse(r[2]);
            }
            return 0;
        }

        public static SaveTarget For(CardGame game)
        {
            var t = new SaveTarget { System = game.System };
            if (t.IsN64)
            {
                byte[] raw = Card.Head(game.Path, 0x40), h = new byte[0x40];
                int swap = Rom.N64Swap(raw);
                if (swap < 0) return t;
                for (int i = 0; i < 0x40; i++) h[i] = raw[i ^ swap];
                t.N64Type = LookUp(h, game.Path);
            }
            else if (t.System == GameSystem.NES)
            {
                byte[] h = Card.Head(game.Path, 16);
                t.RamSize = h.Length == 16 && (h[6] & 2) != 0 ? 8192 : 0;
            }
            else if (t.System == GameSystem.SNES)
            {
                byte[] d = Card.Head(game.Path, 0x10200);
                int skip = game.Size % 1024 == 512 ? 512 : 0;
                foreach (int at in new[] { 0x7FC0, 0xFFC0 })
                {
                    int o = at + skip;
                    if (o + 0x20 > d.Length || ((d[o + 0x1C] | d[o + 0x1D] << 8) ^ (d[o + 0x1E] | d[o + 0x1F] << 8)) != 0xFFFF) continue;
                    int n = d[o + 0x18];
                    t.RamSize = n > 0 && n < 9 ? 1024 << n : 0;
                    return t;
                }
                t.RamSize = 32768;  // no readable header: let it through
            }
            else
            {
                byte[] h = Card.Head(game.Path, 0x150);
                if (h.Length < 0x150) return t;
                bool battery = new byte[] { 0x03, 0x06, 0x09, 0x0D, 0x0F, 0x10, 0x13, 0x1B, 0x1E, 0x22, 0xFF }.Contains(h[0x147]);
                int code = h[0x149];
                t.Banks = code == 3 ? 4 : code == 4 ? 16 : code == 5 ? 8 : 1;   // as gb64 counts them
                if (h[0x147] == 0x22) t.RamSize = -1;
                else if (battery) t.RamSize = h[0x147] == 0x06 ? 512 : code == 1 ? 2048 : code == 0 ? 0 : t.Banks * 8192;
            }
            return t;
        }
    }

    public static class SaveFormat
    {
        const int RetroArchSize = 0x48800, RaPaks = 0x800, RaSram = 0x20800, RaFlash = 0x28800;
        const int NeonAt = 0x10000, Bank = 8192;
        static readonly byte[] neonHeader = { 0x79, 0x78, 0x3B, 0x4A, 0x98, 0x56, 0x26, 0xE0 }, neonFooter = { 0x0B, 0xDF, 0xD3, 0x03, 0x45, 0x79, 0xBC, 0x39 };

        static bool Blank(byte[] d, int from, int to)
        {
            for (int i = from + 1; i < to; i++) if (d[i] != d[from]) return false;
            return from >= to || d[from] == 0 || d[from] == 0xFF;
        }

        static byte[] Part(byte[] d, int at, int length) { var r = new byte[length]; Array.Copy(d, at, r, 0, Math.Min(length, d.Length - at)); return r; }

        public static byte[] Swap(byte[] d)
        {
            var r = new byte[d.Length];
            for (int i = 0; i < d.Length; i++) r[i] = (i ^ 3) < d.Length ? d[i ^ 3] : d[i];
            return r;
        }

        static bool Contains(byte[] d, string text)
        {
            for (int i = 0; i + text.Length <= d.Length; i++)
            {
                int k = 0;
                while (k < text.Length && d[i + k] == text[k]) k++;
                if (k == text.Length) return true;
            }
            return false;
        }

        /// <summary>
        /// PC emulators keep SRAM and FlashRAM with every four bytes reversed. Small numbers give it
        /// away: their zeros are at the front in console order. <paramref name="sure"/> is false for a guess.
        /// </summary>
        public static ByteOrder GuessOrder(string name, byte[] d, out bool sure)
        {
            bool retroArch = d.Length == RetroArchSize;     // always written by a PC emulator
            if (retroArch) d = Part(d, RaSram, d.Length - RaSram);
            sure = true;
            if (Contains(d, "ZELDA")) return ByteOrder.Console;
            if (Contains(Swap(d), "ZELDA")) return ByteOrder.Emulator;
            int console = 0, emulator = 0;
            for (int i = 0; i + 4 <= d.Length; i += 4)
            {
                bool front = d[i] == 0 && d[i + 1] == 0, back = d[i + 2] == 0 && d[i + 3] == 0;
                if (front && !back) console++;
                if (back && !front) emulator++;
            }
            if (console + emulator >= 12 && Math.Max(console, emulator) >= 3 * Math.Min(console, emulator))
                return console > emulator ? ByteOrder.Console : ByteOrder.Emulator;
            sure = retroArch;
            if (retroArch) return ByteOrder.Emulator;
            string ext = Path.GetExtension(name).ToLowerInvariant();
            return ext == ".sra" || ext == ".fla" ? ByteOrder.Emulator : ByteOrder.Console;
        }

        // ---- Controller Paks

        static bool PakIsValid(byte[] d, int at)
        {
            if (at + 32768 > d.Length) return false;
            foreach (int block in new[] { 0x20, 0x60, 0x80, 0xC0 })
            {
                int sum = 0;
                for (int i = 0; i < 28; i += 2) sum += d[at + block + i] << 8 | d[at + block + i + 1];
                sum &= 0xFFFF;
                if (sum != 0 && sum == (d[at + block + 28] << 8 | d[at + block + 29]) && ((0xFFF2 - sum) & 0xFFFF) == (d[at + block + 30] << 8 | d[at + block + 31])) return true;
            }
            return false;
        }

        static int PakNotes(byte[] d, int at)
        {
            int n = 0;
            for (int i = at + 0x300; i < at + 0x500; i += 32)
            {
                int page = d[i + 6] << 8 | d[i + 7];
                if ((d[i] | d[i + 1] | d[i + 2] | d[i + 3]) != 0 && page >= 5 && page < 128) n++;
            }
            return n;
        }

        /// <summary>The Controller Paks in a file that hold something. Empty for ordinary saves.</summary>
        public static List<byte[]> Paks(byte[] d)
        {
            var list = new List<byte[]>();
            if (d.Length > 0x1040 && Encoding.ASCII.GetString(d, 0, 11) == "123-456-STD") d = Part(d, 0x1040, 32768);    // DexDrive
            int start = d.Length == RetroArchSize ? RaPaks : 0, count = d.Length == RetroArchSize ? 4 : d.Length % 32768 == 0 ? d.Length / 32768 : 0;
            for (int i = 0; i < Math.Min(count, 4); i++)
                if (PakIsValid(d, start + i * 32768) && PakNotes(d, start + i * 32768) > 0) list.Add(Part(d, start + i * 32768, 32768));
            return list;
        }

        // ---- in

        static byte[] Fit(byte[] d, int size, string what)
        {
            if (d.Length > size && !Blank(d, size, d.Length))
                throw new SaveException("The save is " + SaveTarget.SizeText(d.Length) + ", but this game uses " + what + ".");
            return Part(d, 0, size);
        }

        /// <summary>Turns any known save into the file the cart needs for one game.</summary>
        public static byte[] ToCard(SaveTarget t, string name, byte[] d, ByteOrder order)
        {
            if (t.RamSize < 0) throw new SaveException("Saves for this kind of cartridge cannot be converted yet.");
            if (!t.HasSave) throw new SaveException(t.IsN64 ? "This game does not save to its cartridge. It may use a Controller Pak." : "This game has no battery save.");
            if (d.Length == 0 || Blank(d, 0, d.Length)) throw new SaveException("The save file is empty.");
            string what = t.Describe();

            if (t.IsN64)
            {
                if (d.Length == RetroArchSize)
                {
                    d = t.IsEeprom ? Part(d, 0, 2048) : t.IsFlash ? Part(d, RaFlash, 131072) : Part(d, RaSram, 32768);
                    if (Blank(d, 0, d.Length)) throw new SaveException("That RetroArch file has no " + what + " save in it.");
                }
                else if (t.IsEeprom ? d.Length > 2048 && !Blank(d, 2048, d.Length) : d.Length < Math.Min(t.N64Size, 32768) || (t.IsFlash && d.Length != 131072))
                    throw new SaveException("This game uses " + what + ", but the file is " + SaveTarget.SizeText(d.Length) + ".");
                d = Fit(d, t.N64Size, what);
                return t.OrderMatters && order == ByteOrder.Emulator ? Swap(d) : d;
            }

            if (t.System == GameSystem.NES)
            {
                if (IsNeon(d)) return d;
                if (d.Length < 2048) throw new SaveException("That is too small to be an NES save.");
                var r = new byte[131072];
                neonHeader.CopyTo(r, NeonAt);
                Fit(d, Bank, what).CopyTo(r, NeonAt + 8);
                neonFooter.CopyTo(r, NeonAt + 8 + Bank);
                return r;
            }

            if (t.System == GameSystem.SNES)
            {
                if (t.RamSize > 32768) throw new SaveException("The SNES emulator only supports saves up to 32 KB.");
                /* The emulator mirrors by size, so only the game's own part counts. */
                Fit(d, t.RamSize, what);
                return Part(d, 0, Math.Min(t.RamSize, d.Length)).Concat(new byte[32768]).Take(32768).ToArray();
            }

            if (IsGb64(d)) return d.Length == 131072 ? d : Part(d, 0, 131072);
            int clock = d.Length % 256;     // clock carts add 44 or 48 bytes at the end in most emulators
            if (clock == 44 || clock == 48 || clock == 16) d = Part(d, 0, d.Length - clock);
            if (d.Length < Math.Min(t.RamSize, 512)) throw new SaveException("That is too small to be a save for this game.");
            byte[] ram = Fit(d, t.RamSize, what);
            var g = Enumerable.Repeat((byte)0xFF, 131072).ToArray();
            Array.Clear(g, 0, 128);
            /* gb64 settings: header, version 2, default buttons, 1.5x picture, then what follows. */
            new byte[] { 0x47, 0x42, 0x36, 0x34, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 8, 9, 11, 10, 15, 14, 13, 12, 2, 3, 1, 0, 0, 0, 0, 0, 0, 0, 0, 2 }.CopyTo(g, 0);
            g[51] = 1;      // settings + cartridge RAM
            byte[] full = ram.Concat(new byte[t.Banks * Bank]).Take(t.Banks * Bank).ToArray();
            if (128 + full.Length <= g.Length) { full.CopyTo(g, 128); return g; }   // size 0 = not compressed
            byte[] packed = Gzip(full);
            if (packed.Length > 32768) throw new SaveException("This save is too big for the Game Boy emulator.");
            for (int i = 0; i < 4; i++) g[52 + i] = (byte)(packed.Length >> (24 - i * 8));
            packed.CopyTo(g, 128);
            return g;
        }

        static bool IsNeon(byte[] d)
        {
            return d.Length == 131072 && neonHeader.SequenceEqual(d.Skip(NeonAt).Take(8)) && neonFooter.SequenceEqual(d.Skip(NeonAt + 8 + Bank).Take(8));
        }
        static bool IsGb64(byte[] d) { return d.Length > 128 && Encoding.ASCII.GetString(d, 0, 4) == "GB64"; }

        static byte[] Gzip(byte[] d)
        {
            using (var m = new MemoryStream())
            {
                using (var z = new GZipStream(m, CompressionMode.Compress, true)) z.Write(d, 0, d.Length);
                return m.ToArray();
            }
        }

        // ---- out

        /// <summary>A save from the card in a form other programs read.</summary>
        public static byte[] FromCard(SaveTarget t, byte[] d, ExportStyle style, out string extension)
        {
            if (t.IsN64)
            {
                extension = t.IsEeprom ? ".eep" : t.IsFlash ? ".fla" : ".sra";
                byte[] other = t.OrderMatters && style != ExportStyle.Flashcart ? Swap(d) : d;
                if (style != ExportStyle.RetroArch) return other;
                if (t.N64Type == 4 || t.N64Type == 5) throw new SaveException("RetroArch cannot hold this kind of save.");
                extension = ".srm";
                var r = new byte[RetroArchSize];
                for (int i = RaFlash; i < r.Length; i++) r[i] = 0xFF;
                Array.Copy(other, 0, r, t.IsEeprom ? 0 : t.IsFlash ? RaFlash : RaSram, other.Length);
                return r;
            }
            extension = style == ExportStyle.RetroArch ? ".srm" : ".sav";
            if (t.System == GameSystem.NES)
            {
                if (!IsNeon(d)) throw new SaveException("Nothing was saved in this game yet.");
                return Part(d, NeonAt + 8, Bank);
            }
            if (t.System == GameSystem.SNES) return Part(d, 0, t.RamSize > 0 ? Math.Min(t.RamSize, d.Length) : d.Length);

            if (!IsGb64(d)) throw new SaveException("Nothing was saved in this game yet.");
            int stored = d[48] << 24 | d[49] << 16 | d[50] << 8 | d[51], packed = d[52] << 24 | d[53] << 16 | d[54] << 8 | d[55];
            if (stored > 1) throw new SaveException("Nothing was saved in this game yet.");
            int size = t.RamSize > 0 ? t.RamSize : t.Banks * Bank;
            if (packed == 0) return Part(d, 128, size);
            if (packed < 0 || 128 + packed > d.Length) throw new SaveException("The save on the card is damaged.");
            using (var z = new GZipStream(new MemoryStream(d, 128, packed), CompressionMode.Decompress))
            using (var m = new MemoryStream())
            {
                try { z.CopyTo(m); } catch (InvalidDataException) { throw new SaveException("The save on the card is damaged."); }
                return Part(m.ToArray(), 0, size);
            }
        }
    }

    /// <summary>One line in the Saves tab: a game's save, or a Controller Pak backup.</summary>
    public class CardSave
    {
        public string Path;             // the .sav (even if only its copies are left), or the pak file
        public CardGame Game;           // null when the game is gone
        public bool IsPak, Main, Earlier, Backup;
        public string Name { get { return global::System.IO.Path.GetFileNameWithoutExtension(Path); } }
    }

    public class CardSaves
    {
        readonly Card card;
        public CardSaves(Card card) { this.card = card; }
        string PakFolder { get { return Path.Combine(card.Root, "cpak_saves"); } }

        public List<CardSave> List(IList<CardGame> games)
        {
            var found = new Dictionary<string, CardSave>(StringComparer.OrdinalIgnoreCase);
            var owner = new Dictionary<string, CardGame>(StringComparer.OrdinalIgnoreCase);
            foreach (var g in games) owner[Card.SavePath(g.Path)] = g;
            var files = new List<string>();
            Card.CollectSaves(card.Root, 0, files);
            foreach (string f in files)
            {
                string trimmed = f.EndsWith(".sav.bak", StringComparison.OrdinalIgnoreCase) ? f.Substring(0, f.Length - 4)
                    : f.EndsWith(".sav.backup", StringComparison.OrdinalIgnoreCase) ? f.Substring(0, f.Length - 7) : f;
                if (!trimmed.EndsWith(".sav", StringComparison.OrdinalIgnoreCase)) continue;
                CardSave s;
                if (!found.TryGetValue(trimmed, out s))
                {
                    found[trimmed] = s = new CardSave { Path = trimmed };
                    owner.TryGetValue(trimmed, out s.Game);
                }
                if (trimmed == f) s.Main = true;
                else if (f.EndsWith(".bak", StringComparison.OrdinalIgnoreCase)) s.Earlier = true;
                else s.Backup = true;
            }
            var list = found.Values.ToList();
            foreach (string folder in new[] { PakFolder, Path.Combine(PakFolder, "notes") })
                if (Directory.Exists(folder))
                    list.AddRange(Directory.GetFiles(folder).Where(f => Regex.IsMatch(f, @"\.(pak|mpk|paknote|mpkn)$", RegexOptions.IgnoreCase)).Select(f => new CardSave { Path = f, IsPak = true, Main = true }));
            return list.OrderBy(s => s.IsPak).ThenBy(s => s.Name, StringComparer.CurrentCultureIgnoreCase).ToList();
        }

        /// <summary>The save that was there stays as the earlier save, just as the menu does it.</summary>
        public void Write(string savePath, byte[] data)
        {
            string fresh = savePath + ".new";
            Card.WriteSafely(fresh, data);
            KeepAsEarlier(savePath);
            File.Move(fresh, savePath);
        }

        static void KeepAsEarlier(string savePath)
        {
            if (!File.Exists(savePath)) return;
            if (File.Exists(savePath + ".bak")) File.Delete(savePath + ".bak");
            File.Move(savePath, savePath + ".bak");
        }

        public void Import(CardGame game, SaveFile file, ByteOrder order)
        {
            Write(Card.SavePath(game.Path), SaveFormat.ToCard(SaveTarget.For(game), file.Name, file.Data, order));
        }

        public string ImportPak(byte[] pak, string name)
        {
            name = Titles.SafeFileName(name);
            string path = Path.Combine(PakFolder, name + ".pak");
            for (int n = 2; File.Exists(path); n++) path = Path.Combine(PakFolder, name + " " + n + ".pak");
            Card.WriteSafely(path, pak);
            return path;
        }

        public void SwapOrder(CardSave s) { Write(s.Path, SaveFormat.Swap(File.ReadAllBytes(s.Path))); }
        public void BackUp(CardSave s) { Card.WriteSafely(s.Path + ".backup", File.ReadAllBytes(s.Path)); }
        public void RestoreBackup(CardSave s) { Write(s.Path, File.ReadAllBytes(s.Path + ".backup")); }

        /// <summary>Swaps the two, so doing it again undoes it.</summary>
        public void RestoreEarlier(CardSave s)
        {
            string temp = s.Path + ".new", bak = s.Path + ".bak";
            if (File.Exists(temp)) File.Delete(temp);
            if (File.Exists(s.Path)) File.Move(s.Path, temp);
            File.Move(bak, s.Path);
            if (File.Exists(temp)) File.Move(temp, bak);
        }

        /// <summary>First time: moves the save aside as the earlier save. When only copies are left: deletes those.</summary>
        public void Delete(CardSave s)
        {
            if (s.IsPak) File.Delete(s.Path);
            else if (s.Main) KeepAsEarlier(s.Path);
            else foreach (string end in new[] { ".bak", ".backup" }) if (File.Exists(s.Path + end)) File.Delete(s.Path + end);
        }

        /// <summary>The game a downloaded save is probably for, or null.</summary>
        public static CardGame Match(string fileName, IEnumerable<CardGame> games)
        {
            string stem = Path.GetFileNameWithoutExtension(fileName), ext = Path.GetExtension(fileName).ToLowerInvariant();
            bool n64Only = ext == ".sra" || ext == ".fla" || ext == ".eep";
            var pool = games.Where(g => !n64Only || g.System == GameSystem.N64 || g.System == GameSystem.Homebrew).ToList();
            var exact = pool.FirstOrDefault(g => g.Name.Equals(stem, StringComparison.OrdinalIgnoreCase));
            if (exact != null) return exact;
            string key = Titles.Key(stem);
            char region = Titles.Region(stem);
            var same = pool.Where(g => key.Length > 0 && Titles.Key(g.Name) == key).OrderBy(g => Titles.RegionRank(Titles.Region(g.Name), region)).FirstOrDefault();
            if (same != null) return same;
            /* Otherwise by shared words, if one game clearly fits best. */
            var words = Words(stem);
            var scored = pool.Select(g => { var w = Words(g.Name); int hit = w.Count(words.Contains); return new { g, hit, share = w.Count == 0 ? 0 : (double)hit / w.Count }; })
                .Where(x => x.share >= 0.5).OrderByDescending(x => x.hit).ThenByDescending(x => x.share).Take(2).ToList();
            if (scored.Count == 0 || (scored.Count == 2 && scored[0].hit == scored[1].hit && scored[0].share == scored[1].share)) return null;
            return scored[0].g;
        }

        static HashSet<string> Words(string name)
        {
            string s = Regex.Replace(name, @"[\(\[].*?[\)\]]", " ").Normalize(NormalizationForm.FormD).ToLowerInvariant();
            return new HashSet<string>(Regex.Split(s, "[^a-z0-9]+").Where(w => w.Length > 0 && w != "the" && w != "of" && w != "and" && w != "a"));
        }
    }
}
