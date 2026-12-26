# SPDX-License-Identifier: GPL-2.0-or-later
# Stage beside nonpareil.exe and the prepared41cv/ directory. Own process only.
# Registry hygiene: the whole HKCU\Software\NonpareilPlus key is snapshotted
# here and restored exactly at the end, after this script's own nonpareil.exe /
# np-*.exe processes have exited (tools/windows-runtime/registry_guard.ps1:
# staged beside this script, or found from its place in the repository).
$npGuardScript=@((Join-Path $PSScriptRoot 'registry_guard.ps1'),(Join-Path $PSScriptRoot 'windows-runtime\registry_guard.ps1'),
 (Join-Path $PSScriptRoot '..\tools\windows-runtime\registry_guard.ps1'))|?{Test-Path -LiteralPath $_}|Select-Object -First 1
if(!$npGuardScript){throw 'registry_guard.ps1 not found beside this script or in tools\windows-runtime'}
. $npGuardScript
$npGuardDir=Join-Path ([IO.Path]::GetTempPath()) ('np-registry-guard-'+[guid]::NewGuid().ToString('N'))
$npGuard=Enter-NpRegistryGuard -Directory $npGuardDir
try {
$ErrorActionPreference='Stop'
Set-Location $PSScriptRoot
Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes
Add-Type @'
using System;using System.Text;using System.Collections.Generic;using System.Runtime.InteropServices;
public class RolloverUI {
 [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
 public delegate bool CB(IntPtr h,IntPtr p);
 [DllImport("user32.dll")] static extern bool EnumWindows(CB c,IntPtr p);
 [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr h,CB c,IntPtr p);
 [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h,out uint p);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h,StringBuilder b,int n);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr SendMessage(IntPtr h,uint m,IntPtr w,StringBuilder b);
 [DllImport("user32.dll",CharSet=CharSet.Unicode,EntryPoint="SendMessageW")] public static extern IntPtr SetText(IntPtr h,uint m,IntPtr w,string b);
 [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr h,int id);
 [DllImport("user32.dll")] public static extern IntPtr GetMenu(IntPtr h);
 [DllImport("user32.dll")] public static extern uint GetMenuState(IntPtr h,uint id,uint flags);
 [DllImport("user32.dll")] public static extern IntPtr GetSubMenu(IntPtr h,int pos);
 [DllImport("user32.dll")] public static extern int GetMenuItemCount(IntPtr h);
 [DllImport("user32.dll")] public static extern uint GetMenuItemID(IntPtr h,int pos);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetMenuString(IntPtr h,uint id,StringBuilder b,int n,uint flags);
 // The id of the menu item with this text, in any top-level menu (0: none).
 public static uint MenuId(IntPtr bar,string text){for(int i=0;i<GetMenuItemCount(bar);i++){IntPtr sub=GetSubMenu(bar,i);
  for(int j=0;j<GetMenuItemCount(sub);j++){var b=new StringBuilder(256);GetMenuString(sub,(uint)j,b,b.Capacity,0x400);if(b.ToString()==text)return GetMenuItemID(sub,j);}}return 0;}
 [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h,out RECT r);
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h,out RECT r);
 [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h,IntPtr dc,uint flags);
 public struct RECT{public int L,T,R,B;}
 public static string Text(IntPtr h){var b=new StringBuilder(65536);SendMessage(h,13,(IntPtr)b.Capacity,b);return b.ToString();}
 public static string Class(IntPtr h){var b=new StringBuilder(256);GetClassName(h,b,b.Capacity);return b.ToString();}
 public static IntPtr[] Windows(int pid){var l=new List<IntPtr>();EnumWindows((h,p)=>{uint id;GetWindowThreadProcessId(h,out id);if(id==pid)l.Add(h);return true;},IntPtr.Zero);return l.ToArray();}
 public static IntPtr[] Children(IntPtr parent){var l=new List<IntPtr>();EnumChildWindows(parent,(h,p)=>{l.Add(h);return true;},IntPtr.Zero);return l.ToArray();}
}
'@
[RolloverUI]::SetProcessDPIAware()|Out-Null
function Assert($yes,$message){if(!$yes){throw $message}}
function Command($h,$id){[RolloverUI]::SendMessage($h,273,[IntPtr]$id,[IntPtr]::Zero)|Out-Null}
function Shot($h,$name){$r=New-Object RolloverUI+RECT;[RolloverUI]::GetWindowRect($h,[ref]$r)|Out-Null;$b=New-Object Drawing.Bitmap ($r.R-$r.L),($r.B-$r.T);$g=[Drawing.Graphics]::FromImage($b);$dc=$g.GetHdc();[RolloverUI]::PrintWindow($h,$dc,2)|Out-Null;$g.ReleaseHdc($dc);$g.Dispose();$b.Save((Join-Path $PSScriptRoot $name));$b.Dispose()}

function Down($key,$scan){[RolloverUI]::SendMessage($main,258,[IntPtr]$key,[IntPtr]($scan -shl 16))|Out-Null}
function Up($key,$scan){[RolloverUI]::SendMessage($main,257,[IntPtr]$key,[IntPtr]($scan -shl 16))|Out-Null}
function Tap($key,$scan){Down $key $scan;Start-Sleep -Milliseconds 180;Up $key $scan;Start-Sleep -Milliseconds 400}
# X is read from Tools > RAM and HP-41 Stack: since 2b4d880c (capability
# menus) the decoded RPN stack is that listing (a NonpareilListing tool window
# with an EDIT child), and command 106 opens the Registers editor.
function Value($expected,$label){
 $memory=[RolloverUI]::MenuId([RolloverUI]::GetMenu($main),'RAM and HP-41 Stack');Assert ($memory -ne 0) 'RAM and HP-41 Stack menu item'
 Tap 13 28;Command $main $memory;Start-Sleep -Milliseconds 500
 $frame=[RolloverUI]::Windows($process.Id)|Where-Object {[RolloverUI]::Class($_) -eq 'NonpareilListing'}|Select-Object -First 1
 $debug=if($frame){[RolloverUI]::Children($frame)|Where-Object {[RolloverUI]::Class($_) -eq 'Edit'}|Select-Object -First 1}
 Assert ([bool]$debug) 'RAM and HP-41 Stack listing absent';$text=[RolloverUI]::Text($debug);$text|Set-Content ($label+'.txt')
 # A RAM row: address, 14 hex digits, label, decoded value (np_memory_debug).
 Assert ($text -match '(?m)^003\s+[0-9A-F]{14}\s+X\s+([0-9.eE+-]+)') 'No decoded X'
 Assert ([double]$Matches[1] -eq $expected) ('Wrong X '+$Matches[1]);Shot $main ($label+'.png')
 [RolloverUI]::SendMessage($frame,16,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null
 if(([RolloverUI]::GetMenuState([RolloverUI]::GetMenu($main),105,0) -band 8) -ne 0){Command $main 105}
 Start-Sleep -Milliseconds 300
 Write-Output ('PASS '+$label+' X='+$expected)
}
$oldData=$env:APPDATA;$env:APPDATA=Join-Path $PSScriptRoot 'rollover-appdata';New-Item -ItemType Directory -Force $env:APPDATA|Out-Null
$process=Start-Process ./nonpareil.exe -ArgumentList ('"'+(Join-Path $PSScriptRoot '41cv/41cv.kml')+'"') -PassThru
try{
 Start-Sleep -Seconds 3;$process.Refresh();$main=$process.MainWindowHandle;Assert ($main -ne 0) 'No main window'
 Tap 8 14;Tap 8 14;Tap 48 11
 Down 50 3;Start-Sleep -Milliseconds 250;Down 51 4;Start-Sleep -Milliseconds 100
 Up 51 4;Start-Sleep -Milliseconds 100;Up 50 3;Start-Sleep -Milliseconds 300
 Value 23 'reverse-release'
 Tap 8 14;Tap 8 14;Tap 48 11
 Down 50 3;Start-Sleep -Milliseconds 250;Down 51 4;Start-Sleep -Milliseconds 100
 Up 57 10;Down 50 3;Up 50 3;Start-Sleep -Milliseconds 150;Up 51 4;Start-Sleep -Milliseconds 300
 Value 23 'forward-unrelated-release-repeat'
}finally{if(!$process.HasExited){Stop-Process -Id $process.Id};$env:APPDATA=$oldData}

} finally {
 try{Exit-NpRegistryGuard $npGuard -WaitChildren|Out-Null;Remove-Item -LiteralPath $npGuardDir -Recurse -Force -ErrorAction SilentlyContinue;Write-Host 'registry: HKCU\Software\NonpareilPlus restored exactly'}
 catch{Write-Host ('FAIL registry: '+$_.Exception.Message+' (snapshot kept in '+$npGuardDir+')');[Environment]::Exit(3)}
}
