# Run on Windows with the bundled Node executable. No game or network required.
param([Parameter(Mandatory=$true)][string]$Node)
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'ProcessRunner.ps1')
$dir=Join-Path ([IO.Path]::GetTempPath()) ('Night Relay test '+[guid]::NewGuid())
[void][IO.Directory]::CreateDirectory($dir)
try {
 $js=Join-Path $dir 'child.mjs'
 [IO.File]::WriteAllText($js,'console.log(JSON.stringify(process.argv.slice(2)));console.error("stderr-"+String.fromCodePoint(0x65e5));process.exitCode=Number(process.argv[2]);')
 $argsToTest=@('0','space path','trailing\','embedded"quote','','日本語')
 $out=Invoke-NrTool -Exe $Node -Arguments (@($js)+$argsToTest) -Label 'success' -WorkingDirectory $dir -LogDirectory $dir
 $actual=@($out|ConvertFrom-Json)
 if($actual.Count -ne $argsToTest.Count){throw 'Argument count mismatch'}
 for($i=0;$i -lt $actual.Count;$i++){if($actual[$i] -cne $argsToTest[$i]){throw "Argument mismatch at $i"}}
 for($i=0;$i -lt 10;$i++){[void](Invoke-NrTool -Exe $Node -Arguments @($js,'0') -Label 'fast child' -WorkingDirectory $dir -LogDirectory $dir)}
 $caught=$false
 try{[void](Invoke-NrTool -Exe $Node -Arguments @($js,'7') -Label 'failure' -WorkingDirectory $dir -LogDirectory $dir)}catch{if($_.Exception.Message -notmatch 'exit code: 7' -or $_.Exception.Message -notmatch 'STDOUT' -or $_.Exception.Message -notmatch 'stderr-'){throw};$caught=$true}
 if(!$caught){throw 'Nonzero exit code not detected'}
 # Live log regression: verify both output and pump before the child exits.
 $live=Join-Path $dir 'live';[void][IO.Directory]::CreateDirectory($live)
 $livejs=Join-Path $dir 'live.mjs';[IO.File]::WriteAllText($livejs,'console.log("live-start");console.error("live-stderr");setTimeout(()=>console.log("live-end"),1800);')
 $seen=@{Out=$false;Err=$false}
 $null=Invoke-NrTool -Exe $Node -Arguments @($livejs) -Label 'live logging' -WorkingDirectory $dir -LogDirectory $live -Pump {foreach($f in @(Get-ChildItem -LiteralPath $live -Filter '*.log')){try{$v=[IO.File]::ReadAllText($f.FullName);if($f.Name -like '*.out.log' -and $v -match 'live-start' -and $v -notmatch 'live-end'){$seen.Out=$true};if($f.Name -like '*.err.log' -and $v -match 'live-stderr'){$seen.Err=$true}}catch{}}}
 if(!$seen.Out -or !$seen.Err){throw 'Live process logs were not visible before exit'}
 $all=Get-NrAllLogs $dir 'current-display';if($all -notmatch 'current-display' -or $all -notmatch 'Exit code: 7' -or $all -notmatch 'stderr-'){throw 'Full log collection missing data'}
 $runtimeLog=Join-Path $dir 'game.log'
 $missing=Get-NrRuntimeLogState $runtimeLog;if($missing.Fatal -or $missing.FirstTick){throw 'Missing log is not a successful runtime'}
 [IO.File]::WriteAllText($runtimeLog,'BUILD SUCCESSFUL');$buildOnly=Get-NrRuntimeLogState $runtimeLog;if($buildOnly.FirstTick){throw 'Build success is not game startup'}
 [IO.File]::AppendAllText($runtimeLog,"`nNightRelay runtime first tick");$started=Get-NrRuntimeLogState $runtimeLog;if(!$started.FirstTick -or $started.Fatal){throw 'First tick not recognized'}
 [IO.File]::AppendAllText($runtimeLog,"`nLogWindows: Error: Unhandled Exception: EXCEPTION_ACCESS_VIOLATION reading address 0x0000000000000034");$crash=Get-NrRuntimeLogState $runtimeLog;if(!$crash.Fatal){throw 'Runtime crash not recognized'}
 Write-Output 'PASS Windows process exit code / argument quoting / UTF-8 / complete logs'
}finally{Remove-Item -LiteralPath $dir -Recurse -Force}
