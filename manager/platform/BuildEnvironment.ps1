# UE SDKs are independent of the managed source. Epic login/EULA handled by user.
function Get-UECatalog {
 $runner=Join-Path $VersionDir 'manager\platform\build.mjs'
 $extra=@()
 foreach($regRoot in @('HKLM:\SOFTWARE\EpicGames\Unreal Engine','HKLM:\SOFTWARE\WOW6432Node\EpicGames\Unreal Engine')){
  foreach($key in @(Get-ChildItem -LiteralPath $regRoot -ErrorAction SilentlyContinue)){
   $reg=Get-ItemProperty -LiteralPath $key.PSPath -ErrorAction SilentlyContinue
   if($reg -and $reg.InstalledDirectory){$extra+=[string]$reg.InstalledDirectory}
  }
 }
 Run-Tool $node (@($runner,'engines',$Root)+$extra) 'UE engine catalog'|ConvertFrom-Json
}
function Select-UEEngine($catalog){
 $d=New-Object Windows.Forms.Form;$d.Text='Unreal Engine / バージョン選択';$d.Size=New-Object Drawing.Size(790,390);$d.StartPosition='CenterScreen';$d.MinimizeBox=$false
 $layout=New-Object Windows.Forms.TableLayoutPanel;$layout.Dock='Fill';$layout.ColumnCount=2;$layout.RowCount=3
 $layout.ColumnStyles.Add((New-Object Windows.Forms.ColumnStyle('Percent',50)))|Out-Null;$layout.ColumnStyles.Add((New-Object Windows.Forms.ColumnStyle('Percent',50)))|Out-Null
 $layout.RowStyles.Add((New-Object Windows.Forms.RowStyle('Absolute',62)))|Out-Null;$layout.RowStyles.Add((New-Object Windows.Forms.RowStyle('Percent',100)))|Out-Null;$layout.RowStyles.Add((New-Object Windows.Forms.RowStyle('Absolute',48)))|Out-Null
 $lab=New-Object Windows.Forms.Label;$lab.Dock='Fill';$lab.Text="実測3D推奨: UE 5.8系（正式Cesium対応）。選択したUEのみ使用。`r`n新しいUEは互換性検査後に利用。旧UEは新UEの起動確認後に削除してください。";$layout.Controls.Add($lab,0,0);$layout.SetColumnSpan($lab,2)
 $list=New-Object Windows.Forms.ListBox;$list.Dock='Fill';$list.HorizontalScrollbar=$true;$items=@($catalog.engines|Where-Object {$_})
 foreach($e in $items){$mark=if(!$e.supported){'未対応'}elseif($e.buildReadiness -and !$e.buildReadiness.ready){'UE構成不足'}elseif($e.cesiumReady){'Cesium導入済み'}elseif($e.profile.state -eq 'recommended'){'推奨・正式Cesium'}elseif($e.profile.cesium -eq 'release'){'正式Cesium候補'}else{'ソースビルド試験的'};[void]$list.Items.Add("UE $($e.version) [$mark]  $($e.root)")}
 if($catalog.selected){for($i=0;$i -lt $items.Count;$i++){if($items[$i].root -ieq $catalog.selected.root){$list.SelectedIndex=$i;break}}}elseif($catalog.recommended){for($i=0;$i -lt $items.Count;$i++){if($items[$i].root -ieq $catalog.recommended.root){$list.SelectedIndex=$i;break}}}
 $layout.Controls.Add($list,0,1);$layout.SetColumnSpan($list,2)
 $ok=New-Object Windows.Forms.Button;$ok.Text='選択したエンジンを使用';$ok.Dock='Fill';$ok.DialogResult='OK';$layout.Controls.Add($ok,0,2)
 $browse=New-Object Windows.Forms.Button;$browse.Text='別のインストール先を指定';$browse.Dock='Fill';$browse.DialogResult='Retry';$layout.Controls.Add($browse,1,2);$d.Controls.Add($layout);$d.AcceptButton=$ok
 try{$answer=$d.ShowDialog();if($answer -eq 'OK' -and $list.SelectedIndex -ge 0){return $items[$list.SelectedIndex].root};if($answer -ne 'Retry'){throw 'UE engine selection cancelled or no engine selected.'}}finally{$d.Dispose()}
 $picker=New-Object Windows.Forms.FolderBrowserDialog;$picker.Description='Select UE installation root (the folder containing Engine).';$picker.ShowNewFolderButton=$false
 $sdk=Join-Path $Root 'SDK\UE';if(Test-Path -LiteralPath $sdk){$picker.SelectedPath=$sdk}
 try{if($picker.ShowDialog() -ne 'OK'){throw 'UE engine selection cancelled.'};return $picker.SelectedPath}finally{$picker.Dispose()}
}
function Ensure-Engine([switch]$Choose){
 # Keep the user's engine pin. Normal launches do not scan all registered
 # engines or repeat Visual Studio/Cesium probes; the builder checks when needed.
 if(!$Choose){
  $runner=Join-Path $VersionDir 'manager\platform\build.mjs'
  $candidate=$env:NIGHTRELAY_UE_ROOT;$pin=Join-Path $Root 'Data\UE-root.txt'
  if(!$candidate -and (Test-Path -LiteralPath $pin -PathType Leaf)){$candidate=(Get-Content -LiteralPath $pin -Raw -Encoding UTF8).Trim()}
  if($candidate){try{
   $info=Run-Tool $node @($runner,'engine',$candidate.Trim()) 'UE selected engine'|ConvertFrom-Json
   $script:ue=$info.root;return $info
  }catch{if($env:NIGHTRELAY_UE_ROOT){throw}}}
 }
 $catalog=Get-UECatalog
 $candidate=if($Choose -or !$catalog.selected){Select-UEEngine $catalog}else{$catalog.selected.root}
 $runner=Join-Path $VersionDir 'manager\platform\build.mjs'
 $info=Run-Tool $node @($runner,'select-engine',$Root,$candidate) 'UE engine selection'|ConvertFrom-Json
 $script:ue=$info.root
 $info
}
function Get-UEEnvironment {
 $info=Ensure-Engine -Choose
 $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
 $vs='Not detected; install Visual Studio C++ game development workload and Windows SDK.'
 if(Test-Path $vswhere){$v=& $vswhere -latest -prerelease -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath;if($v){$vs=$v}}
 $catalog=Get-UECatalog
 $runner=Join-Path $VersionDir 'manager\platform\build.mjs'
 $netfx=Run-Tool $node @($runner,'netfx-probe',$Root) 'Windows .NET Framework SDK check'|ConvertFrom-Json
 @{NetFxSDK=$netfx;Engine=$info;DetectedEngines=$catalog.engines;DiscoveryErrors=$catalog.errors;VisualStudio=$vs;LinuxToolchain=$env:LINUX_MULTIARCH_ROOT;AndroidSDK=$env:ANDROID_HOME;AndroidNDK=$env:NDKROOT;Java=$env:JAVA_HOME;Apple='Native Mac/Xcode required by this C++ builder; AVS xtool does not replace UE toolchain'}|ConvertTo-Json -Depth 8
}
function Ensure-CesiumRelease {
 $runner=Join-Path $VersionDir 'manager\platform\build.mjs'
 $mode=Run-Tool $node @($runner,'earth-status',$Root) 'World mode'|ConvertFrom-Json
 if($mode.mode -eq 'local'){return}
 try{[void](Run-Tool $node @($runner,'earth-probe',$Root,$script:ue) 'Cesium installed runtime verification');return}catch{$probeFailure=$_.Exception.Message}
 $diagnostic=Join-Path $logs 'Cesium-setup-latest.log'
 $python=$env:NIGHTRELAY_GEO_PYTHON
 try{
  if($env:NIGHTRELAY_DISABLE_CESIUM_SETUP -eq '1'){throw 'Cesium automatic setup is disabled by NIGHTRELAY_DISABLE_CESIUM_SETUP.'}
  if(!$python -or !(Test-Path -LiteralPath $python)){
   $candidate=Join-Path $Root 'SDK\Overture\Scripts\python.exe'
   if(Test-Path -LiteralPath $candidate){$python=$candidate}else{Ensure-OvertureClient|Out-Null;$python=$env:NIGHTRELAY_GEO_PYTHON}
  }
  if(!$python -or !(Test-Path -LiteralPath $python)){throw 'Python for Cesium setup was not found.'}
  $helper=Join-Path $VersionDir 'manager\platform\cesium_prepare.py'
  $cache=Join-Path $Root 'Data\BuildCache\Cesium'
  $result=Run-Tool $python @('-B',$helper,$script:ue,$cache,$diagnostic) 'Cesium measured-world preparation'|ConvertFrom-Json
  if($result.status -ne 'ready'){throw ('Cesium '+$result.status+': '+$result.note+' / '+$diagnostic)}
  [void](Run-Tool $node @($runner,'earth-probe',$Root,$script:ue) 'Cesium installed runtime verification')
 }catch{
  $failure=Save-NrFailure $logs 'Cesium measured-world preparation failed' $_
  throw ('実測3Dの起動準備に失敗しました。簡易地形版の自動起動は行いません。ローカル地図は既存の環境選択から明示的に選べます。' + "`r`n" + $failure + "`r`n" + $diagnostic + "`r`n" + $_.Exception.Message)
 }
}
function Get-MicrosoftVsTool([string]$Name){
 if($Name -notin @('vswhere.exe','setup.exe')){throw 'Unsupported Visual Studio tool.'}
 $path=Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) ('Microsoft Visual Studio\Installer\'+$Name)
 if(!(Test-Path -LiteralPath $path -PathType Leaf)){throw ('Visual Studio Installer not found. '+$path)}
 $sig=Get-AuthenticodeSignature -LiteralPath $path
 if($sig.Status -ne 'Valid' -or !$sig.SignerCertificate -or $sig.SignerCertificate.Subject -notmatch '(?i)(^|,\s*)CN=Microsoft Corporation(,|$)'){
  throw ('Microsoft-signed Visual Studio Installer tool could not be verified: '+$Name)
 }
 $path
}
# Keep Visual Studio optional for the standalone official developer pack.
. (Join-Path $PSScriptRoot 'NetFxSetup.ps1')
function Get-NrSdkVsInstance {
 $where=Get-MicrosoftVsTool 'vswhere.exe'
 $raw=Run-Tool $where @('-latest','-products','*','-requires','Microsoft.VisualStudio.Component.VC.Tools.x86.x64','-format','json','-utf8') 'Visual Studio C++ installation selection'
 $items=@(($raw|ConvertFrom-Json) | Where-Object {$_ -and $_.installationPath -and $_.isComplete -eq $true})
 if($items.Count -ne 1){return $null}
 $vs=$items[0];$dir=[string]$vs.installationPath
 if(!$dir -or $dir -match '["\r\n]' -or ![IO.Path]::IsPathRooted($dir) -or !(Test-Path -LiteralPath $dir -PathType Container)){return $null}
 return $vs
}
function Repair-NrFrameworkSdk([string]$Runner){
 $script:nrSdkLog=$null
 if($logs -and (Test-Path -LiteralPath $logs -PathType Container)){
  $script:nrSdkLog=Join-Path $logs ('NetFx-'+(Get-Date -Format yyyyMMdd-HHmmss)+'-'+[guid]::NewGuid().ToString('N').Substring(0,8)+'.log')
 }
 $route='preflight'
 try{
  $before=Run-Tool $node @($Runner,'netfx-probe',$Root) 'Windows .NET Framework SDK recheck'|ConvertFrom-Json
  Write-NrSdkTrace ('before='+$before.status)
  if($before.status -eq 'found'){return $true}
  if($before.status -notin @('not-detected','invalid-path')){throw 'SDK の登録状態を確認できないため、自動追加は行いません。'}
  $vs=$null;$label=''
  try{$vs=Get-NrSdkVsInstance}catch{Write-NrSdkTrace 'vswhere=unavailable'}
  if($vs){
   if($vs.isRebootRequired -eq $true){throw 'Visual Studio の前回の変更を反映するため、Windows を再起動してからやり直してください。'}
   $label=if($vs.displayName){[string]$vs.displayName}else{'Visual Studio'}
   Write-NrSdkTrace ('vs-version='+$vs.installationVersion+' vc-instance=complete')
  }
  $route=Show-NrSdkChoice $label
  Write-NrSdkTrace ('selection='+$route)
  if($route -eq 'Cancel'){return $false}
  if($route -eq 'DeveloperPack'){
   $code=Install-NrDeveloperPack
  }elseif($route -eq 'VisualStudio' -and $vs){
   $setup=Get-MicrosoftVsTool 'setup.exe'
   $install=([string]$vs.installationPath).TrimEnd([char]92,[char]47)
   if(!$install -or ![IO.Path]::IsPathRooted($install)){throw 'Visual Studio のインストール先を特定できません。'}
   if(Get-Process -Name 'devenv','vs_installer','vs_installershell' -ErrorAction SilentlyContinue){
    throw 'Visual Studio と Visual Studio Installer を閉じてから、もう一度お試しください。'
   }
   $argv=@('modify','--installPath',(Q $install),'--add','Microsoft.Net.Component.4.8.SDK','--add','Microsoft.Net.Component.4.8.TargetingPack','--passive','--norestart')
   $code=Start-NrSdkInstaller $setup ($argv -join ' ') 'Visual Studio Installer'
  }else{throw 'SDK の追加方法を確認できません。'}
  if($null -eq $code -or $code -isnot [int]){throw 'SDK インストーラーの終了コードを確認できません。'}
  $result=Get-NrSdkResult $code
  Write-NrSdkTrace ('exit='+$code+' hex='+$result.Hex+' reason='+$result.Reason)
  if($result.Reason -eq 'reboot'){throw ($result.Hint+' ('+$code+')')}
  # A failure, cancel or UAC denial never triggers another installer or a build.
  # Re-check even on failure: record whether an SDK was registered despite it.
  $verified=$false
  for($i=1;$i -le 6;$i++){
   if($i -gt 1){
    Set-NrSdkProgress ('SDK の登録を再確認中 / '+$i+'/6')
    Start-Sleep -Milliseconds 750
   }
   try{
    $after=Run-Tool $node @($Runner,'netfx-probe',$Root) 'Windows .NET Framework SDK verification'|ConvertFrom-Json
    Write-NrSdkTrace ('check='+$i+' status='+$after.status)
    $verified=($after.status -eq 'found')
   }catch{
    Write-NrSdkTrace 'check=error'
    if($result.Reason -eq 'success'){throw}
   }
   if($verified -or $result.Reason -ne 'success'){break}
  }
  if($result.Reason -ne 'success'){
   $extra=if($verified){' SDK は検出されました。自動再試行はせず、次回の起動時に確認します。'}
    elseif($route -eq 'VisualStudio' -and $result.Reason -notin @('busy','permission')){' Installer がすぐ閉じる場合は、次回「開発者パック（推奨）」を選んでください。'}
    else{''}
   throw ($result.Hint+' ('+$result.Hex+' / '+$code+')'+$extra)
  }
  if(!$verified){throw 'インストーラーは正常終了しましたが、.NET Framework SDK の登録先・Include/um・x64 版 mscoree.lib を確認できません。再起動後も続く場合は 4.8 SDK の設定をご確認ください。'}
  Write-NrSdkTrace 'ready=true retry-limit=1'
  return $true
 }catch{
  Write-NrSdkTrace ('stopped='+$route+' exception='+$_.Exception.GetType().Name)
  $msg=$_.Exception.Message
  if($route -eq 'DeveloperPack' -and $msg -notmatch '再起動|中断|取り消|権限|別のインストール'){
   $msg+="`r`n公式の開発者パック: https://dotnet.microsoft.com/ja-jp/download/dotnet-framework/net48"
  }
  throw ('[NetFx] '+$msg)
 }finally{$script:nrSdkLog=$null}
}
function Invoke-UE([string]$Verb,[string]$Target){
 $runner=Join-Path $VersionDir 'manager\platform\build.mjs'
 $sdkRetried=$false;$massRetried=$false;$label="UE $Verb $Target"
 while($true){
  try{
   $result=Run-Tool $node @($runner,$Verb,$Root,$Target,$script:ue) $label|ConvertFrom-Json
   if($Target -eq 'windows'){
    $maintenance=Register-NrStorageBuild $result
    if($maintenance){$result | Add-Member -NotePropertyName storageMaintenance -NotePropertyValue $maintenance -Force}
   }
   return $result
  }catch{
   $failure=$_.Exception.Message
   if(!$sdkRetried -and $failure -match 'NIGHTRELAY_NETFXSDK_MISSING'){
    $sdkRetried=$true
    if(Repair-NrFrameworkSdk $runner){$label="UE $Verb $Target / .NET Framework SDK verified";continue}
    throw '[NetFx] SDK の追加をキャンセルしました。NIGHTRELAY_NETFXSDK_MISSING'
   }
   if(!$massRetried -and $env:NIGHTRELAY_MASS -eq '1' -and $failure -match 'NIGHTRELAY_MASS_BUILD_FAILURE'){
    $massRetried=$true
    [void](Save-NrFailure $logs 'Mass-enabled UE build (automatic fallback)' $_)
    $env:NIGHTRELAY_MASS='0';$label="UE $Verb $Target / standard fallback";continue
   }
   throw
  }
 }
}
function Invoke-SelectedBuilds([string[]]$Targets){
 Assert-Closed;[void](Check-Current);[void](Ensure-Engine);Prepare-LaunchDependencies;$results=@();$failed=$false
 foreach($target in $Targets){try{$r=Invoke-UE 'build' $target;$mode=if($r.buildMode){" [$($r.buildMode)]"}else{""};$results+="[PACKAGED]${mode} ${target}: $($r.output)";if($r.storageMaintenance){$results+="[STORAGE] "+($r.storageMaintenance|ConvertTo-Json -Compress -Depth 6)};if($r.transitAssets -and $r.transitAssets.mode -eq 'runtime-fallback'){$results+="[WARNING] ${target}: transit fallback / $($r.transitAssets.reason)"}}catch{
   # The Windows host SDK is shared by every target. Do not display another
   # installer request for the next OS after cancellation or required reboot.
   if($_.Exception.Message.StartsWith('[NetFx] ')){
    if(!$results.Count){throw}
    throw ($_.Exception.Message+"`r`n`r`n"+($results -join "`r`n"))
   }
   $failed=$true;$results+="[FAILED] ${target}: $(Save-NrFailure $logs "UE $target" $_)"
  }}
 $s=$results -join "`r`n`r`n";if($failed){throw $s};$s
}
