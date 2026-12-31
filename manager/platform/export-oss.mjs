// Export a clean OSS repository tree (MIT/Apache-2.0 hygiene).
// Strictly excludes GPL-3.0 msfs-exporter, noncommercial fetchers, SDKs, caches,
// debug symbols, and secret/credential files. Default mode is --dry-run.
import fs from 'node:fs';
import path from 'node:path';
import {fileURLToPath} from 'node:url';

const EXCLUDED_DIRS = new Set([
  'msfs-exporter', '__pycache__', '.git', 'node_modules',
  'Binaries', 'Intermediate', 'Saved', 'DerivedDataCache', '.vs',
]);
const EXCLUDED_FILE = /^(?:nc-fetch\.py|nc-source\.py|eos-client\.json|steam_appid\.txt|.*\.(?:py[co]|pdb|sav|pem|key|pfx|keystore|lib|exp))$/i;
const SECRET_PATTERN = /(?:clientSecret|clientEncryptionKey|AKIA[0-9A-Z]{16}|AIza[0-9A-Za-z\-_]{35}|BEGIN (?:RSA |EC )?PRIVATE KEY)/;
const GPL_PATTERN = /GNU GENERAL PUBLIC LICENSE\s+Version 3/i;

function walk(dir, baseRel, out) {
  if (!fs.existsSync(dir)) return;
  for (const ent of fs.readdirSync(dir, {withFileTypes: true})) {
    const rel = baseRel ? baseRel + '/' + ent.name : ent.name;
    const full = path.join(dir, ent.name);
    if (ent.isDirectory()) {
      if (EXCLUDED_DIRS.has(ent.name)) continue;
      walk(full, rel, out);
    } else if (ent.isFile()) {
      if (EXCLUDED_FILE.test(ent.name)) continue;
      out.push({rel, full, bytes: fs.statSync(full).size});
    }
  }
}

export function planOssExport(versionDir) {
  const files = [];
  walk(path.join(versionDir, 'game'), 'game', files);
  walk(path.join(versionDir, 'manager'), 'manager', files);
  for (const top of ['README.md', 'MANAGER.md']) {
    const fp = path.join(versionDir, top);
    if (fs.existsSync(fp)) files.push({rel: top, full: fp, bytes: fs.statSync(fp).size});
  }
  const releaseDocs = [
    ['manager/release/LICENSE', 'LICENSE'],
    ['manager/release/THIRD_PARTY_NOTICES.txt', 'THIRD_PARTY_NOTICES.txt'],
    ['manager/release/PRIVACY.md', 'PRIVACY.md'],
    ['manager/release/RELEASE_CHECKLIST.md', 'RELEASE_CHECKLIST.md'],
  ];
  for (const [srcRel, dstRel] of releaseDocs) {
    const fp = path.join(versionDir, ...srcRel.split('/'));
    if (fs.existsSync(fp)) files.push({rel: dstRel, full: fp, bytes: fs.statSync(fp).size});
  }

  const secretHits = [];
  const gplHits = [];
  for (const f of files) {
    if (f.bytes > 2 * 1024 * 1024) continue;
    if (!/\.(?:py|mjs|js|ts|cs|cpp|h|inl|json|ini|md|txt|ps1|css|html|uproject)$/i.test(f.rel)) continue;
    const text = fs.readFileSync(f.full, 'utf8');
    // Ignore the scanner file itself when checking literal regex markers
    if (f.rel === 'manager/platform/export-oss.mjs') continue;
    // Allow field name references in C++ JSON reader & docs (no actual secrets)
    if (SECRET_PATTERN.test(text) && !/NRNetworkClient\.cpp$|open_patch\.py$|bundle-standalone\.mjs$|RELEASE_CHECKLIST\.md$|NIGHTRELAY-0364\.md$/i.test(f.rel)) {
      secretHits.push(f.rel);
    }
    if (GPL_PATTERN.test(text)) gplHits.push(f.rel);
  }

  const checks = {
    noMsfsExporter: !files.some(f => f.rel.includes('msfs-exporter')),
    noNoncommercialFetchers: !files.some(f => /(?:^|\/)nc-(?:fetch|source)\.py$/i.test(f.rel)),
    noSecretsOrKeys: secretHits.length === 0 && !files.some(f => /\.(?:pem|key|pfx|keystore)$/i.test(f.rel)),
    noGplV3Texts: gplHits.length === 0,
    hasLicense: files.some(f => f.rel === 'LICENSE'),
    hasThirdPartyNotices: files.some(f => f.rel === 'THIRD_PARTY_NOTICES.txt'),
    hasPrivacyPolicy: files.some(f => f.rel === 'PRIVACY.md'),
    hasReleaseChecklist: files.some(f => f.rel === 'RELEASE_CHECKLIST.md'),
  };
  return {
    fileCount: files.length,
    totalBytes: files.reduce((a, x) => a + x.bytes, 0),
    secretHits,
    gplHits,
    checks,
    ready: Object.values(checks).every(Boolean),
    files,
  };
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const args = process.argv.slice(2);
  const root = path.resolve(args[0] || path.join(path.dirname(fileURLToPath(import.meta.url)), '..', '..', '..', '..'));
  const active = JSON.parse(fs.readFileSync(path.join(root, 'active.json'), 'utf8'));
  const versionDir = path.join(root, 'History', 'Versions', active.id);
  const outIdx = args.indexOf('--out');
  const writeOut = outIdx >= 0 && args[outIdx + 1] && !args.includes('--dry-run');
  const plan = planOssExport(versionDir);
  if (writeOut) {
    if (!plan.ready) throw Error('OSS export audit failed: ' + JSON.stringify(plan.checks));
    const out = path.resolve(args[outIdx + 1]);
    if (fs.existsSync(out)) throw Error('Output already exists: ' + out);
    for (const f of plan.files) {
      const dst = path.join(out, ...f.rel.split('/'));
      fs.mkdirSync(path.dirname(dst), {recursive: true});
      fs.copyFileSync(f.full, dst);
    }
    fs.writeFileSync(path.join(out, '.gitignore'), [
      'SDK/', 'Data/', 'Logs/', 'Releases/', 'Runtime/', 'BuildWork/', 'History/',
      'Binaries/', 'Intermediate/', 'Saved/', 'DerivedDataCache/', '__pycache__/',
      '*.pdb', '*.sav', '*.pem', '*.key', '*.pfx', 'eos-client.json', 'steam_appid.txt',
      'game/tools/msfs-exporter/',
    ].join('\n') + '\n');
  }
  console.log(JSON.stringify({
    mode: writeOut ? 'exported' : 'dry-run',
    ready: plan.ready,
    fileCount: plan.fileCount,
    totalBytes: plan.totalBytes,
    checks: plan.checks,
    secretHits: plan.secretHits,
    gplHits: plan.gplHits,
  }, null, 2));
  if (!plan.ready) process.exitCode = 1;
}
