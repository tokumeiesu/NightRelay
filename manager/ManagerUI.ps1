param([Parameter(Mandatory=$true)][string]$Root,[Parameter(Mandatory=$true)][string]$VersionDir,[switch]$Play)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Windows.Forms,System.Drawing
[Net.ServicePointManager]::SecurityProtocol=[Net.SecurityProtocolType]::Tls12
$node=Join-Path $Root 'SDK\node\node.exe'; $core=Join-Path $VersionDir 'manager\core.mjs'; $game=Join-Path $VersionDir 'game'
$world=Join-Path $Root 'Data\World'; $logs=Join-Path $Root 'Logs'
foreach($p in @($world,$logs,(Join-Path $world 'transit'))){[void][IO.Directory]::CreateDirectory($p)}
$env:NIGHTRELAY_WORLD_DIR=$world
$env:NIGHTRELAY_SAVE_DIR=Join-Path $Root 'Data\SaveGames'
# Release / OSS default: disable noncommercial-only datasets unless explicitly opted in.
if(!$env:NIGHTRELAY_NONCOMMERCIAL){$env:NIGHTRELAY_NONCOMMERCIAL='0'}
if(!$env:NIGHTRELAY_CACHE_MAX_GB){$env:NIGHTRELAY_CACHE_MAX_GB='16'}
# Standalone / zero-operation launch default: never run pip or winget during game launch.
if(!$env:NIGHTRELAY_ALLOW_RUNTIME_INSTALL){$env:NIGHTRELAY_ALLOW_RUNTIME_INSTALL='0'}
if($env:NIGHTRELAY_NONCOMMERCIAL -ne '0'){foreach($p in @('noncommercial\gba','noncommercial\fabdem','noncommercial\gba-input')){[void][IO.Directory]::CreateDirectory((Join-Path $world $p))}}
$env:NIGHTRELAY_NODE=$node
$env:NIGHTRELAY_MAP_WORKER=Join-Path $game 'tools\runtime-map.mjs'
$env:NIGHTRELAY_TRANSIT_WORKER=Join-Path $game 'tools\transit-data.py'
$env:NIGHTRELAY_ATLAS_WORKER=Join-Path $game 'tools\map-atlas.mjs'
$ov=Join-Path $Root 'SDK\Overture\Scripts\overturemaps.exe'
if(Test-Path $ov){$env:NIGHTRELAY_OVERTURE_CLI=$ov}else{$cmd=Get-Command overturemaps -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1;if($cmd){$env:NIGHTRELAY_OVERTURE_CLI=$cmd.Source}}
foreach($tool in @('gdalwarp','gdal_translate')){$local=Join-Path $Root ('SDK\GDAL\bin\'+$tool+'.exe');$cmd=Get-Command $tool -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1;$resolved=if(Test-Path $local){$local}elseif($cmd){$cmd.Source}else{''};if($resolved){$name=if($tool -eq 'gdalwarp'){'NIGHTRELAY_GDALWARP'}else{'NIGHTRELAY_GDALTRANSLATE'};[Environment]::SetEnvironmentVariable($name,$resolved,'Process')}}
$script:busy=$false; $script:proc=$null; $script:launchState=$null
function Q([string]$s){if($s.Contains('"') -or $s.EndsWith('\')){throw 'Unsupported argument ending or quote'}; '"'+$s+'"'}
. (Join-Path $VersionDir 'manager\ProcessRunner.ps1')
. (Join-Path $VersionDir 'manager\platform\BuildEnvironment.ps1')
. (Join-Path $VersionDir 'manager\platform\StorageUI.ps1')
. (Join-Path $VersionDir 'manager\platform\GeoRoofRuntime.ps1')
. (Join-Path $VersionDir 'manager\platform\OpenTools.ps1')
. (Join-Path $VersionDir 'manager\platform\OpenEarth.ps1')
function Run-Tool([string]$exe,[string[]]$argv,[string]$label){
 $progressFile=Join-Path $logs ('progress-'+[guid]::NewGuid().ToString('N')+'.json')
 $oldProgress=$env:NIGHTRELAY_PROGRESS_FILE;$env:NIGHTRELAY_PROGRESS_FILE=$progressFile
 $clock=[Diagnostics.Stopwatch]::StartNew();$paint=@{Second=-1}
 try{Invoke-NrTool -Exe $exe -Arguments $argv -Label $label -WorkingDirectory $Root -LogDirectory $logs -Pump {
  [Windows.Forms.Application]::DoEvents()
  if($script:busy -and $detail -and [int]$clock.Elapsed.TotalSeconds -ne $paint.Second){
   $paint.Second=[int]$clock.Elapsed.TotalSeconds;$phase=$label;$tail=''
   try{if(Test-Path -LiteralPath $progressFile){$pstate=Get-Content -LiteralPath $progressFile -Raw|ConvertFrom-Json;$phase=$pstate.phase;if($pstate.log -and (Test-Path -LiteralPath $pstate.log)){$tail=(Get-Content -LiteralPath $pstate.log -Tail 35 -Encoding UTF8) -join "`r`n";$age=[int]((Get-Date)-(Get-Item -LiteralPath $pstate.log).LastWriteTime).TotalSeconds;if($age -ge 120){$tail="ログ更新なし: ${age}秒（シェーダー・コンパイル処理中の可能性あり）`r`n"+$tail}}}}catch{}
   $status.Text=('{0} / {1:hh\:mm\:ss}' -f $phase,$clock.Elapsed)
   $detail.Text="処理中: $phase`r`n経過: $($clock.Elapsed.ToString())`r`n$tail";$detail.SelectionStart=$detail.TextLength;$detail.ScrollToCaret()
  }
 }}finally{$env:NIGHTRELAY_PROGRESS_FILE=$oldProgress;Remove-Item -LiteralPath $progressFile -Force -ErrorAction SilentlyContinue}

}
function Core([string[]]$argv){ $s=Run-Tool $node (@($core,$argv[0],$Root)+@($argv|Select-Object -Skip 1)) $argv[0]; if($s){$s|ConvertFrom-Json} }
function Assert-Closed {if(Get-Process -Name 'NightRelay','NightRelay-Win64-Development','UnrealEditor','UnrealEditor-Cmd' -ErrorAction SilentlyContinue){throw 'Close Night Relay and Unreal Editor first.'}}
function Check-Current {$a=Core @('status'); if(!$a -or $a.dir -ine $VersionDir){throw 'Active version changed. Reopen manager.'};$a}
function Ensure-OvertureClient([switch]$AllowInstall) {
 $allow=($AllowInstall -or $env:NIGHTRELAY_ALLOW_RUNTIME_INSTALL -eq '1')
 $venv=Join-Path $Root 'SDK\Overture';$python=Join-Path $venv 'Scripts\python.exe'
 if(!(Test-Path -LiteralPath $python)){
  if(!$allow){return 'Bundled Python runtime not found (runtime pip/winget disabled)'}
  $py=Get-Command py -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
  if($py){$pyTag='-3';try{[void](Run-Tool $py.Source @('-3.12','--version') 'Geodata Python 3.12 availability');$pyTag='-3.12'}catch{};[void](Run-Tool $py.Source @($pyTag,'-m','venv',$venv) 'Geodata Python environment')}
  else{$py=Get-Command python -CommandType Application -ErrorAction SilentlyContinue | Where-Object {$_.Source -notlike '*\WindowsApps\python.exe'} | Select-Object -First 1;$candidate=Join-Path $env:LOCALAPPDATA 'Programs\Python\Python312\python.exe';if(!$py -and (Test-Path -LiteralPath $candidate)){$py=[pscustomobject]@{Source=$candidate}};if(!$py){$winget=Get-Command winget -CommandType Application -ErrorAction SilentlyContinue|Select-Object -First 1;if(!$winget){throw 'Python 3 and winget are missing. Install Python 3.12 from python.org; map terrain remains available.'};[void](Run-Tool $winget.Source @('install','--id','Python.Python.3.12','--exact','--scope','user','--silent','--accept-package-agreements','--accept-source-agreements','--disable-interactivity') 'Python 3.12 automatic installation');$candidate=Join-Path $env:LOCALAPPDATA 'Programs\Python\Python312\python.exe';if(!(Test-Path -LiteralPath $candidate)){throw 'Python installer completed but the expected interpreter was not found; see install log.'};$py=[pscustomobject]@{Source=$candidate}};[void](Run-Tool $py.Source @('-m','venv',$venv) 'Geodata Python environment')}
 }
 $env:NIGHTRELAY_GEO_PYTHON=$python
 if(Test-Path -LiteralPath $ov){$env:NIGHTRELAY_OVERTURE_CLI=$ov}
 if(!$allow){return 'Bundled geodata Python ready (zero-install runtime path)'}
 $issues=@()
 try{[void](Run-Tool $python @('-c','import DracoPy') 'PLATEAU decoder check')}catch{
  try{[void](Run-Tool $python @('-m','pip','install','--disable-pip-version-check','--only-binary=:all:','DracoPy==2.2.0') 'PLATEAU LOD1 decoder')}catch{$issues+='PLATEAU: '+$_.Exception.Message}
 }
 if(!(Test-Path -LiteralPath $ov)){try{[void](Run-Tool $python @('-m','pip','install','--disable-pip-version-check','--only-binary=:all:','overturemaps') 'Overture official client install')}catch{$issues+='Overture: '+$_.Exception.Message}}
 if(Test-Path -LiteralPath $ov){$env:NIGHTRELAY_OVERTURE_CLI=$ov}
 try{Prepare-NrGeoRoofRuntime $python}catch{$issues+='Building geodata: '+$_.Exception.Message}
 if($env:NIGHTRELAY_NONCOMMERCIAL -ne '0'){
  $gbaInput=Join-Path $world 'noncommercial\gba-input';$gbaOutput=Join-Path $world 'noncommercial\gba'
  # No input => no reader installation or indexer needed on the startup path.
  $pending=@(Get-ChildItem -LiteralPath $gbaInput -Filter '*.geojson' -File -Recurse -ErrorAction SilentlyContinue | Where-Object {Test-Path -LiteralPath ([IO.Path]::ChangeExtension($_.FullName,'.json'))})
  if($pending){try{
   $large=$pending | Where-Object {$_.Length -gt 64MB -or (Get-Item -LiteralPath ([IO.Path]::ChangeExtension($_.FullName,'.json'))).Length -gt 64MB} | Select-Object -First 1
   if($large){try{[void](Run-Tool $python @('-c','import ijson') 'GBA streaming reader check')}catch{[void](Run-Tool $python @('-m','pip','install','--disable-pip-version-check','--only-binary=:all:','ijson>=3,<4') 'GBA streaming reader install')}}
   $indexScript=Join-Path $game 'tools\gba-index-batch.py';$indexLog=Join-Path $logs ('gba-index-'+(Get-Date -Format yyyyMMdd-HHmmss)+'.log')
   Start-Process -FilePath $python -ArgumentList ('-B '+(Q $indexScript)+' '+(Q $gbaInput)+' '+(Q $gbaOutput)) -WindowStyle Hidden -RedirectStandardOutput $indexLog -RedirectStandardError ($indexLog+'.err')
  }catch{$issues+='GBA: '+$_.Exception.Message}}
 }
 if($issues.Count){throw ($issues -join "`r`n")};return 'Overture / Sentinel-2 / FABDEM local raster runtime ready' 
}
# Optional point-cloud reader: only a local import/ABI probe and binary Python
# dependencies; map workers, not the builder, fetch approved bounded ranges.
function Prepare-NrCopcReader([string]$Python){
 if($env:NIGHTRELAY_ALLOW_RUNTIME_INSTALL -ne '1'){return}
 $probe='from laspy import CopcReader; import lazrs; from importlib.metadata import version; assert (2,6)<=tuple(map(int,version("laspy").split(".")[:2]))<(3,0); assert (0,7)<=tuple(map(int,version("lazrs").split(".")[:2]))<(0,9)'
 try{[void](Run-Tool $Python @('-B','-c',$probe) 'AIST COPC reader check');return}catch{}
 $retry=Join-Path $logs 'copc-python-install.defer'
 try{if((Test-Path -LiteralPath $retry) -and ((Get-Date)-(Get-Item -LiteralPath $retry).LastWriteTime).TotalHours -lt 6){return}
  [void](Run-Tool $Python @('-m','pip','--isolated','install','--disable-pip-version-check','--retries','1','--timeout','6','--index-url','https://pypi.org/simple','--only-binary=:all:','laspy>=2.6,<3','lazrs>=0.7,<0.9') 'AIST COPC reader install')
  [void](Run-Tool $Python @('-B','-c',$probe) 'AIST COPC reader verification')
  Remove-Item -LiteralPath $retry -Force -ErrorAction SilentlyContinue
 }catch{
  [void](Save-NrFailure $logs 'AIST COPC reader unavailable (other world sources unchanged)' $_)
  try{[IO.File]::WriteAllText($retry,[DateTime]::UtcNow.ToString('o'))}catch{}
 }
}
# Normal launch owns feature preparation. No user-facing regression/test actions.
function Prepare-LaunchDependencies {
 $env:NIGHTRELAY_NPC='1'
 if([string]::IsNullOrEmpty($env:NIGHTRELAY_MASS)){$env:NIGHTRELAY_MASS='1'}
 try{[void](Ensure-OvertureClient)}catch{[void](Save-NrFailure $logs 'Geodata environment (fallback)' $_)}
 $python=$env:NIGHTRELAY_GEO_PYTHON
 if($python -and (Test-Path -LiteralPath $python)){
  try{Install-NrOpenReaders $python}catch{[void](Save-NrFailure $logs 'Open geodata readers (other sources available)' $_)}
  try{Prepare-NrLiving $python}catch{[void](Save-NrFailure $logs 'Living assets (retaining existing files)' $_)}
  Prepare-NrCopcReader $python
  if($env:NIGHTRELAY_ALLOW_RUNTIME_INSTALL -eq '1'){
   try{try{[void](Run-Tool $python @('-c',"from zoneinfo import ZoneInfo; ZoneInfo('Asia/Tokyo')") 'GTFS timezone check')}catch{[void](Run-Tool $python @('-m','pip','install','--disable-pip-version-check','tzdata') 'GTFS timezone install')}}catch{[void](Save-NrFailure $logs 'GTFS timezone (fallback)' $_)}
  }
  $captureVenv=Join-Path $Root 'SDK\Capture';$capturePython=Join-Path $captureVenv 'Scripts\python.exe'
  if(Test-Path -LiteralPath $capturePython){$env:NIGHTRELAY_CAPTURE_PYTHON=$capturePython}
  elseif($env:NIGHTRELAY_ALLOW_RUNTIME_INSTALL -eq '1'){
   # The built-in public aerial catalog and any explicitly supplied data share a capture runtime.
   $captureIndex=Join-Path $world 'composite-capture'
   if(($env:NIGHTRELAY_SWISS_RAW -ne '0') -or (Test-Path -LiteralPath (Join-Path $captureIndex 'providers.json')) -or (Get-ChildItem -LiteralPath $captureIndex -Filter '17-*.json' -File -ErrorAction SilentlyContinue | Select-Object -First 1)){
    try{
     if(!(Test-Path -LiteralPath $capturePython)){[void](Run-Tool $python @('-m','venv',$captureVenv) 'Capture vision environment')}
     try{[void](Run-Tool $capturePython @('-c','import cv2, numpy, PIL, rasterio; assert cv2.__version__.split(".")[0]=="4"') 'Capture vision check')}catch{[void](Run-Tool $capturePython @('-m','pip','install','--disable-pip-version-check','--only-binary=:all:','opencv-python-headless>=4.10,<5','pillow>=10,<13','rasterio>=1.4,<2') 'Capture vision install');[void](Run-Tool $capturePython @('-c','import cv2, numpy, PIL, rasterio') 'Capture vision verification')}
     $env:NIGHTRELAY_CAPTURE_PYTHON=$capturePython
    }catch{[void](Save-NrFailure $logs 'Capture vision environment (fallback)' $_)}
   }
  }
  $refresh=Join-Path $game 'tools\regional-transit.py';$transit=Join-Path $world 'transit';$airLog=Join-Path $logs ('airports-auto-'+[guid]::NewGuid().ToString('N')+'.log')
  try{Start-Process -FilePath $python -ArgumentList ('-B '+(Q $refresh)+' '+(Q $transit)+' --airports') -WindowStyle Hidden -RedirectStandardOutput $airLog -RedirectStandardError ($airLog+'.err')}catch{[void](Save-NrFailure $logs 'Airport automatic refresh (fallback)' $_)}
 }
}
function Launch-Game {
 if($env:NIGHTRELAY_LOCAL_VIEW -and !(Test-NrPublisherActive)){Remove-Item Env:NIGHTRELAY_LOCAL_VIEW -ErrorAction SilentlyContinue}
 [void](Check-Current);Assert-Closed;[void](Ensure-Engine);Prepare-LaunchDependencies;$r=Invoke-UE 'launch' 'windows'
 $tag='game-'+(Get-Date -Format yyyyMMdd-HHmmss)+'-'+[guid]::NewGuid().ToString('N').Substring(0,6)
 $log=Join-Path $logs ($tag+'.log');$launchArgs='-log -abslog='+ (Q $log);if($r.earthPreview){$launchArgs+=' -NRCesiumPreview'};if($r.version -match '^\d+\.\d+\.\d+(?:-[A-Za-z0-9-]+)?$' -and $r.version.Length -le 24){$launchArgs+=' -NRActiveRelease='+$r.version};$script:proc=Start-Process -FilePath $r.output -ArgumentList $launchArgs -WorkingDirectory (Split-Path $r.output) -PassThru
 $script:launchState=@{Log=$log;Started=(Get-Date);FirstTick=$false;Done=$false}
 $r | Add-Member -NotePropertyName runtimeLog -NotePropertyValue $log -Force
 $r | Add-Member -NotePropertyName runtimeStatus -NotePropertyValue 'launch-requested (not runtime verified)' -Force
 $r
}
if($Play){try{Launch-Game;exit 0}catch{
 $failure=Save-NrFailure $logs 'direct launch' $_
 if($_.Exception.Message.StartsWith('[NetFx] ')){$failure=$_.Exception.Message.Substring(8).Replace('NIGHTRELAY_NETFXSDK_MISSING','').Trim()}
 [void][Windows.Forms.MessageBox]::Show($failure,'Night Relay');exit 1
}}
$mutex=[Threading.Mutex]::new($false,('Local\NightRelayManager-'+([BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash([Text.Encoding]::UTF8.GetBytes($Root.ToUpperInvariant()))).Replace('-',''))))
if(!$mutex.WaitOne(0)){[void][Windows.Forms.MessageBox]::Show('Manager already open.','Night Relay');exit 1}
[Windows.Forms.Application]::EnableVisualStyles()
$form=New-Object Windows.Forms.Form; $form.Text='NIGHT RELAY | Universal Manager';$form.Size=New-Object Drawing.Size(850,834);$form.MinimumSize=New-Object Drawing.Size(750,720);$form.StartPosition='CenterScreen';$form.BackColor=[Drawing.ColorTranslator]::FromHtml('#0B1324');$form.ForeColor=[Drawing.Color]::White;$form.Font=New-Object Drawing.Font('Yu Gothic UI',11)
$layout=New-Object Windows.Forms.TableLayoutPanel;$layout.Dock='Fill';$layout.Padding=New-Object Windows.Forms.Padding(20);$layout.ColumnCount=2;$layout.RowCount=12;$layout.ColumnStyles.Add((New-Object Windows.Forms.ColumnStyle('Percent',50)))|Out-Null;$layout.ColumnStyles.Add((New-Object Windows.Forms.ColumnStyle('Percent',50)))|Out-Null
foreach($height in @(70,52,52,52,52,52,52,52,36,18,40)){$layout.RowStyles.Add((New-Object Windows.Forms.RowStyle('Absolute',$height)))|Out-Null};$layout.RowStyles.Add((New-Object Windows.Forms.RowStyle('Percent',100)))|Out-Null;$form.Controls.Add($layout)
$title=New-Object Windows.Forms.Label;$title.Text='NIGHT RELAY    /    UE MANAGER';$title.Font=New-Object Drawing.Font('Segoe UI',20,[Drawing.FontStyle]::Bold);$title.Dock='Fill';$title.ForeColor=[Drawing.ColorTranslator]::FromHtml('#68F3CC');$layout.Controls.Add($title,0,0);$layout.SetColumnSpan($title,2)
$buttons=@();$status=New-Object Windows.Forms.Label;$status.Text='Ready';$status.AutoEllipsis=$true;$status.Dock='Fill';$layout.Controls.Add($status,0,8);$layout.SetColumnSpan($status,2)
$detail=New-Object Windows.Forms.TextBox;$detail.Multiline=$true;$detail.ReadOnly=$true;$detail.ScrollBars='Vertical';$detail.Dock='Fill';$detail.BackColor=[Drawing.ColorTranslator]::FromHtml('#131F35');$detail.ForeColor=[Drawing.Color]::White;$layout.Controls.Add($detail,0,11);$layout.SetColumnSpan($detail,2)
$progress=New-Object Windows.Forms.ProgressBar;$progress.Dock='Fill';$progress.Style='Marquee';$progress.MarqueeAnimationSpeed=30;$progress.Visible=$false;$layout.Controls.Add($progress,0,9);$layout.SetColumnSpan($progress,2)
function Do-Action([string]$label,[scriptblock]$action){if($script:busy){return};$script:busy=$true;$progress.Visible=$true;$detail.Clear();foreach($b in $buttons){$b.Enabled=$false};$status.Text=$label;$form.Refresh();try{$result=& $action;$status.Text=if($label -eq '最新版を起動（UEビルド）'){'ゲーム起動要求済み / 実行確認中'}else{'完了 / '+$label};if($result){$detail.Text=($result|Out-String)}}catch{$status.Text='エラー / '+$label;$detail.Text=Save-NrFailure $logs $label $_
 $msg=$_.Exception.Message
 if($msg.StartsWith('[NetFx] ')){
  $status.Text='SDK の追加を停止 / '+$label
  $info=$msg.Substring(8).Replace('NIGHTRELAY_NETFXSDK_MISSING','').Trim()
  [void][Windows.Forms.MessageBox]::Show($info,'Night Relay / .NET Framework SDK')
 }else{[void][Windows.Forms.MessageBox]::Show('処理に失敗しました。「最新のNIGHT RELAY診断をコピー」で今回の診断を取得できます。','Night Relay')}}finally{$script:busy=$false;$progress.Visible=$false;foreach($b in $buttons){$b.Enabled=$true}}}
function Button($label,$x,$y,[scriptblock]$action,$primary=$false){$b=New-Object Windows.Forms.Button;$b.Text=$label;$b.Dock='Fill';$b.Margin=New-Object Windows.Forms.Padding(4);$b.FlatStyle='Flat';$b.UseVisualStyleBackColor=$false;$b.BackColor=[Drawing.ColorTranslator]::FromHtml($(if($primary){'#68F3CC'}else{'#233550'}));$b.ForeColor=if($primary){[Drawing.ColorTranslator]::FromHtml('#0B1324')}else{[Drawing.Color]::White};$b.Tag=@{Label=$label;Action=$action};$b.Add_Click({param($sender,$eventArgs) Do-Action $sender.Tag.Label $sender.Tag.Action});$layout.Controls.Add($b,$x,$y);$script:buttons+=,$b}
Button '最新版を起動（UEビルド）' 0 1 {Launch-Game} $true
Button 'OSを選択してビルド' 1 1 {
 $d=New-Object Windows.Forms.Form;$d.Text='ビルド対象OS（複数選択可）';$d.Size=New-Object Drawing.Size(600,340);$d.StartPosition='CenterParent'
 $list=New-Object Windows.Forms.CheckedListBox;$list.Dock='Fill';$list.CheckOnClick=$true;$targetIds=@('windows','linux','macos','android','ios')
 foreach($name in @('Windows x64','Linux x64','macOS (Mac/Xcode 必須)','Android ARM64 (SDK required)','iOS (Mac/Xcode 必須)')){[void]$list.Items.Add($name)}
 $list.SetItemChecked(0,$true);$d.Controls.Add($list);$ok=New-Object Windows.Forms.Button;$ok.Text='選択したOSをビルド';$ok.Dock='Bottom';$ok.DialogResult='OK';$d.Controls.Add($ok)
 if($d.ShowDialog($form) -ne 'OK' -or $list.CheckedIndices.Count -eq 0){return}
 $selected=@(foreach($i in $list.CheckedIndices){$targetIds[$i]});Invoke-SelectedBuilds $selected
}
Button 'ZIP更新（自動判別）' 0 2 {
 Assert-Closed;$pick=New-Object Windows.Forms.OpenFileDialog;$pick.Filter='Night Relay ZIP (*.zip)|*.zip';if($pick.ShowDialog() -ne 'OK'){return}
 $p=Core @('inspect',$pick.FileName);if($p.alreadyApplied){$msg='既に '+$p.version+' を導入済みです。更新は不要です。';[void][Windows.Forms.MessageBox]::Show($msg,'Night Relay');return $msg};$msg="Version: $($p.version)`nType: $($p.kind)`nChanged: $($p.changed) / Removed: $($p.removed)`nSHA256: $($p.zipHash)`nSource and manager will be updated. Only trust known senders."
 if([Windows.Forms.MessageBox]::Show($msg,'ZIP update','YesNo','Question') -ne 'Yes'){return}
 $r=Core @('apply',$pick.FileName,$p.zipHash);$script:restart=$true;$form.Close();$r
}
Button 'チャット引き継ぎZIP' 1 2 {
 $memo=New-Object Windows.Forms.Form;$memo.Text='引き継ぎメモ（秘密情報を含めない）';$memo.Size=New-Object Drawing.Size(540,300);$memo.StartPosition='CenterParent';$tb=New-Object Windows.Forms.TextBox;$tb.Multiline=$true;$tb.Dock='Fill';$tb.MaxLength=12000;$memo.Controls.Add($tb);$ok=New-Object Windows.Forms.Button;$ok.Text='作成';$ok.Dock='Bottom';$ok.DialogResult='OK';$memo.Controls.Add($ok);$memo.AcceptButton=$ok;if($memo.ShowDialog($form) -ne 'OK'){return};$tmp=Join-Path $Root ('.memo-'+[guid]::NewGuid()+'.txt');try{[IO.File]::WriteAllText($tmp,$tb.Text,(New-Object Text.UTF8Encoding($false)));Core @('handoff',$tmp)}finally{Remove-Item -LiteralPath $tmp -Force -ErrorAction SilentlyContinue}
}
Button '履歴から復元' 0 3 {
 Assert-Closed;$items=@(Core @('history'));$d=New-Object Windows.Forms.Form;$d.Text='復元するバージョン';$d.Size=New-Object Drawing.Size(620,320);$d.StartPosition='CenterParent';$list=New-Object Windows.Forms.ListBox;$list.Dock='Fill';foreach($i in $items){[void]$list.Items.Add(($i.version+' / '+$i.id))};$d.Controls.Add($list);$ok=New-Object Windows.Forms.Button;$ok.Text='復元';$ok.Dock='Bottom';$ok.DialogResult='OK';$d.Controls.Add($ok);if($d.ShowDialog($form) -ne 'OK' -or $list.SelectedIndex -lt 0){return};$id=$items[$list.SelectedIndex].id;$r=Core @('restore',$id);$script:restart=$true;$form.Close();$r
}
Button '航空写真・キャッシュ設定' 1 3 {
 $choice=[Windows.Forms.MessageBox]::Show('MSFSの許諾済み航空写真キャッシュを接続しますか？ はい: 接続設定 / いいえ: キャッシュフォルダーを開く / キャンセル: 変更しない','Night Relay','YesNoCancel','Question')
 if($choice -eq 'No'){Start-Process explorer.exe -ArgumentList (Q $world);return};if($choice -ne 'Yes'){return}
 $cachePick=New-Object Windows.Forms.FolderBrowserDialog;$cachePick.Description='MSFS互換 DiskCache フォルダー（Zoom 16～18）';if($cachePick.ShowDialog() -ne 'OK'){return}
 $provider=New-Object Windows.Forms.OpenFileDialog;$provider.Filter='許諾情報とキー形式のJSON (*.json)|*.json';if($provider.ShowDialog() -ne 'OK'){return}
 $p=Get-Content -LiteralPath $provider.FileName -Raw -Encoding UTF8|ConvertFrom-Json
 if($p.allowGameUse -ne $true -or !$p.license -or !$p.attribution -or !$p.keyTemplate){throw '明示的なゲーム利用許諾・出典・キャッシュキー形式が必要です。'}
 if([Windows.Forms.MessageBox]::Show('画像のゲーム利用・ローカル変換が提供元から許諾されていることを確認してください。非商用というだけでは許可されません。','Night Relay','YesNo','Question') -ne 'Yes'){return}
 $target=Join-Path $world 'msfs-source.json';$tmp=$target+'.tmp';[IO.File]::WriteAllText($tmp,(@{allowGameUse=$true;cache=$cachePick.SelectedPath;provider=$provider.FileName}|ConvertTo-Json),(New-Object Text.UTF8Encoding($false)));Move-Item -LiteralPath $tmp -Destination $target -Force
 'MSFS連携設定を保存しました。ゲーム内の現在地に応じて許諾済みのZoom 16～18画像を自動変換します。'
}
Button '環境検査・UEバージョン選択' 0 4 { $info=Get-UEEnvironment; try{Ensure-OvertureClient -AllowInstall}catch{Save-NrFailure $logs 'Geodata environment' $_}; $runner=Join-Path $VersionDir 'manager\platform\build.mjs'; $choice=[Windows.Forms.MessageBox]::Show('描画方式を変更しますか？ はい: NRB2標準（自動・無料・Cesium不要） / いいえ: 任意Cesiumビューアー無効（ローカル固定） / キャンセル: 現在の方式を維持','Night Relay','YesNoCancel','Question');if($choice -eq 'Yes'){Run-Tool $node @($runner,'earth-mode',$Root,'auto') 'NRB2 standard automatic'}elseif($choice -eq 'No'){Run-Tool $node @($runner,'earth-mode',$Root,'local') 'Local game'};$info }
Button 'ソース整合性検査' 1 4 {Core @('status')}
Button 'プロジェクトフォルダー' 0 5 {Start-Process explorer.exe -ArgumentList (Q $Root)}
Button 'ログ・履歴を開く' 1 5 {Start-Process explorer.exe -ArgumentList (Q $logs)}
Button '公共交通データを追加（任意）' 0 6 {
 $pick=New-Object Windows.Forms.OpenFileDialog;$pick.Filter='GTFS ZIP (*.zip)|*.zip';if($pick.ShowDialog() -ne 'OK'){return}
 Add-Type -AssemblyName Microsoft.VisualBasic
 $license=[Microsoft.VisualBasic.Interaction]::InputBox('ゲーム内利用を許諾するデータライセンスを記入してください。','Night Relay','');if(!$license){return}
 $credit=[Microsoft.VisualBasic.Interaction]::InputBox('提供元・出典を記入してください。','Night Relay','');if(!$credit){return}
 if([Windows.Forms.MessageBox]::Show('このGTFSのゲーム内利用とローカル変換が許可されていることを確認しましたか？','Night Relay','YesNo','Question') -ne 'Yes'){return}
 Ensure-OvertureClient;$python=$env:NIGHTRELAY_GEO_PYTHON;if(!(Test-Path -LiteralPath $python)){throw 'Python環境が必要です。'}
 try{[void](Run-Tool $python @('-c',"from zoneinfo import ZoneInfo; ZoneInfo('Asia/Tokyo')") 'GTFS timezone')}catch{[void](Run-Tool $python @('-m','pip','install','tzdata') 'GTFS timezone data')}
 $hash=(Get-FileHash -Algorithm SHA256 -LiteralPath $pick.FileName).Hash.ToLower();$output=Join-Path $world ('transit\feed-'+$hash+'.json');Run-Tool $python @('-B',$env:NIGHTRELAY_TRANSIT_WORKER,'gtfs',$pick.FileName,$output,'--license',$license,'--attribution',$credit) '公共交通データ取り込み'
}
Button '最新のNIGHT RELAY診断をコピー' 1 6 {
 $sourceDoc=Get-Content -LiteralPath (Join-Path $VersionDir 'package.json') -Raw -Encoding UTF8|ConvertFrom-Json
 $diag=Get-NrLatestDiagnostics $logs $sourceDoc.version $detail.Text
 [Windows.Forms.Clipboard]::SetText($diag)
 '直近のNIGHT RELAY診断をコピーしました。個人情報を確認してから共有してください。'
}
Button '容量整理（プレビュー）' 0 7 { Invoke-NrStorageReviewed }
$form.Add_FormClosing({param($sender,$e)if($script:busy -and !$script:restart){$e.Cancel=$true}})
$copy=New-Object Windows.Forms.Button;$copy.Text='エラーログを全部コピー';$copy.Dock='Fill';$copy.FlatStyle='Flat';$copy.BackColor=[Drawing.ColorTranslator]::FromHtml('#233550');$copy.ForeColor=[Drawing.Color]::White
$copy.Add_Click({try{$all=Get-NrAllLogs $logs $detail.Text;[Windows.Forms.Clipboard]::SetText($all);if(!$script:busy){$status.Text='全ログをクリップボードにコピーしました（個人情報を確認してから共有してください）'}}catch{[void][Windows.Forms.MessageBox]::Show($_.Exception.Message,'Copy failed')}})
$layout.Controls.Add($copy,0,10);$layout.SetColumnSpan($copy,2)
# Observe the actual packaged game asynchronously without blocking the UI.
$runtimeTimer=New-Object Windows.Forms.Timer;$runtimeTimer.Interval=1000
$runtimeTimer.Add_Tick({
 if($script:busy -or !$script:launchState -or $script:launchState.Done){return}
 try{
  $state=$script:launchState;$runtime=Get-NrRuntimeLogState $state.Log
  if($runtime.Fatal){
   $state.Done=$true;$status.Text='ゲーム実行エラー / クラッシュログを検出'
   $detail.Text="パッケージ生成は成功しましたが、ゲーム実行中に異常終了が記録されました。`r`nLog: $($state.Log)`r`n$($runtime.Tail)";return
  }
  if($runtime.FirstTick -and !$state.FirstTick){$state.FirstTick=$true;$status.Text='ゲーム実行確認済み / 地図ストリーミング開始';$detail.AppendText("`r`nRuntime first tick verified: $($state.Log)")}
  if(((Get-Date)-$state.Started).TotalSeconds -ge 10 -and $script:proc -and $script:proc.HasExited -and !(Get-Process -Name 'NightRelay','NightRelay-Win64-Development','NightRelay-Win64-Shipping' -ErrorAction SilentlyContinue)){
   $state.Done=$true
   if(!$state.FirstTick){$status.Text='ゲーム起動未確認 / プロセス終了';$detail.Text="ゲームは初回フレームを確認する前に終了しました。`r`nLog: $($state.Log)`r`n$($runtime.Tail)"}else{$status.Text='ゲーム終了'}
  }
 }catch{}
});$runtimeTimer.Start()
$script:restart=$false
try{$a=Core @('status');$title.Text=('NIGHT RELAY    /    UE MANAGER '+$a.version);$status.Text=('Version '+$a.version+' / '+$a.id.Substring(0,12));$detail.Text=$Root}catch{$status.Text='エラー / 起動時検査';$detail.Text=Save-NrFailure $logs 'startup status' $_}
try{[void]$form.ShowDialog()}finally{Stop-NrPublisher;$runtimeTimer.Stop();$runtimeTimer.Dispose();$mutex.ReleaseMutex();$mutex.Dispose()}
if($script:restart){Start-Process -FilePath (Join-Path $Root 'NightRelayManager.exe')}
