# Ordinary Manager launch checks the same interpreter that creates building scenes.
# Only its managed Overture venv is modified; no global Python install or SDK cleanup.
function Prepare-NrGeoRoofRuntime([string]$Python){
 $probe=Join-Path $VersionDir 'manager\platform\geo-roof-probe.py'
 $check={Run-Tool $Python @('-I','-B',$probe) 'Building geodata runtime verification'|ConvertFrom-Json}
 $before=&$check
 if($before.ready -eq $true){return}
 $pins=@{numpy='numpy==2.2.6';pillow='Pillow==11.3.0';shapely='Shapely==2.1.2';rasterio='rasterio==1.4.3'}
 function Describe-NrGeoRoof($r){return (($r.errors.PSObject.Properties | ForEach-Object { $_.Name + ': ' + $_.Value }) -join ' | ')}
 $need=@($before.errors.PSObject.Properties.Name|Where-Object {$pins.ContainsKey($_)}|Sort-Object -Unique)
 if(!$need.Count){throw ('Building analysis unavailable: '+(Describe-NrGeoRoof $before))}
 $retry=Join-Path $logs 'building-geodata-install.defer'
 if((Test-Path -LiteralPath $retry -PathType Leaf) -and ((Get-Date)-(Get-Item -LiteralPath $retry).LastWriteTime).TotalHours -lt 6){
  throw ('Building geodata repair deferred after a failed attempt: '+(Describe-NrGeoRoof $before))
 }
 try{
  $wheelArgs=@('-I','-B','-m','pip','--isolated','install','--index-url','https://pypi.org/simple','--disable-pip-version-check','--only-binary=:all:','--timeout','8','--retries','1')
  $wheelArgs+=@($need|ForEach-Object {$pins[$_]})
  [void](Run-Tool $Python $wheelArgs 'Building geodata runtime repair')
  $after=&$check
  if($after.ready -ne $true){throw ('Building geodata verification failed: '+(Describe-NrGeoRoof $after))}
  Remove-Item -LiteralPath $retry -Force -ErrorAction SilentlyContinue
 }catch{
  try{[IO.File]::WriteAllText($retry,[DateTime]::UtcNow.ToString('o'))}catch{}
  throw ('Building geodata runtime unavailable; '+(Describe-NrGeoRoof $before)+' / '+$_.Exception.Message)
 }
}
