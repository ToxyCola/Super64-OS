// Super64 Manager: the window.
using System;
using System.Collections;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Threading;
using System.Windows.Forms;

[assembly: AssemblyTitle("Super64 Manager")]
[assembly: AssemblyProduct("Super64 Manager")]
[assembly: AssemblyDescription("Game manager for the Super 64 menu")]
[assembly: AssemblyVersion("1.4.1.0")]

namespace Super64Manager
{
    static class Program
    {
        [DllImport("user32.dll")] static extern bool SetProcessDPIAware();

        [STAThread]
        static void Main(string[] args)
        {
            try { SetProcessDPIAware(); } catch (Exception) { }
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.ThreadException += (s, e) => MessageBox.Show(e.Exception.Message, "Super64 Manager", MessageBoxButtons.OK, MessageBoxIcon.Error);
            Application.Run(new MainForm(args.Length > 0 ? args[0] : null, args.Length > 1 ? args[1] : null));
        }
    }

    class CardChoice
    {
        public string Root, Text;
        public override string ToString() { return Text; }
    }

    class ColumnSorter : IComparer
    {
        public int Column;
        public bool Down;
        public int Compare(object x, object y)
        {
            var a = ((ListViewItem)x).SubItems[Column]; var b = ((ListViewItem)y).SubItems[Column];
            int r = a.Tag is long && b.Tag is long ? ((long)a.Tag).CompareTo((long)b.Tag)
                : string.Compare(a.Text, b.Text, StringComparison.CurrentCultureIgnoreCase);
            return Down ? -r : r;
        }
    }

    class SmoothList : ListView
    {
        public readonly ColumnSorter Sorter = new ColumnSorter();
        public SmoothList()
        {
            DoubleBuffered = true;
            View = View.Details; FullRowSelect = true; HideSelection = false; Dock = DockStyle.Fill;
            BorderStyle = BorderStyle.None;
            ListViewItemSorter = Sorter;
            ColumnClick += (s, e) =>
            {
                Sorter.Down = Sorter.Column == e.Column && !Sorter.Down;
                Sorter.Column = e.Column;
                Sort();
            };
        }
    }

    class MainForm : Form
    {
        static readonly Color Blue = Color.FromArgb(0x24, 0x4C, 0xC0), Red = Color.FromArgb(0xD8, 0x2C, 0x30),
            Green = Color.FromArgb(0x12, 0x96, 0x4C), Ink = Color.FromArgb(0x2C, 0x31, 0x3A),
            Quiet = Color.FromArgb(0x6C, 0x74, 0x80), Paper = Color.FromArgb(0xF4, 0xF5, 0xF7);

        readonly ComboBox drives = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 330 };
        readonly Label space = new Label { AutoSize = true, ForeColor = Quiet };
        readonly TabControl tabs = new TabControl { Dock = DockStyle.Fill };
        readonly SmoothList cardList = new SmoothList { AllowDrop = true }, pcList = new SmoothList { CheckBoxes = true };
        readonly ComboBox filter = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 96 };
        readonly TextBox search = new TextBox { Width = 120 };
        readonly Label pcFolderLabel = new Label { AutoSize = true, ForeColor = Quiet };
        readonly CheckBox officialNames = new CheckBox { Text = "Use official game names", Checked = true, AutoSize = true };
        readonly CheckBox getArt = new CheckBox { Text = "Download art", Checked = true, AutoSize = true };
        readonly CheckBox getCheats = new CheckBox { Text = "Download cheats", Checked = true, AutoSize = true };
        readonly PictureBox boxView = NewPicture(), cartView = NewPicture();
        readonly Label previewName = new Label { Dock = DockStyle.Top, Height = 44, TextAlign = ContentAlignment.MiddleCenter, AutoEllipsis = true };
        readonly ProgressBar progress = new ProgressBar { Dock = DockStyle.Fill, Maximum = 1000 };
        readonly Label status = new Label { Dock = DockStyle.Fill, TextAlign = ContentAlignment.MiddleLeft, AutoEllipsis = true };
        readonly Button cancel = new Button { Text = "Cancel", AutoSize = true, Enabled = false };
        readonly Label emptyCard = new Label { Dock = DockStyle.Fill, Height = 72, TextAlign = ContentAlignment.MiddleCenter, ForeColor = Quiet, BackColor = Color.White, AllowDrop = true };
        readonly List<Control> needCard = new List<Control>(), needIdle = new List<Control>();

        Card card;
        readonly SmoothList saveList = new SmoothList { AllowDrop = true };
        readonly Label emptySaves = new Label { Dock = DockStyle.Fill, Height = 72, TextAlign = ContentAlignment.MiddleCenter, ForeColor = Quiet, BackColor = Color.White, AllowDrop = true };
        List<CardGame> games = new List<CardGame>();
        List<CardSave> saves = new List<CardSave>();
        string pcFolder;
        Job running;
        bool filling;

        static PictureBox NewPicture()
        {
            return new PictureBox { Dock = DockStyle.Fill, SizeMode = PictureBoxSizeMode.Zoom, BackColor = Paper, Margin = new Padding(8) };
        }

        public MainForm(string startCard, string startFolder)
        {
            Text = "Super64 Manager";
            Font = new Font("Segoe UI", 9f);
            AutoScaleMode = AutoScaleMode.Dpi;
            AutoScaleDimensions = new SizeF(96, 96);
            ClientSize = new Size(1080, 660);
            MinimumSize = new Size(860, 520);
            StartPosition = FormStartPosition.CenterScreen;
            BackColor = Color.White;
            ForeColor = Ink;
            using (var s = Resources.Open("app.ico")) if (s != null) Icon = new Icon(s);

            BuildCardTab();
            BuildSavesTab();
            BuildPcTab();

            var split = new TableLayoutPanel { Dock = DockStyle.Fill, ColumnCount = 2, RowCount = 1 };
            split.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
            split.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 236));
            split.Controls.Add(tabs, 0, 0);
            tabs.SelectedIndexChanged += (s, e) => ShowPreview();
            split.Controls.Add(BuildPreview(), 1, 0);

            var bottom = new TableLayoutPanel { Dock = DockStyle.Bottom, Height = 42, ColumnCount = 3, Padding = new Padding(10, 6, 10, 6), BackColor = Paper };
            bottom.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
            bottom.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 230));
            bottom.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
            bottom.Controls.Add(status, 0, 0);
            bottom.Controls.Add(progress, 1, 0);
            bottom.Controls.Add(cancel, 2, 0);
            cancel.Click += (s, e) => { if (running != null) { running.Cancelled = true; status.Text = "Stopping..."; } };

            Controls.Add(split);
            Controls.Add(BuildHeader());
            Controls.Add(bottom);

            pcFolder = startFolder ?? Settings.Load("folder");
            Shown += (s, e) => { FindCards(startCard); if (pcFolder != null && Directory.Exists(pcFolder)) ScanPc(); };
            FormClosing += (s, e) =>
            {
                if (running == null) return;
                e.Cancel = true;
                if (MessageBox.Show(this, "Still working on the card. Stop and close when the current file is done?", Text, MessageBoxButtons.YesNo, MessageBoxIcon.Question) == DialogResult.Yes)
                {
                    running.Cancelled = true;
                    closeWhenIdle = true;
                }
            };
            UpdateEnabled();
        }

        bool closeWhenIdle;

        // ---- layout

        Button Command(string text, EventHandler click, bool card, bool primary = false)
        {
            var b = new Button { Text = text, AutoSize = true, Padding = new Padding(6, 2, 6, 2), Margin = new Padding(0, 0, 6, 0), FlatStyle = FlatStyle.Flat, BackColor = primary ? Green : Color.White, ForeColor = primary ? Color.White : Ink };
            b.FlatAppearance.BorderColor = primary ? Green : Color.FromArgb(0xC4, 0xC9, 0xD2);
            b.Click += click;
            (card ? needCard : needIdle).Add(b);
            return b;
        }

        Control BuildHeader()
        {
            var bar = new FlowLayoutPanel { Dock = DockStyle.Top, Height = 58, Padding = new Padding(12, 13, 8, 0), WrapContents = false };
            var big = new Font("Segoe UI", 14f, FontStyle.Bold);
            bar.Controls.Add(new Label { Text = "SUPER", Font = big, ForeColor = Blue, AutoSize = true, Margin = new Padding(0) });
            bar.Controls.Add(new Label { Text = "64", Font = big, ForeColor = Red, AutoSize = true, Margin = new Padding(0, 0, 22, 0) });
            bar.Controls.Add(new Label { Text = "SD card:", AutoSize = true, Margin = new Padding(0, 7, 4, 0) });
            drives.Margin = new Padding(0, 3, 6, 0);
            bar.Controls.Add(drives);
            needIdle.Add(drives);
            bar.Controls.Add(Command("Refresh", (s, e) => FindCards(card == null ? null : card.Root), false));
            space.Margin = new Padding(10, 7, 0, 0);
            bar.Controls.Add(space);
            drives.SelectedIndexChanged += (s, e) => { if (!filling) PickCard(); };
            return bar;
        }

        static FlowLayoutPanel ToolRow()
        {
            return new FlowLayoutPanel { Dock = DockStyle.Top, AutoSize = true, Padding = new Padding(8, 8, 8, 6), BackColor = Color.White };
        }

        void BuildCardTab()
        {
            var page = new TabPage("On the card") { BackColor = Color.White };
            var row = ToolRow();
            row.Controls.Add(Command("Add games...", (s, e) => PickAndAdd(), true, true));
            row.Controls.Add(Command("Get art", (s, e) => GetArt(), true));
            row.Controls.Add(Command("Get cheats", (s, e) => GetCheats(), true));
            row.Controls.Add(Command("Remove", (s, e) => RemoveGames(), true));
            row.Controls.Add(Command("Install menu", (s, e) => InstallMenu(), true));
            filter.Items.AddRange(new object[] { "All games", "N64", "NES", "SNES", "GB", "GBC", "Homebrew" });
            filter.SelectedIndex = 0;
            filter.Margin = new Padding(10, 3, 6, 0);
            search.Margin = new Padding(0, 3, 0, 0);
            row.Controls.Add(filter);
            row.Controls.Add(new Label { Text = "Find:", AutoSize = true, Margin = new Padding(0, 7, 2, 0) });
            row.Controls.Add(search);
            filter.SelectedIndexChanged += (s, e) => ShowGames();
            search.TextChanged += (s, e) => ShowGames();

            cardList.Columns.Add("Name", 310);
            cardList.Columns.Add("System", 80);
            cardList.Columns.Add("Region", 64);
            cardList.Columns.Add("Size", 72, HorizontalAlignment.Right);
            cardList.Columns.Add("Box", 46);
            cardList.Columns.Add("Cart", 46);
            cardList.Columns.Add("Save", 46);
            cardList.Columns.Add("Cheats", 56, HorizontalAlignment.Right);
            cardList.SelectedIndexChanged += (s, e) => ShowPreview();
            cardList.KeyDown += (s, e) =>
            {
                if (e.KeyCode == Keys.Delete && running == null) RemoveGames();
                if (e.Control && e.KeyCode == Keys.A) foreach (ListViewItem i in cardList.Items) i.Selected = true;
            };
            foreach (Control c in new Control[] { cardList, emptyCard })
            {
                c.DragEnter += (s, e) => e.Effect = card != null && running == null && e.Data.GetDataPresent(DataFormats.FileDrop) ? DragDropEffects.Copy : DragDropEffects.None;
                c.DragDrop += (s, e) => Dropped((string[])e.Data.GetData(DataFormats.FileDrop));
            }

            var menu = new ContextMenuStrip();
            menu.Items.Add("Get art", null, (s, e) => GetArt());
            menu.Items.Add("Get cheats", null, (s, e) => GetCheats());
            menu.Items.Add("Choose box picture...", null, (s, e) => ChoosePicture(ArtKind.Box));
            menu.Items.Add("Choose cartridge picture...", null, (s, e) => ChoosePicture(ArtKind.Cart));
            menu.Items.Add("Import save...", null, (s, e) => PickAndImport(Selected().FirstOrDefault()));
            menu.Items.Add("Import cheat file...", null, (s, e) => ImportCheats());
            menu.Items.Add("Delete cheats", null, (s, e) => DeleteCheats());
            menu.Items.Add(new ToolStripSeparator());
            menu.Items.Add("Remove from card", null, (s, e) => RemoveGames());
            menu.Opening += (s, e) => e.Cancel = running != null || cardList.SelectedItems.Count == 0;
            cardList.ContextMenuStrip = menu;

            var body = new TableLayoutPanel { Dock = DockStyle.Fill, ColumnCount = 1, RowCount = 3, Margin = Padding.Empty };
            body.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            body.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            body.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
            body.Controls.Add(row, 0, 0);
            body.Controls.Add(emptyCard, 0, 1);
            body.Controls.Add(cardList, 0, 2);
            page.Controls.Add(body);
            tabs.TabPages.Add(page);
        }

        void BuildSavesTab()
        {
            var page = new TabPage("Saves") { BackColor = Color.White };
            var row = ToolRow();
            row.Controls.Add(Command("Import saves...", (s, e) => PickAndImport(null), true, true));
            row.Controls.Add(Command("Export...", (s, e) => ExportSave(), true));
            row.Controls.Add(Command("Back up", (s, e) => ChangeSaves("Backed up", (c, v) => !v.IsPak && v.Main, (c, v) => c.BackUp(v), "Only saves that are still there can be backed up."), true));
            row.Controls.Add(Command("Restore backup", (s, e) => ChangeSaves("Restored", (c, v) => v.Backup, (c, v) => c.RestoreBackup(v), "There is no backup of that save. Use Back up to make one."), true));
            row.Controls.Add(Command("Restore earlier", (s, e) => ChangeSaves("Restored", (c, v) => v.Earlier, (c, v) => c.RestoreEarlier(v), "There is no earlier version of that save."), true));
            row.Controls.Add(Command("Delete", (s, e) => DeleteSaves(), true));
            row.Controls.Add(Command("Save all to zip...", (s, e) => BackUpSaves(), true));

            saveList.Columns.Add("Game", 330);
            saveList.Columns.Add("System", 104);
            saveList.Columns.Add("Kind", 110);
            saveList.Columns.Add("Status", 230);
            saveList.SelectedIndexChanged += (s, e) => ShowPreview();
            saveList.KeyDown += (s, e) => { if (e.KeyCode == Keys.Delete && running == null) DeleteSaves(); };
            foreach (Control c in new Control[] { saveList, emptySaves })
            {
                c.DragEnter += (s, e) => e.Effect = card != null && running == null && e.Data.GetDataPresent(DataFormats.FileDrop) ? DragDropEffects.Copy : DragDropEffects.None;
                c.DragDrop += (s, e) => ImportSaves((string[])e.Data.GetData(DataFormats.FileDrop), null);
            }
            var menu = new ContextMenuStrip();
            menu.Items.Add("Export...", null, (s, e) => ExportSave());
            var swap = menu.Items.Add("Fix byte order (if the game does not see the save)", null, (s, e) => ChangeSaves("Fixed", (c, v) => CanSwap(v), (c, v) => c.SwapOrder(v), "Only N64 SRAM and FlashRAM saves have a byte order."));
            menu.Opening += (s, e) => { e.Cancel = running != null || saveList.SelectedItems.Count == 0; swap.Enabled = SelectedSaves().Any(CanSwap); };
            saveList.ContextMenuStrip = menu;

            var body = new TableLayoutPanel { Dock = DockStyle.Fill, ColumnCount = 1, RowCount = 3, Margin = Padding.Empty };
            body.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            body.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            body.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
            body.Controls.Add(row, 0, 0);
            body.Controls.Add(emptySaves, 0, 1);
            body.Controls.Add(saveList, 0, 2);
            page.Controls.Add(body);
            tabs.TabPages.Add(page);
        }

        void BuildPcTab()
        {
            var page = new TabPage("On this PC") { BackColor = Color.White };
            var row = ToolRow();
            row.Controls.Add(Command("Choose folder...", (s, e) => PickPcFolder(), false));
            row.Controls.Add(Command("Copy ticked games to card", (s, e) => AddFiles(pcList.CheckedItems.Cast<ListViewItem>().Select(i => (string)i.Tag).ToList()), true, true));
            row.Controls.Add(Command("Tick new", (s, e) => Tick(i => i.SubItems[3].Text == "New"), false));
            row.Controls.Add(Command("Untick all", (s, e) => Tick(i => false), false));
            pcFolderLabel.Margin = new Padding(8, 7, 0, 0);
            row.Controls.Add(pcFolderLabel);
            pcList.Columns.Add("File", 400);
            pcList.Columns.Add("System", 90);
            pcList.Columns.Add("Size", 80, HorizontalAlignment.Right);
            pcList.Columns.Add("Status", 90);
            page.Controls.Add(pcList);
            page.Controls.Add(row);
            tabs.TabPages.Add(page);
        }

        Control BuildPreview()
        {
            var side = new TableLayoutPanel { Dock = DockStyle.Fill, BackColor = Paper, RowCount = 7, ColumnCount = 1, Padding = new Padding(8) };
            side.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            side.RowStyles.Add(new RowStyle(SizeType.Percent, 50));
            side.RowStyles.Add(new RowStyle(SizeType.Percent, 50));
            side.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            side.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            side.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            previewName.Font = new Font("Segoe UI", 9f, FontStyle.Bold);
            side.Controls.Add(previewName, 0, 0);
            side.Controls.Add(boxView, 0, 1);
            side.Controls.Add(cartView, 0, 2);
            side.Controls.Add(new Label { Text = "When adding games:", AutoSize = true, ForeColor = Quiet, Margin = new Padding(3, 8, 3, 2) }, 0, 3);
            side.Controls.Add(officialNames, 0, 4);
            side.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            side.Controls.Add(getArt, 0, 5);
            side.Controls.Add(getCheats, 0, 6);
            return side;
        }

        // ---- jobs

        /// <summary>Runs one thing at a time in the background; <paramref name="done"/> runs in the window.</summary>
        void Run(string title, Action<Job> work, Action<Job> done)
        {
            if (running != null) return;
            var job = new Job();
            running = job;
            status.Text = title;
            progress.Value = 0;
            UpdateEnabled();
            int last = 0;
            job.OnProgress = (text, fraction) =>
            {
                int now = Environment.TickCount;
                if (now - last < 60) return;
                last = now;
                try { BeginInvoke((Action)(() => { if (running == job && !job.Cancelled) { status.Text = text; progress.Value = Math.Max(0, Math.Min(1000, (int)(fraction * 1000))); } })); }
                catch (InvalidOperationException) { }
            };
            var thread = new Thread(() =>
            {
                Exception failure = null;
                try { work(job); }
                catch (OperationCanceledException) { }
                catch (Exception e) { failure = e; }
                BeginInvoke((Action)(() =>
                {
                    running = null;
                    progress.Value = 0;
                    status.Text = job.Cancelled ? "Stopped." : "";
                    UpdateEnabled();
                    if (closeWhenIdle) { Close(); return; }
                    if (failure != null)
                    {
                        status.Text = "Something went wrong.";
                        MessageBox.Show(this, failure.Message, Text, MessageBoxButtons.OK, MessageBoxIcon.Error);
                    }
                    done(job);
                }));
            });
            thread.IsBackground = true;
            thread.Start();
        }

        void UpdateEnabled()
        {
            bool idle = running == null;
            foreach (var c in needIdle) c.Enabled = idle;
            foreach (var c in needCard) c.Enabled = idle && card != null;
            cancel.Enabled = !idle;
        }

        void ShowProblems(Job job, string intro)
        {
            if (job.Problems.Count == 0) return;
            string text = string.Join("\n", job.Problems.Take(12));
            if (job.Problems.Count > 12) text += "\n...and " + (job.Problems.Count - 12) + " more";
            MessageBox.Show(this, intro + "\n\n" + text, Text, MessageBoxButtons.OK, MessageBoxIcon.Warning);
        }

        // ---- choosing a card

        void FindCards(string prefer)
        {
            filling = true;
            drives.Items.Clear();
            string windows = Environment.GetFolderPath(Environment.SpecialFolder.System);
            string system = string.IsNullOrEmpty(windows) ? "/" : Path.GetPathRoot(windows);
            foreach (var d in DriveInfo.GetDrives())
            {
                try
                {
                    if (!d.IsReady || d.RootDirectory.FullName.Equals(system, StringComparison.OrdinalIgnoreCase)) continue;
                    // Some built-in readers call themselves fixed disks, so accept those that already hold the cart's folder.
                    if (d.DriveType != DriveType.Removable && !(d.DriveType == DriveType.Fixed && Directory.Exists(Path.Combine(d.RootDirectory.FullName, "ED64P")))) continue;
                    drives.Items.Add(new CardChoice { Root = d.RootDirectory.FullName, Text = string.Format("{0}  {1}  ({2}, {3})", d.Name, d.VolumeLabel, SizeText(d.TotalSize), d.DriveFormat) });
                }
                catch (IOException) { }
                catch (UnauthorizedAccessException) { }
            }
            if (prefer != null && !drives.Items.Cast<CardChoice>().Any(c => c.Root == prefer) && Directory.Exists(prefer))
                drives.Items.Add(new CardChoice { Root = prefer, Text = prefer });
            drives.Items.Add(new CardChoice { Text = "Choose another folder..." });

            int pick = -1;
            for (int i = 0; i < drives.Items.Count - 1; i++)
            {
                string root = ((CardChoice)drives.Items[i]).Root;
                if (root == prefer) pick = i;
                else if (pick < 0 && prefer == null && Directory.Exists(Path.Combine(root, "ED64P"))) pick = i;
            }
            if (pick < 0 && drives.Items.Count > 1) pick = 0;
            drives.SelectedIndex = pick;
            filling = false;
            if (pick >= 0) PickCard(); else UseCard(null);
        }

        void PickCard()
        {
            var choice = drives.SelectedItem as CardChoice;
            if (choice == null) return;
            if (choice.Root == null)
            {
                string folder = AskFolder("Choose the SD card, or a folder laid out like one");
                FindCards(folder ?? (card == null ? null : card.Root));
                return;
            }
            UseCard(choice.Root);
        }

        void UseCard(string root)
        {
            card = root == null ? null : new Card(root);
            games.Clear();
            saves.Clear();
            ShowGames();
            ShowSaves();
            UpdateEnabled();
            if (card != null) ReloadCard(null);
        }

        void ReloadCard(string finalStatus)
        {
            var target = card;
            List<CardGame> found = null;
            List<CardSave> foundSaves = null;
            string version = null;
            Run("Reading the card...", job => { version = target.FirmwareVersion(); found = target.Games(job); foundSaves = new CardSaves(target).List(found); }, job =>
            {
                if (found != null) games = found;
                if (foundSaves != null) saves = foundSaves;
                ShowGames();
                ShowSaves();
                MarkPcList();
                long free = target.FreeSpace;
                space.Text = string.Format("{0} game{1}{2}", games.Count, games.Count == 1 ? "" : "s", free == long.MaxValue ? "" : "   " + SizeText(free) + " free");
                status.Text = finalStatus ?? (version == null || version == "other" ? "The Super 64 menu is not on this card yet. Use Install menu."
                    : string.CompareOrdinal(version, "1.0.1") < 0 ? "This card has menu " + version + ". Use Install menu to update it to 1.0.1."
                    : "Menu " + version + " is on this card.");
            });
        }

        // ---- lists

        static string SizeText(long bytes)
        {
            if (bytes >= 1L << 30) return ((double)bytes / (1L << 30)).ToString("0.0") + " GB";
            if (bytes >= 1L << 20) return ((double)bytes / (1L << 20)).ToString("0.#") + " MB";
            return Math.Max(1, bytes >> 10) + " KB";
        }

        void ShowGames()
        {
            var keep = new HashSet<string>(Selected().Select(g => g.Path));
            string wanted = filter.SelectedIndex > 0 ? filter.Text : null, text = search.Text.Trim();
            cardList.BeginUpdate();
            cardList.Items.Clear();
            var items = new List<ListViewItem>();
            foreach (var g in games)
            {
                if (wanted != null && g.System.ToString() != wanted) continue;
                if (text.Length > 0 && g.Name.IndexOf(text, StringComparison.CurrentCultureIgnoreCase) < 0) continue;
                var i = new ListViewItem(g.Name) { Tag = g, Selected = keep.Contains(g.Path) };
                i.SubItems.Add(g.System.ToString());
                i.SubItems.Add(Titles.RegionText(Titles.Region(g.Name)));
                i.SubItems.Add(SizeText(g.Size)).Tag = g.Size;
                i.SubItems.Add(g.HasBox ? "Yes" : "-");
                i.SubItems.Add(g.HasCart ? "Yes" : "-");
                i.SubItems.Add(g.HasSave ? "Yes" : "-");
                i.SubItems.Add(g.Cheats > 0 ? g.Cheats.ToString() : "-").Tag = (long)g.Cheats;
                items.Add(i);
            }
            cardList.Items.AddRange(items.ToArray());
            cardList.EndUpdate();
            emptyCard.Text = card == null ? "Put the Super 64's SD card in this PC, then press Refresh."
                : games.Count == 0 ? "No games on this card yet.\nDrop files or folders here, or use Add games." : "Nothing matches.";
            bool empty = items.Count == 0;
            emptyCard.Text = empty ? emptyCard.Text : "";
            emptyCard.Height = empty ? 72 : 1;
            ShowPreview();
        }

        List<CardGame> Selected() { return cardList.SelectedItems.Cast<ListViewItem>().Select(i => (CardGame)i.Tag).ToList(); }

        void ShowPreview()
        {
            var s = SelectedSaves().FirstOrDefault();
            var g = tabs.SelectedIndex == 1 ? (s == null ? null : s.Game) : cardList.SelectedItems.Count > 0 ? (CardGame)cardList.SelectedItems[0].Tag : null;
            previewName.Text = tabs.SelectedIndex == 1 && s != null && g == null ? s.Name.Replace("&", "&&") : g == null ? "" : g.Name.Replace("&", "&&");
            SetPicture(boxView, g, ArtKind.Box);
            SetPicture(cartView, g, ArtKind.Cart);
        }

        void SetPicture(PictureBox view, CardGame g, ArtKind kind)
        {
            var old = view.Image;
            view.Image = null;
            if (old != null) old.Dispose();
            if (g == null || card == null) return;
            try
            {
                string path = card.ArtPath(g.Path, kind);
                if (File.Exists(path)) view.Image = Art.Unpack(File.ReadAllBytes(path));
            }
            catch (IOException) { }
        }

        // ---- commands

        string AskFolder(string text)
        {
            using (var d = new FolderBrowserDialog { Description = text, ShowNewFolderButton = false })
                return d.ShowDialog(this) == DialogResult.OK && Directory.Exists(d.SelectedPath) ? d.SelectedPath : null;
        }

        static bool CanAdd(string file)
        {
            return Rom.LooksLikeGame(file) || Path.GetExtension(file).Equals(".zip", StringComparison.OrdinalIgnoreCase);
        }

        static List<string> Expand(IEnumerable<string> paths)
        {
            var list = new List<string>();
            foreach (string p in paths)
            {
                if (Directory.Exists(p)) { list.AddRange(Files(p)); }
                else if (CanAdd(p)) list.Add(p);
            }
            return list.OrderBy(f => f, StringComparer.CurrentCultureIgnoreCase).ToList();
        }

        /// <summary>Like Directory.GetFiles with subfolders, but folders we may not open are passed over.</summary>
        static IEnumerable<string> Files(string folder)
        {
            string[] files, folders;
            try { files = Directory.GetFiles(folder); folders = Directory.GetDirectories(folder); }
            catch (UnauthorizedAccessException) { yield break; }
            catch (IOException) { yield break; }
            foreach (string f in files) if (CanAdd(f)) yield return f;
            foreach (string d in folders)
            {
                if ((File.GetAttributes(d) & FileAttributes.ReparsePoint) != 0) continue;
                foreach (string f in Files(d)) yield return f;
            }
        }

        void PickAndAdd()
        {
            using (var d = new OpenFileDialog
            {
                Multiselect = true,
                Title = "Add games",
                Filter = "Games|*.z64;*.n64;*.v64;*.nes;*.sfc;*.smc;*.gb;*.gbc;*.zip;*.rom;*.bin|All files|*.*"
            })
                if (d.ShowDialog(this) == DialogResult.OK) AddFiles(d.FileNames.ToList());
        }

        void AddFiles(List<string> files)
        {
            if (card == null || running != null) return;
            if (files.Count == 0) { status.Text = "No games to add."; return; }
            var target = card;
            bool names = officialNames.Checked, art = getArt.Checked, cheats = getCheats.Checked;
            Card.AddResult result = null;
            Run("Adding games...", job => result = target.Add(files, names, art, cheats, job), job =>
            {
                string text = result == null ? "Stopped." : string.Format("Added {0} game{1}{2}.", result.Added, result.Added == 1 ? "" : "s",
                    result.Skipped > 0 ? ", " + result.Skipped + " already on the card" : "");
                ShowProblems(job, "Some files need a look:");
                ReloadCard(text);
            });
        }

        void GetArt()
        {
            var chosen = Selected();
            bool replace = false;
            if (chosen.Count == 0) chosen = games.Where(g => !g.HasBox || !g.HasCart).ToList();
            else replace = chosen.All(g => g.HasBox && g.HasCart);
            if (chosen.Count == 0) { status.Text = "Every game already has art."; return; }
            var target = card;
            int added = 0;
            Run("Finding art...", job => added = target.FetchArt(chosen, replace, job), job =>
            {
                ShowProblems(job, "Some art could not be downloaded:");
                ReloadCard(string.Format("Added {0} picture{1} for {2} game{3}.", added, added == 1 ? "" : "s", chosen.Count, chosen.Count == 1 ? "" : "s"));
            });
        }

        void GetCheats()
        {
            var chosen = Selected().Where(g => g.System != GameSystem.Homebrew).ToList();
            if (chosen.Count == 0 && Selected().Count > 0) { status.Text = "There are no cheat lists for homebrew."; return; }
            if (chosen.Count == 0) chosen = games.Where(g => g.Cheats == 0 && g.System != GameSystem.Homebrew).ToList();
            if (chosen.Count == 0) { status.Text = "Every game already has cheats. Select games to look for new ones."; return; }
            int got = 0, without = 0;
            Run("Finding cheats...", job => got = Cheats.Fetch(chosen, job, out without), job =>
            {
                ShowProblems(job, "Some cheats could not be downloaded:");
                ReloadCard(string.Format("{0} game{1} now {2} cheats.{3}", got, got == 1 ? "" : "s", got == 1 ? "has" : "have",
                    without > 0 ? (without == 1 ? " One has none online." : " " + without + " have none online.") : ""));
            });
        }

        void ImportCheats()
        {
            var g = Selected().FirstOrDefault();
            if (g == null) return;
            using (var d = new OpenFileDialog { Title = "Choose a cheat file for " + g.Name, Filter = "RetroArch cheat files|*.cht|All files|*.*" })
            {
                if (d.ShowDialog(this) != DialogResult.OK) return;
                try { status.Text = Cheats.Import(g, d.FileName) + " cheats for " + g.Name + "."; }
                catch (IOException e) { MessageBox.Show(this, e.Message, Text); return; }
                g.Cheats = CheatFile.Count(g.Path);
                ShowGames();
            }
        }

        void DeleteCheats()
        {
            var chosen = Selected().Where(g => g.Cheats > 0).ToList();
            if (chosen.Count == 0) { status.Text = "There are no cheats to delete."; return; }
            string what = chosen.Count == 1 ? "\"" + chosen[0].Name + "\"" : chosen.Count + " games";
            if (MessageBox.Show(this, "Delete the cheats of " + what + " from the card?", Text, MessageBoxButtons.OKCancel, MessageBoxIcon.Warning, MessageBoxDefaultButton.Button2) != DialogResult.OK) return;
            Run("Deleting cheats...", job => { foreach (var g in chosen) File.Delete(CheatFile.PathFor(g.Path)); }, job => ReloadCard("Cheats deleted."));
        }

        void ChoosePicture(ArtKind kind)
        {
            var g = Selected().FirstOrDefault();
            if (g == null) return;
            using (var d = new OpenFileDialog { Title = "Choose a picture for " + g.Name, Filter = "Pictures|*.png;*.jpg;*.jpeg;*.bmp;*.gif" })
            {
                if (d.ShowDialog(this) != DialogResult.OK) return;
                try { using (var b = Art.Load(File.ReadAllBytes(d.FileName))) card.SetArt(g.Path, kind, b); }
                catch (ArgumentException) { MessageBox.Show(this, "That file is not a picture this program can read.", Text); return; }
                if (kind == ArtKind.Box) g.HasBox = true; else g.HasCart = true;
                ShowGames();
            }
        }

        void RemoveGames()
        {
            var chosen = Selected();
            if (chosen.Count == 0) { status.Text = "Select the games to remove first."; return; }
            string what = chosen.Count == 1 ? "\"" + chosen[0].Name + "\"" : chosen.Count + " games";
            if (MessageBox.Show(this, "Delete " + what + " from the card? This cannot be undone.\n\nIts art and cheats go too. Saves are kept.", Text, MessageBoxButtons.OKCancel, MessageBoxIcon.Warning, MessageBoxDefaultButton.Button2) != DialogResult.OK) return;
            var target = card;
            Run("Removing...", job => target.Remove(chosen), job => ReloadCard("Removed " + what + "."));
        }

        void BackUpSaves()
        {
            using (var d = new SaveFileDialog { Title = "Back up saves", Filter = "Zip file|*.zip", FileName = "Super64 saves " + DateTime.Now.ToString("yyyy-MM-dd") + ".zip" })
            {
                if (d.ShowDialog(this) != DialogResult.OK) return;
                var target = card;
                int count = 0;
                Run("Backing up saves...", job => count = target.BackUpSaves(d.FileName, job), job =>
                    status.Text = count == 0 ? "There are no saves on this card." : "Backed up " + count + " save files.");
            }
        }

        void InstallMenu()
        {
            string version = card.FirmwareVersion();
            string text = version == "other"
                ? "Install the Super 64 menu on " + card.Root + "?\n\nThe menu that is there now will be kept as ED64P\\OS64P-old.v64. To go back, delete OS64P.v64 and rename that file."
                : "Install Super 64 menu 1.0.1 and the NES, SNES and Game Boy emulators on " + card.Root + "?\n\nGames and saves are not touched.";
            if (MessageBox.Show(this, text, Text, MessageBoxButtons.OKCancel, MessageBoxIcon.Question) != DialogResult.OK) return;
            var target = card;
            Run("Installing...", job => target.InstallFirmware(job), job => ReloadCard(job.Cancelled ? "Stopped." : null));
        }

        // ---- saves

        List<CardSave> SelectedSaves() { return saveList.SelectedItems.Cast<ListViewItem>().Select(i => (CardSave)i.Tag).ToList(); }

        static bool CanSwap(CardSave s)
        {
            if (s.IsPak || !s.Main || s.Game == null) return false;
            try { return SaveTarget.For(s.Game).OrderMatters; } catch (IOException) { return false; }
        }

        void ShowSaves()
        {
            var keep = new HashSet<string>(SelectedSaves().Select(s => s.Path));
            saveList.BeginUpdate();
            saveList.Items.Clear();
            foreach (var s in saves)
            {
                string kind = s.IsPak ? (s.Path.EndsWith("note", StringComparison.OrdinalIgnoreCase) || s.Path.EndsWith("mpkn", StringComparison.OrdinalIgnoreCase) ? "One note" : "Whole pak") : "";
                try { if (s.Game != null) kind = SaveTarget.For(s.Game).Describe(); } catch (IOException) { }
                var status = new List<string>();
                if (!s.IsPak && s.Game == null) status.Add("Game not on card");
                if (!s.Main) status.Add("Deleted");
                if (s.Backup) status.Add("Backup kept");
                if (s.Earlier) status.Add("Earlier save kept");
                var i = new ListViewItem(s.Name) { Tag = s, Selected = keep.Contains(s.Path) };
                i.SubItems.Add(s.IsPak ? "Controller Pak" : s.Game == null ? "" : s.Game.System.ToString());
                i.SubItems.Add(kind);
                i.SubItems.Add(string.Join(", ", status));
                if (!s.Main || (!s.IsPak && s.Game == null)) i.ForeColor = Quiet;
                saveList.Items.Add(i);
            }
            saveList.EndUpdate();
            emptySaves.Text = saves.Count > 0 ? "" : card == null ? "Put the Super 64's SD card in this PC, then press Refresh." : "No saves on this card yet.\nDrop downloaded saves here, or use Import saves.";
            emptySaves.Height = saves.Count > 0 ? 1 : 72;
            ShowPreview();
        }

        void Dropped(string[] paths)
        {
            var saveFiles = paths.Where(p => File.Exists(p) && SaveFile.LooksLikeSave(p)).ToArray();
            var rest = paths.Except(saveFiles).ToArray();
            if (rest.Length > 0) AddFiles(Expand(rest));
            else ImportSaves(saveFiles, null);
        }

        void PickAndImport(CardGame game)
        {
            using (var d = new OpenFileDialog
            {
                Multiselect = game == null,
                Title = game == null ? "Import saves" : "Import a save for " + game.Name,
                Filter = "Saves|*.sav;*.srm;*.sra;*.fla;*.eep;*.mpk;*.pak;*.n64;*.zip|All files|*.*"
            })
                if (d.ShowDialog(this) == DialogResult.OK) ImportSaves(d.FileNames, game);
        }

        void ImportSaves(string[] paths, CardGame game)
        {
            if (card == null || running != null) return;
            if (games.Count == 0) { MessageBox.Show(this, "Add the games to the card first, so their saves have somewhere to go.", Text, MessageBoxButtons.OK, MessageBoxIcon.Information); return; }
            var files = new List<SaveFile>();
            var problems = new List<string>();
            foreach (string p in paths.SelectMany(p => Directory.Exists(p) ? Directory.GetFiles(p) : new[] { p }))
            {
                try
                {
                    var found = SaveFile.Open(p);
                    if (found.Count == 0) problems.Add(Path.GetFileName(p) + ": no save in this file");
                    files.AddRange(found);
                }
                catch (Exception e) { if (!(e is IOException || e is InvalidDataException || e is UnauthorizedAccessException)) throw; problems.Add(Path.GetFileName(p) + ": " + e.Message); }
            }

            var store = new CardSaves(card);
            int added = 0;
            for (int i = 0; i < files.Count; i++)
            {
                using (var ask = new ImportForm(files[i], games, game, files.Count > 1 ? string.Format("Import save {0} of {1}", i + 1, files.Count) : "Import save", store))
                {
                    var answer = ask.ShowDialog(this);
                    if (answer == DialogResult.Cancel) break;
                    if (answer == DialogResult.OK) added += ask.Added;
                }
            }
            if (problems.Count > 0) MessageBox.Show(this, "Some files need a look:\n\n" + string.Join("\n", problems.Take(12)), Text, MessageBoxButtons.OK, MessageBoxIcon.Warning);
            if (added > 0) tabs.SelectedIndex = 1;
            ReloadCard(added == 0 ? "No saves imported." : string.Format("Imported {0} save{1}.", added, added == 1 ? "" : "s"));
        }

        void ExportSave()
        {
            var s = SelectedSaves().FirstOrDefault();
            if (s == null) { status.Text = "Select a save first."; return; }
            try
            {
                if (s.IsPak)
                {
                    using (var d = new SaveFileDialog { Title = "Export Controller Pak", FileName = s.Name, Filter = "Controller Pak|*" + (Path.GetExtension(s.Path).ToLowerInvariant() == ".pak" ? ".mpk" : Path.GetExtension(s.Path)) })
                        if (d.ShowDialog(this) == DialogResult.OK) { File.WriteAllBytes(d.FileName, File.ReadAllBytes(s.Path)); status.Text = "Exported " + s.Name + "."; }
                    return;
                }
                if (!s.Main) { status.Text = "This save was deleted. Restore it first."; return; }
                if (s.Game == null) { MessageBox.Show(this, "The game this save belongs to is not on the card, so there is no telling which kind it is. Add the game first.", Text, MessageBoxButtons.OK, MessageBoxIcon.Information); return; }
                var target = SaveTarget.For(s.Game);
                byte[] data = File.ReadAllBytes(s.Path);
                string ext;
                SaveFormat.FromCard(target, data, ExportStyle.Emulator, out ext);
                string filter = target.IsN64 ? "Project64 and similar|*" + ext + "|RetroArch|*.srm|Flashcarts and dumpers|*" + ext : "Most emulators|*.sav|RetroArch|*.srm";
                using (var d = new SaveFileDialog { Title = "Export save", FileName = s.Name, Filter = filter })
                {
                    if (d.ShowDialog(this) != DialogResult.OK) return;
                    var style = d.FilterIndex == 2 ? ExportStyle.RetroArch : d.FilterIndex == 3 ? ExportStyle.Flashcart : ExportStyle.Emulator;
                    File.WriteAllBytes(d.FileName, SaveFormat.FromCard(target, data, style, out ext));
                    status.Text = "Exported " + s.Name + ".";
                }
            }
            catch (SaveException e) { MessageBox.Show(this, e.Message, Text, MessageBoxButtons.OK, MessageBoxIcon.Information); }
            catch (IOException e) { MessageBox.Show(this, e.Message, Text, MessageBoxButtons.OK, MessageBoxIcon.Error); }
        }

        void ChangeSaves(string done, Func<CardSaves, CardSave, bool> can, Action<CardSaves, CardSave> change, string cannot)
        {
            var chosen = SelectedSaves();
            if (chosen.Count == 0) { status.Text = "Select a save first."; return; }
            var store = new CardSaves(card);
            var usable = chosen.Where(s => can(store, s)).ToList();
            if (usable.Count == 0) { status.Text = cannot; return; }
            Run("Working on saves...", job => { foreach (var s in usable) { job.Check(); change(store, s); } }, job =>
                ReloadCard(usable.Count == 1 ? done + " " + usable[0].Name + "." : done + " " + usable.Count + " saves."));
        }

        void DeleteSaves()
        {
            var chosen = SelectedSaves();
            if (chosen.Count == 0) { status.Text = "Select a save first."; return; }
            string what = chosen.Count == 1 ? "\"" + chosen[0].Name + "\"" : chosen.Count + " saves";
            bool final = chosen.Any(s => s.IsPak || !s.Main);
            if (MessageBox.Show(this, "Delete " + what + "?\n\n" + (final ? "This cannot be undone." : "Restore earlier brings it back."), Text, MessageBoxButtons.OKCancel, MessageBoxIcon.Warning, MessageBoxDefaultButton.Button2) != DialogResult.OK) return;
            ChangeSaves("Deleted", (c, s) => true, (c, s) => c.Delete(s), "");
        }

        // ---- games on this PC

        void PickPcFolder()
        {
            string folder = AskFolder("Choose the folder with your games");
            if (folder == null) return;
            pcFolder = folder;
            Settings.Save("folder", folder);
            ScanPc();
        }

        void ScanPc()
        {
            if (running != null)
            {
                // The card is being read at start-up; try again when that is done.
                var wait = new System.Windows.Forms.Timer { Interval = 200 };
                wait.Tick += (s, e) => { if (running == null) { wait.Dispose(); ScanPc(); } };
                wait.Start();
                return;
            }
            string before = status.Text;
            List<string> files = null;
            pcFolderLabel.Text = pcFolder;
            Run("Looking for games in " + pcFolder, job => files = Files(pcFolder).ToList(), job =>
            {
                if (files == null) return;
                pcList.BeginUpdate();
                pcList.Items.Clear();
                foreach (string f in files)
                {
                    string ext = Path.GetExtension(f).ToLowerInvariant();
                    var i = new ListViewItem(Path.GetFileName(f)) { Tag = f };
                    i.SubItems.Add(ext == ".zip" ? "Zip" : ext == ".nes" ? "NES" : ext == ".sfc" || ext == ".smc" ? "SNES" : ext == ".gb" ? "GB" : ext == ".gbc" ? "GBC" : "N64");
                    long size = new FileInfo(f).Length;
                    i.SubItems.Add(SizeText(size)).Tag = size;
                    i.SubItems.Add("New");
                    pcList.Items.Add(i);
                }
                pcList.EndUpdate();
                MarkPcList();
                Tick(i => i.SubItems[3].Text == "New");
                status.Text = before;
            });
        }

        /// <summary>Compares by title and region, since names may have been tidied up on the way to the card.</summary>
        void MarkPcList()
        {
            var have = new HashSet<string>(games.Select(g => Titles.Key(g.Name) + Titles.Region(g.Name)));
            var exact = new HashSet<string>(games.Select(g => g.Name), StringComparer.OrdinalIgnoreCase);
            foreach (ListViewItem i in pcList.Items)
            {
                string name = Path.GetFileNameWithoutExtension((string)i.Tag);
                bool on = exact.Contains(name) || have.Contains(Titles.Key(name) + Titles.Region(name));
                i.SubItems[3].Text = on ? "On card" : "New";
                i.ForeColor = on ? Quiet : Ink;
                if (on) i.Checked = false;
            }
        }

        void Tick(Func<ListViewItem, bool> want) { foreach (ListViewItem i in pcList.Items) i.Checked = want(i); }
    }

    /// <summary>Asks which game one downloaded save is for, and shows what was recognized.</summary>
    class ImportForm : Form
    {
        class Choice { public CardGame Game; public override string ToString() { return Game == null ? "Choose a game..." : Game.Name + "   (" + Game.System + ")"; } }

        readonly SaveFile file;
        readonly CardSaves store;
        readonly List<byte[]> paks;
        readonly ComboBox gameBox = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 420 };
        readonly RadioButton console = new RadioButton { Text = "A real cartridge or a flashcart", AutoSize = true }, emulator = new RadioButton { Text = "A PC emulator", AutoSize = true };
        readonly Label orderTitle = new Label { AutoSize = true, Margin = new Padding(3, 12, 3, 2) };
        readonly Label note = new Label { AutoSize = true, MaximumSize = new Size(420, 0), Margin = new Padding(3, 12, 3, 3) };
        readonly Button ok = new Button { Text = "Import", AutoSize = true };
        byte[] converted;
        public int Added;

        public ImportForm(SaveFile file, List<CardGame> games, CardGame fixedGame, string title, CardSaves store)
        {
            this.file = file;
            this.store = store;
            paks = SaveFormat.Paks(file.Data);
            Text = title;
            Font = new Font("Segoe UI", 9f);
            AutoScaleMode = AutoScaleMode.Dpi;
            AutoScaleDimensions = new SizeF(96, 96);
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = MinimizeBox = ShowInTaskbar = false;
            StartPosition = FormStartPosition.CenterParent;
            BackColor = Color.White;
            AutoSize = true;
            AutoSizeMode = AutoSizeMode.GrowAndShrink;

            var column = new FlowLayoutPanel { FlowDirection = FlowDirection.TopDown, WrapContents = false, AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink, Padding = new Padding(14), Location = new Point(0, 0) };
            column.Controls.Add(new Label { Text = file.Name.Replace("&", "&&"), Font = new Font(Font, FontStyle.Bold), AutoSize = true, MaximumSize = new Size(420, 0) });
            bool pakOnly = paks.Count > 0 && file.Data.Length != 0x48800;
            column.Controls.Add(new Label { Text = pakOnly ? "Goes with this game (only used for its name):" : "This save is for:", AutoSize = true, Margin = new Padding(3, 12, 3, 2) });
            column.Controls.Add(gameBox);
            column.Controls.Add(orderTitle);
            column.Controls.Add(console);
            column.Controls.Add(emulator);
            column.Controls.Add(note);
            var buttons = new FlowLayoutPanel { AutoSize = true, FlowDirection = FlowDirection.LeftToRight, Margin = new Padding(0, 14, 0, 0) };
            var skip = new Button { Text = "Skip", AutoSize = true, DialogResult = DialogResult.Ignore };
            var cancel = new Button { Text = "Cancel", AutoSize = true, DialogResult = DialogResult.Cancel };
            buttons.Controls.AddRange(new Control[] { ok, skip, cancel });
            column.Controls.Add(buttons);
            Controls.Add(column);
            AcceptButton = ok;
            CancelButton = cancel;

            bool sure;
            var order = SaveFormat.GuessOrder(file.Name, file.Data, out sure);
            orderTitle.Text = sure ? "Where it comes from (worked out from the save):" : "Where does it come from? (this is a guess)";
            console.Checked = order == ByteOrder.Console;
            emulator.Checked = !console.Checked;

            var match = fixedGame ?? CardSaves.Match(file.Name, games);
            gameBox.Items.Add(new Choice());
            gameBox.SelectedIndex = 0;
            foreach (var g in games.OrderBy(g => g.Name, StringComparer.CurrentCultureIgnoreCase))
            {
                gameBox.Items.Add(new Choice { Game = g });
                if (g == match) gameBox.SelectedIndex = gameBox.Items.Count - 1;
            }
            gameBox.SelectedIndexChanged += (s, e) => Check();
            console.CheckedChanged += (s, e) => Check();
            ok.Click += (s, e) => Import();
            Check();
        }

        CardGame Game { get { return ((Choice)gameBox.SelectedItem).Game; } }

        void Check()
        {
            converted = null;
            bool showOrder = false;
            string text = "", pakText = paks.Count == 0 ? "" : paks.Count == 1 ? "It holds a Controller Pak. That goes to Pak backups, ready to copy to a real pak from the cart's Saves screen." : "It holds " + paks.Count + " Controller Paks. Those go to Pak backups.";
            if (Game != null && !(paks.Count > 0 && file.Data.Length != 0x48800))
            {
                try
                {
                    var target = SaveTarget.For(Game);
                    showOrder = target.OrderMatters;
                    converted = SaveFormat.ToCard(target, file.Name, file.Data, emulator.Checked ? ByteOrder.Emulator : ByteOrder.Console);
                    text = "Fits: " + target.Describe() + ".";
                    if (File.Exists(Card.SavePath(Game.Path))) text += " The save on the card now is kept as the earlier save.";
                }
                catch (SaveException e) { text = e.Message; }
                catch (IOException e) { text = e.Message; }
            }
            else if (Game == null && paks.Count == 0) text = "Pick the game this save belongs to.";
            orderTitle.Visible = console.Visible = emulator.Visible = showOrder;
            note.Text = (converted == null && paks.Count > 0 ? "" : text) + (pakText.Length > 0 && text.Length > 0 && converted != null ? "\n" : "") + pakText;
            note.ForeColor = converted != null || paks.Count > 0 ? Color.FromArgb(0x12, 0x96, 0x4C) : Color.FromArgb(0xD8, 0x2C, 0x30);
            ok.Enabled = converted != null || paks.Count > 0;
        }

        void Import()
        {
            try
            {
                if (converted != null) { store.Write(Card.SavePath(Game.Path), converted); Added++; }
                for (int i = 0; i < paks.Count; i++) { store.ImportPak(paks[i], (Game != null ? Game.Name : Path.GetFileNameWithoutExtension(file.Name)) + (paks.Count > 1 ? " pak " + (i + 1) : "")); Added++; }
                DialogResult = DialogResult.OK;
            }
            catch (Exception e)
            {
                if (!(e is IOException || e is UnauthorizedAccessException)) throw;
                MessageBox.Show(this, e.Message, Text, MessageBoxButtons.OK, MessageBoxIcon.Error);
            }
        }
    }

    static class Settings
    {
        static string PathOf(string name) { return Path.Combine(Web.CacheFolder, name + ".txt"); }
        public static string Load(string name) { try { return File.ReadAllText(PathOf(name)); } catch (IOException) { return null; } }
        public static void Save(string name, string value)
        {
            try { Directory.CreateDirectory(Web.CacheFolder); File.WriteAllText(PathOf(name), value); } catch (IOException) { }
        }
    }
}
