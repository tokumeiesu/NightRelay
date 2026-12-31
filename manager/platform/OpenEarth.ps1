# The native world, explicit imports and manager use the same sidecar cache.
$env:NIGHTRELAY_OPEN_LIBS=Join-Path $Root 'SDK\OpenEarth479\python'
function Install-NrOpenReaders([string]$Python){
 $target=$env:NIGHTRELAY_OPEN_LIBS
 $deps=@('pyproj','pyogrio','mapbox_earcut','osmium','s2sphere','defusedxml','ezdxf','trimesh','ufbx')
 $missing=@($deps|Where-Object {-not (Test-Path -LiteralPath (Join-Path $target $_))})
 if(!$missing.Count -or $env:NIGHTRELAY_ALLOW_RUNTIME_INSTALL -ne '1' -or $env:NIGHTRELAY_OFFLINE -eq '1' -or $env:NIGHTRELAY_OPEN_EARTH -eq 'off'){return}
 [void][IO.Directory]::CreateDirectory($target)
 $argsList=@('-I','-B','-m','pip','--isolated','install','--disable-pip-version-check','--only-binary=:all:','--no-deps','--no-compile',
  '--timeout','15','--retries','1','--target',$target,'pyproj>=3.6,<4','pyogrio>=0.10,<1','osmium>=4,<5','mapbox-earcut>=1,<3','s2sphere',
  'defusedxml','ezdxf>=1.3,<2','trimesh>=4,<5','ufbx','fonttools','pyparsing','typing_extensions','requests','idna','urllib3','charset-normalizer','certifi','future')
 [void](Run-Tool $Python $argsList '地域データの読み込み環境を準備')
}
function Prepare-NrLiving([string]$Python){
 $shared=Join-Path $world 'living-479'
 $people=Join-Path $shared 'people'
 $plant=Join-Path $shared 'flora'
 $studio=Join-Path $shared 'studio-v1'
 $dl=Join-Path ([Environment]::GetFolderPath('UserProfile')) 'Downloads'
 # Paths are shared by every installed release, including rollbacks. Hot path has no model downloads.
 $hasActors=([IO.Directory]::Exists($people) -and [IO.Directory]::GetFiles($people,'???.nra').Length -ge 111 -and [IO.Directory]::GetFiles($people,'???.nrl').Length -ge 111)
 $hasStudio=([IO.Directory]::Exists($studio) -and [IO.Directory]::GetFiles($studio,'???.nrag').Length -ge 111 -and [IO.Directory]::GetFiles($studio,'???.nrlg').Length -ge 111)
 if($hasStudio){
  foreach($f in @('body.nrg','head.nrg','bridge.nrg','people.atlas','sources.txt','body.weave','head.weave')){
   if(![IO.File]::Exists((Join-Path $studio $f))){$hasStudio=$false;break}
  }
 }
 $hasGarden=([IO.Directory]::Exists($plant) -and [IO.Directory]::GetFiles($plant,'*.nrf').Length -ge 90)
 if(($hasGarden -or ![IO.Directory]::Exists((Join-Path $dl '植物'))) -and $hasActors -and $hasStudio){return}
 [void](Run-Tool $Python @('-I','-B',(Join-Path $game 'tools\living_cache.py'),$shared,$dl) '人物・植物の不足データを変換')
}
