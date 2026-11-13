param(
 [Parameter(Mandatory=$true)][string]$ReferenceDirectory,
 [string]$BuildDirectory='build\win-interop',
 [string]$CalculatorsDirectory=''
)
$ErrorActionPreference='Stop'
# V41 forwards startup requests to an existing instance. Never touch that instance.
if(Get-Process -Name V41 -ErrorAction SilentlyContinue){throw 'Close the existing V41 instance before this optional test'}
$source=Split-Path $PSScriptRoot -Parent
if(!$CalculatorsDirectory){$CalculatorsDirectory=Join-Path $source 'build\all-calculators'}
$work=Join-Path $env:TEMP ('Nonpareil-RAMBOX-reference-'+[Guid]::NewGuid().ToString('N'))
$p=$null
Add-Type @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public class NPRamboxReference {
 delegate bool Callback(IntPtr h,IntPtr l);
 [DllImport("user32.dll")] static extern bool EnumWindows(Callback cb,IntPtr l);
 [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h,out uint id);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h,StringBuilder s,int n);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr h,StringBuilder s,int n);
 [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr h,Callback cb,IntPtr l);
 [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll")] public static extern bool EnableWindow(IntPtr h,bool enabled);
 [DllImport("user32.dll")] static extern IntPtr SendMessageTimeout(IntPtr h,uint msg,IntPtr w,IntPtr l,uint flags,uint timeout,out IntPtr result);
 public static bool Save(IntPtr h){IntPtr result;return SendMessageTimeout(h,0x111,(IntPtr)0xE103,IntPtr.Zero,2,10000,out result)!=IntPtr.Zero;}
 public static string DialogText(int pid){var result=new StringBuilder();EnumWindows((h,l)=>{uint p;GetWindowThreadProcessId(h,out p);if(p==pid&&IsWindowVisible(h)){EnumChildWindows(h,(c,x)=>{var b=new StringBuilder(2048);GetWindowText(c,b,2048);if(b.Length>0)result.AppendLine(b.ToString());return true;},IntPtr.Zero);}return true;},IntPtr.Zero);return result.ToString();}
 public static bool Modal(int pid){bool found=false;EnumWindows((h,l)=>{uint p;GetWindowThreadProcessId(h,out p);var b=new StringBuilder(256);GetClassName(h,b,256);if(p==pid&&IsWindowVisible(h)&&b.ToString()=="#32770"){found=true;return false;}return true;},IntPtr.Zero);return found;}
}
'@
try {
 Copy-Item $ReferenceDirectory $work -Recurse
 if(!(Test-Path "$work\V41.exe")){throw 'ReferenceDirectory must contain extracted V41 and runtime files'}
 Copy-Item "$source\$BuildDirectory\np-rambox-interop.exe" $work
 Copy-Item $CalculatorsDirectory "$work\all-calculators" -Recurse
 foreach($version in @('I','II')) {
  $case=Join-Path $work "case-$version"
  New-Item -ItemType Directory $case|Out-Null
  $module="$work\MOD\WWrambox$version.mod"
  if(!(Test-Path $module)){throw "Missing reference module $module"}
  Push-Location $case
  try {
   # V41 resolves MOD sidecars relative to its executable, not the LOD.
   $lod="$work\interop-$version.lod";$skin="$work\all-calculators\41cv\41cv.kml"
   & "$work\np-rambox-interop.exe" $skin export $version $lod $module
   if($LASTEXITCODE-ne0){throw "RAMBOX $version fixture export failed"}
   & "$work\np-rambox-interop.exe" $skin verify $version $lod $module
   if($LASTEXITCODE-ne0){throw "RAMBOX $version native baseline failed"}
   if(Get-Process -Name V41 -ErrorAction SilentlyContinue){throw 'An existing V41 instance appeared; refusing reference launch'}
   $p=Start-Process "$work\V41.exe" -ArgumentList ('"'+$lod+'"') -WorkingDirectory $work -WindowStyle Minimized -PassThru
   if(!$p.WaitForInputIdle(10000)){throw 'Reference did not become idle'}
   Start-Sleep -Milliseconds 500
   $p.Refresh()
   if($p.HasExited-or!$p.MainWindowHandle-or[NPRamboxReference]::Modal($p.Id)){throw ("Reference load failed or opened a modal dialog: "+[NPRamboxReference]::DialogText($p.Id))}
   [NPRamboxReference]::EnableWindow($p.MainWindowHandle,$false)|Out-Null
   if(![NPRamboxReference]::Save($p.MainWindowHandle)){throw 'Reference save command timed out'}
   $deadline=[DateTime]::UtcNow.AddSeconds(10)
   do {
    Start-Sleep -Milliseconds 100
    $saved=(Get-Content $lod -Raw)-match ';CPU A Register'
    if([NPRamboxReference]::Modal($p.Id)){throw 'Reference save opened a modal dialog'}
   } until($saved-or[DateTime]::UtcNow-ge$deadline-or$p.HasExited)
   if(!$saved){throw 'Reference did not resave the LOD'}
   Stop-Process -Id $p.Id -Force;$p.WaitForExit();$p.Dispose();$p=$null
   & "$work\np-rambox-interop.exe" $skin verify $version $lod $module
   if($LASTEXITCODE-ne0){throw "RAMBOX $version actual V41 snapshot verification failed"}
   Write-Output "PASS actual V41 RAMBOX ${version}: real MOD metadata, visible/hidden writable words, latch3, overlays8/9, uncovered bank selection"
  } finally {Pop-Location;if($p-and!$p.HasExited){Stop-Process -Id $p.Id -Force;$p.WaitForExit()};if($p){$p.Dispose();$p=$null}}
 }
} finally {if($p-and!$p.HasExited){Stop-Process -Id $p.Id -Force};if(Test-Path $work){Remove-Item $work -Recurse -Force}}
