param(
  [Parameter(Mandatory=$true)][string]$ReferenceDirectory,
  [string]$BuildDirectory='build\win64-small',
  [string]$Model='41cv'
)
$ErrorActionPreference='Stop'
if($Model -notin @('41c','41cv','41cx')) { throw 'Select 41c, 41cv or 41cx' }
# Never let V41 single-instance forwarding send test commands to an existing app.
if(Get-Process -Name V41 -ErrorAction SilentlyContinue) { throw 'Close the existing V41 instance before running this optional reference test' }
$source=Split-Path $PSScriptRoot -Parent
$work=Join-Path $env:TEMP ('Nonpareil-V41-reference-'+[Guid]::NewGuid().ToString('N'))
Copy-Item $ReferenceDirectory $work -Recurse
if(!(Test-Path "$work\V41.exe")) { throw 'ReferenceDirectory must contain the extracted V41 executable and its required runtime files' }
Copy-Item "$source\$BuildDirectory\np-lod-test.exe" $work
Copy-Item "$source\build\all-calculators" $work -Recurse
Add-Type @'
using System;
using System.Runtime.InteropServices;
public class NPV41Reference {
 [DllImport("user32.dll")] public static extern bool EnableWindow(IntPtr h,bool enable);
 [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
}
'@
$p=$null
Push-Location $work
try {
 & "$work\np-lod-test.exe" "$work\all-calculators\$Model\$Model.kml" "$work\interop.lod"
 if($LASTEXITCODE -ne 0) { throw 'Native LOD fixture generation failed' }
 $before=Get-Content "$work\interop.lod" -Raw
 if($before -notmatch '\$MODULE interop-qrom-[0-9A-F]+(?:\r?\n|$)'){throw 'Native export omitted the writable MOD2 sidecar'}
 $p=Start-Process "$work\V41.exe" -ArgumentList ('"'+$work+'\interop.lod"') -WorkingDirectory $work -WindowStyle Minimized -PassThru
 if(!$p.WaitForInputIdle(10000)) { throw 'Reference application did not become idle' }
 $p.Refresh()
 if($p.HasExited -or !$p.MainWindowHandle) { throw 'Reference application did not open (check its application-local runtime)' }
 # Isolate the test from keyboard/mouse input while the user keeps working.
 [NPV41Reference]::EnableWindow($p.MainWindowHandle,$false)|Out-Null
 Start-Sleep -Milliseconds 500
 [NPV41Reference]::SendMessage($p.MainWindowHandle,0x111,[IntPtr]0xE103,[IntPtr]0)|Out-Null
 $snapshot=Get-Content "$work\interop.lod" -Raw
 if($snapshot -notmatch ';CPU A Register') { throw 'Reference did not resave the snapshot' }
 & "$work\np-lod-test.exe" "$work\all-calculators\$Model\$Model.kml" "$work\new.lod" "$work\interop.lod"
 if($LASTEXITCODE -ne 0) { throw 'Reference snapshot failed native QROM/program/RPN continuation checks' }
 Write-Output "PASS V41 ${Model}: QROM 8100=2AB preserved; native 5 -> reference save -> native +2 = 7"
} finally {
 # Avoid normal exit persisting this test session as the user preference.
 if($p -and !$p.HasExited) { Stop-Process -Id $p.Id -Force }
 Pop-Location
 Remove-Item $work -Recurse -Force
}
