param([switch]$Play)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Windows.Forms
try {
 $root=$PSScriptRoot
 $node=Join-Path $root 'SDK\node\node.exe'
 if (!(Test-Path -LiteralPath $node)) { throw 'Node.js missing. Run Install-NightRelay.cmd again.' }
 $a=Get-Content -LiteralPath (Join-Path $root 'active.json') -Raw | ConvertFrom-Json
 if ($a.id -cnotmatch '^[a-f0-9]{64}$') { throw 'Invalid active.json' }
 $dir=Join-Path $root ('History\Versions\'+$a.id)
 & (Join-Path $dir 'manager\ManagerUI.ps1') -Root $root -VersionDir $dir -Play:$Play
} catch { [void][Windows.Forms.MessageBox]::Show($_.Exception.Message,'Night Relay'); exit 1 }
