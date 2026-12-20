# Desktop regression/benchmark. Saves and restores Klats settings and the running EXE.
# The native fixture preserves the clipboard. Do not type or switch windows during the run.
param(
 [string]$BuildDir = (Join-Path $PSScriptRoot '..\..\build\release'),
 [string]$BaselineExe,
 [switch]$Benchmark,
 [switch]$Browser
)
$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = New-Object Text.UTF8Encoding($false)
$BuildDir = (Resolve-Path -LiteralPath $BuildDir).Path
$smoke = Join-Path $BuildDir 'klats_smoke.exe'
function Stop-Klats {
 & $smoke --close-app
 if($LASTEXITCODE -ne 0) { throw 'Klats did not close gracefully' }
}
$oldPath = & $smoke --running-path
if($LASTEXITCODE -ne 0) { throw 'Could not identify the running Klats' }
$runPath = 'Software\Microsoft\Windows\CurrentVersion\Run'
$runKey = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey($runPath)
$hadAutostart = $runKey -and ($runKey.GetValueNames() -contains 'Klats')
$autostart = if($hadAutostart) { $runKey.GetValue('Klats',$null,[Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames) } else { $null }
$autostartKind = if($hadAutostart) { $runKey.GetValueKind('Klats') } else { $null }
if($runKey) { $runKey.Close() }
$originalKey = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey('Software\Klats')
$backup = @{}
if ($originalKey) {
 foreach($name in $originalKey.GetValueNames()) { $backup[$name] = [pscustomobject]@{Value=$originalKey.GetValue($name,$null,[Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames);Kind=$originalKey.GetValueKind($name)} }
 $originalKey.Close()
}
try {
 Stop-Klats
 $testKey = [Microsoft.Win32.Registry]::CurrentUser.CreateSubKey('Software\Klats')
 $testKey.SetValue('OnboardingCompleted',1,[Microsoft.Win32.RegistryValueKind]::DWord)
 $testKey.SetValue('CheckForUpdates',0,[Microsoft.Win32.RegistryValueKind]::DWord)
 $testKey.SetValue('SwitchLayoutAfterConversion',1,[Microsoft.Win32.RegistryValueKind]::DWord)
 foreach($name in @('LayoutPair','LayoutHotkey','CaseHotkey','LastWordHotkey','CaseMode','CopyKeys')) {$testKey.DeleteValue($name,$false)}
 $testKey.Close()
 $variants = if($BaselineExe) { @('baseline','release') } else { @('release') }
 foreach($variant in $variants) {
  $exe = if($variant -eq 'baseline') { (Resolve-Path -LiteralPath $BaselineExe).Path } else { Join-Path $BuildDir 'Klats.exe' }
  $app = Start-Process -FilePath $exe -WindowStyle Hidden -PassThru
  Start-Sleep -Milliseconds 1000
  if($app.HasExited) { throw "The $variant EXE did not stay running" }
  Write-Output "started $variant PID=$($app.Id)"
  $mode = if($Benchmark) { if($variant -eq 'baseline') {'--benchmark-baseline'} else {'--benchmark'} } else { if($variant -eq 'baseline') {'--baseline'} else {'--current'} }
  if($Browser) {
   & node (Join-Path $PSScriptRoot 'browser.mjs') $BuildDir *> (Join-Path $BuildDir "$variant-browser.log")
  } else {
   & $smoke $mode *> (Join-Path $BuildDir "$variant-$($mode.TrimStart('-')).log")
  }
  $result = $LASTEXITCODE
  if($Browser) {
   Start-Sleep -Milliseconds 1500
   $app.Refresh()
   Write-Output "MEM browser idle ws=$($app.WorkingSet64) private=$($app.PrivateMemorySize64)"
  }
  if($result -ne 0) { $testFailed = $true }
  Write-Output "$variant smoke exit=$result"
  $log = if($Browser) { Join-Path $BuildDir "$variant-browser.log" } else { Join-Path $BuildDir "$variant-$($mode.TrimStart('-')).log" }
  Get-Content $log | Where-Object { $_ -match '^MEM|FAIL|ERROR|failed' }
  Stop-Klats
 }
} finally {
 try { Stop-Klats } finally {
 $restoreKey = [Microsoft.Win32.Registry]::CurrentUser.CreateSubKey('Software\Klats')
 foreach($name in $restoreKey.GetValueNames()) { $restoreKey.DeleteValue($name,$false) }
 foreach($name in $backup.Keys) { $restoreKey.SetValue($name,$backup[$name].Value,$backup[$name].Kind) }
 $restoreKey.Close()
 if(-not $originalKey) { [Microsoft.Win32.Registry]::CurrentUser.DeleteSubKey('Software\Klats',$false) }
 $runKey = [Microsoft.Win32.Registry]::CurrentUser.CreateSubKey($runPath)
 if($hadAutostart) { $runKey.SetValue('Klats',$autostart,$autostartKind) }
 else { $runKey.DeleteValue('Klats',$false) }
 $runKey.Close()
 if($oldPath) { Start-Process -FilePath $oldPath -WindowStyle Hidden | Out-Null }
 }
}

if($testFailed) { throw "Desktop regression failed; see logs in $BuildDir" }
