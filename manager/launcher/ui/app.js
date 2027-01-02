(() => {
  const send = (msg) => window.chrome?.webview?.postMessage(msg);
  const $ = (id) => document.getElementById(id);

  const state = {
    version: "0.3.518",
    launcherVersion: "0.3.518",
    installedGameVersion: "",
    storeMode: "standalone",
    storeManaged: false,
    installDir: "",
    driveKind: "SSD",
    freeDiskBytes: 0,
    gameExists: false,
    toolsReady: false,
    updateStatus: "checking",
    updateError: "",
    remoteGame: null,
    remoteLauncher: null,
    gameUpdateAvailable: false,
    launcherUpdateAvailable: false,
    downloadRunning: false,
    downloadKind: "",
    partialDownload: "",
    quality: "medium",
    keepRaw: false,
    cacheCapGb: 16,
    desktopShortcut: true,
    startMenuShortcut: true,
    selectedRegions: [],
    regions: [],
    stats: {},
    prefetchRunning: false,
    activeCat: "jp",
    activeSub: "all",
    query: "",
  };

  function fmtBytes(b) {
    if (!Number.isFinite(b) || b <= 0) return "0 MB";
    if (b >= 1024 ** 3) return (b / 1024 ** 3).toFixed(2) + " GB";
    return (b / 1024 ** 2).toFixed(1) + " MB";
  }
  function fmtMB(mb) {
    if (!Number.isFinite(mb) || mb <= 0) return "0 MB";
    if (mb >= 1024) return (mb / 1024).toFixed(2) + " GB";
    return Math.round(mb) + " MB";
  }
  function fmtSpeed(bps) {
    if (!Number.isFinite(bps) || bps <= 0) return "";
    if (bps >= 1024 ** 2) return (bps / 1024 ** 2).toFixed(1) + " MB/s";
    return (bps / 1024).toFixed(0) + " KB/s";
  }

  let toastTimer = null;
  function toast(text) {
    const el = $("toast");
    el.textContent = text;
    el.classList.remove("hidden");
    clearTimeout(toastTimer);
    toastTimer = setTimeout(() => el.classList.add("hidden"), 4000);
  }

  function filteredRegions() {
    const q = state.query.trim().toLowerCase();
    return (state.regions || []).filter((r) => {
      const cat = r.category || (r.region === "日本" ? "jp" : "world");
      if (state.activeCat !== "all" && cat !== state.activeCat) return false;
      if (state.activeSub !== "all" && (r.subregion || r.region) !== state.activeSub) return false;
      if (q) {
        const hay = `${r.name} ${r.region} ${r.subregion || ""} ${r.highlights || ""}`.toLowerCase();
        if (!hay.includes(q)) return false;
      }
      return true;
    });
  }

  function renderMain() {
    $("storeBadge").textContent = state.storeMode.toUpperCase();
    const verLabel = state.gameExists && state.installedGameVersion
      ? `v${state.installedGameVersion} バージョン情報`
      : `Launcher v${state.launcherVersion}`;
    $("btnVersionPill").textContent = verLabel;

    const qLabel = state.quality === "lite" ? "軽量 NRB1" : state.quality === "high" ? "高精細 1024px" : "標準 512px";
    $("qualityPill").textContent = `${qLabel} / ${state.keepRaw ? "生データ保持" : "生データ自動削除"}`;

    const lBtn = $("btnLauncherUpdate");
    if (!state.storeManaged && state.launcherUpdateAvailable && state.remoteLauncher) {
      lBtn.textContent = `ランチャーを更新 (v${state.remoteLauncher.version})`;
      lBtn.classList.remove("hidden");
    } else {
      lBtn.classList.add("hidden");
    }

    const st = state.stats || {};
    const kept = (st.modelsBytes || 0) + (st.tilesBytes || 0) + (st.reliefBytes || 0);
    $("statKept").textContent = fmtBytes(kept);
    $("statRaw").textContent = `${fmtBytes(st.downloadsBytes || 0)} / 上限 ${state.cacheCapGb} GB`;
    const installedCount = Object.keys(st.installedRegions || {}).length;
    $("statRegions").textContent = `${installedCount} 地域`;
    $("patchRevText").textContent = `Patch: ${st.patchRevision || "base"}`;

    const relEl = $("statRelease");
    if (state.storeManaged) {
      relEl.textContent = `${state.storeMode.toUpperCase()} 管理`;
    } else if (state.updateStatus === "checking") {
      relEl.textContent = "GitHub 更新確認中...";
    } else if (state.updateStatus === "offline") {
      relEl.textContent = "オフライン";
    } else if (state.updateStatus === "none") {
      relEl.textContent = "公開待ち";
    } else if (state.gameUpdateAvailable && state.remoteGame) {
      relEl.textContent = `更新あり: v${state.installedGameVersion || "?"} → v${state.remoteGame.version}`;
      relEl.style.color = "var(--gold)";
    } else if (!state.gameExists && state.remoteGame) {
      relEl.textContent = `最新: v${state.remoteGame.version} (${fmtBytes(state.remoteGame.size)})`;
      relEl.style.color = "var(--cyan)";
    } else if (state.remoteGame) {
      relEl.textContent = `最新 (v${state.remoteGame.version})`;
      relEl.style.color = "var(--cyan)";
    } else {
      relEl.textContent = "確認済み";
    }
    if (!state.gameUpdateAvailable && (state.updateStatus === "offline" || state.updateStatus === "checking" || state.updateStatus === "none" || state.storeManaged)) {
      relEl.style.color = "";
    }

    const cta = $("btnPrimary");
    const ctaText = $("ctaText");
    const ctaIcon = $("ctaIcon");
    const playCur = $("btnPlayCurrent");
    const menuBtn = $("btnMenu");
    const menuDot = $("menuDot");
    const menuRegionsDot = $("menuRegionsDot");
    const menuPlayCur = $("menuPlayCurrent");
    const locatePrompt = $("locatePrompt");
    const locateBtn = $("btnLocateBottom");

    cta.disabled = false;
    playCur.classList.add("hidden");
    menuBtn.classList.add("hidden");
    menuPlayCur.classList.add("hidden");
    locatePrompt.classList.remove("hidden");
    locateBtn.classList.remove("hidden");

    const hasNoticeDot = (!state.storeManaged && (state.gameUpdateAvailable || state.launcherUpdateAvailable)) || installedCount === 0;
    menuDot.classList.toggle("hidden", !hasNoticeDot);
    menuRegionsDot.classList.toggle("hidden", installedCount > 0);

    if (state.downloadRunning) {
      cta.disabled = true;
      ctaIcon.innerHTML = "&#8987;";
      ctaText.textContent = state.downloadKind === "launcher" ? "ランチャー更新中" : "ダウンロード中";
      locatePrompt.classList.add("hidden");
      locateBtn.classList.add("hidden");
    } else if (!state.storeManaged && !state.gameExists) {
      if (state.remoteGame) {
        ctaIcon.innerHTML = "&#8595;";
        ctaText.textContent = state.partialDownload ? "再開" : "ダウンロード";
      } else if (state.updateStatus === "checking") {
        ctaIcon.innerHTML = "&#8987;";
        ctaText.textContent = "確認中...";
      } else {
        ctaIcon.innerHTML = "&#8595;";
        ctaText.textContent = "再試行";
      }
      locatePrompt.textContent = state.partialDownload ? `${state.partialDownload} · ` : "インストール済みですか？ ";
    } else if (!state.storeManaged && state.gameExists && state.gameUpdateAvailable && state.remoteGame) {
      ctaIcon.innerHTML = "&#8635;";
      ctaText.textContent = `更新する (v${state.remoteGame.version})`;
      menuBtn.classList.remove("hidden");
      menuPlayCur.classList.remove("hidden");
      locatePrompt.classList.add("hidden");
      locateBtn.classList.add("hidden");
      playCur.classList.remove("hidden");
    } else if (state.gameExists) {
      ctaIcon.innerHTML = "&#9654;";
      ctaText.textContent = "ゲーム開始";
      menuBtn.classList.remove("hidden");
      locatePrompt.classList.add("hidden");
      locateBtn.classList.add("hidden");
    } else {
      ctaIcon.innerHTML = "&#128194;";
      ctaText.textContent = "ゲームの場所を指定";
    }

    $("locateRow").classList.toggle("hidden", state.storeManaged);
    $("modalLocateWrap").classList.toggle("hidden", state.storeManaged);
    $("shortcutsRow").classList.toggle("hidden", state.storeManaged);
    $("btnChangeDir").disabled = state.storeManaged || state.downloadRunning;
    $("btnChangeDir").textContent = state.storeManaged ? "ストア管理" : "変更";

    $("progressWrap").classList.toggle("hidden", !(state.prefetchRunning || state.downloadRunning));
    $("btnPausePrefetch").textContent = state.downloadRunning ? "一時停止" : "一時停止";
  }

  function renderSubChips() {
    const subs = [];
    const seen = new Set();
    for (const r of state.regions || []) {
      const cat = r.category || (r.region === "日本" ? "jp" : "world");
      if (state.activeCat !== "all" && cat !== state.activeCat) continue;
      const s = r.subregion || r.region || "";
      if (s && !seen.has(s)) { seen.add(s); subs.push(s); }
    }
    if (state.activeSub !== "all" && !seen.has(state.activeSub)) state.activeSub = "all";
    const wrap = $("subChips");
    wrap.innerHTML = "";
    const addChip = (label, value) => {
      const b = document.createElement("button");
      b.className = "sub-chip" + (state.activeSub === value ? " active" : "");
      b.textContent = label;
      b.addEventListener("click", () => {
        state.activeSub = value;
        renderSubChips();
        renderRegionGrid();
      });
      wrap.appendChild(b);
    };
    addChip("すべて", "all");
    for (const s of subs) addChip(s, s);
  }

  function renderRegionGrid() {
    const grid = $("regionGrid");
    grid.innerHTML = "";
    const sel = new Set(state.selectedRegions);
    const list = filteredRegions();
    if (!list.length) {
      grid.innerHTML = `<div style="grid-column:1/-1;text-align:center;color:var(--muted);padding:20px;font-size:12.5px;">該当する県・国が見つかりません</div>`;
      return;
    }
    for (const r of list) {
      const est = r.estimateMB?.[state.quality] || { raw: 0, kept: 0 };
      const shownMB = state.keepRaw ? est.raw : est.kept;
      const item = document.createElement("label");
      item.className = "region-item" + (sel.has(r.id) ? " selected" : "");
      const cb = document.createElement("input");
      cb.type = "checkbox";
      cb.checked = sel.has(r.id);
      cb.addEventListener("change", () => {
        if (cb.checked) sel.add(r.id);
        else sel.delete(r.id);
        state.selectedRegions = [...sel];
        item.classList.toggle("selected", cb.checked);
        requestEstimate();
      });
      const info = document.createElement("div");
      info.className = "region-info";
      const badge = r.installed ? `<span class="installed-tag">導入済</span>` : "";
      info.innerHTML =
        `<div class="region-title"><span>${r.name}${badge}</span><span class="region-size">${fmtMB(shownMB)}</span></div>` +
        `<div class="region-sub">${r.subregion || r.region} · ${r.highlights || ""}</div>`;
      item.appendChild(cb);
      item.appendChild(info);
      grid.appendChild(item);
    }
  }

  function renderModal() {
    $("modalDrive").textContent = state.driveKind || "SSD";
    $("modalInstallPath").textContent = state.storeManaged
      ? `${state.installDir} (${state.storeMode.toUpperCase()}管理)`
      : state.installDir;
    $("chkEvictRaw").checked = !state.keepRaw;
    $("rngCap").value = String(state.cacheCapGb);
    $("capLabel").textContent = `${state.cacheCapGb} GB`;
    $("chkDesk").checked = !!state.desktopShortcut;
    $("chkStart").checked = !!state.startMenuShortcut;
    $("estFree").textContent = fmtBytes(state.freeDiskBytes);

    document.querySelectorAll("#qualityGroup .seg").forEach((b) => {
      b.classList.toggle("active", b.dataset.q === state.quality);
    });
    const jpCount = (state.regions || []).filter((r) => (r.category || (r.region === "日本" ? "jp" : "world")) === "jp").length;
    const wCount = (state.regions || []).filter((r) => (r.category || (r.region === "日本" ? "jp" : "world")) === "world").length;
    document.querySelectorAll("#catTabs .cat-tab").forEach((b) => {
      const c = b.dataset.cat;
      b.classList.toggle("active", c === state.activeCat);
      if (c === "jp") b.textContent = `日本（${jpCount}都道府県）`;
      else if (c === "world") b.textContent = `海外（${wCount}地域）`;
      else b.textContent = `すべて（${jpCount + wCount}）`;
    });

    const startBtn = $("btnStartPrefetch");
    if (!state.gameExists && !state.storeManaged && state.remoteGame) {
      startBtn.textContent = `本体をDL (${fmtBytes(state.remoteGame.size)})`;
    } else if (state.gameUpdateAvailable && state.remoteGame) {
      startBtn.textContent = `ゲームを更新 (v${state.remoteGame.version})`;
    } else {
      startBtn.textContent = "高精細・選択地域をDL";
    }

    renderSubChips();
    renderRegionGrid();
    requestEstimate();
  }

  let estTimer = null;
  function requestEstimate() {
    clearTimeout(estTimer);
    estTimer = setTimeout(() => {
      send({
        type: "estimate",
        regions: state.selectedRegions,
        quality: state.quality,
        keepRaw: state.keepRaw,
      });
    }, 80);
  }

  function collectSettings() {
    return {
      quality: state.quality,
      keepRaw: state.keepRaw,
      cacheCapGb: state.cacheCapGb,
      desktopShortcut: $("chkDesk").checked,
      startMenuShortcut: $("chkStart").checked,
      selectedRegions: state.selectedRegions,
    };
  }

  function openModal(cat) {
    if (cat) { state.activeCat = cat; state.activeSub = "all"; }
    renderModal();
    $("modalBackdrop").classList.remove("hidden");
  }
  function closeModal() {
    $("modalBackdrop").classList.add("hidden");
  }

  $("dragBar").addEventListener("mousedown", (e) => {
    if (e.target.closest("button")) return;
    send({ type: "windowControl", action: "drag" });
  });
  $("btnMin").addEventListener("click", () => send({ type: "windowControl", action: "minimize" }));
  $("btnClose").addEventListener("click", () => send({ type: "windowControl", action: "close" }));
  $("btnSettingsTop").addEventListener("click", () => openModal());
  $("btnOpenRegions").addEventListener("click", () => openModal());
  $("btnQuickRegions").addEventListener("click", () => openModal());
  $("btnModalClose").addEventListener("click", closeModal);
  $("btnChangeDir").addEventListener("click", () => send({ type: "browseInstallDir" }));
  $("btnLocateBottom").addEventListener("click", () => send({ type: "locateGame" }));
  $("btnLocateModal").addEventListener("click", () => send({ type: "locateGame" }));
  $("btnPlayCurrent").addEventListener("click", () => send({ type: "launchGame" }));
  $("btnLauncherUpdate").addEventListener("click", () => {
    toast("ランチャー更新をダウンロードしています...");
    send({ type: "updateLauncher" });
  });
  $("btnCheckUpdates").addEventListener("click", () => {
    toast("GitHub リリースと地域パッチを確認しています...");
    send({ type: "checkUpdates" });
  });
  $("btnPrune").addEventListener("click", () => { toast("キャッシュの軽量化整理を実行中..."); send({ type: "pruneCache" }); });
  $("btnOpenWorld").addEventListener("click", () => send({ type: "openFolder", target: "world" }));
  $("btnOpenLogs").addEventListener("click", () => send({ type: "openFolder", target: "logs" }));
  $("btnPausePrefetch").addEventListener("click", () => {
    if (state.downloadRunning) send({ type: "cancelDownload" });
    else send({ type: "pausePrefetch" });
  });
  $("btnVersionPill").addEventListener("click", () => {
    const g = state.installedGameVersion ? `Game v${state.installedGameVersion}` : "Game 未導入";
    toast(`Night Relay (${g} / Launcher v${state.launcherVersion} / ${state.storeMode})`);
  });
  document.querySelectorAll("[data-url]").forEach((el) => {
    el.addEventListener("click", () => send({ type: "openUrl", url: el.dataset.url }));
  });
  function setMenuOpen(open) {
    $("ctaMenu").classList.toggle("hidden", !open);
  }
  $("btnMenu").addEventListener("click", (e) => {
    e.stopPropagation();
    setMenuOpen($("ctaMenu").classList.contains("hidden"));
  });
  document.addEventListener("click", (e) => {
    if (!e.target.closest(".cta-row")) setMenuOpen(false);
  });
  $("menuGameSettings").addEventListener("click", () => { setMenuOpen(false); openModal(); });
  $("menuRegions").addEventListener("click", () => { setMenuOpen(false); openModal("jp"); });
  if ($("menuStoryMods")) {
    $("menuStoryMods").addEventListener("click", () => {
      setMenuOpen(false);
      $("storyModalBackdrop").classList.remove("hidden");
      send({ type: "listStoryMods" });
    });
  }
  if ($("btnStoryModalClose")) $("btnStoryModalClose").addEventListener("click", () => $("storyModalBackdrop").classList.add("hidden"));
  if ($("btnRefreshStories")) $("btnRefreshStories").addEventListener("click", () => send({ type: "listStoryMods" }));
  if ($("btnInstallStory")) $("btnInstallStory").addEventListener("click", () => send({ type: "installStoryMod" }));
  if ($("btnDisableStoryMod")) $("btnDisableStoryMod").addEventListener("click", () => send({ type: "selectStoryMod", modId: "none" }));
  if ($("btnSearchOnlineStories")) $("btnSearchOnlineStories").addEventListener("click", () => {
    const q = ($("storySearchInput") && $("storySearchInput").value) || "";
    send({ type: "searchOnlineStories", query: q });
  });
  $("menuPlayCurrent").addEventListener("click", () => { setMenuOpen(false); send({ type: "launchGame" }); });
  $("menuShortcut").addEventListener("click", () => { setMenuOpen(false); send({ type: "createDesktopShortcut" }); });
  $("menuCheckUpdates").addEventListener("click", () => {
    setMenuOpen(false);
    toast("GitHub リリースと地域パッチを確認しています...");
    send({ type: "checkUpdates" });
  });
  $("menuRepair").addEventListener("click", () => { setMenuOpen(false); send({ type: "repairGame" }); });

  $("btnPrimary").addEventListener("click", () => {
    if (state.downloadRunning) return;
    if (!state.storeManaged && !state.gameExists) {
      if (state.remoteGame) {
        send({ type: "downloadGame", ...collectSettings() });
      } else {
        toast("GitHub リリースを再確認しています...");
        send({ type: "checkUpdates" });
      }
    } else if (!state.storeManaged && state.gameExists && state.gameUpdateAvailable && state.remoteGame) {
      send({ type: "downloadGame", ...collectSettings() });
    } else if (state.gameExists) {
      send({ type: "launchGame" });
    } else {
      send({ type: "locateGame" });
    }
  });

  document.querySelectorAll("#catTabs .cat-tab").forEach((b) => {
    b.addEventListener("click", () => {
      state.activeCat = b.dataset.cat;
      state.activeSub = "all";
      renderModal();
    });
  });
  $("regionSearch").addEventListener("input", () => {
    state.query = $("regionSearch").value;
    renderRegionGrid();
  });
  $("btnSelectVisible").addEventListener("click", () => {
    const sel = new Set(state.selectedRegions);
    for (const r of filteredRegions()) sel.add(r.id);
    state.selectedRegions = [...sel];
    renderRegionGrid();
    requestEstimate();
  });
  $("btnClearVisible").addEventListener("click", () => {
    const visible = new Set(filteredRegions().map((r) => r.id));
    state.selectedRegions = state.selectedRegions.filter((id) => !visible.has(id));
    renderRegionGrid();
    requestEstimate();
  });

  document.querySelectorAll("#qualityGroup .seg").forEach((b) => {
    b.addEventListener("click", () => {
      state.quality = b.dataset.q;
      renderModal();
      renderMain();
    });
  });
  $("chkEvictRaw").addEventListener("change", () => {
    state.keepRaw = !$("chkEvictRaw").checked;
    renderModal();
    renderMain();
  });
  $("rngCap").addEventListener("input", () => {
    state.cacheCapGb = Number($("rngCap").value);
    $("capLabel").textContent = `${state.cacheCapGb} GB`;
  });

  $("btnSaveOnly").addEventListener("click", () => {
    send({ type: "saveSettings", ...collectSettings() });
    closeModal();
    toast("軽量化・キャッシュ設定を保存しました");
  });
  $("btnStartPrefetch").addEventListener("click", () => {
    if (!state.gameExists && !state.storeManaged && state.remoteGame) {
      send({ type: "downloadGame", ...collectSettings() });
      closeModal();
      toast(`Night Relay v${state.remoteGame.version} のダウンロードを開始しました`);
      return;
    }
    if (state.gameUpdateAvailable && state.remoteGame) {
      send({ type: "downloadGame", ...collectSettings() });
      closeModal();
      toast(`Night Relay v${state.remoteGame.version} への更新を開始しました`);
      return;
    }
    if (!state.selectedRegions.length) {
      toast("先に県または国にチェックを入れてください");
      return;
    }
    send({ type: "startPrefetch", ...collectSettings() });
    closeModal();
    toast(`${state.selectedRegions.length} 地域の直接ダウンロードを開始しました`);
  });

  window.chrome?.webview?.addEventListener("message", (ev) => {
    const msg = ev.data || {};
    if (msg.type === "state") {
      Object.assign(state, msg);
      renderMain();
      if (!$("modalBackdrop").classList.contains("hidden")) renderModal();
    } else if (msg.type === "estimateResult" && msg.data) {
      $("estDown").textContent = fmtMB(msg.data.downloadMB);
      $("estKept").textContent = fmtMB(msg.data.finalKeptMB);
      if (msg.data.freeDiskBytes) $("estFree").textContent = fmtBytes(msg.data.freeDiskBytes);
    } else if (msg.type === "downloadEvent") {
      $("progressWrap").classList.remove("hidden");
      const pct = Number(msg.percent || 0);
      $("progressFill").style.width = `${Math.min(100, Math.max(0, pct))}%`;
      $("progressPct").textContent = `${pct.toFixed(0)}%`;
      $("progressLabel").textContent = msg.message || "処理中...";
      $("progressSpeed").textContent = msg.phase === "downloading" ? fmtSpeed(msg.speedBps) : "";
    } else if (msg.type === "prefetchStarted") {
      state.prefetchRunning = true;
      $("progressWrap").classList.remove("hidden");
      $("progressSpeed").textContent = "";
    } else if (msg.type === "prefetchEvent") {
      const pct = Number(msg.percent || 0);
      $("progressFill").style.width = `${Math.min(100, Math.max(0, pct))}%`;
      $("progressPct").textContent = `${pct.toFixed(0)}%`;
      $("progressLabel").textContent = msg.message || "取得中...";
      $("progressSpeed").textContent = "";
      if (msg.phase === "done" || msg.phase === "paused") {
        state.prefetchRunning = false;
        toast(msg.message || "完了しました");
      }
    } else if (msg.type === "updatesResult" && msg.data) {
      $("patchRevText").textContent = `Patch: ${msg.data.patchRevision || "base"}`;
    } else if (msg.type === "pruneResult") {
      toast("キャッシュ整理を実行しました");
    } else if (msg.type === "storyMods") {
      const box = $("storyModList");
      if (!box) return;
      box.innerHTML = "";
      const activeId = msg.activeModId || "";
      const mods = Array.isArray(msg.mods) ? msg.mods : [];
      if (!mods.length) {
        box.innerHTML = '<div class="panel-box">ストーリーMODが見つかりません。「.nrstory を追加」またはゲーム本体更新で標準作『境界残響』が入ります。</div>';
      } else {
        for (const m of mods) {
          const row = document.createElement("div");
          row.className = "panel-box";
          row.style.justifyContent = "space-between";
          const isAct = m.modId === activeId;
          const info = document.createElement("div");
          info.innerHTML = `<strong>${String(m.title || m.modId).replace(/[<>&]/g, "")}</strong> <span style="opacity:.7">(${String(m.modId).replace(/[<>&]/g, "")} v${String(m.version || "").replace(/[<>&]/g, "")})</span><div style="font-size:12px;opacity:.75;">作者: ${String(m.author || "-").replace(/[<>&]/g, "")} / 経済: ${m.economyPolicy === "sandbox" ? "カスタム" : "公式準拠"}</div>`;
          const btn = document.createElement("button");
          btn.className = isAct ? "ghost-btn" : "gold-btn";
          btn.textContent = isAct ? "使用中" : "切替";
          btn.disabled = isAct;
          btn.addEventListener("click", () => send({ type: "selectStoryMod", modId: m.modId }));
          row.appendChild(info);
          row.appendChild(btn);
          box.appendChild(row);
        }
      }
    } else if (msg.type === "onlineStories") {
      const box = $("onlineStoryResults");
      if (!box) return;
      box.innerHTML = "";
      const list = Array.isArray(msg.results) ? msg.results : [];
      if (!list.length) {
        box.innerHTML = '<div class="panel-box">一致する公開ストーリーMODはありません。</div>';
      } else {
        for (const m of list) {
          const row = document.createElement("div");
          row.className = "panel-box";
          row.style.justifyContent = "space-between";
          const info = document.createElement("div");
          info.innerHTML = `<strong>${String(m.title || m.modId).replace(/[<>&]/g, "")}</strong> <span style="opacity:.7">${String(m.author || "").replace(/[<>&]/g, "")}</span><div style="font-size:12px;opacity:.75;">${String(m.description || "").replace(/[<>&]/g, "")}</div>`;
          const btn = document.createElement("button");
          btn.className = "gold-btn";
          btn.textContent = m.bundled ? "有効化" : "DL導入";
          btn.addEventListener("click", () => {
            if (m.bundled) send({ type: "selectStoryMod", modId: m.modId });
            else send({ type: "downloadStoryMod", url: m.downloadUrl, modId: m.modId });
          });
          row.appendChild(info);
          row.appendChild(btn);
          box.appendChild(row);
        }
      }
    } else if (msg.type === "toast" || msg.type === "error") {
      toast(msg.message || "");
    }
  });

  window.__nrOpenTab = (cat) => openModal(cat);
  window.__nrOpenMenu = (open) => setMenuOpen(!!open);
  window.__nrMockState = (patch) => {
    Object.assign(state, patch);
    renderMain();
    if (!$("modalBackdrop").classList.contains("hidden")) renderModal();
  };
  send({ type: "uiReady" });
})();
