// Standalone release layout validator and bundler (zero pip/winget runtime).
// Default mode is --dry-run (prints exact inventory & hygiene audit without copying GBs).
import fs from 'node:fs';
import path from 'node:path';
import {fileURLToPath} from 'node:url';

const EXCLUDED_TOOL_DIRS = new Set(['msfs-exporter', '__pycache__', '.git', 'node_modules']);
const EXCLUDED_TOOL_FILE = /^(?:test-.*\.(?:py|mjs|cpp|ps1)|.*\.py[co]|.*\.md|nc-fetch\.py)$/i;
const EXCLUDED_RUNTIME_FILE = /(?:Manifest_DebugFiles_.*\.txt|\.pdb|\.exp|\.lib)$/i;

function walkFiles(dir, {skipDir = () => false, skipFile = () => false} = {}) {
  const out = [];
  if (!fs.existsSync(dir)) return out;
  const go = (cur, relBase) => {
    for (const ent of fs.readdirSync(cur, {withFileTypes: true})) {
      const rel = relBase ? relBase + '/' + ent.name : ent.name;
      const full = path.join(cur, ent.name);
      if (ent.isDirectory()) {
        if (skipDir(rel, ent.name)) continue;
        go(full, rel);
      } else if (ent.isFile()) {
        if (skipFile(rel, ent.name)) continue;
        const st = fs.statSync(full);
        out.push({rel, full, bytes: st.size});
      }
    }
  };
  go(dir, '');
  return out;
}

export function planStandaloneBundle(root, versionDir) {
  const runtimeDir = path.join(root, 'Runtime', 'windows');
  const toolsSrc = path.join(versionDir, 'game', 'tools');
  const nodeSrc = path.join(root, 'SDK', 'node');
  const livingSrc = path.join(root, 'Data', 'World', 'living-479');
  const storiesSrc = path.join(versionDir, 'game', 'Stories');
  const openLibsSrc = path.join(root, 'SDK', 'OpenEarth479', 'python');

  const hasShippingBin = fs.existsSync(path.join(runtimeDir, 'NightRelay', 'Binaries', 'Win64', 'NightRelay-Win64-Shipping.exe'));
  const runtimeFiles = walkFiles(runtimeDir, {
    skipDir: (rel) => /^(?:NightRelay\/Saved|Saved)(?:\/|$)/i.test(rel),
    skipFile: (rel, name) => EXCLUDED_RUNTIME_FILE.test(name) || /^nightrelay-build\.json$/i.test(name) ||
      (hasShippingBin && /^NightRelay\/Binaries\/Win64\/NightRelay\.exe$/i.test(rel)),
  });
  const toolFiles = walkFiles(toolsSrc, {
    skipDir: (_rel, name) => EXCLUDED_TOOL_DIRS.has(name),
    skipFile: (_rel, name) => EXCLUDED_TOOL_FILE.test(name),
  });
  const nodeFiles = walkFiles(nodeSrc, {
    skipDir: (_rel, name) => name === 'node_modules',
  }).filter(f => /(?:^|\/)(?:node\.exe|LICENSE)$/i.test(f.rel));
  const livingFiles = walkFiles(livingSrc);
  const storyFiles = walkFiles(storiesSrc);
  const openLibsFiles = walkFiles(openLibsSrc, {
    skipDir: (_rel, name) => name === '__pycache__',
    skipFile: (_rel, name) => /\.py[co]$/i.test(name),
  });

  const sum = arr => arr.reduce((a, x) => a + x.bytes, 0);
  const hasTool = name => toolFiles.some(f => f.rel === name);
  const checks = {
    hasGameExe: runtimeFiles.some(f => f.rel === 'NightRelay.exe'),
    hasNodeExe: nodeFiles.some(f => f.rel === 'node.exe'),
    hasRuntimeMap: hasTool('runtime-map.mjs'),
    hasOpenAtlas: hasTool('open_atlas.py'),
    hasOpenLru: hasTool('open_lru.py'),
    hasOpenPrefetch: hasTool('open_prefetch.py'),
    hasOpenPatch: hasTool('open_patch.py'),
    hasOpenRegions: hasTool('open-regions.json'),
    hasOpenSources: hasTool('open-sources.json'),
    noMsfsExporter: !toolFiles.some(f => f.rel.includes('msfs-exporter')),
    noPdbOrDebugManifest: !runtimeFiles.some(f => EXCLUDED_RUNTIME_FILE.test(f.rel)),
    noTestFiles: !toolFiles.some(f => /^test-/i.test(path.basename(f.rel))),
    noNoncommercialFetcher: !toolFiles.some(f => /(?:^|\/)nc-fetch\.py$/i.test(f.rel)),
    noSecretsJson: !toolFiles.some(f => /secret|credential|\.pem$|\.key$/i.test(f.rel)),
    hasLivingAssets: livingFiles.length > 0,
    hasDefaultStory: storyFiles.some(f => /(?:^|\/)story\.json$/i.test(f.rel)),
  };
  return {
    layout: {
      runtime: {files: runtimeFiles.length, bytes: sum(runtimeFiles)},
      tools: {files: toolFiles.length, bytes: sum(toolFiles)},
      node: {files: nodeFiles.length, bytes: sum(nodeFiles)},
      living479: {files: livingFiles.length, bytes: sum(livingFiles)},
      stories: {files: storyFiles.length, bytes: sum(storyFiles)},
      pythonLibs: {files: openLibsFiles.length, bytes: sum(openLibsFiles)},
      pythonNote: 'Embeddable Python 3.12 runtime should be placed in <bundle>/python/ (no dev venv .exe shims).',
      cachePolicy: {location: '%LOCALAPPDATA%\\NightRelay\\World\\open-earth-v1\\downloads', defaultCapGiB: 16},
      viewerPolicy: {defaultRenderer: 'nrb2', cesiumOptional: true, cesiumIonRequired: false},
    },
    checks,
    ready: Object.values(checks).every(Boolean),
    groups: {runtimeFiles, toolFiles, nodeFiles, livingFiles, storyFiles, openLibsFiles},
  };
}

function copyGroup(files, outBase) {
  for (const f of files) {
    const dst = path.join(outBase, ...f.rel.split('/'));
    fs.mkdirSync(path.dirname(dst), {recursive: true});
    fs.copyFileSync(f.full, dst);
  }
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const args = process.argv.slice(2);
  const root = path.resolve(args[0] || path.join(path.dirname(fileURLToPath(import.meta.url)), '..', '..', '..', '..'));
  const active = JSON.parse(fs.readFileSync(path.join(root, 'active.json'), 'utf8'));
  const versionDir = path.join(root, 'History', 'Versions', active.id);
  const outIdx = args.indexOf('--out');
  const writeOut = outIdx >= 0 && args[outIdx + 1] && !args.includes('--dry-run');
  const plan = planStandaloneBundle(root, versionDir);
  if (writeOut) {
    const out = path.resolve(args[outIdx + 1]);
    if (fs.existsSync(out)) throw Error('Output directory already exists: ' + out);
    if (!plan.ready) throw Error('Bundle audit failed: ' + JSON.stringify(plan.checks));
    copyGroup(plan.groups.runtimeFiles, out);
    copyGroup(plan.groups.toolFiles, path.join(out, 'tools'));
    copyGroup(plan.groups.nodeFiles, path.join(out, 'node'));
    copyGroup(plan.groups.livingFiles, path.join(out, 'Data', 'World', 'living-479'));
    copyGroup(plan.groups.storyFiles, path.join(out, 'Data', 'Stories'));
    copyGroup(plan.groups.openLibsFiles, path.join(out, 'python-libs'));
    fs.writeFileSync(path.join(out, 'standalone-manifest.json'), JSON.stringify({
      version: JSON.parse(fs.readFileSync(path.join(versionDir, 'package.json'), 'utf8')).version,
      source: active.id,
      layout: plan.layout,
      checks: plan.checks,
    }, null, 2));
  }
  console.log(JSON.stringify({mode: writeOut ? 'bundled' : 'dry-run', ready: plan.ready, checks: plan.checks, layout: plan.layout}, null, 2));
  if (!plan.ready) process.exitCode = 1;
}
