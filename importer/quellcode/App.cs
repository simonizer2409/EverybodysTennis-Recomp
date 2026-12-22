// Windows-11-App-Huelle: zeigt index.html (aus dem Ordner der EXE) in einem eigenen Fenster
// mit Mica-Hintergrund, eigener Titelleiste, echten Fensterknoepfen und Andock-Layouts.
// Daten liegen im Ordner der EXE. Bauen: bauen.ps1 (csc.exe aus .NET Framework 4.x, keine Installation).
//
// ANPASSEN: nur der Block "App-Einstellungen" in class App.

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.Http;
using System.Reflection;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Threading.Tasks;
using System.Windows.Forms;
using Microsoft.Web.WebView2.Core;
using Microsoft.Web.WebView2.WinForms;

[assembly: AssemblyTitle("PS2-Charakter-Importer")]
[assembly: AssemblyProduct("PS2-Charakter-Importer")]
[assembly: AssemblyVersion("1.0.0.0")]
[assembly: AssemblyFileVersion("1.0.0.0")]

static class App
{
    // ===== App-Einstellungen =====
    public const string Name = "PS2-Importer";               // Fenstertitel, Ordner in %LOCALAPPDATA%, Mutex-Name
    public const string Language = "de-DE";
    public const int PortFrom = 8870, PortTo = 8890;      // pro App einen eigenen Bereich waehlen
    public const int StartWidth = 1440, StartHeight = 920, MinWidth = 1060, MinHeight = 640;   // in DIP (100 %)
    // Hosts, die /api/fetch abrufen darf (leer = /api/fetch aus). Beispiel: @"(^|\.)example\.com$"
    public const string FetchHosts = "";
    // =============================

    public const string SdkVersion = "1.0.4370.26";
    public static string Root, LocalDir, BinDir;

    [DllImport("user32.dll")] static extern bool SetProcessDpiAwarenessContext(IntPtr value);

    [STAThread]
    static void Main()
    {
        try { SetProcessDpiAwarenessContext(new IntPtr(-4)); } catch { }   // PER_MONITOR_AWARE_V2: scharf bei jeder Skalierung
        Root = Path.GetDirectoryName(Path.GetFullPath(Application.ExecutablePath));
        LocalDir = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), Name);
        BinDir = Path.Combine(LocalDir, "bin", SdkVersion);
        AppDomain.CurrentDomain.AssemblyResolve += Resolve;
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        Run();
    }

    static Assembly Resolve(object sender, ResolveEventArgs a)
    {
        string n = new AssemblyName(a.Name).Name;
        if (n == "Microsoft.Web.WebView2.Core" || n == "Microsoft.Web.WebView2.WinForms")
        {
            string f = Path.Combine(BinDir, n + ".dll");
            if (File.Exists(f)) return Assembly.LoadFrom(f);
        }
        return null;
    }

    // Die WebView2-DLLs stecken als Ressourcen in der EXE und werden nach %LOCALAPPDATA% entpackt
    static void ExtractLibs()
    {
        Directory.CreateDirectory(BinDir);
        Assembly asm = Assembly.GetExecutingAssembly();
        foreach (string name in new[] { "Microsoft.Web.WebView2.Core.dll", "Microsoft.Web.WebView2.WinForms.dll", "WebView2Loader.dll" })
        {
            using (Stream s = asm.GetManifestResourceStream(name))
            {
                if (s == null) continue;
                string target = Path.Combine(BinDir, name);
                if (File.Exists(target) && new FileInfo(target).Length == s.Length) continue;
                using (FileStream fs = File.Create(target)) s.CopyTo(fs);
            }
        }
    }

    [MethodImpl(MethodImplOptions.NoInlining)]   // WebView2-Typen erst nach AssemblyResolve laden
    static void Run()
    {
        bool created;
        Mutex mutex = new Mutex(true, @"Local\" + Name + ".Instanz", out created);
        if (!created)
        {
            try { using (EventWaitHandle ev = EventWaitHandle.OpenExisting(@"Local\" + Name + ".Zeigen")) ev.Set(); } catch { }
            return;
        }
        EventWaitHandle showEvent = new EventWaitHandle(false, EventResetMode.AutoReset, @"Local\" + Name + ".Zeigen");

        if (!File.Exists(Path.Combine(Root, "index.html")))
        {
            MessageBox.Show("index.html wurde nicht gefunden.\n\nDie EXE muss neben index.html liegen.\n\nOrdner: " + Root, Name, MessageBoxButtons.OK, MessageBoxIcon.Error);
            return;
        }
        try { ExtractLibs(); }
        catch (Exception ex) { MessageBox.Show("Programmdateien konnten nicht entpackt werden:\n" + ex.Message, Name, MessageBoxButtons.OK, MessageBoxIcon.Error); return; }

        Server server = new Server(Root);
        if (!server.Start())
        {
            MessageBox.Show("Kein freier Port gefunden (" + PortFrom + "-" + PortTo + ").", Name, MessageBoxButtons.OK, MessageBoxIcon.Error);
            return;
        }
        MainForm form = new MainForm(server);
        Thread waiter = new Thread(() => { while (true) { showEvent.WaitOne(); try { form.BeginInvoke(new Action(form.BringToFrontNow)); } catch { } } });
        waiter.IsBackground = true;
        waiter.Start();
        Application.Run(form);
        server.Stop();
        GC.KeepAlive(mutex);
    }
}

// ---------------------------------------------------------------------------
// Hauptfenster
// ---------------------------------------------------------------------------
class MainForm : Form
{
    readonly Server server;
    readonly WebView2 web;
    bool closeReady, closing;
    readonly bool customFrame = MicaSupported;     // eigene Titelleiste nur ab Windows 11 22H2
    readonly float scale;
    Rectangle captionBtns = Rectangle.Empty;       // Fensterknoepfe (Client-Koordinaten)
    int captionH;
    bool active = true;

    public MainForm(Server server)
    {
        this.server = server;
        try { string t = File.ReadAllText(ThemeFile).Trim(); if (t == "light" || t == "dark") ThemeSetting = t; } catch { }
        Text = App.Name;
        try { Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch { }
        StartPosition = FormStartPosition.Manual;
        using (Graphics g = Graphics.FromHwnd(IntPtr.Zero)) scale = g.DpiX / 96f;
        MinimumSize = new Size((int)(App.MinWidth * scale), (int)(App.MinHeight * scale));
        RestoreBounds_();
        web = new WebView2();
        web.Dock = DockStyle.Fill;
        if (MicaSupported)
        {
            BackColor = Color.Black;                       // Schwarz = durchsichtig fuer DWM, dahinter Mica
            web.DefaultBackgroundColor = Color.Transparent;
        }
        else
        {
            BackColor = DarkMode ? Color.FromArgb(0x20, 0x20, 0x20) : Color.FromArgb(0xF3, 0xF3, 0xF3);
            web.DefaultBackgroundColor = BackColor;
        }
        Controls.Add(web);
        Load += (s, e) => InitWeb();
        if (customFrame)
        {
            SizeChanged += (s, e) => UpdateCaption();
            Activated += (s, e) => { active = true; PushHost(); };
            Deactivate += (s, e) => { active = false; PushHost(); };
        }
        Microsoft.Win32.SystemEvents.UserPreferenceChanged += OnUserPreferenceChanged;
        FormClosed += (s, e) => Microsoft.Win32.SystemEvents.UserPreferenceChanged -= OnUserPreferenceChanged;
    }

    static bool MicaSupported
    {
        get
        {
            try
            {
                object v = Microsoft.Win32.Registry.GetValue(@"HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\Windows NT\CurrentVersion", "CurrentBuildNumber", "0");
                int b; return int.TryParse(v as string, out b) && b >= 22621;
            }
            catch { return false; }
        }
    }

    // Alles, was die Oberflaeche vom Fenster wissen muss -> window.winHost / winApplyHost(...)
    string HostJs()
    {
        string a = AccentJs();
        string extra = ",active:" + (active ? "true" : "false");
        if (customFrame && captionH > 0)
            extra += ",caption:{w:" + Math.Max(0, ClientSize.Width - captionBtns.Left) + ",h:" + captionH + ",inset:" + OffscreenTop + ",scale:" + scale.ToString(System.Globalization.CultureInfo.InvariantCulture) + "}";
        return a.Substring(0, a.Length - 1) + extra + "}";
    }

    void PushHost()
    {
        try { if (web != null && web.CoreWebView2 != null) web.CoreWebView2.ExecuteScriptAsync("window.winApplyHost&&winApplyHost(" + HostJs() + ")"); } catch { }
    }

    // Akzentfarbe aus Personalisierung > Farben (AccentPalette: 8 RGBA-Farben, hell -> dunkel)
    static string AccentJs()
    {
        string light = null, dark = null;
        try
        {
            byte[] p = Microsoft.Win32.Registry.GetValue(@"HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Explorer\Accent", "AccentPalette", null) as byte[];
            if (p != null && p.Length >= 32)
            {
                dark = string.Format("#{0:X2}{1:X2}{2:X2}", p[4], p[5], p[6]);       // Light2: Akzent im dunklen Design
                light = string.Format("#{0:X2}{1:X2}{2:X2}", p[16], p[17], p[18]);   // Dark1: Akzent im hellen Design
            }
        }
        catch { }
        return "{native:true" + (light != null ? ",accentLight:'" + light + "',accentDark:'" + dark + "'" : "") + "}";
    }

    void OnUserPreferenceChanged(object sender, Microsoft.Win32.UserPreferenceChangedEventArgs e)
    {
        if (e.Category != Microsoft.Win32.UserPreferenceCategory.General && e.Category != Microsoft.Win32.UserPreferenceCategory.Color && e.Category != Microsoft.Win32.UserPreferenceCategory.VisualStyle) return;
        try { BeginInvoke(new Action(() => { ApplyFrame(); UpdateCaption(); PushHost(); })); } catch { }
    }

    // Farbmodus aus den App-Einstellungen: "system", "light" oder "dark" (Seite schickt {cmd:'theme',value})
    static string ThemeSetting = "system";
    static string ThemeFile { get { return Path.Combine(App.LocalDir, "farbmodus.txt"); } }

    void SetTheme(string value)
    {
        if (value != "light" && value != "dark") value = "system";
        if (value == ThemeSetting) return;
        ThemeSetting = value;
        try { Directory.CreateDirectory(App.LocalDir); File.WriteAllText(ThemeFile, value); } catch { }
        ApplyColorScheme();
        ApplyFrame();
    }

    void ApplyColorScheme()
    {
        try
        {
            if (web == null || web.CoreWebView2 == null) return;
            web.CoreWebView2.Profile.PreferredColorScheme = ThemeSetting == "dark" ? CoreWebView2PreferredColorScheme.Dark
                : ThemeSetting == "light" ? CoreWebView2PreferredColorScheme.Light : CoreWebView2PreferredColorScheme.Auto;
        }
        catch { }
    }

    static bool DarkMode
    {
        get
        {
            if (ThemeSetting == "dark") return true;
            if (ThemeSetting == "light") return false;
            try
            {
                object v = Microsoft.Win32.Registry.GetValue(@"HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize", "AppsUseLightTheme", 1);
                return v is int && (int)v == 0;
            }
            catch { return false; }
        }
    }

    [DllImport("dwmapi.dll")] static extern int DwmSetWindowAttribute(IntPtr hwnd, int attr, ref int value, int size);
    [StructLayout(LayoutKind.Sequential)] struct MARGINS { public int Left, Right, Top, Bottom; }
    [DllImport("dwmapi.dll")] static extern int DwmExtendFrameIntoClientArea(IntPtr hwnd, ref MARGINS m);
    [StructLayout(LayoutKind.Sequential)] struct RECT { public int Left, Top, Right, Bottom; }
    [StructLayout(LayoutKind.Sequential)] struct NCCALCSIZE_PARAMS { public RECT r0, r1, r2; public IntPtr pos; }
    [DllImport("dwmapi.dll")] static extern bool DwmDefWindowProc(IntPtr hwnd, int msg, IntPtr wParam, IntPtr lParam, out IntPtr result);
    [DllImport("dwmapi.dll")] static extern int DwmGetWindowAttribute(IntPtr hwnd, int attr, out RECT value, int size);
    [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr hwnd, out RECT r);
    [DllImport("user32.dll")] static extern bool IsZoomed(IntPtr hwnd);
    [DllImport("user32.dll")] static extern uint GetDpiForWindow(IntPtr hwnd);
    [DllImport("user32.dll")] static extern bool SetWindowPos(IntPtr hwnd, IntPtr after, int x, int y, int cx, int cy, uint flags);

    const int WM_NCCALCSIZE = 0x0083, WM_NCHITTEST = 0x0084, WM_DPICHANGED = 0x02E0;
    const int HTCLIENT = 1, HTCAPTION = 2, HTTOP = 12, HTTOPLEFT = 13, HTTOPRIGHT = 14;

    uint Dpi { get { try { return GetDpiForWindow(Handle); } catch { return (uint)(96 * scale); } } }
    // Maximiert ragt das Fenster oben ueber den Bildschirm; so viele Pixel rueckt die Oberflaeche nach unten (--tb-inset)
    int OffscreenTop
    {
        get
        {
            if (!IsHandleCreated || !IsZoomed(Handle)) return 0;
            try { Screen sc = Screen.FromHandle(Handle); return Math.Max(0, sc.WorkingArea.Top - PointToScreen(Point.Empty).Y); } catch { return 0; }
        }
    }
    int TopBorder { get { return Math.Max(4, (int)Math.Round(5 * Dpi / 96.0)); } }

    protected override void OnHandleCreated(EventArgs e)
    {
        base.OnHandleCreated(e);
        ApplyFrame();
        if (customFrame) SetWindowPos(Handle, IntPtr.Zero, 0, 0, 0, 0, 0x0027);   // SWP_FRAMECHANGED|NOMOVE|NOSIZE|NOZORDER
    }

    protected override void WndProc(ref Message m)
    {
        if (customFrame && IsHandleCreated)
        {
            IntPtr res;
            // Fensterknoepfe inkl. Andock-Layouts zeichnet und bedient Windows selbst
            if (DwmDefWindowProc(m.HWnd, m.Msg, m.WParam, m.LParam, out res)) { m.Result = res; return; }
            if (m.Msg == WM_NCCALCSIZE && m.WParam != IntPtr.Zero)
            {
                NCCALCSIZE_PARAMS p = (NCCALCSIZE_PARAMS)Marshal.PtrToStructure(m.LParam, typeof(NCCALCSIZE_PARAMS));
                int top = p.r0.Top;
                base.WndProc(ref m);
                p = (NCCALCSIZE_PARAMS)Marshal.PtrToStructure(m.LParam, typeof(NCCALCSIZE_PARAMS));
                // WICHTIG: oben KEIN Versatz, auch nicht maximiert - sonst sind die Fensterknoepfe maximiert tot.
                p.r0.Top = top;
                Marshal.StructureToPtr(p, m.LParam, false);
                m.Result = IntPtr.Zero;
                return;
            }
            if (m.Msg == WM_NCHITTEST)
            {
                base.WndProc(ref m);
                if (m.Result.ToInt32() == HTCLIENT)
                {
                    long lp = m.LParam.ToInt64();
                    Point pt = PointToClient(new Point((short)(lp & 0xFFFF), (short)((lp >> 16) & 0xFFFF)));
                    int b = TopBorder;
                    if (!IsZoomed(m.HWnd) && pt.Y < b) m.Result = (IntPtr)(pt.X < b * 2 ? HTTOPLEFT : pt.X >= ClientSize.Width - b * 2 ? HTTOPRIGHT : HTTOP);
                    else if (pt.Y < captionH) m.Result = (IntPtr)HTCAPTION;
                }
                return;
            }
            if (m.Msg == WM_DPICHANGED)
            {
                RECT r = (RECT)Marshal.PtrToStructure(m.LParam, typeof(RECT));
                SetWindowPos(m.HWnd, IntPtr.Zero, r.Left, r.Top, r.Right - r.Left, r.Bottom - r.Top, 0x0014);
                m.Result = IntPtr.Zero;
                UpdateCaption();
                return;
            }
        }
        base.WndProc(ref m);
    }

    // Lage der Fensterknoepfe ermitteln; dort und am oberen Rand (Groesse aendern) wird die WebView ausgespart
    void UpdateCaption()
    {
        if (!customFrame || !IsHandleCreated || web == null) return;
        try
        {
            RECT b, w;
            if (DwmGetWindowAttribute(Handle, 5, out b, 16) != 0 || !GetWindowRect(Handle, out w)) return;   // DWMWA_CAPTION_BUTTON_BOUNDS
            Point tl = PointToClient(new Point(w.Left + b.Left, w.Top + b.Top));
            Point br = PointToClient(new Point(w.Left + b.Right, w.Top + b.Bottom));
            captionBtns = Rectangle.FromLTRB(tl.X, Math.Min(0, tl.Y), br.X + 2, br.Y);
            captionH = Math.Max(br.Y, (int)(32 * Dpi / 96.0));
            Region rg = new Region(new Rectangle(0, 0, Math.Max(1, web.Width), Math.Max(1, web.Height)));
            rg.Exclude(captionBtns);
            if (WindowState != FormWindowState.Maximized) rg.Exclude(new Rectangle(0, 0, web.Width, TopBorder));
            Region old = web.Region;
            web.Region = rg;
            if (old != null) old.Dispose();
            PushHost();
        }
        catch { }
    }

    void ApplyFrame()
    {
        try
        {
            int dark = DarkMode ? 1 : 0;
            DwmSetWindowAttribute(Handle, 20, ref dark, 4);           // DWMWA_USE_IMMERSIVE_DARK_MODE
            if (MicaSupported)
            {
                int mica = 2;                                         // DWMSBT_MAINWINDOW = Mica (4 = Mica Alt, 3 = Acrylic)
                DwmSetWindowAttribute(Handle, 38, ref mica, 4);       // DWMWA_SYSTEMBACKDROP_TYPE
                MARGINS mg = new MARGINS { Left = -1, Right = -1, Top = -1, Bottom = -1 };
                DwmExtendFrameIntoClientArea(Handle, ref mg);
            }
            else if (web != null)
            {
                BackColor = DarkMode ? Color.FromArgb(0x20, 0x20, 0x20) : Color.FromArgb(0xF3, 0xF3, 0xF3);
                web.DefaultBackgroundColor = BackColor;
            }
        }
        catch { }
    }

    public void BringToFrontNow()
    {
        if (WindowState == FormWindowState.Minimized) WindowState = FormWindowState.Normal;
        Show(); Activate();
        TopMost = true; TopMost = false;
    }

    async void InitWeb()
    {
        try
        {
            CoreWebView2Environment.SetLoaderDllFolderPath(App.BinDir);
            CoreWebView2EnvironmentOptions opts = new CoreWebView2EnvironmentOptions();
            opts.Language = App.Language;
            CoreWebView2Environment env = await CoreWebView2Environment.CreateAsync(null, Path.Combine(App.LocalDir, "WebView2"), opts);
            await web.EnsureCoreWebView2Async(env);
        }
        catch (WebView2RuntimeNotFoundException)
        {
            if (MessageBox.Show(this, "Benoetigt wird die \"Microsoft Edge WebView2 Runtime\" (bei Windows 11 vorinstalliert).\n\nDownload-Seite jetzt oeffnen?", App.Name, MessageBoxButtons.YesNo, MessageBoxIcon.Warning) == DialogResult.Yes)
                OpenExternal("https://developer.microsoft.com/microsoft-edge/webview2/");
            closeReady = true; Close(); return;
        }
        catch (Exception ex)
        {
            MessageBox.Show(this, "Das Programmfenster konnte nicht gestartet werden:\n" + ex.Message, App.Name, MessageBoxButtons.OK, MessageBoxIcon.Error);
            closeReady = true; Close(); return;
        }

        CoreWebView2 cw = web.CoreWebView2;
        cw.Settings.AreDefaultScriptDialogsEnabled = false;
        cw.Settings.IsStatusBarEnabled = false;
        cw.Settings.IsGeneralAutofillEnabled = false;
        cw.Settings.IsPasswordAutosaveEnabled = false;
        cw.Settings.IsSwipeNavigationEnabled = false;
        bool debug = Environment.GetCommandLineArgs().Any(a => a == "--debug");   // --debug: F12 / Neu laden erlaubt
        cw.Settings.AreBrowserAcceleratorKeysEnabled = debug;
        cw.Settings.AreDevToolsEnabled = debug;
        ApplyColorScheme();
        cw.Settings.IsNonClientRegionSupportEnabled = customFrame;   // CSS app-region:drag = Titelleiste
        UpdateCaption();
        await cw.AddScriptToExecuteOnDocumentCreatedAsync("window.winHost=" + HostJs() + ";");
        cw.NavigationCompleted += (s, e) => PushHost();
        cw.PermissionRequested += (s, e) =>
        {
            if (e.PermissionKind == CoreWebView2PermissionKind.ClipboardRead && IsInternal(e.Uri)) e.State = CoreWebView2PermissionState.Allow;
        };
        cw.NewWindowRequested += (s, e) => { e.Handled = true; OpenExternal(e.Uri); };
        cw.NavigationStarting += (s, e) => { if (!IsInternal(e.Uri)) { e.Cancel = true; OpenExternal(e.Uri); } };
        cw.ScriptDialogOpening += OnScriptDialog;
        cw.DownloadStarting += OnDownload;
        cw.WebMessageReceived += (s, e) =>
        {
            string msg = null;
            try { msg = e.TryGetWebMessageAsString(); } catch { }
            if (msg == null) return;
            if (msg == "closeok") { BeginInvoke(new Action(() => { closeReady = true; Close(); })); return; }
            Match cmd = Regex.Match(msg, "\"cmd\"\\s*:\\s*\"(\\w+)\"");
            if (!cmd.Success) return;
            switch (cmd.Groups[1].Value)
            {
                case "openFolder":
                    try { Process.Start("explorer.exe", "\"" + App.Root + "\""); } catch { }
                    break;
                case "theme":
                    Match tm = Regex.Match(msg, "\"value\"\\s*:\\s*\"(\\w+)\"");
                    if (tm.Success) { string v = tm.Groups[1].Value; BeginInvoke(new Action(() => SetTheme(v))); }
                    break;
                case "pickIso": BeginInvoke(new Action(PickIso)); break;
                case "pickFolder": BeginInvoke(new Action(PickFolder)); break;
                case "showExport": BeginInvoke(new Action(() => { string f = Engine.LastFolder; if (f != null && Directory.Exists(f)) try { Process.Start("explorer.exe", "\"" + f + "\""); } catch { } })); break;
            }
        };
        cw.Navigate(server.Url);
    }

    void Reply(string what, string value) { try { web.CoreWebView2.ExecuteScriptAsync("window.hostReply&&hostReply(" + Server.J(what) + "," + Server.J(value) + ")"); } catch { } }

    void PickIso()
    {
        using (OpenFileDialog d = new OpenFileDialog())
        {
            d.Title = "PS2-Abbild waehlen".Replace("ae", "\u00e4");
            d.Filter = "PS2-Abbild (*.iso)|*.iso|Alle Dateien (*.*)|*.*";
            if (d.ShowDialog(this) == DialogResult.OK) Reply("iso", d.FileName);
        }
    }

    void PickFolder()
    {
        using (FolderBrowserDialog d = new FolderBrowserDialog())
        {
            d.Description = "Ordner f\u00fcr den Export";
            if (d.ShowDialog(this) == DialogResult.OK) Reply("folder", d.SelectedPath);
        }
    }

    bool IsInternal(string uri)
    {
        if (string.IsNullOrEmpty(uri)) return true;
        if (uri.StartsWith(server.Url, StringComparison.OrdinalIgnoreCase)) return true;
        return uri.StartsWith("about:") || uri.StartsWith("blob:") || uri.StartsWith("data:");
    }

    static void OpenExternal(string uri)
    {
        Uri u;
        if (Uri.TryCreate(uri, UriKind.Absolute, out u) && (u.Scheme == "http" || u.Scheme == "https" || u.Scheme == "mailto"))
        {
            try { Process.Start(new ProcessStartInfo(u.AbsoluteUri) { UseShellExecute = true }); } catch { }
        }
    }

    // alert/confirm/prompt als Windows-Dialoge (besser: eigener dlg() in der Seite)
    void OnScriptDialog(object sender, CoreWebView2ScriptDialogOpeningEventArgs e)
    {
        CoreWebView2Deferral def = e.GetDeferral();
        BeginInvoke(new Action(() =>
        {
            try
            {
                switch (e.Kind)
                {
                    case CoreWebView2ScriptDialogKind.Alert:
                        MessageBox.Show(this, e.Message, App.Name, MessageBoxButtons.OK, MessageBoxIcon.Information); e.Accept(); break;
                    case CoreWebView2ScriptDialogKind.Confirm:
                        if (MessageBox.Show(this, e.Message, App.Name, MessageBoxButtons.OKCancel, MessageBoxIcon.Question) == DialogResult.OK) e.Accept(); break;
                    default: e.Accept(); break;
                }
            }
            finally { def.Complete(); }
        }));
    }

    // Downloads aus der Seite (a[download], Blob) mit "Speichern unter"
    void OnDownload(object sender, CoreWebView2DownloadStartingEventArgs e)
    {
        CoreWebView2Deferral def = e.GetDeferral();
        BeginInvoke(new Action(() =>
        {
            try
            {
                using (SaveFileDialog dlg = new SaveFileDialog())
                {
                    string name = Path.GetFileName(e.ResultFilePath), ext = Path.GetExtension(name);
                    dlg.Title = "Speichern unter";
                    dlg.FileName = name;
                    dlg.InitialDirectory = Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments);
                    dlg.Filter = (string.IsNullOrEmpty(ext) ? "" : ext.TrimStart('.').ToUpper() + "-Datei (*" + ext + ")|*" + ext + "|") + "Alle Dateien (*.*)|*.*";
                    if (dlg.ShowDialog(this) == DialogResult.OK) { e.ResultFilePath = dlg.FileName; e.Handled = true; }
                    else e.Cancel = true;
                }
            }
            finally { def.Complete(); }
        }));
    }

    // Vor dem Schliessen darf die Seite noch speichern: window.winBeforeClose (async) wird abgewartet (max. 5 s)
    protected override void OnFormClosing(FormClosingEventArgs e)
    {
        if (!closeReady && web.CoreWebView2 != null)
        {
            e.Cancel = true;
            if (closing) return;
            closing = true;
            try
            {
                web.CoreWebView2.ExecuteScriptAsync(
                    "(async()=>{try{if(window.winBeforeClose)await window.winBeforeClose();}catch(e){}window.chrome.webview.postMessage('closeok');})();");
            }
            catch { closeReady = true; }
            System.Windows.Forms.Timer t = new System.Windows.Forms.Timer();
            t.Interval = closeReady ? 1 : 5000;
            t.Tick += (a, b) => { t.Stop(); closeReady = true; Close(); };
            t.Start();
            return;
        }
        SaveBounds();
        base.OnFormClosing(e);
    }

    string BoundsFile { get { return Path.Combine(App.LocalDir, "fenster.txt"); } }

    void RestoreBounds_()
    {
        Rectangle wa = Screen.PrimaryScreen.WorkingArea;
        Size = new Size(Math.Min((int)(App.StartWidth * scale), wa.Width - 80), Math.Min((int)(App.StartHeight * scale), wa.Height - 60));
        Location = new Point(wa.Left + (wa.Width - Width) / 2, wa.Top + (wa.Height - Height) / 2);
        try
        {
            string[] p = File.ReadAllText(BoundsFile).Trim().Split(',');   // v2,x,y,w,h,max|normal (echte Pixel)
            if (p[0] != "v2") return;
            Rectangle r = new Rectangle(int.Parse(p[1]), int.Parse(p[2]), int.Parse(p[3]), int.Parse(p[4]));
            if (r.Width >= MinimumSize.Width / 2 && r.Height >= MinimumSize.Height / 2 && Screen.AllScreens.Any(sc => sc.WorkingArea.IntersectsWith(new Rectangle(r.X, r.Y, r.Width, 60))))
                Bounds = r;
            if (p.Length > 5 && p[5] == "max") WindowState = FormWindowState.Maximized;
        }
        catch { }
    }

    void SaveBounds()
    {
        try
        {
            Rectangle r = WindowState == FormWindowState.Normal ? Bounds : RestoreBounds;
            Directory.CreateDirectory(App.LocalDir);
            File.WriteAllText(BoundsFile, "v2," + r.X + "," + r.Y + "," + r.Width + "," + r.Height + "," + (WindowState == FormWindowState.Maximized ? "max" : "normal"));
        }
        catch { }
    }
}

// ---------------------------------------------------------------------------
// Lokaler Mini-Server (nur localhost, nur fuer das eigene Fenster)
//   GET  /api/ping
//   GET  /api/data?name=x   -> data\x.json (oder {} wenn neu)
//   PUT  /api/data?name=x   -> speichern (tmp + Kopie, taegliche Sicherung in backups\, die letzten 5)
//   GET  /api/fetch?url=... -> Seite abrufen (nur Hosts aus App.FetchHosts, umgeht CORS)
//   alles andere: statische Dateien aus dem App-Ordner (keine .exe/.dll/.cs/.ps1/.bat)
// ---------------------------------------------------------------------------
class Server
{
    readonly string root, dataDir, backupDir;
    readonly object ioLock = new object();
    readonly HttpClient client;
    HttpListener listener;
    public int Port;
    public string Url { get { return "http://localhost:" + Port + "/"; } }
    static readonly Encoding Utf8 = new UTF8Encoding(false);

    public Server(string root)
    {
        this.root = root;
        dataDir = Path.Combine(root, "data");
        backupDir = Path.Combine(root, "backups");
        try { ServicePointManager.SecurityProtocol |= SecurityProtocolType.Tls12; } catch { }
        HttpClientHandler h = new HttpClientHandler();
        h.AutomaticDecompression = DecompressionMethods.GZip | DecompressionMethods.Deflate;
        client = new HttpClient(h);
        client.Timeout = TimeSpan.FromSeconds(25);
        client.DefaultRequestHeaders.TryAddWithoutValidation("User-Agent", "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/130.0.0.0 Safari/537.36");
        client.DefaultRequestHeaders.TryAddWithoutValidation("Accept-Language", App.Language + "," + App.Language.Substring(0, 2) + ";q=0.9,en;q=0.7");
    }

    public bool Start()
    {
        for (int p = App.PortFrom; p <= App.PortTo; p++)
        {
            try
            {
                HttpListener l = new HttpListener();
                l.Prefixes.Add("http://localhost:" + p + "/");
                l.Start();
                listener = l; Port = p;
                Task.Run(() => Loop());
                return true;
            }
            catch { }
        }
        return false;
    }

    public void Stop() { try { listener.Stop(); } catch { } }

    async Task Loop()
    {
        while (listener.IsListening)
        {
            HttpListenerContext ctx;
            try { ctx = await listener.GetContextAsync(); } catch { break; }
            HttpListenerContext c = ctx;
            Task.Run(() => HandleSafe(c));
        }
    }

    void HandleSafe(HttpListenerContext ctx)
    {
        try { Handle(ctx); }
        catch (Exception ex)
        {
            Exception inner = ex is AggregateException && ex.InnerException != null ? ex.InnerException : ex;
            try { SendJson(ctx, 500, "{\"error\":" + J(inner.Message) + "}"); } catch { }
        }
    }

    public static string J(string s)
    {
        if (s == null) return "null";
        StringBuilder b = new StringBuilder("\"");
        foreach (char ch in s)
        {
            switch (ch)
            {
                case '"': b.Append("\\\""); break;
                case '\\': b.Append("\\\\"); break;
                case '\n': b.Append("\\n"); break;
                case '\r': b.Append("\\r"); break;
                case '\t': b.Append("\\t"); break;
                default: if (ch < 0x20) b.Append("\\u").Append(((int)ch).ToString("x4")); else b.Append(ch); break;
            }
        }
        return b.Append('"').ToString();
    }

    static void Send(HttpListenerContext ctx, int status, string type, byte[] bytes)
    {
        HttpListenerResponse res = ctx.Response;
        res.StatusCode = status;
        res.ContentType = type;
        res.Headers.Add("Cache-Control", "no-store");
        res.ContentLength64 = bytes.Length;
        if (bytes.Length > 0) res.OutputStream.Write(bytes, 0, bytes.Length);
        res.OutputStream.Close();
    }
    static void SendJson(HttpListenerContext ctx, int status, string json) { Send(ctx, status, "application/json; charset=utf-8", Utf8.GetBytes(json)); }
    static void SendError(HttpListenerContext ctx, int status, string msg) { SendJson(ctx, status, "{\"error\":" + J(msg) + "}"); }
    static byte[] ReadBody(HttpListenerContext ctx) { using (MemoryStream ms = new MemoryStream()) { ctx.Request.InputStream.CopyTo(ms); return ms.ToArray(); } }

    static string Mime(string path)
    {
        switch (Path.GetExtension(path).ToLowerInvariant())
        {
            case ".html": return "text/html; charset=utf-8";
            case ".js": return "text/javascript; charset=utf-8";
            case ".css": return "text/css; charset=utf-8";
            case ".json": return "application/json; charset=utf-8";
            case ".png": return "image/png";
            case ".jpg": case ".jpeg": return "image/jpeg";
            case ".webp": return "image/webp";
            case ".gif": return "image/gif";
            case ".svg": return "image/svg+xml";
            case ".ico": return "image/x-icon";
            case ".woff2": return "font/woff2";
            default: return "application/octet-stream";
        }
    }

    void SaveData(string name, byte[] bytes)
    {
        string text = Utf8.GetString(bytes).Trim().TrimStart('﻿');
        if (!(text.StartsWith("{") || text.StartsWith("["))) throw new Exception("Kein JSON.");
        string file = Path.Combine(dataDir, name + ".json");
        lock (ioLock)
        {
            Directory.CreateDirectory(dataDir);
            if (File.Exists(file))
            {
                Directory.CreateDirectory(backupDir);
                string daily = Path.Combine(backupDir, name + "-" + DateTime.Now.ToString("yyyy-MM-dd") + ".json");
                if (!File.Exists(daily)) File.Copy(file, daily);
                foreach (FileInfo old in new DirectoryInfo(backupDir).GetFiles(name + "-*.json").OrderByDescending(f => f.Name).Skip(5))
                {
                    try { old.Delete(); } catch { }
                }
            }
            string tmp = file + ".tmp";
            File.WriteAllBytes(tmp, bytes);
            File.Copy(tmp, file, true);
            File.Delete(tmp);
        }
    }

    void Handle(HttpListenerContext ctx)
    {
        HttpListenerRequest req = ctx.Request;
        string path = Uri.UnescapeDataString(req.Url.AbsolutePath);
        string method = req.HttpMethod;

        if (path == "/api/ping") { SendJson(ctx, 200, "{\"ok\":true,\"app\":" + J(App.Name) + "}"); return; }

        if (path == "/api/data")
        {
            string name = req.QueryString["name"] ?? "";
            if (!Regex.IsMatch(name, "^[a-z0-9_-]{1,40}$")) { SendError(ctx, 400, "Ungueltiger Name"); return; }
            string file = Path.Combine(dataDir, name + ".json");
            if (method == "GET")
            {
                byte[] data;
                lock (ioLock) { data = File.Exists(file) ? File.ReadAllBytes(file) : Utf8.GetBytes("{}"); }
                Send(ctx, 200, "application/json; charset=utf-8", data);
                return;
            }
            if (method == "PUT" || method == "POST") { SaveData(name, ReadBody(ctx)); SendJson(ctx, 200, "{\"ok\":true}"); return; }
        }

        // engine.py: nur vom eigenen Fenster (eigener Kopf, den fremde Seiten ohne Freigabe nicht schicken koennen)
        if (path == "/api/engine" && method == "POST")
        {
            if (req.Headers["X-Importer"] != "1") { SendError(ctx, 403, "Nicht erlaubt"); return; }
            SendJson(ctx, 200, Engine.Run(req.QueryString["cmd"], req.QueryString["iso"], req.QueryString["pc"], req.QueryString["out"], ReadBody(ctx)));
            return;
        }
        if (path == "/api/defaults") { SendJson(ctx, 200, "{\"out\":" + J(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "PS2-Charaktere")) + "}"); return; }
        if (path.StartsWith("/cache/"))
        {
            string cf = Path.GetFullPath(Path.Combine(Engine.Cache, path.Substring(7).Replace('/', '\\')));
            if (cf.StartsWith(Engine.Cache + "\\", StringComparison.OrdinalIgnoreCase) && File.Exists(cf)) { Send(ctx, 200, cf.EndsWith(".wav") ? "audio/wav" : Mime(cf), File.ReadAllBytes(cf)); return; }
            SendError(ctx, 404, "Nicht gefunden"); return;
        }

        if (path == "/api/fetch" && App.FetchHosts.Length > 0)
        {
            Uri u;
            if (!Uri.TryCreate(req.QueryString["url"], UriKind.Absolute, out u) || u.Scheme != "https" || !Regex.IsMatch(u.Host, App.FetchHosts, RegexOptions.IgnoreCase))
            {
                SendError(ctx, 400, "Diese Adresse darf nicht abgerufen werden."); return;
            }
            HttpResponseMessage resp = client.GetAsync(u.AbsoluteUri).GetAwaiter().GetResult();
            byte[] bytes = resp.Content.ReadAsByteArrayAsync().GetAwaiter().GetResult();
            if ((int)resp.StatusCode >= 400) { SendError(ctx, 502, "Die Seite antwortete mit Status " + (int)resp.StatusCode + "."); return; }
            string type = resp.Content.Headers.ContentType != null ? resp.Content.Headers.ContentType.ToString() : "text/html; charset=utf-8";
            Send(ctx, 200, type, bytes);
            return;
        }

        if (path == "/") path = "/index.html";
        string full;
        try { full = Path.GetFullPath(Path.Combine(root, path.TrimStart('/').Replace('/', '\\'))); }
        catch { SendError(ctx, 404, "Nicht gefunden"); return; }
        string rootSlash = root.TrimEnd('\\') + "\\";
        if (full.StartsWith(rootSlash, StringComparison.OrdinalIgnoreCase) && File.Exists(full) &&
            !Regex.IsMatch(full, @"\.(ps1|bat|cmd|tmp|exe|dll|cs)$", RegexOptions.IgnoreCase) &&
            !full.StartsWith(Path.Combine(root, "backups") + "\\", StringComparison.OrdinalIgnoreCase))
        {
            Send(ctx, 200, Mime(full), File.ReadAllBytes(full));
            return;
        }
        SendError(ctx, 404, "Nicht gefunden");
    }
}

// ---------------------------------------------------------------------------
// Liest die Disc und schreibt das Exportpaket: quellcode\engine.py mit dem Python des Projekts
// ---------------------------------------------------------------------------
static class Engine
{
    public static string Cache { get { return Path.Combine(App.LocalDir, "cache"); } }
    public static string LastFolder;
    static readonly object one = new object();

    static string Python()
    {
        string own = Path.Combine(App.Root, "python.txt");      // optional: Pfad zu python.exe
        if (File.Exists(own)) return File.ReadAllText(own).Trim();
        string l = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), @"Python\bin\python.exe");
        if (File.Exists(l)) return l;
        foreach (string p in (Environment.GetEnvironmentVariable("PATH") ?? "").Split(';'))
        {
            try { string f = Path.Combine(p.Trim(), "python.exe"); if (File.Exists(f) && f.IndexOf("WindowsApps", StringComparison.OrdinalIgnoreCase) < 0) return f; } catch { }
        }
        return null;
    }

    static string Q(string s) { return "\"" + (s ?? "").Replace("\"", "").TrimEnd('\\') + "\""; }

    public static string Run(string cmd, string iso, string pc, string outDir, byte[] body)
    {
        string py = Python();
        if (py == null) return "{\"error\":\"Python 3 wurde nicht gefunden. Der Pfad zu python.exe kann in python.txt neben dem Programm stehen.\"}";
        if (string.IsNullOrEmpty(iso) || !File.Exists(iso)) return "{\"error\":\"Das Abbild wurde nicht gefunden.\",\"missing\":true}";
        string args = "-I " + Q(Path.Combine(App.Root, @"quellcode\engine.py")) + " ";
        lock (one)
        {
            Directory.CreateDirectory(Cache);
            if (cmd == "scan") args += "scan " + Q(iso) + " " + Q(Cache);
            else if (cmd == "load" && Regex.IsMatch(pc ?? "", @"^\d{1,2}$")) args += "load " + Q(iso) + " " + Q(Cache) + " " + pc;
            else if (cmd == "export" && !string.IsNullOrEmpty(outDir))
            {
                string job = Path.Combine(App.LocalDir, "auftrag.json");
                File.WriteAllBytes(job, body);
                args += "export " + Q(iso) + " " + Q(Cache) + " " + Q(job) + " " + Q(outDir);
            }
            else return "{\"error\":\"Unbekannter Befehl\"}";
            ProcessStartInfo si = new ProcessStartInfo(py, args) { UseShellExecute = false, CreateNoWindow = true, RedirectStandardOutput = true, RedirectStandardError = true, StandardOutputEncoding = Encoding.UTF8 };
            using (Process p = Process.Start(si))
            {
                StringBuilder err = new StringBuilder();
                p.ErrorDataReceived += (s, e) => { if (e.Data != null) err.AppendLine(e.Data); };
                p.BeginErrorReadLine();
                string r = p.StandardOutput.ReadToEnd();
                p.WaitForExit();
                if (r.Length == 0) return "{\"error\":" + Server.J("Das Einlesen ist abgebrochen. " + err.ToString().Trim()) + "}";
                if (cmd == "export") { Match m = Regex.Match(r, "\"folder\": (\"(?:[^\"\\\\]|\\\\.)*\")"); if (m.Success) LastFolder = Regex.Unescape(m.Groups[1].Value.Trim('"')); }
                return r;
            }
        }
    }
}