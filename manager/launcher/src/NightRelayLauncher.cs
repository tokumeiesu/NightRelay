using System;
using System.Collections;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text;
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
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            string storeMode = null;
            string rootOverride = null;
            bool smokeTest = false;
            bool smokeModal = false;
            string smokeTab = null;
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
                } else if (string.Equals(a, "--smoke-tab", StringComparison.OrdinalIgnoreCase) && i + 1 < args.Length) {
                    smokeTab = args[++i];
                } else if (string.Equals(a, "--smoke-out", StringComparison.OrdinalIgnoreCase) && i + 1 < args.Length) {
                    smokeOut = args[++i];
                } else {
                    gameArgs.Add(a);
                }
            }
            try {
                Application.Run(new LauncherForm(storeMode, rootOverride, gameArgs, smokeTest, smokeModal, smokeTab, smokeOut));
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

    sealed class LauncherForm : Form {
        [DllImport("dwmapi.dll")]
        static extern int DwmSetWindowAttribute(IntPtr hwnd, int attr, ref int attrValue, int attrSize);
        [DllImport("user32.dll")]
        static extern bool ReleaseCapture();
        [DllImport("user32.dll")]
        static extern IntPtr SendMessage(IntPtr hWnd, int msg, int wParam, int lParam);

        const int WM_NCLBUTTONDOWN = 0xA1;
        const int HT_CAPTION = 0x2;

        readonly JavaScriptSerializer _json = new JavaScriptSerializer();
        readonly WebView2 _web = new WebView2();
        readonly string _storeMode;
        readonly string _root;
        readonly string _toolsDir;
        readonly string _nodeExe;
        readonly string _pythonExe;
        readonly string _openLibs;
        readonly string _overtureExe;
        readonly string _uiDir;
        readonly string _settingsPath;
        readonly string _stopFile;
        readonly List<string> _passThroughArgs;
        readonly bool _smokeTest;
        readonly bool _smokeModal;
        readonly string _smokeTab;
        readonly string _smokeOut;
        readonly string _appVersion;

        Dictionary<string, object> _settings = new Dictionary<string, object>();
        Process _prefetchProc;
        string _gameExe;
        string _worldDir;
        string _saveDir;

        public LauncherForm(string storeMode, string rootOverride, List<string> gameArgs, bool smokeTest, bool smokeModal, string smokeTab, string smokeOut) {
            _passThroughArgs = gameArgs ?? new List<string>();
            _smokeTest = smokeTest;
            _smokeModal = smokeModal;
            _smokeTab = smokeTab;
            _smokeOut = smokeOut;
            _root = ResolveRoot(rootOverride);
            _storeMode = DetectStoreMode(storeMode, _root);

            string versionDir = ResolveActiveVersionDir(_root);
            _appVersion = ReadVersion(_root, versionDir);
            _toolsDir = FirstDir(new[] {
                Path.Combine(_root, "tools"),
                Path.Combine(_root, "NightRelay", "tools"),
                versionDir != null ? Path.Combine(versionDir, "game", "tools") : null,
                Path.Combine(_root, "game", "tools")
            });
            _nodeExe = FirstFile(new[] {
                Path.Combine(_root, "node", "node.exe"),
                Path.Combine(_root, "SDK", "node", "node.exe")
            });
            _pythonExe = FirstFile(new[] {
                Path.Combine(_root, "python", "python.exe"),
                Path.Combine(_root, "SDK", "Overture", "Scripts", "python.exe")
            });
            _openLibs = FirstDir(new[] {
                Path.Combine(_root, "python-libs"),
                Path.Combine(_root, "SDK", "OpenEarth479", "python")
            });
            _overtureExe = FirstFile(new[] {
                Path.Combine(_root, "python", "Scripts", "overturemaps.exe"),
                Path.Combine(_root, "SDK", "Overture", "Scripts", "overturemaps.exe")
            });
            _uiDir = FirstDir(new[] {
                Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "ui"),
                versionDir != null ? Path.Combine(versionDir, "manager", "launcher", "ui") : null,
                Path.Combine(_root, "manager", "launcher", "ui")
            });

            string localBase = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
            if (string.IsNullOrEmpty(localBase)) localBase = _root;
            string nrLocal = Path.Combine(localBase, "NightRelay");
            Directory.CreateDirectory(nrLocal);
            _settingsPath = Path.Combine(nrLocal, "launcher-settings.json");
            LoadSettings();

            string devWorld = Path.Combine(_root, "Data", "World");
            string devSave = Path.Combine(_root, "Data", "SaveGames");
            _worldDir = Directory.Exists(devWorld) ? devWorld : Path.Combine(nrLocal, "World");
            _saveDir = Directory.Exists(devSave) ? devSave : Path.Combine(nrLocal, "SaveGames");
            Directory.CreateDirectory(_worldDir);
            Directory.CreateDirectory(_saveDir);
            Directory.CreateDirectory(Path.Combine(_worldDir, "open-earth-v1", "jobs"));
            _stopFile = Path.Combine(_worldDir, "open-earth-v1", "jobs", "prefetch.stop");

            string cfgExe = GetStr("gameExe", "");
            if (!string.IsNullOrEmpty(cfgExe) && File.Exists(cfgExe)) {
                _gameExe = cfgExe;
            } else {
                _gameExe = FirstFile(new[] {
                    Path.Combine(_root, "NightRelay.exe"),
                    Path.Combine(_root, "Runtime", "windows", "NightRelay.exe"),
                    Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "NightRelay.exe")
                }) ?? "";
            }

            Text = "Night Relay Launcher";
            Size = new Size(1200, 720);
            MinimumSize = new Size(1024, 640);
            StartPosition = FormStartPosition.CenterScreen;
            FormBorderStyle = FormBorderStyle.None;
            BackColor = Color.FromArgb(11, 16, 32);

            try {
                string ico = FirstFile(new[] {
                    Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "NightRelay.ico"),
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
            FormClosing += delegate { SignalStopPrefetch(); };
        }

        async void InitializeWebViewAsync() {
            try {
                string userData = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "NightRelay", "WebView2");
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
                    "Microsoft Edge WebView2 ランタイムが見つかりません。\n「はい」を押すと直接ゲームを起動します。",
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
                        if (_smokeTest) RunSmokeCapture();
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
                        RunSimplePythonAsync("check-updates", new[] { "check-updates", _worldDir }, "updatesResult");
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
                }
            } catch (Exception ex) {
                PostJson(new Dictionary<string, object> { { "type", "error" }, { "message", ex.Message } });
            }
        }

        async void RunSmokeCapture() {
            await Task.Delay(600);
            if (_smokeModal) {
                string tab = (_smokeTab == "world" || _smokeTab == "all" || _smokeTab == "jp") ? _smokeTab : "jp";
                try { await _web.CoreWebView2.ExecuteScriptAsync("window.__nrOpenTab && window.__nrOpenTab('" + tab + "')"); } catch { }
                await Task.Delay(700);
            }
            try {
                if (!string.IsNullOrEmpty(_smokeOut)) {
                    Directory.CreateDirectory(Path.GetDirectoryName(Path.GetFullPath(_smokeOut)));
                    using (var fs = File.Create(_smokeOut)) {
                        await _web.CoreWebView2.CapturePreviewAsync(CoreWebView2CapturePreviewImageFormat.Png, fs);
                    }
                }
                Console.WriteLine("SMOKE_OK store=" + _storeMode + " version=" + _appVersion);
            } catch (Exception ex) {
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

        void SendState() {
            string installDir = GetStr("installDir", _root);
            var listJson = RunPrefetchSync(new[] { "list", _worldDir });
            var regions = new ArrayList();
            var stats = new Dictionary<string, object>();
            if (!string.IsNullOrEmpty(listJson)) {
                try {
                    var parsed = _json.Deserialize<Dictionary<string, object>>(listJson);
                    if (parsed != null) {
                        if (parsed.ContainsKey("regions") && parsed["regions"] is ArrayList) regions = (ArrayList)parsed["regions"];
                        if (parsed.ContainsKey("stats") && parsed["stats"] is Dictionary<string, object>) stats = (Dictionary<string, object>)parsed["stats"];
                    }
                } catch { }
            }
            PostJson(new Dictionary<string, object> {
                { "type", "state" },
                { "version", _appVersion },
                { "storeMode", _storeMode },
                { "storeManaged", _storeMode == "steam" || _storeMode == "egs" },
                { "root", _root },
                { "installDir", installDir },
                { "driveKind", DetectDriveKind(installDir) },
                { "freeDiskBytes", GetFreeBytes(installDir) },
                { "worldDir", _worldDir },
                { "gameExe", _gameExe },
                { "gameExists", !string.IsNullOrEmpty(_gameExe) && File.Exists(_gameExe) },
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

        void BrowseInstallDir() {
            if (_storeMode == "steam" || _storeMode == "egs") return;
            using (var dlg = new FolderBrowserDialog()) {
                dlg.Description = "Night Relay のインストール先フォルダーを選択";
                dlg.SelectedPath = Directory.Exists(GetStr("installDir", _root)) ? GetStr("installDir", _root) : _root;
                if (dlg.ShowDialog(this) == DialogResult.OK && !string.IsNullOrEmpty(dlg.SelectedPath)) {
                    _settings["installDir"] = dlg.SelectedPath;
                    SaveSettings();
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
                    _settings["gameExe"] = _gameExe;
                    SaveSettings();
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
            var argv = new List<string> { "estimate", _worldDir, "--regions", string.Join(",", regions), "--quality", quality };
            if (keepRaw) argv.Add("--keep-raw");
            if (msg.ContainsKey("customLat") && msg.ContainsKey("customLon") && msg["customLat"] != null && msg["customLon"] != null) {
                double lat, lon;
                if (double.TryParse(Convert.ToString(msg["customLat"]), out lat) && double.TryParse(Convert.ToString(msg["customLon"]), out lon)) {
                    argv.AddRange(new[] { "--lat", lat.ToString(System.Globalization.CultureInfo.InvariantCulture), "--lon", lon.ToString(System.Globalization.CultureInfo.InvariantCulture), "--radius", Convert.ToString(msg.ContainsKey("customRadius") ? msg["customRadius"] : 0) });
                }
            }
            RunSimplePythonAsync("estimate", argv.ToArray(), "estimateResult");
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
                PostJson(new Dictionary<string, object> { { "type", "error" }, { "message", "Python環境または open_prefetch.py が見つかりません。" } });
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
            if (msg.ContainsKey("customLat") && msg.ContainsKey("customLon") && msg["customLat"] != null && msg["customLon"] != null) {
                double lat, lon;
                if (double.TryParse(Convert.ToString(msg["customLat"]), out lat) && double.TryParse(Convert.ToString(msg["customLon"]), out lon)) {
                    argsList.AddRange(new[] {
                        "--lat", lat.ToString(System.Globalization.CultureInfo.InvariantCulture),
                        "--lon", lon.ToString(System.Globalization.CultureInfo.InvariantCulture),
                        "--radius", Convert.ToString(msg.ContainsKey("customRadius") ? msg["customRadius"] : 0)
                    });
                }
            }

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
            if (string.IsNullOrEmpty(_pythonExe) || !File.Exists(script)) return;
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
                PostJson(new Dictionary<string, object> { { "type", "error" }, { "message", "NightRelay.exe が見つかりません。「ゲームの場所を特定」から指定してください。" } });
                return;
            }
            // Auto-pause background prefetch while playing so GPU/CPU/network stay smooth.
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
                : target == "install" ? GetStr("installDir", _root)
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

        static string Q(string s) {
            if (s == null) return "\"\"";
            return "\"" + s.Replace("\"", "\\\"") + "\"";
        }

        static string DetectStoreMode(string explicitMode, string root) {
            if (explicitMode == "steam" || explicitMode == "egs" || explicitMode == "standalone") return explicitMode;
            if (File.Exists(Path.Combine(root, "steam_appid.txt")) || File.Exists(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "steam_appid.txt"))) return "steam";
            if (!string.IsNullOrEmpty(Environment.GetEnvironmentVariable("EPIC_ORG"))) return "egs";
            return "standalone";
        }

        static string ResolveRoot(string explicitRoot) {
            if (!string.IsNullOrEmpty(explicitRoot) && Directory.Exists(explicitRoot)) return Path.GetFullPath(explicitRoot);
            string cur = Path.GetFullPath(AppDomain.CurrentDomain.BaseDirectory);
            for (int i = 0; i < 4; i++) {
                if (File.Exists(Path.Combine(cur, "active.json")) || File.Exists(Path.Combine(cur, "NightRelay.exe")) || Directory.Exists(Path.Combine(cur, "tools"))) {
                    return cur;
                }
                var parent = Directory.GetParent(cur);
                if (parent == null) break;
                cur = parent.FullName;
            }
            return Path.GetFullPath(AppDomain.CurrentDomain.BaseDirectory);
        }

        string ResolveActiveVersionDir(string root) {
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

        string ReadVersion(string root, string versionDir) {
            try {
                if (versionDir != null) {
                    string pkg = Path.Combine(versionDir, "package.json");
                    if (File.Exists(pkg)) {
                        var d = _json.Deserialize<Dictionary<string, object>>(File.ReadAllText(pkg, Encoding.UTF8));
                        if (d != null && d.ContainsKey("version")) return Convert.ToString(d["version"]);
                    }
                }
            } catch { }
            return "0.3.494";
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
