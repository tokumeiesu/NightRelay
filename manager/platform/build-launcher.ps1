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
  '/r:System.Drawing.dll'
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
Write-Output ("LAUNCHER_BUILT=" + $outExe)
