# Portable fixtures: do not invoke installers, elevate, access the network or alter the registry.
$ErrorActionPreference='Stop'
foreach($rel in @('BuildEnvironment.ps1','NetFxSetup.ps1','../ManagerUI.ps1','../ProcessRunner.ps1')){
 $tokens=$null;$errors=$null
 [void][Management.Automation.Language.Parser]::ParseFile((Join-Path $PSScriptRoot $rel),[ref]$tokens,[ref]$errors)
 if($errors.Count){throw (($errors|Out-String).Trim())}
}
. (Join-Path $PSScriptRoot 'BuildEnvironment.ps1')
. (Join-Path $PSScriptRoot '../ProcessRunner.ps1')
function Assert-Case($Value,[string]$Name){if(!$Value){throw ('FAIL '+$Name)}}
function Expect-Stop([scriptblock]$Action,[string]$Pattern){
 $caught=$null
 try{[void](& $Action)}catch{$caught=$_.Exception.Message}
 if(!$caught -or $caught -notmatch $Pattern){throw ('Expected '+$Pattern+', got: '+$caught)}
}
$Root=Join-Path ([IO.Path]::GetTempPath()) ('Night Relay NetFx '+[guid]::NewGuid())
$logs=Join-Path $Root 'Logs'
[void][IO.Directory]::CreateDirectory($logs)
$VersionDir=$Root;$node='node-fixture';$script:ue='UE-fixture'
function Q([string]$Text){return '"'+$Text+'"'}
function Get-NrInstallDirectory {return $Root}
function Get-MicrosoftVsTool($Name){return (Join-Path $Root ('Installer/'+$Name))}
function Get-Process {if($script:busyInstance){return 'devenv'}}
function Show-NrSdkChoice([string]$Label){$script:seenLabel=$Label;return $script:routeFixture}
function Set-NrSdkProgress([string]$Message){}
function Start-Sleep {}
function Run-Tool([string]$Bin,[string[]]$Argv,[string]$Label){
 if($Bin -match 'vswhere.exe$'){
  if($script:noVs){throw 'VS detection unavailable'}
  return (ConvertTo-Json -InputObject @(@{installationPath=$Root;isComplete=$true;isRebootRequired=$script:pending;displayName='Visual Studio Community 2022'}) -Compress)
 }
 if($Argv[1] -eq 'netfx-probe'){
  $script:probes++
  $found=$script:probes -ge $script:foundAt
  if($script:unavailable){return '{"status":"probe-unavailable"}'}
  if($found){return '{"status":"found"}'}
  return '{"status":"not-detected"}'
 }
 $script:calls++
 if($script:alwaysFail -or $script:calls -eq 1){throw 'NIGHTRELAY_NETFXSDK_MISSING / SwarmInterface'}
 return '{"output":"fixture"}'
}
function Start-Process($FilePath,$ArgumentList,$WorkingDirectory,$Verb,[switch]$PassThru,$ErrorAction){
 if($Verb -ne 'RunAs' -or !$PassThru -or $WorkingDirectory -ne $Root){throw 'Bad elevation or current directory'}
 $script:callsToInstaller++
 $script:argsUsed=$ArgumentList
 $script:pathUsed=$FilePath
 if($script:denyElevation){throw [ComponentModel.Win32Exception]::new(1223)}
 $p=[pscustomobject]@{Handle=42;HasExited=$true;ExitCode=$script:installerExit}
 $p|Add-Member ScriptMethod WaitForExit {}
 $p|Add-Member ScriptMethod Dispose {}
 return $p
}
function Reset-Fixture {
 $script:foundAt=2;$script:probes=0;$script:calls=0;$script:callsToInstaller=0
 $script:routeFixture='VisualStudio';$script:installerExit=0
 $script:alwaysFail=$false;$script:noVs=$false;$script:busyInstance=$false
 $script:denyElevation=$false;$script:pending=$false;$script:unavailable=$false
 $script:packDownloads=0;$script:packVerified=0;$script:packRejected=$false
 $script:seenLabel='';$script:argsUsed='';$script:pathUsed=''
}
function Run-Fixture {Invoke-UE 'launch' 'windows'}
try{
 # Verify actual validation logic separately from the mocked install operation.
 $testFile=Join-Path $Root 'fixture.exe'
 [IO.File]::WriteAllText($testFile,'not the real pack')
 Expect-Stop {Test-NrDeveloperPack $testFile} 'サイズ'
 $stream=[IO.File]::OpenWrite($testFile)
 try{$stream.SetLength(147605328)}finally{$stream.Dispose()}
 Expect-Stop {Test-NrDeveloperPack $testFile} 'SHA-256'
 function Get-FileHash {return [pscustomobject]@{Hash='b37882cda5610b291b2a984e4c2270f67a448f79d6b1f78337736c95b35c5a7f'}}
 function Get-AuthenticodeSignature {return [pscustomobject]@{Status=$script:trust;SignerCertificate=[pscustomobject]@{Subject=$script:subject}}}
 $script:trust='NotTrusted';$script:subject='CN=Microsoft Corporation'
 Expect-Stop {Test-NrDeveloperPack $testFile} '署名'
 $script:trust='Valid';$script:subject='CN=Not Microsoft Corporation'
 Expect-Stop {Test-NrDeveloperPack $testFile} '署名'
 $script:subject='CN=Microsoft Corporation, O=Microsoft Corporation'
 Test-NrDeveloperPack $testFile
 'PASS wrong size, wrong SHA-256, untrusted or unrelated signer rejected; trusted fixture accepted'
 function Receive-NrDeveloperPack([string]$Destination){$script:packDownloads++;[IO.File]::WriteAllText($Destination,'fixture')}
 function Test-NrDeveloperPack([string]$File){$script:packVerified++;if($script:packRejected){throw 'SHA-256 fixture rejection'}}
 Reset-Fixture
 $r=Run-Fixture
 Assert-Case ($r.output -eq 'fixture' -and $script:callsToInstaller -eq 1 -and $script:calls -eq 2 -and $script:probes -eq 2) 'VS verified one retry'
 Assert-Case ($script:pathUsed -match 'setup.exe$' -and $script:seenLabel -match 'Community 2022') 'existing instance selection'
 Assert-Case ($script:argsUsed -eq ('modify --installPath "'+$Root+'" --add Microsoft.Net.Component.4.8.SDK --add Microsoft.Net.Component.4.8.TargetingPack --passive --norestart')) 'component list, no bootstrapper-only flag'
 'PASS modify targets the existing C++ instance and explicitly uses a separate working directory'
 Reset-Fixture
 $script:installerExit=-2146233029;$script:foundAt=99
 Expect-Stop {Run-Fixture} '0x8013153B'
 Assert-Case ($script:callsToInstaller -eq 1 -and $script:packDownloads -eq 0 -and $script:calls -eq 1 -and $script:probes -eq 2) 'reported cancellation never installs alternative without a new choice'
 $audit=Get-NrLatestDiagnostics $logs 'fixture' 'state'
 Assert-Case ($audit -match 'hex=0x8013153B reason=cancelled' -and $audit -match 'check=1 status=not-detected') 'latest diagnostic contains checked exit and observation'
 Assert-Case ($audit -notmatch 'USERPROFILE|installationPath|instanceId') 'trace does not copy VS private paths'
 'PASS reported signed exit and latest diagnosis with no silent fallback'
 Reset-Fixture
 $script:routeFixture='DeveloperPack';$script:foundAt=4;$script:noVs=$true
 $r=Run-Fixture
 Assert-Case ($r.output -eq 'fixture' -and $script:calls -eq 2 -and $script:callsToInstaller -eq 1 -and $script:probes -eq 4) 'late registration'
 Assert-Case ($script:packDownloads -eq 1 -and $script:packVerified -eq 1 -and $script:pathUsed -match 'NDP48-DevPack-ENU.exe$' -and $script:argsUsed -eq '/norestart' -and !(Test-Path -LiteralPath $script:pathUsed)) 'interactive standalone with verification and temporary-file cleanup'
 'PASS standalone developer pack, no VS bootstrap, delayed SDK verification, one retry'
 Reset-Fixture
 $script:routeFixture='DeveloperPack';$script:packRejected=$true
 Expect-Stop {Run-Fixture} 'SHA-256'
 Assert-Case ($script:callsToInstaller -eq 0 -and $script:calls -eq 1) 'rejected pack not executed'
 Reset-Fixture
 $script:routeFixture='Cancel'
 Expect-Stop {Run-Fixture} 'NIGHTRELAY_NETFXSDK_MISSING'
 Assert-Case ($script:packDownloads -eq 0 -and $script:callsToInstaller -eq 0 -and $script:calls -eq 1) 'cancel before download'
 Reset-Fixture
 function Assert-Closed {}
 function Check-Current {}
 function Ensure-Engine {}
 function Prepare-LaunchDependencies {}
 $script:foundAt=99;$script:installerExit=-2146233029
 Expect-Stop {Invoke-SelectedBuilds @('windows','android')} '0x8013153B'
 Assert-Case ($script:calls -eq 1 -and $script:callsToInstaller -eq 1) 'one interrupted SDK request stops all dependent host targets'
 'PASS multi-target SDK interruption does not re-open the installer for the next OS'
 Reset-Fixture
 $script:denyElevation=$true
 Expect-Stop {Run-Fixture} '0x000004C7'
 Assert-Case ($script:calls -eq 1 -and $script:callsToInstaller -eq 1) 'UAC denial'
 Reset-Fixture
 $script:busyInstance=$true
 Expect-Stop {Run-Fixture} '閉じて'
 Assert-Case ($script:callsToInstaller -eq 0) 'VS in use'
 Reset-Fixture
 $script:pending=$true
 Expect-Stop {Run-Fixture} '再起動'
 Assert-Case ($script:callsToInstaller -eq 0) 'VS pending reboot'
 Reset-Fixture
 $script:unavailable=$true
 Expect-Stop {Run-Fixture} '自動追加'
 Assert-Case ($script:callsToInstaller -eq 0) 'unknown registry status'
 Reset-Fixture
 $script:foundAt=1
 $r=Run-Fixture
 Assert-Case ($r.output -eq 'fixture' -and $script:callsToInstaller -eq 0 -and $script:probes -eq 1) 'external completed install'
 Reset-Fixture
 $script:foundAt=99
 Expect-Stop {Run-Fixture} '登録先'
 Assert-Case ($script:calls -eq 1 -and $script:callsToInstaller -eq 1 -and $script:probes -eq 7) 'zero exit does not bypass missing SDK'
 Reset-Fixture
 $script:alwaysFail=$true
 Expect-Stop {Run-Fixture} 'NIGHTRELAY_NETFXSDK_MISSING'
 Assert-Case ($script:calls -eq 2 -and $script:callsToInstaller -eq 1) 'no repair loop'
 Reset-Fixture
 $script:installerExit=$null
 Expect-Stop {Run-Fixture} '終了コード'
 Assert-Case ($script:calls -eq 1 -and $script:callsToInstaller -eq 1) 'no false success on unknown process exit'
 'PASS validation failure, user choice, UAC, busy or pending VS, probe failure, absent SDK, bounded retries and null code'
 foreach($pair in @(@(3010,'reboot'),@(1641,'reboot'),@(1001,'busy'),@(1003,'busy'),@(1618,'busy'),@(8006,'busy'),@(1602,'cancelled'),@(5004,'cancelled'),@(-2147023673,'cancelled'),@(740,'permission'),@(1638,'existing'),@(1603,'failed'))){
  Reset-Fixture
  $script:installerExit=[int]$pair[0]
  Assert-Case ((Get-NrSdkResult $script:installerExit).Reason -eq $pair[1]) ('result '+$pair[0])
  Expect-Stop {Run-Fixture} ('\b'+$pair[0]+'\)|'+[regex]::Escape([string]$pair[0]))
  Assert-Case ($script:callsToInstaller -eq 1 -and $script:calls -eq 1) ('no automatic retry '+$pair[0])
 }
 'PASS restart, busy, cancellation, permission, already-installed and unexpected exits all stop safely'
}finally{
 [IO.Directory]::Delete($Root,$true)
}
