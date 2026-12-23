// Super64 Manager: finding cheats online and putting them on the card.
using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net;
using System.Text;
using System.Text.RegularExpressions;

namespace Super64Manager
{
    public class Cheat { public string Name, Code; public bool On; }

    /// <summary>
    /// NAME.cht next to a game, in RetroArch's format. The menu only overwrites the true/false
    /// values, so they are always written with room for either.
    /// </summary>
    public static class CheatFile
    {
        public static string PathFor(string game) { return Path.ChangeExtension(game, ".cht"); }

        public static List<Cheat> Parse(byte[] data)
        {
            var list = new List<Cheat>();
            Cheat now = null;
            string number = null;
            foreach (string raw in Encoding.UTF8.GetString(data).Split('\n'))
            {
                var m = Regex.Match(raw, @"^\s*cheat(\d+)_(desc|code|enable)\s*=\s*(.*?)\s*$");
                if (!m.Success) continue;
                if (m.Groups[1].Value != number)
                {
                    number = m.Groups[1].Value;
                    list.Add(now = new Cheat { Name = "", Code = "" });
                }
                string v = m.Groups[3].Value;
                if (v.StartsWith("\"")) v = v.Substring(1);
                if (v.EndsWith("\"")) v = v.Substring(0, v.Length - 1);
                if (m.Groups[2].Value == "desc") now.Name = CleanName(v);
                else if (m.Groups[2].Value == "code") now.Code = v.Trim();
                else now.On = v.Trim() == "true" || v.Trim() == "1";
            }
            return list;
        }

        public static byte[] Write(IList<Cheat> cheats)
        {
            var s = new StringBuilder("cheats = " + cheats.Count + "\n");
            for (int i = 0; i < cheats.Count; i++)
                s.AppendFormat("\ncheat{0}_desc = \"{1}\"\ncheat{0}_code = \"{2}\"\ncheat{0}_enable = {3}\n", i, cheats[i].Name, cheats[i].Code, cheats[i].On ? "true " : "false");
            return Encoding.UTF8.GetBytes(s.ToString());
        }

        static string CleanName(string s)
        {
            s = WebUtility.HtmlDecode(Regex.Replace(s, "<[^>]*>", ""));
            s = Regex.Replace(s.Replace('"', '\'').Replace('\\', ' '), @"\s+", " ").Trim();
            return s.Length > 100 ? s.Substring(0, 100).TrimEnd() : s;
        }

        /// <summary>How many cheats the card has for a game, without reading the whole file.</summary>
        public static int Count(string game)
        {
            string path = PathFor(game);
            if (!File.Exists(path)) return 0;
            var m = Regex.Match(Encoding.ASCII.GetString(Card.Head(path, 64)), @"cheats\s*=\s*""?(\d+)");
            return m.Success ? int.Parse(m.Groups[1].Value) : 1;
        }

        /// <summary>The same rules as cheat_codes.c in the menu, which hides what it cannot use.</summary>
        public static bool Usable(GameSystem system, string code)
        {
            if (system == GameSystem.N64 || system == GameSystem.Homebrew)
            {
                var lines = Regex.Split(code, "[^0-9A-Za-z ]+").Select(l => l.Trim()).Where(l => l.Length > 0).ToList();
                if (lines.Count == 0 || lines.Count > 512) return false;
                foreach (string l in lines)
                    if (!Regex.IsMatch(l, "^((8[01]|A[01]|D[0-3]|50|F[01]|CC|DE|EE|FF)[0-9A-F]{6} *[0-9A-F]{4}|DE[0-9A-F]{6} *[0-9A-F]{8})$", RegexOptions.IgnoreCase)) return false;
                return !Regex.IsMatch(lines.Last(), "^(50|D[0-3])", RegexOptions.IgnoreCase);
            }
            var parts = code.Split(new[] { '+', ';', ' ', '\t' }, StringSplitOptions.RemoveEmptyEntries);
            return parts.Length > 0 && parts.Length <= 255 && parts.All(p => system == GameSystem.NES ? Nes(p) : system == GameSystem.SNES ? Snes(p) : Gb(p));
        }

        static bool Nes(string p)
        {
            var m = Regex.Match(p, @"^([0-9A-F]{4})(\?[0-9A-F]{2})?:[0-9A-F]{2}$", RegexOptions.IgnoreCase);
            if (!m.Success) return Regex.IsMatch(p, "^([APZLGITYEOXUKSVN]{6}|[APZLGITYEOXUKSVN]{8})$", RegexOptions.IgnoreCase);
            int a = Convert.ToInt32(m.Groups[1].Value, 16);
            return a < 0x2000 || a >= 0x6000;
        }

        static bool Snes(string p)
        {
            int a;
            if (Regex.IsMatch(p, "^[0-9A-F]{4}-[0-9A-F]{4}$", RegexOptions.IgnoreCase))
            {
                int c = 0;
                foreach (char ch in p.ToUpperInvariant().Remove(4, 1).Substring(2)) c = c << 4 | "DF4709156BC8A23E".IndexOf(ch);
                a = (c & 0x003C00) << 10 | (c & 0x00003C) << 14 | (c & 0xF00000) >> 8 | (c & 0x000003) << 10 | (c & 0x00C000) >> 6 | (c & 0x0F0000) >> 12 | (c & 0x0003C0) >> 6;
            }
            else if (Regex.IsMatch(p, "^[0-9A-F]{6}:?[0-9A-F]{2}$", RegexOptions.IgnoreCase)) a = Convert.ToInt32(p.Substring(0, 6), 16);
            else return false;
            int bank = (a >> 16) & 0x7F, low = a & 0xFFFF;
            if (a >> 17 == 0x3F || (bank < 0x40 && low < 0x2000)) return true;
            return low >= 0x8000 || (bank >= 0x40 && bank < 0x70);
        }

        static bool Gb(string p)
        {
            if (Regex.IsMatch(p, "^[0-9A-F]{3}-[0-9A-F]{3}(-[0-9A-F]{3})?$", RegexOptions.IgnoreCase)) return (Convert.ToInt32(p.Substring(6, 1), 16) ^ 15) < 8;
            if (!Regex.IsMatch(p, "^(0[01]|80|9[0-7])[0-9A-F]{6}$", RegexOptions.IgnoreCase)) return false;
            int a = Convert.ToInt32(p.Substring(6, 2) + p.Substring(4, 2), 16);
            return (a >= 0xA000 && a < 0xFE00) || (a >= 0xFF80 && a < 0xFFFF);
        }
    }

    /// <summary>What a file name says about a game: "Tetris (World) (Rev 1) (Game Genie)".</summary>
    class Edition
    {
        public string Key;
        public string Regions = "";     // one letter each; "W" is everywhere, "" is not known
        public int Revision;
        public string Special = "";     // beta, prototype and so on: only good for the same

        const string Devices = "^(Game Genie|Action Replay|GameShark|Xploder|Pro Action Replay|Code ?Breaker|Cheat Device.*)$";
        const string Harmless = @"^([A-Z][a-z](,[A-Z][a-z])*|M\d|SGB Enhanced|GB Compatible|GBC,SGB Enhanced|CGB\+SGB Enhanced|Unl|\d|NP|NTSC|PAL|Rumble Version|.*Virtual Console.*|Switch Online.*|Limited Run Games)$";

        public Edition(string name)
        {
            Key = Titles.Key(Regex.Replace(name, @"\b(The|A|An)\b", " ", RegexOptions.IgnoreCase));
            foreach (Match m in Regex.Matches(name, @"\(([^\)]*)\)"))
            {
                string t = m.Groups[1].Value;
                string found = "";
                foreach (string part in t.Split(',').Select(p => p.Trim())) found += Letter(part);
                var rev = Regex.Match(t, @"^(?:Rev |v1\.|V1\.|1\.)(\d+|[A-Z])$");
                if (found.Length > 0) Regions += found;
                else if (rev.Success) Revision = char.IsDigit(rev.Groups[1].Value[0]) ? int.Parse(rev.Groups[1].Value) : rev.Groups[1].Value[0] - 'A' + 1;
                else if (!Regex.IsMatch(t, Devices, RegexOptions.IgnoreCase) && !Regex.IsMatch(t, Harmless)) Special += "(" + t.ToLowerInvariant() + ")";
            }
        }

        static string Letter(string r)
        {
            switch (r)
            {
                case "USA": case "U": case "US": case "Canada": return "U";
                case "Japan": case "J": case "JP": return "J";
                case "Europe": case "E": case "EU": case "United Kingdom": return "E";
                case "World": case "W": case "UE": case "JU": case "JUE": return "W";
                case "Germany": case "G": return "G";
                case "France": case "F": return "F";
                case "Italy": case "I": return "I";
                case "Spain": case "S": return "S";
                case "Australia": case "A": return "A";
                case "Korea": case "Asia": case "Brazil": case "China": case "Ch": return "O";
                default: return "";
            }
        }

        /// <summary>0 is the same edition; less than 0 means its codes are for something else.</summary>
        public int Distance(Edition game, bool strictRevision)
        {
            if (Special != game.Special) return -1;
            int d = 0;
            if (Regions == "" || game.Regions == "") d += 2;
            else if (Regions.Contains("W") != game.Regions.Contains("W")) d += 1;
            else if (!Regions.Any(r => game.Regions.IndexOf(r) >= 0)) return -1;
            if (Revision != game.Revision) { if (strictRevision) return -1; d += 4; }
            return d;
        }
    }

    public static class Cheats
    {
        static readonly object gate = new object();
        static Dictionary<string, List<string>> index;

        static List<string> Files(GameSystem system, string key)
        {
            lock (gate)
            {
                if (index == null)
                {
                    index = new Dictionary<string, List<string>>();
                    using (var gz = new GZipStream(Resources.Open("cheats.gz"), CompressionMode.Decompress))
                    using (var r = new StreamReader(gz, Encoding.UTF8))
                    {
                        string line;
                        while ((line = r.ReadLine()) != null)
                        {
                            int tab = line.IndexOf('\t');
                            string name = line.Substring(tab + 1), k = line.Substring(0, tab) + ":" + new Edition(name).Key;
                            List<string> l;
                            if (!index.TryGetValue(k, out l)) index[k] = l = new List<string>();
                            l.Add(name);
                        }
                    }
                }
                List<string> found;
                return index.TryGetValue(system + ":" + key, out found) ? found : new List<string>();
            }
        }

        /// <summary>The cheat files for one edition of a game, by its official name.</summary>
        public static List<string> Match(GameSystem system, string officialName)
        {
            var game = new Edition(officialName);
            // N64 games move around in memory from one revision to the next; the others hardly do.
            var ranked = Files(system, game.Key).Select(f => new { Name = f, D = new Edition(f).Distance(game, system == GameSystem.N64) }).Where(f => f.D >= 0).ToList();
            if (ranked.Count == 0) return new List<string>();
            int best = ranked.Min(f => f.D);
            return ranked.Where(f => f.D == best).Select(f => f.Name).ToList();
        }

        /// <summary>N64 games carry their region and revision, which beats going by the file name.</summary>
        static string N64Name(string name, byte[] head)
        {
            int swap = Rom.N64Swap(head);
            if (swap < 0) return name;
            string region;
            switch ((char)head[0x3E ^ swap])
            {
                case 'E': case 'N': region = "USA"; break;
                case 'J': region = "Japan"; break;
                case 'P': case 'X': case 'Y': case 'Z': region = "Europe"; break;
                case 'D': region = "Germany"; break;
                case 'F': region = "France"; break;
                case 'I': region = "Italy"; break;
                case 'S': region = "Spain"; break;
                case 'U': region = "Australia"; break;
                case 'A': region = "World"; break;
                default: return name;
            }
            var tags = Regex.Matches(name, @"\([^\)]*\)").Cast<Match>().Select(m => m.Value).Where(t => new Edition(t).Special != "");
            int revision = head[0x3F ^ swap];
            return Regex.Replace(name, @"[\(\[].*?[\)\]]", "").Trim() + " (" + region + ")" + (revision > 0 ? " (Rev " + revision + ")" : "") + string.Concat(tags.Select(t => " " + t));
        }

        /// <summary>Official names to try, best first.</summary>
        static List<string> Names(CardGame g)
        {
            var names = new List<string>();
            var db = NameDatabase.For(g.System);
            bool n64 = g.System == GameSystem.N64;
            var byTitle = db == null ? new List<string>() : db.ByTitle(g.Name);
            bool named = Titles.Region(g.Name) != '-' && byTitle.Count > 0;
            string official = g.Name;
            if (!named && db != null)
            {
                // The name does not say which edition this is, so go by the game itself.
                var rom = Rom.Read(Path.GetFileName(g.Path), File.ReadAllBytes(g.Path));
                string exact = rom == null ? null : db.ByCrc(rom.Crc);
                if (exact == null && n64) exact = db.BySerial(g.Serial).OrderBy(n => n.Length).FirstOrDefault();
                if (exact != null) official = exact;
            }
            names.Add(n64 ? N64Name(official, Card.Head(g.Path, 0x40)) : official);
            return names;
        }

        static GameSystem[] Shelves(GameSystem s)
        {
            return s == GameSystem.GB ? new[] { s, GameSystem.GBC } : s == GameSystem.GBC ? new[] { s, GameSystem.GB } : new[] { s };
        }

        /// <summary>
        /// Puts every known cheat for a game on the card. What was switched on stays on, and cheats
        /// that are on the card but not online are kept. Returns how many are new, or -1 if there are none online.
        /// </summary>
        public static int Fetch(CardGame g, Job job)
        {
            if (g.System == GameSystem.Homebrew) return -1;
            var all = new List<Cheat>();
            var seen = new Dictionary<string, Cheat>();
            foreach (string name in Names(g))
            {
                foreach (var shelf in Shelves(g.System))
                {
                    var lists = new List<List<Cheat>>();
                    foreach (string file in Match(shelf, name))
                    {
                        job.Check();
                        byte[] data = Web.Get("https://raw.githubusercontent.com/libretro/libretro-database/master/cht/"
                            + Uri.EscapeDataString(NameDatabase.Folder(shelf)) + "/" + Uri.EscapeDataString(file + ".cht"));
                        if (data != null) lists.Add(CheatFile.Parse(data).Where(c => CheatFile.Usable(g.System, c.Code)).ToList());
                    }
                    // Short lists are picked by hand. The long ones hold thousands of raw values.
                    foreach (var list in lists.OrderBy(l => l.Count)) Merge(all, seen, list);
                    if (all.Count > 0) break;
                }
                if (all.Count > 0) break;
            }
            foreach (var c in all) c.On = false;
            all = UsefulFirst(all);
            return all.Count == 0 ? -1 : Store(g, all, seen);
        }

        /// <summary>Moves names that say nothing by themselves ("Letter 7", "42", the same one ten times) to the end.</summary>
        static List<Cheat> UsefulFirst(List<Cheat> all)
        {
            var times = all.GroupBy(c => c.Name.ToLowerInvariant()).ToDictionary(g => g.Key, g => g.Count());
            Func<Cheat, bool> vague = c => times[c.Name.ToLowerInvariant()] > 3 || !c.Name.Any(char.IsLetter)
                || Regex.IsMatch(c.Name, @"^(Letter|Line|Digit|Digits|Slot|Activator|Dual Activator|Quantity|Value|Part|Row)\b[ \d#]*$", RegexOptions.IgnoreCase);
            return all.Where(c => !vague(c)).Concat(all.Where(vague)).ToList();
        }

        static int Store(CardGame g, List<Cheat> all, Dictionary<string, Cheat> seen)
        {
            string path = CheatFile.PathFor(g.Path);
            int before = 0;
            if (File.Exists(path))
            {
                var old = CheatFile.Parse(File.ReadAllBytes(path));
                before = old.Count(c => seen.ContainsKey(Id(c)));
                foreach (var c in old) { Cheat same; if (c.On && seen.TryGetValue(Id(c), out same)) same.On = true; }
                Merge(all, seen, old.Where(c => CheatFile.Usable(g.System, c.Code)));
                before += all.Count(c => old.Contains(c));
            }
            Card.WriteSafely(path, CheatFile.Write(all));
            return Math.Max(0, all.Count - before);
        }

        /// <summary>Adds a cheat file from this PC. Returns how many cheats the game has now.</summary>
        public static int Import(CardGame g, string file)
        {
            if (new FileInfo(file).Length > 8 << 20) throw new IOException("That is not a RetroArch cheat file.");
            var all = new List<Cheat>();
            var seen = new Dictionary<string, Cheat>();
            var given = CheatFile.Parse(File.ReadAllBytes(file));
            if (given.Count == 0) throw new IOException("That is not a RetroArch cheat file.");
            Merge(all, seen, given.Where(c => CheatFile.Usable(g.System, c.Code)));
            if (all.Count == 0) throw new IOException("None of the cheats in that file are for " + g.System + " games.");
            Store(g, all, seen);
            return all.Count;
        }

        static string Id(Cheat c) { return c.Name.ToLowerInvariant() + "\n" + c.Code.ToUpperInvariant(); }

        static void Merge(List<Cheat> all, Dictionary<string, Cheat> seen, IEnumerable<Cheat> more)
        {
            foreach (var c in more)
            {
                if (seen.ContainsKey(Id(c))) continue;
                seen[Id(c)] = c;
                all.Add(c);
            }
        }

        public static int Fetch(IList<CardGame> games, Job job, out int without)
        {
            int got = 0;
            without = 0;
            for (int i = 0; i < games.Count; i++)
            {
                var g = games[i];
                job.Report("Finding cheats for " + g.Name, (double)i / games.Count);
                try { if (Fetch(g, job) < 0) without++; else got++; }
                catch (WebException e) { job.Problems.Add(g.Name + ": no connection (" + e.Message + ")"); if (job.Problems.Count > 3) break; }
                catch (IOException e) { job.Problems.Add(g.Name + ": " + e.Message); }
            }
            return got;
        }
    }
}
