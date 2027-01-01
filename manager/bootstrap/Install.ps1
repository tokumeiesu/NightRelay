param([string]$Root)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Windows.Forms
[Net.ServicePointManager]::SecurityProtocol=[Net.SecurityProtocolType]::Tls12
function Folder($p){[void][IO.Directory]::CreateDirectory($p)}
try {
 if (!$Root) {
  $dlg=New-Object Windows.Forms.FolderBrowserDialog
  $dlg.Description='Select existing NightRelay root, or create a new folder named NightRelay.'
  $default=Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'NightRelay'
  Folder $default; $dlg.SelectedPath=$default
  if($dlg.ShowDialog() -ne 'OK'){exit 2}; $Root=$dlg.SelectedPath
 }
 $Root=[IO.Path]::GetFullPath($Root); Folder $Root
 if ((Get-Item -LiteralPath $Root).Attributes -band [IO.FileAttributes]::ReparsePoint){throw 'Root cannot be a junction or symlink.'}
 if (Get-Process NightRelayManager,Play-NightRelay -ErrorAction SilentlyContinue){throw 'Close existing NightRelay manager and game before installation.'}
 $confirm=[Windows.Forms.MessageBox]::Show("Install native Night Relay in:`n$Root`nExisting browser launchers will be replaced. The legacy game is archived, not used. Continue?",'Night Relay','YesNo','Question')
 if($confirm -ne 'Yes'){exit 2}
 $sdk=Join-Path $Root 'SDK'; Folder $sdk
 $node=Join-Path $sdk 'node\node.exe'
 if (!(Test-Path -LiteralPath $node)) {
  $work=Join-Path $sdk ('.node-'+[guid]::NewGuid()); Folder $work
  try {
   $base='https://nodejs.org/dist/v22.24.0'; $name='node-v22.24.0-win-x64.zip'
   Write-Host 'Downloading official Node.js 22 LTS...'
   Invoke-WebRequest -UseBasicParsing "$base/SHASUMS256.txt" -OutFile (Join-Path $work 'sums.txt')
   $line=Get-Content (Join-Path $work 'sums.txt') | Where-Object {$_ -match ('^[a-fA-F0-9]{64}\s+\*?'+[regex]::Escape($name)+'$')} | Select-Object -First 1
   if(!$line){throw 'Node checksum missing'}
   $zip=Join-Path $work $name; Invoke-WebRequest -UseBasicParsing "$base/$name" -OutFile $zip
   if((Get-FileHash $zip -Algorithm SHA256).Hash -ine ($line -split '\s+')[0]){throw 'Node SHA256 mismatch'}
   Expand-Archive -LiteralPath $zip -DestinationPath $work
   if(Test-Path (Join-Path $sdk 'node')){throw 'Incomplete Node directory. Move SDK\node aside and retry.'}
   Move-Item -LiteralPath (Join-Path $work 'node-v22.24.0-win-x64') -Destination (Join-Path $sdk 'node')
  } finally {Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue}
 }
 $nodeVersion=& $node --version; if($LASTEXITCODE -ne 0 -or $nodeVersion -notmatch '^v(22|23|24|25|26)\.'){throw 'Node.js 22+ required.'}
 $stage=Join-Path $Root ('.launcher-'+[guid]::NewGuid()); Folder $stage
 try {
  $csc=Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
  if(!(Test-Path $csc)){ $csc=Join-Path $env:WINDIR 'Microsoft.NET\Framework\v4.0.30319\csc.exe' }
  & $csc /nologo /target:winexe /optimize+ /r:System.Windows.Forms.dll /r:System.dll ("/win32icon:"+(Join-Path $PSScriptRoot 'NightRelay.ico')) ("/out:"+(Join-Path $stage 'NightRelayManager.exe')) (Join-Path $PSScriptRoot 'Launcher.cs')
  if($LASTEXITCODE -ne 0){throw 'Launcher build failed'}
  Copy-Item (Join-Path $stage 'NightRelayManager.exe') (Join-Path $stage 'Play-NightRelay.exe')
  $pkg=Join-Path $PSScriptRoot 'NightRelay-0.2.1-Update.zip'
  $preview=& $node (Join-Path $PSScriptRoot 'core.mjs') inspect $Root $pkg
  if($LASTEXITCODE -ne 0){throw 'Package verification failed'}
  $p=$preview | ConvertFrom-Json
  if(Test-Path (Join-Path $Root 'active.json')){ $a=Get-Content (Join-Path $Root 'active.json') -Raw|ConvertFrom-Json; if($a.id -ne $p.id){throw 'An active native version already exists. Use its ZIP update button instead.'} }
  $result=& $node (Join-Path $PSScriptRoot 'core.mjs') apply $Root $pkg $p.zipHash
  if($LASTEXITCODE -ne 0){throw 'Package installation failed'}
  $legacy=Join-Path $Root ('History\Legacy-'+(Get-Date -Format yyyyMMdd-HHmmss)+'-'+[guid]::NewGuid().ToString('N').Substring(0,6))
  foreach($n in @('game','manager','NightRelayManager.exe','Play-NightRelay.exe','Launcher.ps1')){ $old=Join-Path $Root $n; if(Test-Path -LiteralPath $old){Folder $legacy; Move-Item -LiteralPath $old -Destination (Join-Path $legacy $n)} }
  Copy-Item (Join-Path $PSScriptRoot 'Launcher.ps1') $Root
  Copy-Item (Join-Path $stage '*.exe') $Root
  $shell=New-Object -ComObject WScript.Shell
  foreach($folder in @([Environment]::GetFolderPath('Desktop'),[Environment]::GetFolderPath('Programs'))){if($folder){$link=$shell.CreateShortcut((Join-Path $folder 'Night Relay Manager.lnk'));$link.TargetPath=Join-Path $Root 'NightRelayManager.exe';$link.WorkingDirectory=$Root;$link.Save()}}
  Write-Host $result
  Start-Process -FilePath (Join-Path $Root 'NightRelayManager.exe')
 } finally {Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue}
} catch {Write-Error -ErrorAction Continue $_; [void][Windows.Forms.MessageBox]::Show($_.Exception.Message,'Night Relay installation failed'); exit 1}
