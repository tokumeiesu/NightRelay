(() => {
  const send = (msg) => window.chrome?.webview?.postMessage(msg);
  const $ = (id) => document.getElementById(id);

  const state = {
    version: "0.3.494",
    storeMode: "standalone",
    storeManaged: false,
    installDir: "",
    driveKind: "SSD",
    freeDiskBytes: 0,
    gameExists: false,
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

  let toastTimer = null;
  function toast(text) {
    const el = $("toast");
    el.textContent = text;
    el.classList.remove("hidden");
    clearTimeout(toastTimer);
    toastTimer = setTimeout(() => el.classList.add("hidden"), 3600);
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
    $("btnVersionPill").textContent = `v${state.version} バージョン情報`;
    const qLabel = state.quality === "lite" ? "軽量 NRB1" : state.quality === "high" ? "高精細 1024px" : "標準 512px";
    $("qualityPill").textContent = `${qLabel} / ${state.keepRaw ? "生データ保持" : "生データ自動削除"}`;

    const st = state.stats || {};
    const kept = (st.modelsBytes || 0) + (st.tilesBytes || 0) + (st.reliefBytes || 0);
    $("statKept").textContent = fmtBytes(kept);
    $("statRaw").textContent = `${fmtBytes(st.downloadsBytes || 0)} / 上限 ${state.cacheCapGb} GB`;
    const installedCount = Object.keys(st.installedRegions || {}).length;
    $("statRegions").textContent = `${installedCount} 地域`;
    $("patchRevText").textContent = `Patch: ${st.patchRevision || "base"}`;

    $("ctaText").textContent = state.gameExists ? "プレイ" : "ゲームの場所を指定";
    $("locateRow").classList.toggle("hidden", state.storeManaged);
    $("modalLocateWrap").classList.toggle("hidden", state.storeManaged);
    $("shortcutsRow").classList.toggle("hidden", state.storeManaged);
    $("btnChangeDir").disabled = state.storeManaged;
    $("btnChangeDir").textContent = state.storeManaged ? "ストア管理" : "変更";

    $("progressWrap").classList.toggle("hidden", !state.prefetchRunning);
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
  $("btnCheckUpdates").addEventListener("click", () => { toast("パッチと地域更新を確認しています..."); send({ type: "checkUpdates" }); });
  $("btnPrune").addEventListener("click", () => { toast("キャッシュの軽量化整理を実行中..."); send({ type: "pruneCache" }); });
  $("btnOpenWorld").addEventListener("click", () => send({ type: "openFolder", target: "world" }));
  $("btnOpenLogs").addEventListener("click", () => send({ type: "openFolder", target: "logs" }));
  $("btnPausePrefetch").addEventListener("click", () => send({ type: "pausePrefetch" }));
  $("btnVersionPill").addEventListener("click", () => toast(`Night Relay v${state.version} (${state.storeMode}) / NRB2標準・無登録無料データ`));
  document.querySelectorAll("[data-url]").forEach((el) => {
    el.addEventListener("click", () => send({ type: "openUrl", url: el.dataset.url }));
  });
  $("btnPrimary").addEventListener("click", () => {
    if (state.gameExists) send({ type: "launchGame" });
    else send({ type: "locateGame" });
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
    } else if (msg.type === "prefetchStarted") {
      state.prefetchRunning = true;
      $("progressWrap").classList.remove("hidden");
    } else if (msg.type === "prefetchEvent") {
      const pct = Number(msg.percent || 0);
      $("progressFill").style.width = `${Math.min(100, Math.max(0, pct))}%`;
      $("progressPct").textContent = `${pct.toFixed(0)}%`;
      $("progressLabel").textContent = msg.message || "取得中...";
      if (msg.phase === "done" || msg.phase === "paused") {
        state.prefetchRunning = false;
        toast(msg.message || "完了しました");
      }
    } else if (msg.type === "updatesResult" && msg.data) {
      $("patchRevText").textContent = `Patch: ${msg.data.patchRevision || "base"}`;
      toast(`パッチ確認完了 (Rev: ${msg.data.patchRevision || "base"} / 導入地域 ${msg.data.installedRegionCount || 0})`);
    } else if (msg.type === "pruneResult") {
      toast("キャッシュ整理を実行しました");
    } else if (msg.type === "toast" || msg.type === "error") {
      toast(msg.message || "");
    }
  });

  window.__nrOpenTab = (cat) => openModal(cat);
  send({ type: "uiReady" });
})();
