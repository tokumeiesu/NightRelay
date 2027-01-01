# Windows PowerShell 5.1 / PowerShell 7. No Start-Process -PassThru exit-code race.
function Quote-NrArgument([AllowEmptyString()][string]$Value) {
 # Windows CRT quoting: double backslashes before a quote or the closing quote.
 $v=[regex]::Replace($Value,'(\\*)"','$1$1\"')
 $v=[regex]::Replace($v,'(\\+)$','$1$1')
 return '"'+$v+'"'
}
function Invoke-NrTool {
 param([Parameter(Mandatory=$true)][string]$Exe,[string[]]$Arguments,[string]$Label,[string]$WorkingDirectory,[string]$LogDirectory,[scriptblock]$Pump)
 [void][IO.Directory]::CreateDirectory($LogDirectory)
 $tag=(Get-Date -Format yyyyMMdd-HHmmss)+'-'+[guid]::NewGuid().ToString('N').Substring(0,8)
 $out=Join-Path $LogDirectory "$tag.out.log"; $err=Join-Path $LogDirectory "$tag.err.log"; $info=Join-Path $LogDirectory "$tag.command.log"
 $utf8=New-Object Text.UTF8Encoding($false)
 $psi=New-Object Diagnostics.ProcessStartInfo
 $psi.FileName=$Exe; $psi.Arguments=(($Arguments|ForEach-Object {Quote-NrArgument $_}) -join ' ');$psi.WorkingDirectory=$WorkingDirectory
 $psi.UseShellExecute=$false;$psi.CreateNoWindow=$true;$psi.RedirectStandardOutput=$true;$psi.RedirectStandardError=$true
 $psi.StandardOutputEncoding=$utf8;$psi.StandardErrorEncoding=$utf8
 $p=New-Object Diagnostics.Process;$p.StartInfo=$psi
 $text='';$errors='';$code=$null;$failure=''
 try {
  if(!$p.Start()){throw 'Process did not start'}
  # Keep the same process handle alive until its exit code has been captured.
  $handle=$p.Handle
  # Drain both pipes concurrently in bounded chunks; logs exist while the job runs.
  $ob=New-Object char[] 4096;$eb=New-Object char[] 4096
  $ot=$p.StandardOutput.ReadAsync($ob,0,$ob.Length);$et=$p.StandardError.ReadAsync($eb,0,$eb.Length)
  $os=New-Object Text.StringBuilder;$es=New-Object Text.StringBuilder
  [IO.File]::WriteAllText($out,'',$utf8);[IO.File]::WriteAllText($err,'',$utf8)
  [IO.File]::WriteAllText($info,"Label: $Label`r`nTime: $(Get-Date -Format o)`r`nExecutable: $Exe`r`nArguments: $($psi.Arguments)`r`nState: running`r`n",$utf8)
  while($null -ne $ot -or $null -ne $et -or !$p.HasExited){
   if($null -ne $ot -and $ot.IsCompleted){$n=$ot.GetAwaiter().GetResult();if($n -eq 0){$ot=$null}else{$chunk=[string]::new($ob,0,$n);[void]$os.Append($chunk);[IO.File]::AppendAllText($out,$chunk,$utf8);$ot=$p.StandardOutput.ReadAsync($ob,0,$ob.Length)}}
   if($null -ne $et -and $et.IsCompleted){$n=$et.GetAwaiter().GetResult();if($n -eq 0){$et=$null}else{$chunk=[string]::new($eb,0,$n);[void]$es.Append($chunk);[IO.File]::AppendAllText($err,$chunk,$utf8);$et=$p.StandardError.ReadAsync($eb,0,$eb.Length)}}
   if($Pump){& $Pump | Out-Null};Start-Sleep -Milliseconds 80
  }
  $p.WaitForExit();$code=$p.ExitCode;$text=$os.ToString();$errors=$es.ToString()
  if($null -eq $code){throw 'Process exit code unavailable'}
 }catch{$failure=($_|Out-String)+"`r`n"+$_.ScriptStackTrace}finally{
  $p.Dispose()
  [IO.File]::WriteAllText($out,[string]$text,$utf8)
  [IO.File]::WriteAllText($err,([string]$errors+$(if($failure){"`r`n"+$failure})),$utf8)
  [IO.File]::WriteAllText($info,("Label: $Label`r`nTime: $(Get-Date -Format o)`r`nExecutable: $Exe`r`nArguments: $($psi.Arguments)`r`nWorking directory: $WorkingDirectory`r`nExit code: $(if($null -eq $code){'unavailable'}else{$code})`r`nSTDOUT: $out`r`nSTDERR: $err`r`n"),$utf8)
 }
 if($failure -or $null -eq $code -or $code -ne 0 -or ($Label -like 'Godot import*' -and $errors -match 'SCRIPT ERROR|Parse Error|Failed to load script')){
  throw "$Label failed (exit code: $(if($null -eq $code){'unavailable'}else{$code})).`r`n$failure`r`n--- STDOUT ---`r`n$text`r`n--- STDERR ---`r`n$errors`r`n--- Logs ---`r`n$info`r`n$out`r`n$err"
 }
 return $text
}
function Save-NrFailure([string]$LogDirectory,[string]$Label,[System.Management.Automation.ErrorRecord]$Record){
 $path=Join-Path $LogDirectory ((Get-Date -Format yyyyMMdd-HHmmss)+'-'+[guid]::NewGuid().ToString('N').Substring(0,8)+'.error.log')
 $text="Time: $(Get-Date -Format o)`r`nOperation: $Label`r`n$($Record.Exception.ToString())`r`n$($Record|Out-String)`r`n$($Record.ScriptStackTrace)"
 try{[void][IO.Directory]::CreateDirectory($LogDirectory);[IO.File]::WriteAllText($path,$text,(New-Object Text.UTF8Encoding($false)));return "$text`r`nLog: $path"}catch{return "$text`r`nLog write failed: $($_.Exception.Message)"}
}
function Get-NrAllLogs([string]$LogDirectory,[string]$CurrentText){
 $sb=New-Object Text.StringBuilder
 [void]$sb.AppendLine('=== Night Relay diagnostics ===');[void]$sb.AppendLine((Get-Date -Format o));[void]$sb.AppendLine('=== Current manager display ===');[void]$sb.AppendLine($CurrentText)
 foreach($file in @(Get-ChildItem -LiteralPath $LogDirectory -File -Filter '*.log' -ErrorAction SilentlyContinue|Sort-Object Name)){
  [void]$sb.AppendLine("`r`n=== $($file.Name) ===")
  try{[void]$sb.AppendLine([IO.File]::ReadAllText($file.FullName))}catch{[void]$sb.AppendLine("[Read failed: $($_.Exception.Message)]")}
 }
 return $sb.ToString()
}

function Read-NrLogTail([string]$Path){
 $tail='';$stream=$null
 try{
  if(Test-Path -LiteralPath $Path -PathType Leaf){
   $stream=[IO.File]::Open($Path,[IO.FileMode]::Open,[IO.FileAccess]::Read,([IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete))
   $count=[int][Math]::Min($stream.Length,131072);[void]$stream.Seek(-$count,[IO.SeekOrigin]::End)
   $bytes=New-Object byte[] $count;$read=0
   while($read -lt $count){$n=$stream.Read($bytes,$read,$count-$read);if($n -le 0){break};$read+=$n}
   $tail=[Text.Encoding]::UTF8.GetString($bytes,0,$read)
  }
 }catch{}finally{if($null -ne $stream){$stream.Dispose()}}
 return $tail
}

# The full-log action remains unchanged. Use this bounded Night Relay-only
# bundle for a bug report, without reading every earlier copy or build.
function Get-NrLatestDiagnostics([string]$LogDirectory,[string]$Version,[string]$CurrentText){
 $sb=New-Object Text.StringBuilder
 [void]$sb.AppendLine("=== NIGHT RELAY $Version diagnostics ===")
 [void]$sb.AppendLine((Get-Date -Format o))
 if($CurrentText){
  [void]$sb.AppendLine('=== Manager state ===')
  [void]$sb.AppendLine($CurrentText.Substring([Math]::Max(0,$CurrentText.Length-12000)))
 }
 $recent=@(Get-ChildItem -LiteralPath $LogDirectory -File -Filter '*.log' -ErrorAction SilentlyContinue|
  Sort-Object LastWriteTimeUtc -Descending)
 foreach($rule in @('^NetFx-[0-9]{8}-[0-9]{6}-[a-f0-9]{8}\.log$','^UE-(windows|linux|android|macos|ios)-[0-9]+\.log$','^game-[0-9]{8}-[0-9]{6}-[0-9a-f]+\.log$','\.error\.log$')){
  $f=$recent|Where-Object {$_.Name -match $rule -and !(($_.Attributes -band [IO.FileAttributes]::ReparsePoint))}|Select-Object -First 1
  if(!$f){continue}
  [void]$sb.AppendLine("=== $($f.Name) / $($f.LastWriteTime.ToString('o')) / tail up to 128 KiB ===")
  [void]$sb.AppendLine((Read-NrLogTail $f.FullName))
 }
 return $sb.ToString()
}

# Inspect only the current launch log; never infer runtime success from UAT.
function Get-NrRuntimeLogState([string]$Path){
 $tail=Read-NrLogTail $Path
 $fatal=$tail -match '(?im)LogWindows:\s*Error:\s*(?:Fatal error!|Unhandled Exception:|=== Critical error: ===)|Assertion failed:|LowLevelFatalError'
 $ready=$tail -match 'NightRelay runtime first tick'
 return [pscustomobject]@{Fatal=$fatal;FirstTick=$ready;Tail=(($tail -split '\r?\n' | Select-Object -Last 45) -join "`r`n")}
}
