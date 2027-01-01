# Extract the production function without loading the Windows UI or downloading
# anything. Only a fake command runner is called in this portable test.
$ErrorActionPreference='Stop'
$errors=$null
$ast=[System.Management.Automation.Language.Parser]::ParseFile((Join-Path (Split-Path $PSScriptRoot) 'ManagerUI.ps1'),[ref]$null,[ref]$errors)
if($errors.Count){throw ($errors|Out-String)}
$f=$ast.Find({param($a) $a -is [System.Management.Automation.Language.FunctionDefinitionAst] -and $a.Name -eq 'Prepare-NrCopcReader'},$true)
if(!$f){throw 'No production COPC setup'}
. ([scriptblock]::Create($f.Extent.Text))
$logs=Join-Path ([IO.Path]::GetTempPath()) ('nr-copc-test-'+[guid]::NewGuid().ToString('N'));[void][IO.Directory]::CreateDirectory($logs)
$script:installed=$false;$script:failInstall=$false;$script:installs=0;$script:logsWritten=0
function Run-Tool([string]$bin,[string[]]$argv,[string]$label){
 if($bin -ne 'python-fixture'){throw 'Unexpected executable'}
 if($argv[0] -eq '-B' -and $argv[1] -eq '-c' -and $argv[2] -match 'from laspy import CopcReader; import lazrs'){
  if(!$script:installed){throw 'Missing COPC packages'}
  return ''
 }
 if($argv[0] -ne '-m' -or $argv[1] -ne 'pip' -or $argv -notcontains '--only-binary=:all:' -or
    $argv -notcontains 'laspy>=2.6,<3' -or $argv -notcontains 'lazrs>=0.7,<0.9' -or
    $argv -notcontains 'https://pypi.org/simple'){throw 'Unexpected install flags'}
 $script:installs++
 if($script:failInstall){throw 'Offline wheel download'}
 $script:installed=$true
 return ''
}
function Save-NrFailure([string]$path,[string]$label,$failure){$script:logsWritten++;return 'fixture'}
try{
 Prepare-NrCopcReader 'python-fixture'
 Prepare-NrCopcReader 'python-fixture'
 if($installs -ne 1 -or !$installed){throw 'Packages were not verified/reused'}
 $script:installed=$false;$script:failInstall=$true
 Prepare-NrCopcReader 'python-fixture'
 Prepare-NrCopcReader 'python-fixture'
 if($installs -ne 2 -or $logsWritten -ne 1){throw 'Optional failure did not defer repeated downloads while continuing'}
 'PASS optional COPC probe, wheel-only provisioning, bounded failure and reuse'
}finally{Remove-Item -LiteralPath $logs -Force -Recurse}
