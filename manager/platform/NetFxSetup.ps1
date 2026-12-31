# On demand only, after an explicit choice. Compatible with Windows PowerShell 5.1.
# Never use an installer path, hash or URL supplied by an incoming log or project.
function Write-NrSdkTrace([string]$Message) {
 if(!$script:nrSdkLog){return}
 try{[IO.File]::AppendAllText($script:nrSdkLog,((Get-Date -Format o)+' '+$Message+"`r`n"),[Text.UTF8Encoding]::new($false))}catch{}
}
function Set-NrSdkProgress([string]$Message) {
 if($status -and !$status.IsDisposed){$status.Text=$Message}
 [Windows.Forms.Application]::DoEvents()
}
function Show-NrSdkChoice([string]$Label) {
 $dlg=New-Object Windows.Forms.Form
 $dlg.SuspendLayout()
 $dlg.Text='NIGHT RELAY / .NET Framework 4.8 SDK の追加'
 $dlg.Font=New-Object Drawing.Font('Yu Gothic UI',10)
 $dlg.StartPosition='CenterScreen'; $dlg.FormBorderStyle='FixedDialog'
 $dlg.MinimizeBox=$false;$dlg.MaximizeBox=$false
 $dlg.ClientSize=New-Object Drawing.Size(608,306)
 $dlg.AutoScaleDimensions=[Drawing.SizeF]::new(96,96)
 $dlg.AutoScaleMode='Dpi'
 $top=New-Object Windows.Forms.Label
 $top.SetBounds(14,12,582,174)
 $top.Text="UE ビルドに必要な .NET Framework SDK が見つかりません。`r`n.NET 10 や Windows SDK とは別の部品です。`r`n`r`n推奨：Microsoft の開発者パック（約148 MB、英語版）で SDK とターゲット パックを追加します。Visual Studio Installer を使いません。`r`n保存中の作業を終えて Visual Studio を閉じてください。ダウンロードと管理者権限が必要です。PC は自動再起動しません。"
 $dlg.Controls.Add($top)
 $pack=New-Object Windows.Forms.Button;$pack.Text='開発者パック（推奨）';$pack.DialogResult='OK';$pack.SetBounds(14,193,580,36)
 $vs=New-Object Windows.Forms.Button;$vs.DialogResult='Retry';$vs.SetBounds(14,240,428,40)
 $vs.Enabled=[bool]$Label
 $vs.Text=if($Label){"既存の $Label に部品を追加"}else{'変更可能な Visual Studio が見つかりません'}
 $cancel=New-Object Windows.Forms.Button;$cancel.Text='キャンセル';$cancel.DialogResult='Cancel';$cancel.SetBounds(454,240,140,40)
 $dlg.Controls.AddRange([Windows.Forms.Control[]]@($pack,$vs,$cancel))
 $dlg.CancelButton=$cancel;$dlg.ActiveControl=$cancel
 $dlg.ResumeLayout($true)
 try{
  $choice=if($form -and !$form.IsDisposed){$dlg.ShowDialog($form)}else{$dlg.ShowDialog()}
  if($choice -eq 'OK'){return 'DeveloperPack'}
  if($choice -eq 'Retry' -and $Label){return 'VisualStudio'}
  return 'Cancel'
 }finally{$dlg.Dispose()}
}
function Get-NrSdkResult([int]$Code) {
 $hex='0x'+$Code.ToString('X8')
 $kind='failed'
 $hint='インストールを完了できませんでした。新しい診断ログを確認してください。'
 switch($hex){
  '0x00000000' {$kind='success';$hint=''}
  {$_ -in @('0x8013153B','0x800704C7','0x000004C7','0x00000642','0x80070642','0x0000138C','0xC000013A')}{
   $kind='cancelled';$hint='インストールが中断されました。利用者が取り消したか、Installer 内部で中断されたかはこのコードだけでは判別できません。'
  }
  {$_ -in @('0x00000BC2','0x00000669','0x80070BC2','0x80070669')}{
   $kind='reboot';$hint='Windows の再起動が必要です。作業を保存して再起動後に「最新版を起動」を選んでください。'
  }
  {$_ -in @('0x000003E9','0x000003EB','0x00000652','0x80070652','0x00001F46')}{
   $kind='busy';$hint='別のインストールの完了を待ち、Visual Studio と Installer を閉じてから再度お試しください。'
  }
  {$_ -in @('0x000002E4','0x800702E4','0x80070005')}{
   $kind='permission';$hint='管理者の承認が必要です。権限をご確認ください。'
  }
  {$_ -in @('0x00000666','0x80070666')}{
   $kind='existing';$hint='同種の製品が登録済みです。既存の開発者パックの修復、または Visual Studio Installer の個別コンポーネントで SDK を確認してください。'
  }
 }
 [pscustomobject]@{Reason=$kind;Code=$Code;Hex=$hex;Hint=$hint}
}
function Get-NrInstallDirectory {
 $dir=[Environment]::SystemDirectory
 if(!$dir -or !(Test-Path -LiteralPath $dir -PathType Container)){throw 'Windows のシステムフォルダーを確認できません。'}
 return $dir
}
function Test-NrDeveloperPack([string]$File) {
 $item=Get-Item -LiteralPath $File -ErrorAction Stop
 if($item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or $item.Length -ne 147605328){throw '開発者パックのサイズまたは種類が一致しません。実行しません。'}
 $hash=(Get-FileHash -Algorithm SHA256 -LiteralPath $File).Hash
 if($hash -ine 'b37882cda5610b291b2a984e4c2270f67a448f79d6b1f78337736c95b35c5a7f'){throw '開発者パックの SHA-256 が一致しません。実行しません。'}
 $sign=Get-AuthenticodeSignature -LiteralPath $File -ErrorAction Stop
 if($sign.Status -ne 'Valid' -or !$sign.SignerCertificate -or $sign.SignerCertificate.Subject -notmatch '(?i)(^|,\s*)CN=Microsoft Corporation(,|$)'){
  throw '開発者パックの Microsoft 署名を検証できません。実行しません。'
 }
 Write-NrSdkTrace 'pack=4.8 publisher=Microsoft-Corporation signature=valid sha256=verified'
}
function Wait-NrSdkDownload($Task,$Timer,[string]$Text) {
 # Task.Wait(timeout) wakes immediately when the next chunk arrives.
 while(!$Task.IsCompleted){
  if($Timer.Elapsed.TotalMinutes -gt 15){throw '開発者パックのダウンロードがタイムアウトしました。'}
  Set-NrSdkProgress $Text
  [void]$Task.Wait(100)
 }
 return $Task.GetAwaiter().GetResult()
}
function Receive-NrDeveloperPack([string]$Destination) {
 # The Microsoft .NET Framework 4.8 Dev Pack offline installer, not Runtime.
 $address='https://download.microsoft.com/download/6/4/2/642ec242-448b-49a1-8371-5d9c202eaa46/NDP48-DevPack-ENU.exe'
 $size=147605328L
 Add-Type -AssemblyName System.Net.Http
 $handler=[Net.Http.HttpClientHandler]::new();$handler.AllowAutoRedirect=$false
 $http=[Net.Http.HttpClient]::new($handler)
 $http.Timeout=[TimeSpan]::FromSeconds(90)
 $clock=[Diagnostics.Stopwatch]::StartNew()
 $resp=$null;$stream=$null;$out=$null
 try{
  Set-NrSdkProgress '開発者パック / Microsoft に接続中'
  $resp=Wait-NrSdkDownload ($http.GetAsync($address,[Net.Http.HttpCompletionOption]::ResponseHeadersRead)) $clock '開発者パック / Microsoft に接続中'
  if([int]$resp.StatusCode -ne 200){throw ('Microsoft ダウンロード HTTP '+[int]$resp.StatusCode)}
  $advertised=$resp.Content.Headers.ContentLength
  if($null -ne $advertised -and $advertised -ne $size){throw '開発者パックの配布サイズが変わりました。手動で公式サイトをご確認ください。'}
  $stream=Wait-NrSdkDownload ($resp.Content.ReadAsStreamAsync()) $clock '開発者パック / 接続中'
  $out=[IO.File]::Open($Destination,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::None)
  $buf=New-Object byte[] 131072
  $last=0;$readBytes=0L
  while($true){
   $caption=('開発者パック / {0:N1} MB / 147.6 MB' -f ($readBytes/1000000.0))
   $n=Wait-NrSdkDownload ($stream.ReadAsync($buf,0,$buf.Length)) $clock $caption
   if(!$n){break}
   $readBytes+=$n
   if($readBytes -gt $size){throw '開発者パックの受信量が上限を超えました。'}
   $out.Write($buf,0,$n)
   if(($clock.ElapsedMilliseconds-$last) -gt 250){Set-NrSdkProgress $caption;$last=$clock.ElapsedMilliseconds}
  }
  if($readBytes -ne $size){throw '開発者パックのダウンロードが途中で途切れました。'}
 }finally{
  if($out){$out.Dispose()};if($stream){$stream.Dispose()};if($resp){$resp.Dispose()};$http.Dispose()
 }
}
function Start-NrSdkInstaller([string]$Program,[string]$Arguments,[string]$Label) {
 $cwd=Get-NrInstallDirectory
 if(([IO.Path]::GetDirectoryName($Program)) -ieq $cwd){throw 'Installer と同一の作業フォルダーでは起動できません。'}
 $p=$null;$timer=[Diagnostics.Stopwatch]::StartNew()
 try{
  Set-NrSdkProgress ($Label+' / Windows の確認画面をお待ちください')
  try{$p=Start-Process -FilePath $Program -WorkingDirectory $cwd -ArgumentList $Arguments -Verb RunAs -PassThru -ErrorAction Stop}
  catch{
   $ex=$_.Exception
   while($ex){
    if(($ex -is [ComponentModel.Win32Exception] -and $ex.NativeErrorCode -eq 1223) -or $ex.HResult.ToString('X8') -eq '800704C7'){return 1223}
    $ex=$ex.InnerException
   }
   throw
  }
  if(!$p){throw 'インストーラーの起動を確認できません。'}
  # Retain the process handle where available; an immediate exit must still be checked.
  try{$handle=$p.Handle}catch{Write-NrSdkTrace 'installer-handle=unavailable'}
  while(!$p.HasExited){
   Set-NrSdkProgress ('{0} / {1:hh\:mm\:ss}' -f $Label,$timer.Elapsed)
   Start-Sleep -Milliseconds 125
  }
  $p.WaitForExit();$code=$p.ExitCode
  if($null -eq $code){throw 'インストーラーの終了コードを取得できません。'}
  return [int]$code
 }finally{
  if($p){$p.Dispose()}
  Write-NrSdkTrace ('installer-elapsed-ms='+$timer.ElapsedMilliseconds)
 }
}
function Install-NrDeveloperPack {
 $privateDir=Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) ('NightRelay\Setup\'+[guid]::NewGuid().ToString('N'))
 [void][IO.Directory]::CreateDirectory($privateDir)
 $file=Join-Path $privateDir 'NDP48-DevPack-ENU.exe'
 $lock=$null
 try{
  Receive-NrDeveloperPack $file
  Set-NrSdkProgress '開発者パック / SHA-256 と Microsoft 署名を検証中'
  # No writer or deletion is allowed while the verified file is in use.
  $lock=[IO.File]::Open($file,[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::Read)
  Test-NrDeveloperPack $file
  return (Start-NrSdkInstaller $file '/norestart' '.NET Framework 4.8 Developer Pack')
 }finally{
  if($lock){$lock.Dispose()}
  if([IO.File]::Exists($file)){try{[IO.File]::Delete($file)}catch{Write-NrSdkTrace 'cleanup=deferred'}}
  try{[IO.Directory]::Delete($privateDir,$false)}catch{}
 }
}
