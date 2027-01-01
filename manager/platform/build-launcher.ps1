param(
  [Parameter(Mandatory=$true)][string]$SourceRoot,
  [Parameter(Mandatory=$true)][string]$OutDir,
  [string]$WebView2Version = '1.0.3650.58'
)
$ErrorActionPreference = 'Stop'
$csc = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
if (!(Test-Path -LiteralPath $csc)) { throw "csc.exe not found: $csc" }
$wv2Root = Join-Path $env:USERPROFILE ".nuget\packages\microsoft.web.webview2\$WebView2Version"
$coreDll = Join-Path $wv2Root 'lib\net462\Microsoft.Web.WebView2.Core.dll'
$wfDll = Join-Path $wv2Root 'lib\net462\Microsoft.Web.WebView2.WinForms.dll'
$loaderDll = Join-Path $wv2Root 'runtimes\win-x64\native\WebView2Loader.dll'
foreach ($f in @($coreDll, $wfDll, $loaderDll)) {
  if (!(Test-Path -LiteralPath $f)) { throw "Missing WebView2 SDK file: $f" }
}
$src = Join-Path $SourceRoot 'manager\launcher\src\NightRelayLauncher.cs'
$ico = Join-Path $SourceRoot 'manager\bootstrap\NightRelay.ico'
$uiSrc = Join-Path $SourceRoot 'manager\launcher\ui'
[void][IO.Directory]::CreateDirectory($OutDir)
$outExe = Join-Path $OutDir 'NightRelayLauncher.exe'
$argsList = @(
  '/nologo', '/target:winexe', '/platform:x64', '/optimize+',
  "/out:$outExe",
  "/r:$coreDll",
  "/r:$wfDll",
  '/r:System.Web.Extensions.dll',
  '/r:System.Windows.Forms.dll',
  '/r:System.Drawing.dll',
  '/r:System.IO.Compression.dll',
  '/r:System.IO.Compression.FileSystem.dll'
)
if (Test-Path -LiteralPath $ico) { $argsList += "/win32icon:$ico" }
$argsList += $src
& $csc @argsList
if ($LASTEXITCODE -ne 0) { throw "csc.exe failed with exit code $LASTEXITCODE" }
Copy-Item $coreDll $OutDir -Force
Copy-Item $wfDll $OutDir -Force
Copy-Item $loaderDll $OutDir -Force
if (Test-Path -LiteralPath $ico) { Copy-Item $ico $OutDir -Force }
$uiDst = Join-Path $OutDir 'ui'
if (Test-Path -LiteralPath $uiDst) { Remove-Item $uiDst -Recurse -Force }
Copy-Item $uiSrc $uiDst -Recurse -Force
$regionsJson = Join-Path $SourceRoot 'game\tools\open-regions.json'
if (Test-Path -LiteralPath $regionsJson) {
  Copy-Item -LiteralPath $regionsJson -Destination (Join-Path $uiDst 'open-regions.json') -Force
}
foreach ($doc in @('LICENSE','THIRD_PARTY_NOTICES.txt','PRIVACY.md')) {
  $docPath = Join-Path $SourceRoot "manager\release\$doc"
  if (Test-Path -LiteralPath $docPath) { Copy-Item -LiteralPath $docPath -Destination (Join-Path $OutDir $doc) -Force }
}
Write-Output ("LAUNCHER_BUILT=" + $outExe)
