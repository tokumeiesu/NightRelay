# PS 5.1/7 platform-neutral smoke; no WinForms, Windows Registry or actual deletion.
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'StorageUI.ps1')
$script:Root=Join-Path ([IO.Path]::GetTempPath()) ('nr-storage-ui-test-'+[guid]::NewGuid().ToString('N'))
$script:logs=Join-Path $Root 'Logs';$script:VersionDir=$Root;$script:node='test-node'
$script:current=[pscustomobject]@{id='a'*64;version='0.3.92'}
$script:invocations=@();$script:blocked=$false
function Check-Current { $script:current }
function Get-NrStorageDownloads { Join-Path $Root 'Downloads' }
function Assert-NrStorageIdle { if($script:blocked){throw 'active process'} }
function Save-NrFailure([string]$directory,[string]$label,$failure) { return $label }
function Run-Tool([string]$exe,[string[]]$argv,[string]$label){
 $script:invocations+=,@($argv)
 return '{"status":"ok"}'
}
function Is-True($ok,[string]$message){if(!$ok){throw $message}}
try{
 $cache=Join-Path $Root 'Releases\UE-0.3.92-windows-test'
 [void][IO.Directory]::CreateDirectory($cache);[void][IO.Directory]::CreateDirectory($logs)
 $output=Join-Path $cache 'NightRelay.exe';[IO.File]::WriteAllBytes($output,[byte[]](0x4d,0x5a))
 $valid=[pscustomobject]@{status='packaged-artifact-present';packageSource=$current.id;version=$current.version;cache=$cache;output=$output;reused=$false}
 $old=[pscustomobject]@{status=$valid.status;packageSource='b'*64;version='0.3.91';cache=$cache;output=$output;reused=$false}
 Is-True ($null -eq (Register-NrStorageBuild $old)) 'older cached source not silent no-op'
 Is-True ($invocations.Count -eq 0) 'old build tried to clean'
 $valid.reused=$true
 Is-True ($null -eq (Register-NrStorageBuild $valid)) 'build reuse should be dry'
 Is-True ($null -ne (Get-NrStorageBuild $current)) 'validated cache was not written'
 Is-True ($invocations.Count -eq 0) 'reused build tried to automatically clean'
 $valid.reused=$false
 $blockResult=$null
 $script:blocked=$true;$blockResult=Register-NrStorageBuild $valid
 Is-True ($blockResult.status -eq 'storage-maintenance-deferred') 'running process did not defer'
 Is-True ($invocations.Count -eq 0) 'process guard allowed deletion'
 $script:blocked=$false
 $fresh=Register-NrStorageBuild $valid; Is-True ($fresh.status -eq 'ok') ('fresh matching build not connected: '+$fresh.reason)
 Is-True ($invocations[0][-1] -eq '--auto') 'automatic cleanup attempted manual scope'
 Is-True ((Invoke-NrStorageApply $valid (Get-NrStorageDownloads) -PlanToken ('c'*64)).status -eq 'ok') 'manual apply not connected'
 Is-True (($invocations[1][-2] -eq '--plan') -and ($invocations[1][-1] -eq ('c'*64))) 'reviewed plan token not transmitted'
 [IO.File]::Delete($output)
 Is-True ($null -eq (Get-NrStorageBuild $current)) 'vanished artifact still validated'
 'PASS Windows Manager storage gate (portable PowerShell fixture; no device writes)'
}finally{Remove-Item -LiteralPath $Root -Force -Recurse -ErrorAction SilentlyContinue}
