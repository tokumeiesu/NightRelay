using System;
using System.Collections;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Threading.Tasks;
using System.Web.Script.Serialization;
using System.Windows.Forms;
using Microsoft.Web.WebView2.Core;
using Microsoft.Web.WebView2.WinForms;

namespace NightRelayLauncherApp {
    static class Program {
        [STAThread]
        static int Main(string[] args) {
            // Ensure TLS 1.2 / 1.3 for GitHub Releases API on .NET Framework 4.6.2+
            try {
                ServicePointManager.SecurityProtocol |= (SecurityProtocolType)3072 | (SecurityProtocolType)12288;
            } catch {
                try { ServicePointManager.SecurityProtocol |= (SecurityProtocolType)3072; } catch { }
            }
            ServicePointManager.DefaultConnectionLimit = 8;

            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            string storeMode = null;
            string rootOverride = null;
            bool smokeTest = false;
            bool smokeModal = false;
            bool smokeMenu = false;
            bool smokeLiveApi = false;
            string smokeTab = null;
            string smokeState = null;
            string smokeOut = null;
            List<string> gameArgs = new List<string>();
            for (int i = 0; i < args.Length; i++) {
                string a = args[i];
                if (a.StartsWith("--store=", StringComparison.OrdinalIgnoreCase)) {
                    storeMode = a.Substring(8).Trim().ToLowerInvariant();
                } else if (string.Equals(a, "--root", StringComparison.OrdinalIgnoreCase) && i + 1 < args.Length) {
                    rootOverride = args[++i];
                } else if (string.Equals(a, "--smoke-test", StringComparison.OrdinalIgnoreCase)) {
                    smokeTest = true;
                } else if (string.Equals(a, "--smoke-modal", StringComparison.OrdinalIgnoreCase)) {
                    smokeModal = true;
                } else if (string.Equals(a, "--smoke-menu", StringComparison.OrdinalIgnoreCase)) {
                    smokeMenu = true;
                } else if (string.Equals(a, "--smoke-live-api", StringComparison.OrdinalIgnoreCase)) {
                    smokeLiveApi = true;
                } else if (string.Equals(a, "--smoke-tab", StringComparison.OrdinalIgnoreCase) && i + 1 < args.Length) {
                    smokeTab = args[++i];
                } else if (string.Equals(a, "--smoke-state", StringComparison.OrdinalIgnoreCase) && i + 1 < args.Length) {
                    smokeState = args[++i];
                } else if (string.Equals(a, "--smoke-out", StringComparison.OrdinalIgnoreCase) && i + 1 < args.Length) {
                    smokeOut = args[++i];
                } else {
                    gameArgs.Add(a);
                }
            }
            try {
                Application.Run(new LauncherForm(storeMode, rootOverride, gameArgs, smokeTest, smokeModal, smokeMenu, smokeLiveApi, smokeTab, smokeState, smokeOut));
                return 0;
            } catch (Exception ex) {
                if (smokeTest) {
                    Console.Error.WriteLine(ex.ToString());
                    return 1;
                }
                MessageBox.Show(ex.Message, "Night Relay Launcher", MessageBoxButtons.OK, MessageBoxIcon.Error);
                return 1;
            }
        }
    }

    sealed class ReleaseAssetInfo {
        public string Version = "";
        public string Tag = "";
        public string Name = "";
        public string DownloadUrl = "";
        public string Sha256 = "";
        public string SumsUrl = "";
        public string Notes = "";
        public long Size = 0;
        public bool IsPrerelease = false;
    }

    sealed class LauncherForm : Form {
        const string LAUNCHER_VERSION = "0.3.518";
        const string DEFAULT_RELEASE_API = "https://api.github.com/repos/tokumeiesu/NightRelay/releases?per_page=15";
        const string GITHUB_REPO_URL = "https://github.com/tokumeiesu/NightRelay";

        [DllImport("dwmapi.dll")]
        static extern int DwmSetWindowAttribute(IntPtr hwnd, int attr, ref int attrValue, int attrSize);
        [DllImport("user32.dll")]
        static extern bool ReleaseCapture();
        [DllImport("user32.dll")]
        static extern IntPtr SendMessage(IntPtr hWnd, int msg, int wParam, int lParam);

        const int WM_NCLBUTTONDOWN = 0xA1;
        const int HT_CAPTION = 0x2;

        readonly JavaScriptSerializer _json = new JavaScriptSerializer { MaxJsonLength = 32 * 1024 * 1024 };
        readonly WebView2 _web = new WebView2();
        readonly string _storeMode;
        readonly string _nrLocal;
        readonly string _downloadsDir;
        readonly string _settingsPath;
        readonly string _logPath;
        readonly List<string> _passThroughArgs;
        readonly bool _smokeTest;
        readonly bool _smokeModal;
        readonly bool _smokeMenu;
        readonly bool _smokeLiveApi;
        readonly string _smokeTab;
        readonly string _smokeState;
        readonly string _smokeOut;
        readonly string _releaseApiUrl;
        readonly string _explicitRoot;
        readonly bool _allowInsecureLocal;

        Dictionary<string, object> _settings = new Dictionary<string, object>();
        string _root;
        string _installDir;
        string _toolsDir;
        string _nodeExe;
        string _pythonExe;
        string _openLibs;
        string _overtureExe;
        string _uiDir;
        string _stopFile;
        string _gameExe;
        string _worldDir;
        string _saveDir;
        string _installedGameVersion;

        Process _prefetchProc;
        CancellationTokenSource _dlCts;
        bool _dlRunning = false;
        string _dlKind = ""; // "game" | "launcher"
        string _updateStatus = "checking"; // "checking" | "online" | "offline" | "none" | "store"
        string _updateError = "";
        ReleaseAssetInfo _remoteGame;
        ReleaseAssetInfo _remoteLauncher;
        string _selfBaseDir;

        public LauncherForm(string storeMode, string rootOverride, List<string> gameArgs, bool smokeTest, bool smokeModal, bool smokeMenu, bool smokeLiveApi, string smokeTab, string smokeState, string smokeOut) {
            _passThroughArgs = gameArgs ?? new List<string>();
            _smokeTest = smokeTest;
            _smokeModal = smokeModal;
            _smokeMenu = smokeMenu;
            _smokeLiveApi = smokeLiveApi;
            _smokeTab = smokeTab;
            _smokeState = smokeState;
            _smokeOut = smokeOut;
            _explicitRoot = rootOverride;
            _selfBaseDir = Path.GetFullPath(AppDomain.CurrentDomain.BaseDirectory);

            string apiOverride = Environment.GetEnvironmentVariable("NIGHTRELAY_RELEASE_API_URL");
            _releaseApiUrl = string.IsNullOrEmpty(apiOverride) ? DEFAULT_RELEASE_API : apiOverride.Trim();
            _allowInsecureLocal = !string.IsNullOrEmpty(apiOverride) &&
                (apiOverride.StartsWith("http://127.0.0.1", StringComparison.OrdinalIgnoreCase) ||
                 apiOverride.StartsWith("http://localhost", StringComparison.OrdinalIgnoreCase));

            string localBase = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
            if (string.IsNullOrEmpty(localBase)) localBase = _selfBaseDir;
            _nrLocal = Path.Combine(localBase, "NightRelay");
            _downloadsDir = Path.Combine(_nrLocal, "Downloads");
            Directory.CreateDirectory(_nrLocal);
            Directory.CreateDirectory(_downloadsDir);
            _settingsPath = Path.Combine(_nrLocal, "launcher-settings.json");
            _logPath = Path.Combine(_nrLocal, "launcher.log");
            LoadSettings();
            WriteLog("Start launcher=" + LAUNCHER_VERSION + " base=" + _selfBaseDir);

            _root = ResolveInitialRoot(rootOverride);
            _storeMode = DetectStoreMode(storeMode, _root);
            _installDir = ResolveInstallDir(rootOverride);
            RefreshPaths();

            Text = "Night Relay Launcher";
            Size = new Size(1200, 720);
            MinimumSize = new Size(1024, 640);
            StartPosition = FormStartPosition.CenterScreen;
            FormBorderStyle = FormBorderStyle.None;
            BackColor = Color.FromArgb(11, 16, 32);

            try {
                string versionDir = ResolveActiveVersionDir(_root);
                string ico = FirstFile(new[] {
                    Path.Combine(_selfBaseDir, "NightRelay.ico"),
                    versionDir != null ? Path.Combine(versionDir, "manager", "bootstrap", "NightRelay.ico") : null
                });
                if (ico != null) Icon = new Icon(ico);
            } catch { }

            int round = 2; // DWMWCP_ROUND on Windows 11
            try { DwmSetWindowAttribute(Handle, 33, ref round, 4); } catch { }

            _web.Dock = DockStyle.Fill;
            _web.DefaultBackgroundColor = Color.FromArgb(11, 16, 32);
            Controls.Add(_web);

            Load += delegate { InitializeWebViewAsync(); };
            FormClosing += delegate {
                SignalStopPrefetch();
                if (_dlCts != null) { try { _dlCts.Cancel(); } catch { } }
            };
        }

        string ResolveInitialRoot(string explicitRoot) {
            if (!string.IsNullOrEmpty(explicitRoot) && Directory.Exists(explicitRoot)) return Path.GetFullPath(explicitRoot);
            string cur = _selfBaseDir;
            for (int i = 0; i < 4; i++) {
                if (File.Exists(Path.Combine(cur, "active.json")) ||
                    File.Exists(Path.Combine(cur, "NightRelay.exe")) ||
                    File.Exists(Path.Combine(cur, "standalone-manifest.json"))) {
                    return cur;
                }
                var parent = Directory.GetParent(cur);
                if (parent == null) break;
                cur = parent.FullName;
            }
            return _selfBaseDir;
        }

        string ResolveInstallDir(string explicitRoot) {
            if (!string.IsNullOrEmpty(explicitRoot)) return Path.GetFullPath(explicitRoot);
            // If running inside an installed game directory or dev repo, prefer it directly
            if (File.Exists(Path.Combine(_root, "NightRelay.exe")) ||
                File.Exists(Path.Combine(_root, "standalone-manifest.json")) ||
                File.Exists(Path.Combine(_root, "active.json"))) {
                return _root;
            }
            string cfgInstall = GetStr("installDir", "");
            if (!string.IsNullOrEmpty(cfgInstall)) return Path.GetFullPath(cfgInstall);
            // Default clean location when launched from a tiny bootstrap folder (e.g. Downloads)
            return Path.Combine(_nrLocal, "Game");
        }

        void RefreshPaths() {
            // Prefer installDir if it now holds the game after download
            string candidateRoot = _root;
            if (!string.IsNullOrEmpty(_installDir) &&
                (File.Exists(Path.Combine(_installDir, "NightRelay.exe")) ||
                 File.Exists(Path.Combine(_installDir, "standalone-manifest.json")) ||
                 File.Exists(Path.Combine(_installDir, "active.json")))) {
                candidateRoot = _installDir;
            }
            _root = candidateRoot;
            string versionDir = ResolveActiveVersionDir(_root);

            _toolsDir = FirstDir(new[] {
                Path.Combine(_root, "tools"),
                Path.Combine(_installDir, "tools"),
                Path.Combine(_root, "NightRelay", "tools"),
                versionDir != null ? Path.Combine(versionDir, "game", "tools") : null,
                Path.Combine(_root, "game", "tools")
            });
            _nodeExe = FirstFile(new[] {
                Path.Combine(_root, "node", "node.exe"),
                Path.Combine(_installDir, "node", "node.exe"),
                Path.Combine(_root, "SDK", "node", "node.exe")
            });
            _pythonExe = FirstFile(new[] {
                Path.Combine(_root, "python", "python.exe"),
                Path.Combine(_installDir, "python", "python.exe"),
                Path.Combine(_root, "SDK", "Overture", "Scripts", "python.exe")
            });
            _openLibs = FirstDir(new[] {
                Path.Combine(_root, "python-libs"),
                Path.Combine(_installDir, "python-libs"),
                Path.Combine(_root, "SDK", "OpenEarth479", "python")
            });
            _overtureExe = FirstFile(new[] {
                Path.Combine(_root, "python", "Scripts", "overturemaps.exe"),
                Path.Combine(_installDir, "python", "Scripts", "overturemaps.exe"),
                Path.Combine(_root, "SDK", "Overture", "Scripts", "overturemaps.exe")
            });
            _uiDir = FirstDir(new[] {
                Path.Combine(_selfBaseDir, "ui"),
                versionDir != null ? Path.Combine(versionDir, "manager", "launcher", "ui") : null,
                Path.Combine(_root, "manager", "launcher", "ui")
            });

            string devWorld = Path.Combine(_root, "Data", "World");
            string devSave = Path.Combine(_root, "Data", "SaveGames");
            _worldDir = (File.Exists(Path.Combine(_root, "active.json")) && Directory.Exists(devWorld))
                ? devWorld
                : Path.Combine(_nrLocal, "World");
            _saveDir = (File.Exists(Path.Combine(_root, "active.json")) && Directory.Exists(devSave))
                ? devSave
                : Path.Combine(_nrLocal, "SaveGames");
            Directory.CreateDirectory(_worldDir);
            Directory.CreateDirectory(_saveDir);
            Directory.CreateDirectory(Path.Combine(_worldDir, "open-earth-v1", "jobs"));
            _stopFile = Path.Combine(_worldDir, "open-earth-v1", "jobs", "prefetch.stop");

            string cfgExe = GetStr("gameExe", "");
            if (!string.IsNullOrEmpty(cfgExe) && File.Exists(cfgExe)) {
                _gameExe = cfgExe;
            } else {
                _gameExe = FirstFile(new[] {
                    Path.Combine(_installDir, "NightRelay.exe"),
                    Path.Combine(_root, "NightRelay.exe"),
                    Path.Combine(_root, "Runtime", "windows", "NightRelay.exe"),
                    Path.Combine(_selfBaseDir, "NightRelay.exe")
                }) ?? "";
            }
            _installedGameVersion = ReadInstalledGameVersion(_installDir, _root, versionDir);
        }

        async void InitializeWebViewAsync() {
            try {
                string userData = Path.Combine(_nrLocal, "WebView2");
                Directory.CreateDirectory(userData);
                var env = await CoreWebView2Environment.CreateAsync(null, userData);
                await _web.EnsureCoreWebView2Async(env);
                var core = _web.CoreWebView2;
                core.Settings.AreDevToolsEnabled = false;
                core.Settings.AreDefaultContextMenusEnabled = false;
                core.Settings.IsStatusBarEnabled = false;
                core.Settings.IsZoomControlEnabled = false;
                core.WebMessageReceived += OnWebMessage;
                core.NavigationStarting += delegate(object s, CoreWebView2NavigationStartingEventArgs e) {
                    if (!e.Uri.StartsWith("https://launcher.nightrelay.local/", StringComparison.OrdinalIgnoreCase)) {
                        e.Cancel = true;
                    }
                };
                if (string.IsNullOrEmpty(_uiDir) || !File.Exists(Path.Combine(_uiDir, "index.html"))) {
                    throw new DirectoryNotFoundException("ランチャーUIが見つかりません: " + (_uiDir ?? "(null)"));
                }
                core.SetVirtualHostNameToFolderMapping("launcher.nightrelay.local", _uiDir, CoreWebView2HostResourceAccessKind.Allow);
                core.Navigate("https://launcher.nightrelay.local/index.html");
            } catch (WebView2RuntimeNotFoundException) {
                if (_smokeTest) { Console.Error.WriteLine("WebView2RuntimeNotFound"); Application.Exit(); return; }
                var dr = MessageBox.Show(
                    "Microsoft Edge WebView2 ランタイムが見つかりません。\n「はい」を押すと直接ゲームを起動します（未導入時は GitHub Releases から取得してください）。",
                    "Night Relay Launcher", MessageBoxButtons.YesNo, MessageBoxIcon.Warning);
                if (dr == DialogResult.Yes && !string.IsNullOrEmpty(_gameExe) && File.Exists(_gameExe)) {
                    LaunchGameInternal();
                }
                Close();
            } catch (Exception ex) {
                if (_smokeTest) { Console.Error.WriteLine(ex.ToString()); Environment.ExitCode = 1; Application.Exit(); return; }
                MessageBox.Show("ランチャー初期化エラー:\n" + ex.Message, "Night Relay Launcher", MessageBoxButtons.OK, MessageBoxIcon.Error);
                Close();
            }
        }

        void OnWebMessage(object sender, CoreWebView2WebMessageReceivedEventArgs e) {
            try {
                var msg = _json.Deserialize<Dictionary<string, object>>(e.WebMessageAsJson);
                if (msg == null || !msg.ContainsKey("type")) return;
                string type = Convert.ToString(msg["type"]);
                switch (type) {
                    case "uiReady":
                        SendState();
                        if (_smokeTest && !_smokeLiveApi) {
                            RunSmokeCapture();
                        } else if (_storeMode == "standalone") {
                            CheckRemoteReleasesAsync(false);
                            if (_smokeTest && _smokeLiveApi) RunSmokeCapture();
                        } else {
                            _updateStatus = "store";
                            SendState();
                            if (_smokeTest) RunSmokeCapture();
                        }
                        break;
                    case "windowControl":
                        HandleWindowControl(Convert.ToString(msg.ContainsKey("action") ? msg["action"] : ""));
                        break;
                    case "saveSettings":
                        ApplySettingsPayload(msg);
                        SaveSettings();
                        SendState();
                        break;
                    case "browseInstallDir":
                        BrowseInstallDir();
                        break;
                    case "locateGame":
                        LocateGame();
                        break;
                    case "estimate":
                        RunEstimateAsync(msg);
                        break;
                    case "startPrefetch":
                        StartPrefetch(msg);
                        break;
                    case "pausePrefetch":
                        SignalStopPrefetch();
                        PostJson(new Dictionary<string, object> { { "type", "toast" }, { "message", "一時停止を要求しました（現在の区画終了後に停止します）" } });
                        break;
                    case "checkUpdates":
                        CheckRemoteReleasesAsync(true);
                        if (!string.IsNullOrEmpty(_toolsDir) && !string.IsNullOrEmpty(_pythonExe)) {
                            RunSimplePythonAsync("check-updates", new[] { "check-updates", _worldDir }, "updatesResult");
                        }
                        break;
                    case "downloadGame":
                        ApplySettingsPayload(msg);
                        SaveSettings();
                        StartGameDownloadAsync(false);
                        break;
                    case "createDesktopShortcut":
                        try {
                            CreateDesktopShortcutOnly();
                            PostJson(new Dictionary<string, object> { { "type", "toast" }, { "message", "デスクトップにショートカットを作成しました" } });
                        } catch (Exception ex) {
                            PostJson(new Dictionary<string, object> { { "type", "error" }, { "message", "ショートカット作成失敗: " + ex.Message } });
                        }
                        break;
                    case "repairGame":
                        RunRepairCheckAsync();
                        break;
                    case "updateLauncher":
                        StartLauncherSelfUpdateAsync();
                        break;
                    case "cancelDownload":
                        if (_dlCts != null) {
                            try { _dlCts.Cancel(); } catch { }
                            PostJson(new Dictionary<string, object> { { "type", "toast" }, { "message", "ダウンロードを一時停止しました（続きから再開できます）" } });
                        }
                        break;
                    case "pruneCache":
                        RunPruneCacheAsync();
                        break;
                    case "launchGame":
                        LaunchGameInternal();
                        break;
                    case "openFolder":
                        OpenFolder(Convert.ToString(msg.ContainsKey("target") ? msg["target"] : "world"));
                        break;
                    case "openUrl":
                        OpenSafeUrl(Convert.ToString(msg.ContainsKey("url") ? msg["url"] : ""));
                        break;
                    case "listStoryMods":
                        SendStoryMods();
                        break;
                    case "installStoryMod":
                        InstallStoryModDialog();
                        break;
                    case "selectStoryMod":
                        SelectStoryMod(Convert.ToString(msg.ContainsKey("modId") ? msg["modId"] : ""));
                        break;
                    case "searchOnlineStories":
                        SearchOnlineStoriesAsync(Convert.ToString(msg.ContainsKey("query") ? msg["query"] : ""));
                        break;
                    case "downloadStoryMod":
                        DownloadStoryModAsync(Convert.ToString(msg.ContainsKey("url") ? msg["url"] : ""), Convert.ToString(msg.ContainsKey("modId") ? msg["modId"] : ""));
                        break;
                }
            } catch (Exception ex) {
                PostJson(new Dictionary<string, object> { { "type", "error" }, { "message", ex.Message } });
            }
        }

        async void RunSmokeCapture() {
            if (_smokeLiveApi) {
                for (int i = 0; i < 60 && _updateStatus == "checking"; i++) {
                    await Task.Delay(200);
                }
                await Task.Delay(350);
            } else {
                await Task.Delay(500);
            }
            if (!string.IsNullOrEmpty(_smokeState)) {
                string js = null;
                if (_smokeState == "not-installed") {
                    js = "window.__nrMockState && window.__nrMockState({ gameExists:false, installedGameVersion:'', updateStatus:'online', remoteGame:{ version:'0.3.495', size:1328192680, name:'NightRelay-Win64-0.3.495.zip', tag:'v0.3.495-dev', isPrerelease:true }, gameUpdateAvailable:false })";
                } else if (_smokeState == "update") {
                    js = "window.__nrMockState && window.__nrMockState({ gameExists:true, installedGameVersion:'0.3.495', updateStatus:'online', remoteGame:{ version:'0.3.499', size:1350000000, name:'NightRelay-Win64-0.3.499.zip', tag:'v0.3.499-dev', isPrerelease:true }, gameUpdateAvailable:true, launcherUpdateAvailable:true, remoteLauncher:{ version:'0.3.500', size:990000, name:'NightRelayLauncher-Win64.zip', tag:'launcher-v0.3.500' } })";
                } else if (_smokeState == "up-to-date") {
                    js = "window.__nrMockState && window.__nrMockState({ gameExists:true, installedGameVersion:'0.3.495', updateStatus:'online', remoteGame:{ version:'0.3.495', size:1328192680, name:'NightRelay-Win64-0.3.495.zip', tag:'v0.3.495-dev', isPrerelease:true }, gameUpdateAvailable:false, launcherUpdateAvailable:false })";
                }
                if (js != null) {
                    try { await _web.CoreWebView2.ExecuteScriptAsync(js); } catch { }
                    await Task.Delay(250);
                }
            }
            if (_smokeMenu) {
                try { await _web.CoreWebView2.ExecuteScriptAsync("window.__nrOpenMenu && window.__nrOpenMenu(true)"); } catch { }
                await Task.Delay(250);
            }
            if (_smokeModal) {
                string tab = (_smokeTab == "world" || _smokeTab == "all" || _smokeTab == "jp") ? _smokeTab : "jp";
                try { await _web.CoreWebView2.ExecuteScriptAsync("window.__nrOpenTab && window.__nrOpenTab('" + tab + "')"); } catch { }
                await Task.Delay(600);
            }
            try {
                if (!string.IsNullOrEmpty(_smokeOut)) {
                    Directory.CreateDirectory(Path.GetDirectoryName(Path.GetFullPath(_smokeOut)));
                    using (var fs = File.Create(_smokeOut)) {
                        await _web.CoreWebView2.CapturePreviewAsync(CoreWebView2CapturePreviewImageFormat.Png, fs);
                    }
                }
                string summary = "SMOKE_OK store=" + _storeMode + " launcher=" + LAUNCHER_VERSION +
                    " status=" + _updateStatus + " remoteGame=" + (_remoteGame != null ? _remoteGame.Version : "none") +
                    " remoteLauncher=" + (_remoteLauncher != null ? _remoteLauncher.Version : "none") +
                    " err=" + (_updateError ?? "");
                WriteLog(summary);
                Console.WriteLine(summary);
            } catch (Exception ex) {
                WriteLog("SMOKE_ERR " + ex.ToString());
                Console.Error.WriteLine(ex.ToString());
                Environment.ExitCode = 1;
            }
            Close();
        }

        void HandleWindowControl(string action) {
            if (action == "minimize") WindowState = FormWindowState.Minimized;
            else if (action == "close") Close();
            else if (action == "drag") {
                ReleaseCapture();
                SendMessage(Handle, WM_NCLBUTTONDOWN, HT_CAPTION, 0);
            }
        }

        ArrayList LoadFallbackRegions() {
            try {
                string f = FirstFile(new[] {
                    Path.Combine(_uiDir ?? "", "open-regions.json"),
                    Path.Combine(_selfBaseDir, "ui", "open-regions.json")
                });
                if (f != null) {
                    object parsed = _json.DeserializeObject(File.ReadAllText(f, Encoding.UTF8));
                    if (parsed is object[]) return new ArrayList((object[])parsed);
                    if (parsed is ArrayList) return (ArrayList)parsed;
                    var dict = parsed as Dictionary<string, object>;
                    if (dict != null && dict.ContainsKey("regions")) {
                        if (dict["regions"] is ArrayList) return (ArrayList)dict["regions"];
                        if (dict["regions"] is object[]) return new ArrayList((object[])dict["regions"]);
                    }
                }
            } catch { }
            return new ArrayList();
        }

        Dictionary<string, object> SerializeRelease(ReleaseAssetInfo info) {
            if (info == null) return null;
            return new Dictionary<string, object> {
                { "version", info.Version },
                { "tag", info.Tag },
                { "name", info.Name },
                { "size", info.Size },
                { "sha256", info.Sha256 },
                { "notes", info.Notes },
                { "isPrerelease", info.IsPrerelease }
            };
        }

        void SendState() {
            bool gameExists = !string.IsNullOrEmpty(_gameExe) && File.Exists(_gameExe);
            bool toolsReady = !string.IsNullOrEmpty(_toolsDir) && !string.IsNullOrEmpty(_pythonExe) && File.Exists(Path.Combine(_toolsDir, "open_prefetch.py"));
            var regions = new ArrayList();
            var stats = new Dictionary<string, object>();

            if (toolsReady) {
                var listJson = RunPrefetchSync(new[] { "list", _worldDir });
                if (!string.IsNullOrEmpty(listJson)) {
                    try {
                        var parsed = _json.Deserialize<Dictionary<string, object>>(listJson);
                        if (parsed != null) {
                            if (parsed.ContainsKey("regions") && parsed["regions"] is ArrayList) regions = (ArrayList)parsed["regions"];
                            if (parsed.ContainsKey("stats") && parsed["stats"] is Dictionary<string, object>) stats = (Dictionary<string, object>)parsed["stats"];
                        }
                    } catch { }
                }
            }
            if (regions.Count == 0) {
                regions = LoadFallbackRegions();
            }

            bool gameUpdateAvailable = false;
            if (_storeMode == "standalone" && gameExists && _remoteGame != null && !string.IsNullOrEmpty(_remoteGame.Version)) {
                if (string.IsNullOrEmpty(_installedGameVersion) || CompareVersions(_remoteGame.Version, _installedGameVersion) > 0) {
                    gameUpdateAvailable = true;
                }
            }
            bool launcherUpdateAvailable = false;
            if (_storeMode == "standalone" && _remoteLauncher != null && !string.IsNullOrEmpty(_remoteLauncher.Version)) {
                if (CompareVersions(_remoteLauncher.Version, LAUNCHER_VERSION) > 0) {
                    launcherUpdateAvailable = true;
                }
            }

            string partInfo = "";
            if (_remoteGame != null && !string.IsNullOrEmpty(_remoteGame.Name)) {
                string partFile = Path.Combine(_downloadsDir, _remoteGame.Name + ".part");
                if (File.Exists(partFile)) {
                    try {
                        long partLen = new FileInfo(partFile).Length;
                        if (partLen > 0) partInfo = FormatBytes(partLen) + " ダウンロード済み";
                    } catch { }
                }
            }

            PostJson(new Dictionary<string, object> {
                { "type", "state" },
                { "version", string.IsNullOrEmpty(_installedGameVersion) ? LAUNCHER_VERSION : _installedGameVersion },
                { "launcherVersion", LAUNCHER_VERSION },
                { "installedGameVersion", _installedGameVersion ?? "" },
                { "repoUrl", GITHUB_REPO_URL },
                { "storeMode", _storeMode },
                { "storeManaged", _storeMode == "steam" || _storeMode == "egs" },
                { "root", _root },
                { "installDir", _installDir },
                { "driveKind", DetectDriveKind(_installDir) },
                { "freeDiskBytes", GetFreeBytes(_installDir) },
                { "worldDir", _worldDir },
                { "gameExe", _gameExe },
                { "gameExists", gameExists },
                { "toolsReady", toolsReady },
                { "updateStatus", _updateStatus },
                { "updateError", _updateError },
                { "remoteGame", SerializeRelease(_remoteGame) },
                { "remoteLauncher", SerializeRelease(_remoteLauncher) },
                { "gameUpdateAvailable", gameUpdateAvailable },
                { "launcherUpdateAvailable", launcherUpdateAvailable },
                { "downloadRunning", _dlRunning },
                { "downloadKind", _dlKind },
                { "partialDownload", partInfo },
                { "quality", GetStr("quality", "medium") },
                { "keepRaw", GetBool("keepRaw", false) },
                { "cacheCapGb", GetInt("cacheCapGb", 16) },
                { "desktopShortcut", GetBool("desktopShortcut", true) },
                { "startMenuShortcut", GetBool("startMenuShortcut", true) },
                { "selectedRegions", GetStringArray("selectedRegions") },
                { "regions", regions },
                { "stats", stats },
                { "prefetchRunning", _prefetchProc != null && !_prefetchProc.HasExited }
            });
        }

        // =========================================================================
        // GitHub Releases API, Resumable Download, SHA-256 Verify & Atomic Extract
        // =========================================================================

        bool IsAllowedDownloadUrl(string url) {
            if (string.IsNullOrEmpty(url)) return false;
            if (url.StartsWith("https://", StringComparison.OrdinalIgnoreCase)) return true;
            if (_allowInsecureLocal &&
                (url.StartsWith("http://127.0.0.1", StringComparison.OrdinalIgnoreCase) ||
                 url.StartsWith("http://localhost", StringComparison.OrdinalIgnoreCase))) {
                return true;
            }
            return false;
        }

        HttpWebRequest CreateHttpRequest(string url, int timeoutMs) {
            var req = (HttpWebRequest)WebRequest.Create(url);
            req.UserAgent = "NightRelayLauncher/" + LAUNCHER_VERSION;
            req.Accept = "application/vnd.github+json";
            req.AllowAutoRedirect = true;
            req.Timeout = timeoutMs;
            req.ReadWriteTimeout = timeoutMs;
            return req;
        }

        string FetchText(string url, int timeoutMs) {
            if (!IsAllowedDownloadUrl(url)) throw new InvalidOperationException("許可されていないURL: " + url);
            var req = CreateHttpRequest(url, timeoutMs);
            using (var resp = (HttpWebResponse)req.GetResponse())
            using (var stream = resp.GetResponseStream())
            using (var reader = new StreamReader(stream, Encoding.UTF8)) {
                return reader.ReadToEnd();
            }
        }

        void CheckRemoteReleasesAsync(bool notifyUser) {
            if (_storeMode != "standalone") return;
            _updateStatus = "checking";
            _updateError = "";
            SendState();
            Task.Run(delegate {
                ReleaseAssetInfo bestGame = null;
                ReleaseAssetInfo bestLauncher = null;
                string status = "online";
                string err = "";
                try {
                    string raw = FetchText(_releaseApiUrl, 12000);
                    object obj = _json.DeserializeObject(raw);
                    ArrayList list = ToArrayList(obj);
                    if (list == null) throw new InvalidOperationException("リリース情報の形式が不正です。");

                    foreach (object item in list) {
                        var rel = item as Dictionary<string, object>;
                        if (rel == null) continue;
                        bool isDraft = rel.ContainsKey("draft") && Convert.ToBoolean(rel["draft"]);
                        if (isDraft) continue;
                        string tag = rel.ContainsKey("tag_name") ? Convert.ToString(rel["tag_name"]) : "";
                        bool isPre = rel.ContainsKey("prerelease") && Convert.ToBoolean(rel["prerelease"]);
                        string body = rel.ContainsKey("body") && rel["body"] != null ? Convert.ToString(rel["body"]) : "";
                        string ver = ParseSemver(tag);
                        var assets = rel.ContainsKey("assets") ? ToArrayList(rel["assets"]) : null;
                        if (assets == null) continue;

                        string sumsGameUrl = "";
                        string sumsLauncherUrl = "";
                        foreach (object ao in assets) {
                            var a = ao as Dictionary<string, object>;
                            if (a == null) continue;
                            string aname = a.ContainsKey("name") ? Convert.ToString(a["name"]) : "";
                            string aurl = a.ContainsKey("browser_download_url") ? Convert.ToString(a["browser_download_url"]) : "";
                            if (Regex.IsMatch(aname, @"^SHA256SUMS-launcher.*\.txt$", RegexOptions.IgnoreCase)) sumsLauncherUrl = aurl;
                            else if (Regex.IsMatch(aname, @"^SHA256SUMS.*\.txt$", RegexOptions.IgnoreCase)) sumsGameUrl = aurl;
                        }

                        foreach (object ao in assets) {
                            var a = ao as Dictionary<string, object>;
                            if (a == null) continue;
                            string aname = a.ContainsKey("name") ? Convert.ToString(a["name"]) : "";
                            string aurl = a.ContainsKey("browser_download_url") ? Convert.ToString(a["browser_download_url"]) : "";
                            long asize = 0;
                            if (a.ContainsKey("size") && a["size"] != null) {
                                long.TryParse(Convert.ToString(a["size"]), out asize);
                            }
                            string digest = a.ContainsKey("digest") && a["digest"] != null ? Convert.ToString(a["digest"]) : "";
                            string sha = "";
                            if (digest.StartsWith("sha256:", StringComparison.OrdinalIgnoreCase)) {
                                sha = digest.Substring(7).Trim().ToLowerInvariant();
                            }
                            if (!IsAllowedDownloadUrl(aurl)) continue;

                            if (Regex.IsMatch(aname, @"^NightRelay-Win64-.*\.zip$", RegexOptions.IgnoreCase)) {
                                string assetVer = !string.IsNullOrEmpty(ver) ? ver : ParseSemver(aname);
                                var candidate = new ReleaseAssetInfo {
                                    Version = assetVer, Tag = tag, Name = aname, DownloadUrl = aurl,
                                    Sha256 = sha, SumsUrl = sumsGameUrl, Size = asize,
                                    Notes = body, IsPrerelease = isPre
                                };
                                if (IsBetterRelease(candidate, bestGame)) bestGame = candidate;
                            } else if (Regex.IsMatch(aname, @"^NightRelayLauncher-Win64.*\.zip$", RegexOptions.IgnoreCase)) {
                                string lVer = !string.IsNullOrEmpty(ver) ? ver : ParseSemver(aname);
                                var candidate = new ReleaseAssetInfo {
                                    Version = lVer, Tag = tag, Name = aname, DownloadUrl = aurl,
                                    Sha256 = sha, SumsUrl = sumsLauncherUrl, Size = asize,
                                    Notes = body, IsPrerelease = isPre
                                };
                                if (IsBetterRelease(candidate, bestLauncher)) bestLauncher = candidate;
                            }
                        }
                    }
                    if (bestGame == null && bestLauncher == null) status = "none";
                    WriteLog("Releases OK status=" + status + " game=" + (bestGame != null ? bestGame.Version : "none") + " launcher=" + (bestLauncher != null ? bestLauncher.Version : "none"));
                } catch (Exception ex) {
                    status = "offline";
                    err = ex.Message;
                    WriteLog("Releases ERR " + ex.GetType().Name + ": " + ex.Message);
                }

                BeginInvoke((Action)delegate {
                    _remoteGame = bestGame;
                    _remoteLauncher = bestLauncher;
                    _updateStatus = status;
                    _updateError = err;
                    SendState();
                    if (notifyUser) {
                        if (status == "offline") {
                            PostJson(new Dictionary<string, object> { { "type", "toast" }, { "message", "更新サーバーに接続できませんでした（オフライン起動は可能です）" } });
                        } else if (status == "none") {
                            PostJson(new Dictionary<string, object> { { "type", "toast" }, { "message", "公開中のリリースがまだありません" } });
                        } else if (bestGame != null && (string.IsNullOrEmpty(_installedGameVersion) || CompareVersions(bestGame.Version, _installedGameVersion) > 0)) {
                            PostJson(new Dictionary<string, object> { { "type", "toast" }, { "message", "新しいゲーム版 v" + bestGame.Version + " が利用できます" } });
                        } else if (bestLauncher != null && CompareVersions(bestLauncher.Version, LAUNCHER_VERSION) > 0) {
                            PostJson(new Dictionary<string, object> { { "type", "toast" }, { "message", "ランチャー更新 v" + bestLauncher.Version + " が利用できます" } });
                        } else {
                            PostJson(new Dictionary<string, object> { { "type", "toast" }, { "message", "最新バージョンです" } });
                        }
                    }
                });
            });
        }

        static bool IsBetterRelease(ReleaseAssetInfo cand, ReleaseAssetInfo current) {
            if (current == null) return true;
            int cmp = CompareVersions(cand.Version, current.Version);
            if (cmp != 0) return cmp > 0;
            if (!cand.IsPrerelease && current.IsPrerelease) return true;
            return false;
        }

        static string ParseSemver(string text) {
            if (string.IsNullOrEmpty(text)) return "";
            var m = Regex.Match(text, @"(\d+\.\d+\.\d+)");
            return m.Success ? m.Groups[1].Value : "";
        }

        static int CompareVersions(string a, string b) {
            int[] pa = ParseParts(a);
            int[] pb = ParseParts(b);
            for (int i = 0; i < 3; i++) {
                if (pa[i] != pb[i]) return pa[i].CompareTo(pb[i]);
            }
            return 0;
        }

        static int[] ParseParts(string v) {
            var res = new int[3];
            string clean = ParseSemver(v);
            if (string.IsNullOrEmpty(clean)) return res;
            var parts = clean.Split('.');
            for (int i = 0; i < Math.Min(3, parts.Length); i++) int.TryParse(parts[i], out res[i]);
            return res;
        }

        static bool IsGameProcessRunning() {
            try {
                if (Process.GetProcessesByName("NightRelay").Length > 0) return true;
                if (Process.GetProcessesByName("NightRelay-Win64-Shipping").Length > 0) return true;
            } catch { }
            return false;
        }

        string ResolveExpectedSha256(ReleaseAssetInfo info) {
            if (!string.IsNullOrEmpty(info.Sha256) && Regex.IsMatch(info.Sha256, @"^[0-9a-f]{64}$")) {
                return info.Sha256;
            }
            if (!string.IsNullOrEmpty(info.SumsUrl) && IsAllowedDownloadUrl(info.SumsUrl)) {
                try {
                    string txt = FetchText(info.SumsUrl, 12000);
                    foreach (string line in txt.Split(new[] { '\r', '\n' }, StringSplitOptions.RemoveEmptyEntries)) {
                        var m = Regex.Match(line.Trim(), @"^([0-9a-fA-F]{64})\s+\*?(.+)$");
                        if (m.Success) {
                            string fname = m.Groups[2].Value.Trim();
                            if (string.Equals(fname, info.Name, StringComparison.OrdinalIgnoreCase)) {
                                return m.Groups[1].Value.ToLowerInvariant();
                            }
                        }
                    }
                } catch { }
            }
            return "";
        }

        void PostDownloadProgress(string kind, string phase, string message, double pct, long doneBytes, long totalBytes, double speedBps) {
            try {
                BeginInvoke((Action)delegate {
                    PostJson(new Dictionary<string, object> {
                        { "type", "downloadEvent" },
                        { "kind", kind },
                        { "phase", phase },
                        { "message", message },
                        { "percent", pct },
                        { "doneBytes", doneBytes },
                        { "totalBytes", totalBytes },
                        { "speedBps", speedBps }
                    });
                });
            } catch { }
        }

        void DownloadAssetWithResume(string kind, ReleaseAssetInfo info, string destZipPath, CancellationToken token) {
            Directory.CreateDirectory(Path.GetDirectoryName(destZipPath));
            string partPath = destZipPath + ".part";
            long existing = 0;
            if (File.Exists(partPath)) {
                existing = new FileInfo(partPath).Length;
                if (info.Size > 0 && existing > info.Size) {
                    File.Delete(partPath);
                    existing = 0;
                }
            }
            if (info.Size > 0 && existing == info.Size) {
                if (File.Exists(destZipPath)) File.Delete(destZipPath);
                File.Move(partPath, destZipPath);
                return;
            }

            long totalBytes = info.Size;
            var req = CreateHttpRequest(info.DownloadUrl, 30000);
            req.Accept = "*/*";
            if (existing > 0) req.AddRange(existing);

            HttpWebResponse resp = null;
            try {
                resp = (HttpWebResponse)req.GetResponse();
            } catch (WebException wex) {
                var hresp = wex.Response as HttpWebResponse;
                if (hresp != null && hresp.StatusCode == HttpStatusCode.RequestedRangeNotSatisfiable && existing > 0) {
                    hresp.Close();
                    File.Delete(partPath);
                    existing = 0;
                    req = CreateHttpRequest(info.DownloadUrl, 30000);
                    req.Accept = "*/*";
                    resp = (HttpWebResponse)req.GetResponse();
                } else {
                    throw;
                }
            }

            using (resp) {
                bool append = (resp.StatusCode == HttpStatusCode.PartialContent) && existing > 0;
                if (!append) existing = 0;
                long contentLen = resp.ContentLength;
                if (contentLen > 0) totalBytes = append ? (existing + contentLen) : contentLen;

                long done = existing;
                var sw = Stopwatch.StartNew();
                long windowStartBytes = done;
                double lastPostMs = -1000;
                double speedBps = 0;
                byte[] buf = new byte[262144];

                using (var src = resp.GetResponseStream())
                using (var dst = new FileStream(partPath, append ? FileMode.Append : FileMode.Create, FileAccess.Write, FileShare.None, 262144)) {
                    int read;
                    while ((read = src.Read(buf, 0, buf.Length)) > 0) {
                        token.ThrowIfCancellationRequested();
                        dst.Write(buf, 0, read);
                        done += read;
                        double ms = sw.Elapsed.TotalMilliseconds;
                        if (ms - lastPostMs >= 160 || (totalBytes > 0 && done >= totalBytes)) {
                            double sec = Math.Max(0.05, ms / 1000.0);
                            speedBps = (done - windowStartBytes) / sec;
                            double pct = totalBytes > 0 ? Math.Min(100.0, done * 100.0 / totalBytes) : 0.0;
                            string label = "ダウンロード中 (" + FormatBytes(done) + (totalBytes > 0 ? " / " + FormatBytes(totalBytes) : "") + ")";
                            PostDownloadProgress(kind, "downloading", label, pct, done, totalBytes, speedBps);
                            lastPostMs = ms;
                        }
                    }
                }
            }

            if (File.Exists(destZipPath)) File.Delete(destZipPath);
            File.Move(partPath, destZipPath);
        }

        string ComputeFileSha256(string path, string kind, CancellationToken token) {
            long total = new FileInfo(path).Length;
            long done = 0;
            byte[] buf = new byte[1024 * 1024];
            var sw = Stopwatch.StartNew();
            double lastPost = -1000;
            using (var sha = SHA256.Create())
            using (var fs = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.Read, buf.Length)) {
                int read;
                while ((read = fs.Read(buf, 0, buf.Length)) > 0) {
                    token.ThrowIfCancellationRequested();
                    sha.TransformBlock(buf, 0, read, null, 0);
                    done += read;
                    double ms = sw.Elapsed.TotalMilliseconds;
                    if (ms - lastPost >= 200 || done >= total) {
                        double pct = total > 0 ? done * 100.0 / total : 100.0;
                        PostDownloadProgress(kind, "verifying", "整合性チェック中 (SHA-256)...", pct, done, total, 0);
                        lastPost = ms;
                    }
                }
                sha.TransformFinalBlock(new byte[0], 0, 0);
                var sb = new StringBuilder(64);
                foreach (byte b in sha.Hash) sb.Append(b.ToString("x2"));
                return sb.ToString();
            }
        }

        void SafeExtractZip(string zipPath, string targetDir, string kind, bool preserveUserData, bool skipSelfLocked, CancellationToken token) {
            Directory.CreateDirectory(targetDir);
            string fullTarget = Path.GetFullPath(targetDir);
            if (!fullTarget.EndsWith(Path.DirectorySeparatorChar.ToString())) fullTarget += Path.DirectorySeparatorChar;
            string selfExeFull = Path.GetFullPath(Application.ExecutablePath);
            string selfDirFull = _selfBaseDir.EndsWith(Path.DirectorySeparatorChar.ToString()) ? _selfBaseDir : _selfBaseDir + Path.DirectorySeparatorChar;

            using (var archive = ZipFile.OpenRead(zipPath)) {
                // Detect single common root folder prefix (e.g. "NightRelay-Win64-0.3.495/")
                string stripPrefix = "";
                bool first = true;
                foreach (var entry in archive.Entries) {
                    string norm = entry.FullName.Replace('\\', '/');
                    int slash = norm.IndexOf('/');
                    if (slash <= 0) { stripPrefix = ""; break; }
                    string head = norm.Substring(0, slash + 1);
                    if (first) { stripPrefix = head; first = false; }
                    else if (!string.Equals(stripPrefix, head, StringComparison.OrdinalIgnoreCase)) { stripPrefix = ""; break; }
                }

                int total = archive.Entries.Count;
                int idx = 0;
                var sw = Stopwatch.StartNew();
                double lastPost = -1000;
                foreach (var entry in archive.Entries) {
                    token.ThrowIfCancellationRequested();
                    idx++;
                    string rel = entry.FullName.Replace('\\', '/');
                    if (!string.IsNullOrEmpty(stripPrefix) && rel.StartsWith(stripPrefix, StringComparison.OrdinalIgnoreCase)) {
                        rel = rel.Substring(stripPrefix.Length);
                    }
                    if (string.IsNullOrEmpty(rel)) continue;
                    string winRel = rel.Replace('/', Path.DirectorySeparatorChar);
                    if (preserveUserData) {
                        // Preserve user-downloaded map tiles, saves & custom story mods (never skip living-479 or default kyokai-zankyo).
                        if (winRel.StartsWith(@"Data\World\open-earth-v1\", StringComparison.OrdinalIgnoreCase) ||
                            winRel.StartsWith(@"Data\SaveGames\", StringComparison.OrdinalIgnoreCase) ||
                            (winRel.StartsWith(@"Data\Stories\", StringComparison.OrdinalIgnoreCase) &&
                             !winRel.StartsWith(@"Data\Stories\kyokai-zankyo\", StringComparison.OrdinalIgnoreCase)) ||
                            string.Equals(winRel, "launcher-settings.json", StringComparison.OrdinalIgnoreCase)) {
                            continue;
                        }
                    }

                    string outPath = Path.GetFullPath(Path.Combine(fullTarget, winRel));
                    if (!outPath.StartsWith(fullTarget, StringComparison.OrdinalIgnoreCase)) {
                        throw new InvalidOperationException("不正なZIPパスを検出しました: " + entry.FullName);
                    }
                    if (rel.EndsWith("/")) {
                        Directory.CreateDirectory(outPath);
                        continue;
                    }
                    Directory.CreateDirectory(Path.GetDirectoryName(outPath));
                    if (skipSelfLocked) {
                        if (string.Equals(outPath, selfExeFull, StringComparison.OrdinalIgnoreCase) ||
                            (outPath.StartsWith(selfDirFull, StringComparison.OrdinalIgnoreCase) &&
                             (outPath.EndsWith(".dll", StringComparison.OrdinalIgnoreCase) || outPath.EndsWith(".exe", StringComparison.OrdinalIgnoreCase)))) {
                            // Avoid failing on currently running launcher EXE/DLLs; self-update handles those separately
                            if (File.Exists(outPath)) continue;
                        }
                    }
                    try {
                        entry.ExtractToFile(outPath, true);
                    } catch (IOException) {
                        if (skipSelfLocked && File.Exists(outPath)) continue;
                        throw;
                    }

                    double ms = sw.Elapsed.TotalMilliseconds;
                    if (ms - lastPost >= 150 || idx == total) {
                        double pct = total > 0 ? idx * 100.0 / total : 100.0;
                        PostDownloadProgress(kind, "extracting", "展開中 (" + idx + " / " + total + " ファイル)", pct, idx, total, 0);
                        lastPost = ms;
                    }
                }
            }
        }

        static ArrayList ToArrayList(object obj) {
            if (obj == null) return null;
            if (obj is ArrayList) return (ArrayList)obj;
            if (obj is object[]) return new ArrayList((object[])obj);
            if (obj is Dictionary<string, object>) {
                var a = new ArrayList();
                a.Add(obj);
                return a;
            }
            return null;
        }

        void WriteLog(string msg) {
            try {
                File.AppendAllText(_logPath, DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss") + " " + msg + Environment.NewLine, new UTF8Encoding(false));
            } catch { }
        }

        void StartGameDownloadAsync(bool forceRepair) {
            if (_storeMode != "standalone") return;
            if (_dlRunning) return;
            if (_remoteGame == null || string.IsNullOrEmpty(_remoteGame.DownloadUrl)) {
                PostJson(new Dictionary<string, object> { { "type", "error" }, { "message", "ダウンロード可能なリリース情報が見つかりません。" } });
                return;
            }
            if (IsGameProcessRunning()) {
                PostJson(new Dictionary<string, object> { { "type", "error" }, { "message", "ゲームが実行中のためインストール/更新できません。終了してから再試行してください。" } });
                return;
            }
            long free = GetFreeBytes(_installDir);
            if (_remoteGame.Size > 0 && free > 0 && free < _remoteGame.Size * 2) {
                PostJson(new Dictionary<string, object> {
                    { "type", "error" },
                    { "message", "空き容量が不足しています（目安: " + FormatBytes(_remoteGame.Size * 2) + " 以上 / 空き: " + FormatBytes(free) + "）" }
                });
                return;
            }

            _dlRunning = true;
            _dlKind = "game";
            _dlCts = new CancellationTokenSource();
            var token = _dlCts.Token;
            var info = _remoteGame;
            string targetDir = _installDir;
            string zipPath = Path.Combine(_downloadsDir, info.Name);
            WriteLog("Game download start forceRepair=" + forceRepair + " url=" + info.DownloadUrl + " target=" + targetDir);
            SendState();

            Task.Run(delegate {
                try {
                    PostDownloadProgress("game", "downloading", "ダウンロード準備中...", 0, 0, info.Size, 0);
                    DownloadAssetWithResume("game", info, zipPath, token);

                    string expectedSha = ResolveExpectedSha256(info);
                    if (!string.IsNullOrEmpty(expectedSha)) {
                        string actualSha = ComputeFileSha256(zipPath, "game", token);
                        if (!string.Equals(actualSha, expectedSha, StringComparison.OrdinalIgnoreCase)) {
                            try { File.Delete(zipPath); } catch { }
                            throw new InvalidOperationException("SHA-256 整合性チェックに失敗しました。ファイルを削除しました。再試行してください。");
                        }
                    }

                    SignalStopPrefetch();
                    SafeExtractZip(zipPath, targetDir, "game", true, true, token);

                    try { File.Delete(zipPath); } catch { }

                    BeginInvoke((Action)delegate {
                        _dlRunning = false;
                        _dlKind = "";
                        _installDir = targetDir;
                        _settings["installDir"] = _installDir;
                        string exe = Path.Combine(_installDir, "NightRelay.exe");
                        if (File.Exists(exe)) {
                            _gameExe = exe;
                            _settings["gameExe"] = _gameExe;
                        }
                        SaveSettings();
                        RefreshPaths();
                        try { CreateShortcutsIfRequested(); } catch { }
                        PostDownloadProgress("game", "done", "インストール完了 (v" + (_installedGameVersion ?? info.Version) + ")", 100, 1, 1, 0);
                        SendState();
                        PostJson(new Dictionary<string, object> { { "type", "toast" }, { "message", "Night Relay v" + (_installedGameVersion ?? info.Version) + " の準備が完了しました！" } });
                    });
                } catch (OperationCanceledException) {
                    BeginInvoke((Action)delegate {
                        _dlRunning = false;
                        _dlKind = "";
                        PostDownloadProgress("game", "paused", "一時停止中（再開できます）", 0, 0, 0, 0);
                        SendState();
                    });
                } catch (Exception ex) {
                    BeginInvoke((Action)delegate {
                        _dlRunning = false;
                        _dlKind = "";
                        PostDownloadProgress("game", "error", "エラー: " + ex.Message, 0, 0, 0, 0);
                        SendState();
                        PostJson(new Dictionary<string, object> { { "type", "error" }, { "message", "インストールエラー: " + ex.Message } });
                    });
                }
            });
        }

        void StartLauncherSelfUpdateAsync() {
            if (_storeMode != "standalone" || _dlRunning) return;
            if (_remoteLauncher == null || string.IsNullOrEmpty(_remoteLauncher.DownloadUrl)) return;
            _dlRunning = true;
            _dlKind = "launcher";
            _dlCts = new CancellationTokenSource();
            var token = _dlCts.Token;
            var info = _remoteLauncher;
            string zipPath = Path.Combine(_downloadsDir, "launcher-update", info.Name);
            string stageDir = Path.Combine(_downloadsDir, "launcher-update", "staged");
            SendState();

            Task.Run(delegate {
                try {
                    Directory.CreateDirectory(Path.GetDirectoryName(zipPath));
                    if (Directory.Exists(stageDir)) Directory.Delete(stageDir, true);
                    DownloadAssetWithResume("launcher", info, zipPath, token);

                    string expectedSha = ResolveExpectedSha256(info);
                    if (!string.IsNullOrEmpty(expectedSha)) {
                        string actualSha = ComputeFileSha256(zipPath, "launcher", token);
                        if (!string.Equals(actualSha, expectedSha, StringComparison.OrdinalIgnoreCase)) {
                            try { File.Delete(zipPath); } catch { }
                            throw new InvalidOperationException("ランチャー更新ファイルの SHA-256 が一致しませんでした。");
                        }
                    }

                    SafeExtractZip(zipPath, stageDir, "launcher", false, false, token);
                    string newExe = Path.Combine(stageDir, "NightRelayLauncher.exe");
                    if (!File.Exists(newExe)) throw new FileNotFoundException("更新パッケージ内に NightRelayLauncher.exe がありません。");

                    string targetDir = _selfBaseDir.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar);
                    string selfExe = Application.ExecutablePath;
                    string relaunchArgs = "--store=" + _storeMode;
                    string cmdPath = Path.Combine(_downloadsDir, "launcher-update", "apply-launcher-update.cmd");
                    var sb = new StringBuilder();
                    sb.AppendLine("@echo off");
                    sb.AppendLine("setlocal");
                    sb.AppendLine("set SRC=" + stageDir);
                    sb.AppendLine("set DST=" + targetDir);
                    sb.AppendLine("ping 127.0.0.1 -n 2 > nul");
                    sb.AppendLine("for /L %%i in (1,1,12) do (");
                    sb.AppendLine("  xcopy /E /Y /Q \"%SRC%\\*\" \"%DST%\\\" > nul 2>&1");
                    sb.AppendLine("  if not errorlevel 1 goto done");
                    sb.AppendLine("  ping 127.0.0.1 -n 2 > nul");
                    sb.AppendLine(")");
                    sb.AppendLine(":done");
                    sb.AppendLine("start \"\" \"" + selfExe + "\" " + relaunchArgs);
                    sb.AppendLine("rmdir /S /Q \"%SRC%\" > nul 2>&1");
                    sb.AppendLine("del /F /Q \"" + zipPath + "\" > nul 2>&1");
                    sb.AppendLine("del \"%~f0\"");
                    File.WriteAllText(cmdPath, sb.ToString(), new UTF8Encoding(false));

                    bool noRestart = Environment.GetEnvironmentVariable("NIGHTRELAY_TEST_NO_RESTART") == "1";
                    BeginInvoke((Action)delegate {
                        _dlRunning = false;
                        _dlKind = "";
                        PostDownloadProgress("launcher", "done", "ランチャー更新を適用して再起動します...", 100, 1, 1, 0);
                        if (!noRestart) {
                            var psi = new ProcessStartInfo("cmd.exe", "/C \"" + cmdPath + "\"") {
                                UseShellExecute = false,
                                CreateNoWindow = true,
                                WindowStyle = ProcessWindowStyle.Hidden
                            };
                            Process.Start(psi);
                            Close();
                        } else {
                            SendState();
                        }
                    });
                } catch (Exception ex) {
                    BeginInvoke((Action)delegate {
                        _dlRunning = false;
                        _dlKind = "";
                        PostDownloadProgress("launcher", "error", "ランチャー更新エラー: " + ex.Message, 0, 0, 0, 0);
                        SendState();
                        PostJson(new Dictionary<string, object> { { "type", "error" }, { "message", "ランチャー更新エラー: " + ex.Message } });
                    });
                }
            });
        }

        // =========================================================================
        // Existing Regional Prefetch & Launch Controls
        // =========================================================================

        void BrowseInstallDir() {
            if (_storeMode == "steam" || _storeMode == "egs") return;
            using (var dlg = new FolderBrowserDialog()) {
                dlg.Description = "Night Relay のインストール先フォルダーを選択";
                dlg.SelectedPath = Directory.Exists(_installDir) ? _installDir : _nrLocal;
                if (dlg.ShowDialog(this) == DialogResult.OK && !string.IsNullOrEmpty(dlg.SelectedPath)) {
                    _installDir = Path.GetFullPath(dlg.SelectedPath);
                    _settings["installDir"] = _installDir;
                    _settings.Remove("gameExe");
                    SaveSettings();
                    RefreshPaths();
                    SendState();
                }
            }
        }

        void LocateGame() {
            using (var dlg = new OpenFileDialog()) {
                dlg.Filter = "NightRelay.exe|NightRelay.exe|実行ファイル (*.exe)|*.exe";
                dlg.Title = "インストール済みの NightRelay.exe を選択";
                if (dlg.ShowDialog(this) == DialogResult.OK && File.Exists(dlg.FileName)) {
                    _gameExe = dlg.FileName;
                    _installDir = Path.GetDirectoryName(_gameExe);
                    _settings["gameExe"] = _gameExe;
                    _settings["installDir"] = _installDir;
                    SaveSettings();
                    RefreshPaths();
                    SendState();
                }
            }
        }

        void ApplySettingsPayload(Dictionary<string, object> msg) {
            if (msg.ContainsKey("quality")) {
                string q = Convert.ToString(msg["quality"]).ToLowerInvariant();
                if (q == "lite" || q == "medium" || q == "high") _settings["quality"] = q;
            }
            if (msg.ContainsKey("keepRaw")) _settings["keepRaw"] = Convert.ToBoolean(msg["keepRaw"]);
            if (msg.ContainsKey("cacheCapGb")) _settings["cacheCapGb"] = Math.Max(4, Math.Min(64, Convert.ToInt32(msg["cacheCapGb"])));
            if (msg.ContainsKey("desktopShortcut")) _settings["desktopShortcut"] = Convert.ToBoolean(msg["desktopShortcut"]);
            if (msg.ContainsKey("startMenuShortcut")) _settings["startMenuShortcut"] = Convert.ToBoolean(msg["startMenuShortcut"]);
            if (msg.ContainsKey("selectedRegions") && msg["selectedRegions"] is ArrayList) {
                _settings["selectedRegions"] = ((ArrayList)msg["selectedRegions"]).Cast<object>().Select(x => Convert.ToString(x)).ToArray();
            }
        }

        void RunEstimateAsync(Dictionary<string, object> msg) {
            var regions = msg.ContainsKey("regions") && msg["regions"] is ArrayList
                ? ((ArrayList)msg["regions"]).Cast<object>().Select(x => Convert.ToString(x)).Where(s => !string.IsNullOrEmpty(s)).ToArray()
                : new string[0];
            string quality = msg.ContainsKey("quality") ? Convert.ToString(msg["quality"]) : GetStr("quality", "medium");
            bool keepRaw = msg.ContainsKey("keepRaw") ? Convert.ToBoolean(msg["keepRaw"]) : GetBool("keepRaw", false);
            if (!string.IsNullOrEmpty(_toolsDir) && !string.IsNullOrEmpty(_pythonExe) && File.Exists(Path.Combine(_toolsDir, "open_prefetch.py"))) {
                var argv = new List<string> { "estimate", _worldDir, "--regions", string.Join(",", regions), "--quality", quality };
                if (keepRaw) argv.Add("--keep-raw");
                RunSimplePythonAsync("estimate", argv.ToArray(), "estimateResult");
            } else {
                // Lightweight local estimate before game is installed
                double rawSum = 0, keptSum = 0;
                var selSet = new HashSet<string>(regions);
                foreach (object ro in LoadFallbackRegions()) {
                    var r = ro as Dictionary<string, object>;
                    if (r == null || !r.ContainsKey("id") || !selSet.Contains(Convert.ToString(r["id"]))) continue;
                    var emap = r.ContainsKey("estimateMB") ? r["estimateMB"] as Dictionary<string, object> : null;
                    var qmap = (emap != null && emap.ContainsKey(quality)) ? emap[quality] as Dictionary<string, object> : null;
                    if (qmap != null) {
                        if (qmap.ContainsKey("raw")) rawSum += Convert.ToDouble(qmap["raw"]);
                        if (qmap.ContainsKey("kept")) keptSum += Convert.ToDouble(qmap["kept"]);
                    }
                }
                PostJson(new Dictionary<string, object> {
                    { "type", "estimateResult" },
                    { "label", "estimate" },
                    { "data", new Dictionary<string, object> {
                        { "downloadMB", Math.Round(rawSum) },
                        { "finalKeptMB", Math.Round(keepRaw ? rawSum : keptSum) },
                        { "freeDiskBytes", GetFreeBytes(_installDir) }
                    } }
                });
            }
        }

        void StartPrefetch(Dictionary<string, object> msg) {
            if (_prefetchProc != null && !_prefetchProc.HasExited) return;
            ApplySettingsPayload(msg);
            SaveSettings();
            if (_storeMode == "standalone") {
                try { CreateShortcutsIfRequested(); } catch { }
            }
            string script = Path.Combine(_toolsDir ?? "", "open_prefetch.py");
            if (string.IsNullOrEmpty(_pythonExe) || !File.Exists(script)) {
                PostJson(new Dictionary<string, object> { { "type", "error" }, { "message", "先にゲーム本体をダウンロードしてください（ダウンロード完了後に地域パックを取得できます）。" } });
                return;
            }
            try { if (File.Exists(_stopFile)) File.Delete(_stopFile); } catch { }

            string[] regions = GetStringArray("selectedRegions");
            string quality = GetStr("quality", "medium");
            bool keepRaw = GetBool("keepRaw", false);
            var argsList = new List<string> {
                "-B", Q(script), "fetch", Q(_worldDir),
                "--regions", Q(string.Join(",", regions)),
                "--quality", quality,
                "--stop-file", Q(_stopFile)
            };
            if (keepRaw) argsList.Add("--keep-raw");

            var psi = new ProcessStartInfo(_pythonExe, string.Join(" ", argsList)) {
                UseShellExecute = false,
                CreateNoWindow = true,
                RedirectStandardOutput = true,
                RedirectStandardError = true,
                StandardOutputEncoding = Encoding.UTF8,
                WorkingDirectory = _toolsDir
            };
            ConfigureChildEnv(psi.EnvironmentVariables);
            var proc = new Process { StartInfo = psi, EnableRaisingEvents = true };
            proc.OutputDataReceived += delegate(object s, DataReceivedEventArgs ev) {
                if (string.IsNullOrEmpty(ev.Data)) return;
                BeginInvoke((Action)delegate {
                    try {
                        var payload = _json.Deserialize<Dictionary<string, object>>(ev.Data);
                        if (payload != null) {
                            payload["type"] = "prefetchEvent";
                            PostJson(payload);
                        }
                    } catch { }
                });
            };
            proc.Exited += delegate {
                BeginInvoke((Action)delegate {
                    _prefetchProc = null;
                    SendState();
                });
            };
            _prefetchProc = proc;
            proc.Start();
            try { proc.PriorityClass = ProcessPriorityClass.BelowNormal; } catch { }
            proc.BeginOutputReadLine();
            PostJson(new Dictionary<string, object> { { "type", "prefetchStarted" } });
        }

        void SignalStopPrefetch() {
            try {
                Directory.CreateDirectory(Path.GetDirectoryName(_stopFile));
                File.WriteAllText(_stopFile, "1", Encoding.ASCII);
            } catch { }
        }

        void RunPruneCacheAsync() {
            string script = Path.Combine(_toolsDir ?? "", "open_lru.py");
            if (string.IsNullOrEmpty(_pythonExe) || !File.Exists(script)) {
                PostJson(new Dictionary<string, object> { { "type", "toast" }, { "message", "ゲーム未導入のため整理対象キャッシュはありません" } });
                return;
            }
            int cap = GetInt("cacheCapGb", 16);
            Task.Run(delegate {
                string output = RunPythonScript(script, new[] { _worldDir, "--max-gb", cap.ToString(), "--force" });
                BeginInvoke((Action)delegate {
                    PostJson(new Dictionary<string, object> { { "type", "pruneResult" }, { "raw", output } });
                    SendState();
                });
            });
        }

        void RunSimplePythonAsync(string label, string[] argv, string eventType) {
            string script = Path.Combine(_toolsDir ?? "", "open_prefetch.py");
            if (string.IsNullOrEmpty(_pythonExe) || !File.Exists(script)) return;
            Task.Run(delegate {
                string output = RunPythonScript(script, argv);
                object parsed = null;
                try { if (!string.IsNullOrEmpty(output)) parsed = _json.DeserializeObject(output); } catch { }
                BeginInvoke((Action)delegate {
                    PostJson(new Dictionary<string, object> { { "type", eventType }, { "label", label }, { "data", parsed } });
                });
            });
        }

        string RunPrefetchSync(string[] argv) {
            string script = Path.Combine(_toolsDir ?? "", "open_prefetch.py");
            if (string.IsNullOrEmpty(_pythonExe) || !File.Exists(script)) return "";
            return RunPythonScript(script, argv);
        }

        string RunPythonScript(string script, string[] argv) {
            try {
                var psi = new ProcessStartInfo(_pythonExe, "-B " + Q(script) + " " + string.Join(" ", argv.Select(Q))) {
                    UseShellExecute = false,
                    CreateNoWindow = true,
                    RedirectStandardOutput = true,
                    RedirectStandardError = true,
                    StandardOutputEncoding = Encoding.UTF8,
                    WorkingDirectory = _toolsDir
                };
                ConfigureChildEnv(psi.EnvironmentVariables);
                using (var p = Process.Start(psi)) {
                    string outText = p.StandardOutput.ReadToEnd();
                    p.WaitForExit(15000);
                    return outText.Trim();
                }
            } catch {
                return "";
            }
        }

        void ConfigureChildEnv(System.Collections.Specialized.StringDictionary env) {
            env["PYTHONDONTWRITEBYTECODE"] = "1";
            env["NIGHTRELAY_NONCOMMERCIAL"] = "0";
            env["NIGHTRELAY_ALLOW_RUNTIME_INSTALL"] = "0";
            env["NIGHTRELAY_QUALITY"] = GetStr("quality", "medium");
            env["NIGHTRELAY_CACHE_MAX_GB"] = GetInt("cacheCapGb", 16).ToString();
            env["NIGHTRELAY_WORLD_DIR"] = _worldDir;
            env["NIGHTRELAY_SAVE_DIR"] = _saveDir;
            if (!string.IsNullOrEmpty(_nodeExe)) env["NIGHTRELAY_NODE"] = _nodeExe;
            if (!string.IsNullOrEmpty(_pythonExe)) env["NIGHTRELAY_GEO_PYTHON"] = _pythonExe;
            if (!string.IsNullOrEmpty(_openLibs)) env["NIGHTRELAY_OPEN_LIBS"] = _openLibs;
            if (!string.IsNullOrEmpty(_overtureExe)) env["NIGHTRELAY_OVERTURE_CLI"] = _overtureExe;
            if (!string.IsNullOrEmpty(_toolsDir)) {
                env["NIGHTRELAY_MAP_WORKER"] = Path.Combine(_toolsDir, "runtime-map.mjs");
                env["NIGHTRELAY_TRANSIT_WORKER"] = Path.Combine(_toolsDir, "transit-data.py");
                env["NIGHTRELAY_ATLAS_WORKER"] = Path.Combine(_toolsDir, "map-atlas.mjs");
            }
        }

        void LaunchGameInternal() {
            if (string.IsNullOrEmpty(_gameExe) || !File.Exists(_gameExe)) {
                PostJson(new Dictionary<string, object> { { "type", "error" }, { "message", "NightRelay.exe が見つかりません。まずダウンロードまたは「ゲームの場所を特定」を実行してください。" } });
                return;
            }
            SignalStopPrefetch();
            string args = string.Join(" ", _passThroughArgs.Select(Q));
            var psi = new ProcessStartInfo(_gameExe, args) {
                UseShellExecute = false,
                WorkingDirectory = Path.GetDirectoryName(_gameExe)
            };
            ConfigureChildEnv(psi.EnvironmentVariables);
            Process.Start(psi);
            WindowState = FormWindowState.Minimized;
        }

        void RunRepairCheckAsync() {
            if (_dlRunning) return;
            if (string.IsNullOrEmpty(_gameExe) || !File.Exists(_gameExe)) {
                if (_remoteGame != null) StartGameDownloadAsync(true);
                else PostJson(new Dictionary<string, object> { { "type", "error" }, { "message", "ゲーム本体が未導入です。先にダウンロードを実行してください。" } });
                return;
            }
            string gameDir = Path.GetDirectoryName(_gameExe);
            string[] required = new[] {
                Path.Combine(gameDir, "NightRelay.exe"),
                Path.Combine(gameDir, "tools", "open_prefetch.py"),
                Path.Combine(gameDir, "node", "node.exe"),
                Path.Combine(gameDir, "python", "python.exe"),
                Path.Combine(gameDir, "Data", "World", "living-479"),
                Path.Combine(gameDir, "Data", "World", "living-479", "people")
            };
            var missing = new List<string>();
            foreach (string r in required) {
                bool ok = r.EndsWith("living-479") ? Directory.Exists(r) : File.Exists(r);
                if (!ok) missing.Add(Path.GetFileName(r));
            }
            if (missing.Count == 0) {
                PostJson(new Dictionary<string, object> { { "type", "toast" }, { "message", "一括修復チェック完了：主要ファイルはすべて正常です" } });
            } else if (_remoteGame != null) {
                PostJson(new Dictionary<string, object> { { "type", "toast" }, { "message", "不足ファイル検出 (" + string.Join(", ", missing.ToArray()) + ")：修復ダウンロードを開始します" } });
                StartGameDownloadAsync(true);
            } else {
                PostJson(new Dictionary<string, object> { { "type", "error" }, { "message", "不足ファイル検出: " + string.Join(", ", missing.ToArray()) + "（更新確認後に再試行してください）" } });
            }
        }

        void CreateDesktopShortcutOnly() {
            Type shellType = Type.GetTypeFromProgID("WScript.Shell");
            if (shellType == null) throw new InvalidOperationException("WScript.Shell を利用できません");
            object shell = Activator.CreateInstance(shellType);
            string exe = Application.ExecutablePath;
            string work = Path.GetDirectoryName(exe);
            string lnk = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory), "Night Relay.lnk");
            WriteShortcut(shell, lnk, exe, work);
        }

        void CreateShortcutsIfRequested() {
            Type shellType = Type.GetTypeFromProgID("WScript.Shell");
            if (shellType == null) return;
            object shell = Activator.CreateInstance(shellType);
            string exe = Application.ExecutablePath;
            string work = Path.GetDirectoryName(exe);
            if (GetBool("desktopShortcut", true)) {
                string lnk = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory), "Night Relay.lnk");
                WriteShortcut(shell, lnk, exe, work);
            }
            if (GetBool("startMenuShortcut", true)) {
                string lnk = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Programs), "Night Relay.lnk");
                WriteShortcut(shell, lnk, exe, work);
            }
        }

        static void WriteShortcut(object shell, string path, string target, string workDir) {
            object sc = shell.GetType().InvokeMember("CreateShortcut", System.Reflection.BindingFlags.InvokeMethod, null, shell, new object[] { path });
            sc.GetType().InvokeMember("TargetPath", System.Reflection.BindingFlags.SetProperty, null, sc, new object[] { target });
            sc.GetType().InvokeMember("WorkingDirectory", System.Reflection.BindingFlags.SetProperty, null, sc, new object[] { workDir });
            sc.GetType().InvokeMember("Description", System.Reflection.BindingFlags.SetProperty, null, sc, new object[] { "Night Relay" });
            sc.GetType().InvokeMember("Save", System.Reflection.BindingFlags.InvokeMethod, null, sc, null);
        }

        void OpenFolder(string target) {
            string p = target == "logs" ? Path.Combine(_root, "Logs")
                : target == "install" ? _installDir
                : _worldDir;
            Directory.CreateDirectory(p);
            Process.Start("explorer.exe", Q(p));
        }

        static void OpenSafeUrl(string url) {
            if (!string.IsNullOrEmpty(url) && url.StartsWith("https://", StringComparison.OrdinalIgnoreCase)) {
                Process.Start(new ProcessStartInfo(url) { UseShellExecute = true });
            }
        }

        void PostJson(object payload) {
            if (_web.CoreWebView2 == null) return;
            _web.CoreWebView2.PostWebMessageAsJson(_json.Serialize(payload));
        }

        void LoadSettings() {
            if (!File.Exists(_settingsPath)) return;
            try {
                var d = _json.Deserialize<Dictionary<string, object>>(File.ReadAllText(_settingsPath, Encoding.UTF8));
                if (d != null) _settings = d;
            } catch { }
        }

        void SaveSettings() {
            File.WriteAllText(_settingsPath, _json.Serialize(_settings), new UTF8Encoding(false));
        }

        string GetStr(string key, string fallback) {
            return _settings.ContainsKey(key) && _settings[key] != null ? Convert.ToString(_settings[key]) : fallback;
        }
        bool GetBool(string key, bool fallback) {
            return _settings.ContainsKey(key) && _settings[key] != null ? Convert.ToBoolean(_settings[key]) : fallback;
        }
        int GetInt(string key, int fallback) {
            try { return _settings.ContainsKey(key) && _settings[key] != null ? Convert.ToInt32(_settings[key]) : fallback; } catch { return fallback; }
        }
        string[] GetStringArray(string key) {
            if (!_settings.ContainsKey(key) || _settings[key] == null) return new string[0];
            if (_settings[key] is string[]) return (string[])_settings[key];
            if (_settings[key] is ArrayList) return ((ArrayList)_settings[key]).Cast<object>().Select(x => Convert.ToString(x)).ToArray();
            return new string[0];
        }

        static bool IsSafeStoryId(string s) {
            if (string.IsNullOrEmpty(s) || s.Length > 64) return false;
            foreach (char c in s) {
                bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
                if (!ok) return false;
            }
            return true;
        }

        string UserStoriesDir() {
            return Path.Combine(_nrLocal, "Stories");
        }

        string ActiveStoryModId() {
            try {
                string f = Path.Combine(_saveDir, "story-active-v1.json");
                if (File.Exists(f)) {
                    var d = _json.Deserialize<Dictionary<string, object>>(File.ReadAllText(f, Encoding.UTF8));
                    if (d != null && d.ContainsKey("modId")) {
                        string id = Convert.ToString(d["modId"]);
                        if (id == "none" || IsSafeStoryId(id)) return id;
                    }
                }
            } catch { }
            return "none";
        }

        void SelectStoryMod(string modId) {
            if (modId != "none" && !IsSafeStoryId(modId)) {
                PostJson(new Dictionary<string, object> { { "type", "error" }, { "message", "不正なMOD IDです" } });
                return;
            }
            Directory.CreateDirectory(_saveDir);
            string f = Path.Combine(_saveDir, "story-active-v1.json");
            File.WriteAllText(f, _json.Serialize(new Dictionary<string, object> { { "modId", modId } }), new UTF8Encoding(false));
            PostJson(new Dictionary<string, object> { { "type", "toast" }, { "message", modId == "none" ? "ストーリーMODを無効化しました（純オープンワールド）" : ("有効ストーリーを切替ました: " + modId) } });
            SendStoryMods();
        }

        void SendStoryMods() {
            var list = new List<Dictionary<string, object>>();
            var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            string[] roots = new[] {
                UserStoriesDir(),
                Path.Combine(string.IsNullOrEmpty(_installDir) ? _root : _installDir, "Data", "Stories")
            };
            foreach (string r in roots) {
                if (string.IsNullOrEmpty(r) || !Directory.Exists(r)) continue;
                string[] dirs;
                try { dirs = Directory.GetDirectories(r); } catch { continue; }
                Array.Sort(dirs, StringComparer.OrdinalIgnoreCase);
                foreach (string d in dirs) {
                    string mf = Path.Combine(d, "story.json");
                    if (!File.Exists(mf)) continue;
                    try {
                        var obj = _json.Deserialize<Dictionary<string, object>>(File.ReadAllText(mf, Encoding.UTF8));
                        if (obj == null || !obj.ContainsKey("modId")) continue;
                        string id = Convert.ToString(obj["modId"]);
                        if (!IsSafeStoryId(id) || seen.Contains(id)) continue;
                        seen.Add(id);
                        list.Add(new Dictionary<string, object> {
                            { "modId", id },
                            { "title", obj.ContainsKey("title") ? Convert.ToString(obj["title"]) : id },
                            { "version", obj.ContainsKey("version") ? Convert.ToString(obj["version"]) : "0.0.0" },
                            { "author", obj.ContainsKey("author") ? Convert.ToString(obj["author"]) : "" },
                            { "economyPolicy", obj.ContainsKey("economyPolicy") ? Convert.ToString(obj["economyPolicy"]) : "standard" }
                        });
                    } catch { }
                }
            }
            PostJson(new Dictionary<string, object> {
                { "type", "storyMods" },
                { "activeModId", ActiveStoryModId() },
                { "mods", list }
            });
        }

        string InstallStoryModFromZip(string zipPath) {
            string[] badExts = new[] { ".dll", ".exe", ".bat", ".cmd", ".ps1", ".sh", ".py", ".js", ".mjs", ".so", ".dylib", ".msi" };
            string[] blockedKeys = new[] { "\"realmoney\"", "\"iap\"", "\"microtransaction\"", "\"cryptowallet\"", "\"paywall\"", "\"checkouturl\"" };
            string modId = "";
            string strip = "";
            using (var z = ZipFile.OpenRead(zipPath)) {
                ZipArchiveEntry storyEntry = null;
                foreach (var e in z.Entries) {
                    string rel = e.FullName.Replace('\\', '/');
                    if (rel.Contains("..") || rel.StartsWith("/") || rel.Contains(":")) {
                        throw new InvalidOperationException("不正なZIPパス: " + e.FullName);
                    }
                    string low = rel.ToLowerInvariant();
                    foreach (string ext in badExts) {
                        if (low.EndsWith(ext)) throw new InvalidOperationException("実行可能ファイルが含まれるため拒否しました: " + e.FullName);
                    }
                    if (string.Equals(rel, "story.json", StringComparison.OrdinalIgnoreCase)) { storyEntry = e; strip = ""; }
                    else if (storyEntry == null && rel.EndsWith("/story.json", StringComparison.OrdinalIgnoreCase) && rel.Split('/').Length == 2) {
                        storyEntry = e;
                        strip = rel.Substring(0, rel.Length - "story.json".Length);
                    }
                }
                if (storyEntry == null) throw new InvalidOperationException("story.json が見つかりません");
                string storyJson;
                using (var sr = new StreamReader(storyEntry.Open(), Encoding.UTF8)) storyJson = sr.ReadToEnd();
                string lowJson = storyJson.ToLowerInvariant();
                foreach (string bk in blockedKeys) {
                    if (lowJson.Contains(bk)) throw new InvalidOperationException("外部課金・通貨関連キーは禁止されています");
                }
                var meta = _json.Deserialize<Dictionary<string, object>>(storyJson);
                modId = meta != null && meta.ContainsKey("modId") ? Convert.ToString(meta["modId"]) : "";
                if (!IsSafeStoryId(modId)) throw new InvalidOperationException("modId が不正です");

                string dest = Path.GetFullPath(Path.Combine(UserStoriesDir(), modId));
                if (Directory.Exists(dest)) Directory.Delete(dest, true);
                Directory.CreateDirectory(dest);
                foreach (var e in z.Entries) {
                    string rel = e.FullName.Replace('\\', '/');
                    if (!string.IsNullOrEmpty(strip) && rel.StartsWith(strip, StringComparison.OrdinalIgnoreCase)) {
                        rel = rel.Substring(strip.Length);
                    }
                    if (string.IsNullOrEmpty(rel) || rel.EndsWith("/")) continue;
                    string outPath = Path.GetFullPath(Path.Combine(dest, rel.Replace('/', Path.DirectorySeparatorChar)));
                    if (!outPath.StartsWith(dest, StringComparison.OrdinalIgnoreCase)) throw new InvalidOperationException("Zip-Slip を検出");
                    Directory.CreateDirectory(Path.GetDirectoryName(outPath));
                    e.ExtractToFile(outPath, true);
                }
            }
            return modId;
        }

        void InstallStoryModDialog() {
            using (var dlg = new OpenFileDialog()) {
                dlg.Title = "ストーリーMOD (.nrstory / .zip) を選択";
                dlg.Filter = "NightRelay Story MOD (*.nrstory;*.zip)|*.nrstory;*.zip";
                if (dlg.ShowDialog(this) != DialogResult.OK) return;
                try {
                    string modId = InstallStoryModFromZip(dlg.FileName);
                    SelectStoryMod(modId);
                } catch (Exception ex) {
                    PostJson(new Dictionary<string, object> { { "type", "error" }, { "message", "MOD導入失敗: " + ex.Message } });
                }
            }
        }

        void InvokeIfOpen(Action action) {
            if (IsDisposed || !IsHandleCreated) return;
            try { BeginInvoke(action); } catch { }
        }

        void SearchOnlineStoriesAsync(string query) {
            ThreadPool.QueueUserWorkItem(_ => {
                string q = (query ?? "").Trim().ToLowerInvariant();
                var results = new List<Dictionary<string, object>>();
                var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                // 1) Official catalog on GitHub (fallback to bundled Data/Stories/story-catalog.json)
                string catalogJson = "";
                try {
                    var req = (HttpWebRequest)WebRequest.Create("https://raw.githubusercontent.com/tokumeiesu/NightRelay/main/game/Stories/story-catalog.json");
                    req.UserAgent = "NightRelayLauncher/" + LAUNCHER_VERSION;
                    req.Timeout = 8000;
                    using (var res = (HttpWebResponse)req.GetResponse())
                    using (var sr = new StreamReader(res.GetResponseStream(), Encoding.UTF8)) catalogJson = sr.ReadToEnd();
                } catch {
                    string localCat = Path.Combine(string.IsNullOrEmpty(_installDir) ? _root : _installDir, "Data", "Stories", "story-catalog.json");
                    if (File.Exists(localCat)) catalogJson = File.ReadAllText(localCat, Encoding.UTF8);
                }
                if (!string.IsNullOrEmpty(catalogJson)) {
                    try {
                        var root = _json.Deserialize<Dictionary<string, object>>(catalogJson);
                        if (root != null && root.ContainsKey("stories")) {
                            foreach (object item in ToArrayList(root["stories"])) {
                                var d = item as Dictionary<string, object>;
                                if (d == null) continue;
                                string id = d.ContainsKey("modId") ? Convert.ToString(d["modId"]) : "";
                                string title = d.ContainsKey("title") ? Convert.ToString(d["title"]) : id;
                                string desc = d.ContainsKey("description") ? Convert.ToString(d["description"]) : "";
                                if (!string.IsNullOrEmpty(q) && (id + " " + title + " " + desc).ToLowerInvariant().IndexOf(q, StringComparison.Ordinal) < 0) continue;
                                if (!IsSafeStoryId(id) || seen.Contains(id)) continue;
                                seen.Add(id);
                                results.Add(new Dictionary<string, object> {
                                    { "modId", id },
                                    { "title", title },
                                    { "author", d.ContainsKey("author") ? Convert.ToString(d["author"]) : "" },
                                    { "version", d.ContainsKey("version") ? Convert.ToString(d["version"]) : "" },
                                    { "description", desc },
                                    { "downloadUrl", d.ContainsKey("downloadUrl") ? Convert.ToString(d["downloadUrl"]) : "" },
                                    { "bundled", d.ContainsKey("bundled") && Convert.ToBoolean(d["bundled"]) }
                                });
                            }
                        }
                    } catch { }
                }
                // 2) Community repos tagged topic:nightrelay-story-mod on GitHub
                try {
                    string ghUrl = "https://api.github.com/search/repositories?per_page=10&q=topic:nightrelay-story-mod";
                    if (!string.IsNullOrEmpty(q)) ghUrl += "+" + Uri.EscapeDataString(q);
                    var req = (HttpWebRequest)WebRequest.Create(ghUrl);
                    req.UserAgent = "NightRelayLauncher/" + LAUNCHER_VERSION;
                    req.Timeout = 8000;
                    using (var res = (HttpWebResponse)req.GetResponse())
                    using (var sr = new StreamReader(res.GetResponseStream(), Encoding.UTF8)) {
                        var obj = _json.Deserialize<Dictionary<string, object>>(sr.ReadToEnd());
                        if (obj != null && obj.ContainsKey("items")) {
                            foreach (object item in ToArrayList(obj["items"])) {
                                var repo = item as Dictionary<string, object>;
                                if (repo == null) continue;
                                string name = repo.ContainsKey("name") ? Convert.ToString(repo["name"]) : "";
                                string full = repo.ContainsKey("full_name") ? Convert.ToString(repo["full_name"]) : "";
                                string desc = repo.ContainsKey("description") ? Convert.ToString(repo["description"]) : "";
                                if (string.IsNullOrEmpty(full) || seen.Contains(name)) continue;
                                seen.Add(name);
                                results.Add(new Dictionary<string, object> {
                                    { "modId", name },
                                    { "title", full },
                                    { "author", full.Contains("/") ? full.Split('/')[0] : "" },
                                    { "version", "community" },
                                    { "description", desc ?? "" },
                                    { "downloadUrl", "https://github.com/" + full + "/archive/refs/heads/main.zip" },
                                    { "bundled", false }
                                });
                            }
                        }
                    }
                } catch { }
                InvokeIfOpen(() => PostJson(new Dictionary<string, object> {
                    { "type", "onlineStories" },
                    { "results", results }
                }));
            });
        }

        void DownloadStoryModAsync(string url, string modIdHint) {
            if (string.IsNullOrEmpty(url) || !url.StartsWith("https://", StringComparison.OrdinalIgnoreCase)) {
                PostJson(new Dictionary<string, object> { { "type", "error" }, { "message", "安全な HTTPS URL からのみ取得できます" } });
                return;
            }
            ThreadPool.QueueUserWorkItem(_ => {
                string tmp = Path.Combine(Path.GetTempPath(), "nrstory-" + Guid.NewGuid().ToString("N") + ".zip");
                try {
                    using (var wc = new WebClient()) {
                        wc.Headers.Add("User-Agent", "NightRelayLauncher/" + LAUNCHER_VERSION);
                        wc.DownloadFile(url, tmp);
                    }
                    string installedId = InstallStoryModFromZip(tmp);
                    InvokeIfOpen(() => SelectStoryMod(installedId));
                } catch (Exception ex) {
                    InvokeIfOpen(() => PostJson(new Dictionary<string, object> { { "type", "error" }, { "message", "ダウンロード導入失敗: " + ex.Message } }));
                } finally {
                    try { if (File.Exists(tmp)) File.Delete(tmp); } catch { }
                }
            });
        }

        static string Q(string s) {
            if (s == null) return "\"\"";
            return "\"" + s.Replace("\"", "\\\"") + "\"";
        }

        static string FormatBytes(long b) {
            if (b <= 0) return "0 MB";
            if (b >= 1073741824L) return (b / 1073741824.0).ToString("0.00") + " GB";
            return (b / 1048576.0).ToString("0.0") + " MB";
        }

        static string DetectStoreMode(string explicitMode, string root) {
            if (explicitMode == "steam" || explicitMode == "egs" || explicitMode == "standalone") return explicitMode;
            if (File.Exists(Path.Combine(root, "steam_appid.txt")) || File.Exists(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "steam_appid.txt"))) return "steam";
            if (!string.IsNullOrEmpty(Environment.GetEnvironmentVariable("EPIC_ORG"))) return "egs";
            return "standalone";
        }

        string ResolveActiveVersionDir(string root) {
            if (string.IsNullOrEmpty(root)) return null;
            string activeFile = Path.Combine(root, "active.json");
            if (!File.Exists(activeFile)) return null;
            try {
                var d = _json.Deserialize<Dictionary<string, object>>(File.ReadAllText(activeFile, Encoding.UTF8));
                if (d != null && d.ContainsKey("id")) {
                    string id = Convert.ToString(d["id"]);
                    if (id.Length == 64 && id.All(c => (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) {
                        string dir = Path.Combine(root, "History", "Versions", id);
                        if (Directory.Exists(dir)) return dir;
                    }
                }
            } catch { }
            return null;
        }

        string ReadInstalledGameVersion(string installDir, string root, string versionDir) {
            try {
                foreach (string baseDir in new[] { installDir, root }) {
                    if (string.IsNullOrEmpty(baseDir)) continue;
                    string sm = Path.Combine(baseDir, "standalone-manifest.json");
                    if (File.Exists(sm)) {
                        var d = _json.Deserialize<Dictionary<string, object>>(File.ReadAllText(sm, Encoding.UTF8));
                        if (d != null && d.ContainsKey("version")) return Convert.ToString(d["version"]);
                    }
                }
                if (versionDir != null) {
                    string pkg = Path.Combine(versionDir, "package.json");
                    if (File.Exists(pkg)) {
                        var d = _json.Deserialize<Dictionary<string, object>>(File.ReadAllText(pkg, Encoding.UTF8));
                        if (d != null && d.ContainsKey("version")) return Convert.ToString(d["version"]);
                    }
                }
            } catch { }
            return null;
        }

        static string DetectDriveKind(string path) {
            try {
                string root = Path.GetPathRoot(Path.GetFullPath(path));
                if (!string.IsNullOrEmpty(root)) {
                    var di = new DriveInfo(root);
                    if (di.DriveType == DriveType.Fixed) return "SSD";
                    if (di.DriveType == DriveType.Removable) return "USB";
                }
            } catch { }
            return "DISK";
        }

        static long GetFreeBytes(string path) {
            try {
                string root = Path.GetPathRoot(Path.GetFullPath(path));
                if (!string.IsNullOrEmpty(root)) return new DriveInfo(root).AvailableFreeSpace;
            } catch { }
            return 0;
        }

        static string FirstFile(string[] list) {
            foreach (string p in list) if (!string.IsNullOrEmpty(p) && File.Exists(p)) return Path.GetFullPath(p);
            return null;
        }
        static string FirstDir(string[] list) {
            foreach (string p in list) if (!string.IsNullOrEmpty(p) && Directory.Exists(p)) return Path.GetFullPath(p);
            return null;
        }
    }
}
