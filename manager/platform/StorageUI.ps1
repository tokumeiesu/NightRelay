# Storage cleanup always goes through the shared inventory and retention engine.
function Get-NrStorageDownloads {
 $downloadKey='{374DE290-123F-4565-9164-39C4925E467B}'
 $shell=Get-ItemProperty -LiteralPath 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Explorer\User Shell Folders' -ErrorAction SilentlyContinue
 $value=if($shell){$shell.PSObject.Properties[$downloadKey].Value}else{$null}
 if($value){$dir=[Environment]::ExpandEnvironmentVariables([string]$value)}
 elseif($env:USERPROFILE){$dir=Join-Path $env:USERPROFILE 'Downloads'}
 else{throw 'Windows のダウンロードフォルダーを確認できません。変更は行いません。'}
 if(![IO.Path]::IsPathRooted($dir) -or !(Test-Path -LiteralPath $dir -PathType Container)){
  throw 'Windows のダウンロードフォルダーが利用できません。変更は行いません。'
 }
 return [IO.Path]::GetFullPath($dir)
}
function Get-NrStorageRunner { Join-Path $VersionDir 'manager\platform\storage-policy.mjs' }
function Get-NrStorageReceiptPath { Join-Path $logs 'storage-current-build.json' }
function Test-NrStorageBuild($build,$current){
 return ($build.status -eq 'packaged-artifact-present' -and $build.packageSource -ceq $current.id -and
         $build.version -ceq $current.version -and $build.cache -and $build.output -and
         [IO.Path]::IsPathRooted($build.cache) -and [IO.Path]::IsPathRooted($build.output) -and
         [IO.Path]::GetFileName($build.output) -ceq 'NightRelay.exe' -and
         (Test-Path -LiteralPath $build.cache -PathType Container) -and
         (Test-Path -LiteralPath $build.output -PathType Leaf))
}
function Write-NrStorageBuild($build){
 $path=Get-NrStorageReceiptPath
 if((Get-Item -LiteralPath $logs).Attributes -band [IO.FileAttributes]::ReparsePoint){throw 'Linked log folder cannot store build receipt.'}
 $tmp=$path+'.'+[guid]::NewGuid().ToString('N')+'.tmp'
 try{
  [IO.File]::WriteAllText($tmp,($build|Select-Object status,packageSource,version,cache,output|ConvertTo-Json -Compress),(New-Object Text.UTF8Encoding($false)))
  if(Test-Path -LiteralPath $path){
   $existing=Get-Item -LiteralPath $path
   if($existing.PSIsContainer -or $existing.Attributes -band [IO.FileAttributes]::ReparsePoint){throw 'Linked build receipt is not allowed.'}
   [IO.File]::Replace($tmp,$path,[NullString]::Value)
  }else{[IO.File]::Move($tmp,$path)}
 }finally{Remove-Item -LiteralPath $tmp -Force -ErrorAction SilentlyContinue}
}
function Get-NrStorageBuild($current){
 try{
  $path=Get-NrStorageReceiptPath;$item=Get-Item -LiteralPath $path -ErrorAction Stop
  if($item.Length -ge 8192 -or $item.Attributes -band [IO.FileAttributes]::ReparsePoint){return $null}
  $build=Get-Content -LiteralPath $path -Raw -Encoding UTF8|ConvertFrom-Json
  if(Test-NrStorageBuild $build $current){return $build}
 }catch{}
 return $null
}
function Assert-NrStorageIdle {
 Assert-Closed
 if(Get-Process -Name 'AutomationTool','UnrealBuildTool','ShaderCompileWorker','MSBuild' -ErrorAction SilentlyContinue){
  throw 'ビルドやシェーダーの処理を終了してから容量整理を実行してください。'
 }
}
function Invoke-NrStorageApply($build,[string]$downloads,[switch]$Automatic,[string]$PlanToken=''){
 if((!$Automatic -and $PlanToken -cnotmatch '^[0-9a-f]{64}$') -or ($Automatic -and $PlanToken)){
  throw '整理条件を確認できません。プレビューからやり直してください。'
 }
 Assert-NrStorageIdle
 $current=Check-Current
 if(!(Test-NrStorageBuild $build $current)){throw '現在のバージョンの Windows ビルドを検証できません。変更は行いません。'}
 $argv=@((Get-NrStorageRunner),'apply',$Root,$downloads,$build.cache,$build.output)
 if($Automatic){$argv+='--auto'}
 if($PlanToken){$argv+=@('--plan',$PlanToken)}
 Run-Tool $node $argv $(if($Automatic){'Night Relay 自動容量整理（生成物のみ）'}else{'Night Relay 確認済み容量整理'})|ConvertFrom-Json
}
function Register-NrStorageBuild($build){
 try{
  $current=Check-Current
  if(!(Test-NrStorageBuild $build $current)){return $null}
  Write-NrStorageBuild $build
  # Launch can reuse a validated package from a previous build. A fresh
  # package alone may trigger automatic cleanup; a reuse is preview-only.
  if($build.reused -eq $true){return $null}
  Invoke-NrStorageApply $build (Get-NrStorageDownloads) -Automatic
 }catch{
  [void](Save-NrFailure $logs 'Night Relay storage maintenance deferred; Windows build remains valid' $_)
  [pscustomobject]@{status='storage-maintenance-deferred';reason=$_.Exception.Message}
 }
}
function Invoke-NrStorageReviewed {
 $current=Check-Current
 $downloads=Get-NrStorageDownloads
 $build=Get-NrStorageBuild $current
 $argv=@((Get-NrStorageRunner),'preview',$Root,$downloads)
 if($build){$argv+=@($build.cache,$build.output)}
 $preview=Run-Tool $node $argv 'Night Relay 容量整理プレビュー（変更なし）'|ConvertFrom-Json
 if(!$preview){throw '整理候補を検証できません。変更は行いません。'}
 $dialog=New-Object Windows.Forms.Form
 $dialog.Text='容量整理プレビュー / Night Relay';$dialog.StartPosition='CenterParent';$dialog.Size=New-Object Drawing.Size(780,610)
 $textbox=New-Object Windows.Forms.TextBox
 $textbox.Multiline=$true;$textbox.ReadOnly=$true;$textbox.ScrollBars='Both';$textbox.WordWrap=$false;$textbox.Dock='Fill'
 $summary=if($preview.readyForRemoval -eq $true){'現在版のビルドと直前版を照合しました。下の一覧はまだ削除していません。'}
  elseif(!$build){'先に現在のバージョンの Windows ビルドを成功させてください。プレビューからは削除しません。'}
  else{'直前バージョンの確認ができません。プレビューからは削除しません。'}
 $summary+="`r`n整理候補: $($preview.candidateFolders) フォルダー / 約 $('{0:N2}' -f ([double]$preview.candidateBytes / 1GB)) GiB（ファイルサイズ合計）"
 $summary+="`r`n直前版のソース ZIP を検証してダウンロード先に作成できた場合だけ整理します。"
 $textbox.Text="$summary`r`nダウンロード先: $downloads`r`nセーブ、地図データ、SDK、ログ、未確認ファイルは削除しません。`r`n`r`n"+($preview|ConvertTo-Json -Depth 12)
 $close=New-Object Windows.Forms.Button
 $close.Dock='Bottom';$close.Height=40;$close.DialogResult='Cancel';$close.Text='整理せずに閉じる'
 $go=New-Object Windows.Forms.Button
 $go.Dock='Bottom';$go.Height=40;$go.DialogResult='OK';$go.Text='一覧を確認して整理する'
 $token=[string]$preview.planToken
 $go.Enabled=($null -ne $build -and $preview.readyForRemoval -eq $true -and $token -match '^[0-9a-f]{64}$')
 $dialog.Controls.Add($textbox);$dialog.Controls.Add($go);$dialog.Controls.Add($close);$dialog.CancelButton=$close
 try{if($dialog.ShowDialog($form) -ne 'OK' -or !$go.Enabled){return $preview}}finally{$dialog.Dispose()}
 Invoke-NrStorageApply $build $downloads -PlanToken $token
}
