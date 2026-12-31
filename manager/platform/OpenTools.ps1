$script:nrPublisher=$null
$script:nrLatestExport=''
$script:nrTilesDirectory=''
$script:nrTilesAddress='http://127.0.0.1:47839/tiles/tileset.json'
$env:NIGHTRELAY_LOCAL_VIEW=$null

function Select-NrApplication([string]$var,[string]$name,[string]$filter){
 $current=[Environment]::GetEnvironmentVariable($var,'Process')
 if($current -and [IO.Path]::IsPathRooted($current) -and (Test-Path -LiteralPath $current -PathType Leaf)){return $current}
 $dialog=New-Object Windows.Forms.OpenFileDialog
 $dialog.Title=$name+' の実行ファイルを選択';$dialog.Filter=$filter
 try{
  if($dialog.ShowDialog($form) -ne 'OK'){return $null}
  $exe=[IO.Path]::GetFullPath($dialog.FileName)
  [Environment]::SetEnvironmentVariable($var,$exe,'Process')
  return $exe
 }finally{$dialog.Dispose()}
}
function Get-NrConverter([string]$operation){
 $appFilter='実行ファイル|*.exe'
 switch($operation){
  'plateau'{return [bool](Select-NrApplication 'NIGHTRELAY_NUSAMAI' 'PLATEAU GIS Converter（nusamai）' $appFilter)}
  'blender'{return [bool](Select-NrApplication 'NIGHTRELAY_BLENDER' 'Blender' 'Blender|blender.exe')}
  'osm2world'{
   $program=Select-NrApplication 'NIGHTRELAY_OSM2WORLD' 'OSM2World' 'OSM2World|*.exe;*.jar'
   if(!$program){return $false}
   if([IO.Path]::GetExtension($program) -ieq '.jar'){
    return [bool](Select-NrApplication 'NIGHTRELAY_JAVA' 'Java' 'Java|java.exe')
   }
   return $true
  }
 }
 return $true
}
function Stop-NrPublisher {
 $env:NIGHTRELAY_LOCAL_VIEW=$null
 $p=$script:nrPublisher;$script:nrPublisher=$null;$script:nrTilesDirectory=''
 if(!$p){return}
 try{
  if(!$p.HasExited){$p.StandardInput.Close();[void]$p.WaitForExit(1800)}
 }catch{}finally{$p.Dispose()}
}
function Test-NrPublisherActive {
 if(!$script:nrPublisher){return $false}
 try{if(!$script:nrPublisher.HasExited){return $true}}catch{}
 Stop-NrPublisher
 return $false
}
function Start-NrPublisher([string]$Source,[bool]$ForGame){
 $Source=[IO.Path]::GetFullPath($Source)
 $view=$null
 if($ForGame){
  $file=Join-Path $Source '.nr-view'
  if(!(Test-Path -LiteralPath $file -PathType Leaf) -or (Get-Item -LiteralPath $file).Length -gt 8192){
   throw 'ゲーム内表示には地形を含む書き出しと開始地点が必要です。地域資料を取得し、「地形と街を 3D Tiles に書き出す」を選んでください。'
  }
  $meta=Get-Content -LiteralPath $file -Raw -Encoding UTF8|ConvertFrom-Json
  if($meta.version -ne 1 -or $meta.cells.Count -lt 1 -or $meta.cells.Count -gt 25 -or
     [Math]::Abs([double]$meta.lat) -gt 84.99 -or [Math]::Abs([double]$meta.lon) -gt 180){
   throw 'ローカル地形の範囲を読み込めません。'
  }
  $view=$meta|ConvertTo-Json -Depth 6 -Compress
 }
 $reuse=(Test-NrPublisherActive) -and $script:nrTilesDirectory -eq $Source
 if(!$reuse){
  if($script:nrPublisher){
   throw '別の資料を配信しています。利用中の表示を終えてから「この PC の配信を停止」を選んでください。'
  }
  $info=New-Object Diagnostics.ProcessStartInfo
  $info.FileName=$node;$info.WorkingDirectory=$Root
  $info.Arguments=(Q (Join-Path $game 'tools\open-tools.mjs'))+' serve --managed --input '+(Q $Source)
  $info.UseShellExecute=$false;$info.CreateNoWindow=$true;$info.WindowStyle='Hidden'
  $info.RedirectStandardInput=$true;$info.RedirectStandardOutput=$true;$info.RedirectStandardError=$true
  $info.StandardOutputEncoding=[Text.Encoding]::UTF8;$info.StandardErrorEncoding=[Text.Encoding]::UTF8
  $p=[Diagnostics.Process]::Start($info)
  $script:nrPublisher=$p
  try{
   $reply=$p.StandardOutput.ReadLineAsync()
   if(!$reply.Wait(5500) -or $reply.Result -ne $script:nrTilesAddress){
    $reason=if($p.HasExited){$p.StandardError.ReadToEnd()}else{'ポート 47839 またはファイルを利用できません。'}
    throw ('配信を開始できません。'+$reason)
   }
   $script:nrTilesDirectory=$Source
  }catch{Stop-NrPublisher;throw}
 }
 $env:NIGHTRELAY_LOCAL_VIEW=$view
 $lines=@('この PC の中で 3D Tiles を配信中です。',$script:nrTilesAddress,$Source)
 if($ForGame){
  $lines+='「最新版を起動（UEビルド）」でこの地域を開きます。対応する Cesium for Unreal が必要です。'
  $lines+='表示中はマネージャーを開いたままにしてください。停止後は通常の起動設定に戻ります。'
 }else{$lines+='Cesium Native / Unity / Unreal の URL 欄に上記のアドレスを指定します。'}
 return ($lines -join [Environment]::NewLine)
}
function Select-NrLocalTiles([bool]$ForGame){
 $selection=New-Object Windows.Forms.OpenFileDialog
 $selection.Title=if($ForGame){'地形を含む書き出しの tileset.json を開く'}else{'配信する tileset.json または .3dtiles を開く'}
 $selection.Filter=if($ForGame){'地域データ|tileset.json'}else{'3D Tiles|tileset.json;*.3dtiles'}
 $base=Join-Path $world 'open-earth-v1\exports'
 if($script:nrLatestExport){$selection.InitialDirectory=$script:nrLatestExport}
 elseif(Test-Path -LiteralPath $base){$selection.InitialDirectory=$base}
 try{
  if($selection.ShowDialog($form) -ne 'OK'){return}
  $dir=if([IO.Path]::GetFileName($selection.FileName) -ieq 'tileset.json'){[IO.Path]::GetDirectoryName($selection.FileName)}else{$selection.FileName}
  return (Start-NrPublisher $dir $ForGame)
 }finally{$selection.Dispose()}
}
