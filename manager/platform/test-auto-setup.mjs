import fs from 'node:fs';import assert from 'node:assert/strict';
const ui=fs.readFileSync(new URL('../ManagerUI.ps1',import.meta.url),'utf8'), env=fs.readFileSync(new URL('BuildEnvironment.ps1',import.meta.url),'utf8');
assert(!/Button '[^']*試験/.test(ui));assert(!ui.includes("Button '世界の空港・滑走路を取得'"));assert.match(ui,/\$title.Text=\('NIGHT RELAY    \/    UE MANAGER '\+\$a.version\)/);assert.match(ui,/Ensure-Engine\);Prepare-LaunchDependencies;\$r=Invoke-UE/);assert.match(env,/Ensure-Engine\);Prepare-LaunchDependencies;\$results/);assert.match(env,/Mass-enabled UE build \(automatic fallback\)/);assert.match(ui,/regional-transit\.py/);assert.match(ui,/Python\.Python\.3\.12/);console.log('PASS automatic launch/build preparation and dynamic version / no test buttons (source checks)');

const proc=fs.readFileSync(new URL('../ProcessRunner.ps1',import.meta.url),'utf8');
assert.match(ui,/'最新のNIGHT RELAY診断をコピー'/);
assert.match(ui,/Get-NrLatestDiagnostics \$logs/);
assert.match(ui,/'エラーログを全部コピー'/);
assert.match(proc,/Math\]::Min\(\$stream.Length,131072\)/);
assert.match(env,/UE selected engine/);
console.log('PASS Night Relay-only recent diagnosis and retained full diagnostic copy (source checks)');
