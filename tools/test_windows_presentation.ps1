# SPDX-License-Identifier: GPL-2.0-or-later
# Stage beside nonpareil.exe and the prepared41cv/ directory. Own process only.
# 0.19 (the packages ship only adaptive skins): each model opens its
# <m>-adaptive\<m>.kml beside this script, so the gate driver copies
# faceplates\15c-adaptive, 41cv-adaptive, 97-adaptive and 65-adaptive (each with
# its .face, fonts and .ncd) here under those folder names. Scale persistence is
# measured on the face's design units (the app's base size for an adaptive face).
# Registry hygiene: the whole HKCU\Software\NonpareilPlus key is snapshotted
# here and restored exactly at the end, after this script's own nonpareil.exe /
# np-*.exe processes have exited (tools/windows-runtime/registry_guard.ps1:
# staged beside this script, or found from its place in the repository).
# Gate waits and timing (0.19): ready-condition waits; sleeps and launches by call site when the gate sets NP_GATE_TIMING.
$npDir=Split-Path -Parent $MyInvocation.MyCommand.Path;$npTiming=@((Join-Path $npDir 'gate_timing.ps1'),(Join-Path $npDir 'windows-runtime\gate_timing.ps1'),(Join-Path $npDir '..\tools\windows-runtime\gate_timing.ps1'))|?{Test-Path -LiteralPath $_}|Select-Object -First 1;if(!$npTiming){throw 'gate_timing.ps1 (waits, timing) not found beside this script or in windows-runtime\'};. $npTiming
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
public class PresentationUI {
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
 [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h,IntPtr after,int x,int y,int width,int height,uint flags);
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
[PresentationUI]::SetProcessDPIAware()|Out-Null
function Assert($yes,$message){if(!$yes){throw $message}}
function Command($h,$id){[PresentationUI]::SendMessage($h,273,[IntPtr]$id,[IntPtr]::Zero)|Out-Null}
function Shot($h,$name){$r=New-Object PresentationUI+RECT;[PresentationUI]::GetWindowRect($h,[ref]$r)|Out-Null;$b=New-Object Drawing.Bitmap ($r.R-$r.L),($r.B-$r.T);$g=[Drawing.Graphics]::FromImage($b);$dc=$g.GetHdc();[PresentationUI]::PrintWindow($h,$dc,2)|Out-Null;$g.ReleaseHdc($dc);$g.Dispose();$b.Save((Join-Path $PSScriptRoot $name));$b.Dispose()}


# Only our processes, and restore the per-model registry values after acceptance.
$key='HKCU:\Software\NonpareilPlus\ModelZoom'
$backup=@{};foreach($id in @('15c','41cv','97','65')) {try {$backup[$id]=(Get-ItemPropertyValue $key $id -ErrorAction Stop)}catch {$backup[$id]=$null}}
$oldData=$env:APPDATA;$env:APPDATA=Join-Path $PSScriptRoot 'presentation-appdata';New-Item -ItemType Directory -Force $env:APPDATA|Out-Null
$process=$null
try {
 foreach($model in @('15c','41cv','97','65')) {
  $process=Start-Process ./nonpareil.exe -ArgumentList ('"'+(Join-Path $PSScriptRoot ($model+'-adaptive/'+$model+'.kml'))+'"') -PassThru
  Start-Sleep -Seconds 2;$process.Refresh();$main=$process.MainWindowHandle;Assert ($main -ne 0) 'No calculator window'
  $menu=[PresentationUI]::GetMenu($main)
  function Exists($id){return [PresentationUI]::GetMenuState($menu,$id,0) -ne [uint32]::MaxValue}
  # The separate Load HP-41 Module item (117) is gone; the HP-41 Modules window (125) is the 41's module entry.
  Assert ((Exists 125) -eq ($model -eq '41cv')) ('HP41 Modules menu visibility '+$model)
  Assert ((Exists 111) -eq ($model -in @('97','65'))) ('Card visibility '+$model)
  Assert ((Exists 114) -eq ($model -eq '97')) ('Paper visibility '+$model)
  Command $main 105 # pause so dirty LCD refresh cannot conceal resize defects
  Command $main 109;$one=New-Object PresentationUI+RECT;[PresentationUI]::GetClientRect($main,[ref]$one)|Out-Null
  Command $main 110;$two=New-Object PresentationUI+RECT;[PresentationUI]::GetClientRect($main,[ref]$two)|Out-Null
  Write-Output ('geometry '+$model+' original='+$one.R+'x'+$one.B+' double='+$two.R+'x'+$two.B)
  Assert ([Math]::Abs($two.R-2*$one.R) -le 1 -and [Math]::Abs($two.B-2*$one.B) -le 1) ('Double-size client geometry '+$model)   # 1x is a fractional scale, so 2x is twice it to within a pixel of rounding
  Command $main 109
  [PresentationUI]::SetWindowPos($main,[IntPtr]::Zero,40,40,740,540,4)|Out-Null
  [PresentationUI]::SendMessage($main,562,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null # WM_EXITSIZEMOVE
  Start-Sleep -Milliseconds 250
  Shot $main ($model+'-resized.png')
  $stored=Get-ItemPropertyValue $key $model
  # 1x is no longer the design size, so the expectation is built from the design size of the face the skin
  # opens with (its first face; the faces test does the same), times the stored scale, as it was from the 1x client before.
  $kmlText=Get-Content -Raw (Join-Path $PSScriptRoot ($model+'-adaptive/'+$model+'.kml'))
  $faceFile=[regex]::Match($kmlText,'face\s+"([^"]+)"').Groups[1].Value
  $faceSize=[regex]::Match((Get-Content -Raw (Join-Path $PSScriptRoot ($model+'-adaptive/'+$faceFile))),'(?m)^size\s+(\d+)\s+(\d+)')
  $designW=[double]$faceSize.Groups[1].Value;$designH=[double]$faceSize.Groups[2].Value
  Command $main 121;Start-Sleep -Milliseconds 250 # Breakpoints
  $dialog=[PresentationUI]::Windows($process.Id)|Where-Object {[PresentationUI]::Class($_) -eq 'NonpareilBreakpoints'}|Select-Object -First 1
  Assert ([bool]$dialog) 'Breakpoint dialog present'
  Assert ([PresentationUI]::SendMessage([PresentationUI]::GetDlgItem($dialog,2),49,[IntPtr]::Zero,[IntPtr]::Zero) -ne [IntPtr]::Zero) 'Dialog uses GUI font'
  Shot $dialog ($model+'-themed-dialog.png')
  [PresentationUI]::SendMessage($dialog,16,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null
  [PresentationUI]::SendMessage($main,16,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null
  $process.WaitForExit(3000)|Out-Null;Assert $process.HasExited 'Own calculator closed'
  $process=Start-Process ./nonpareil.exe -ArgumentList ('"'+(Join-Path $PSScriptRoot ($model+'-adaptive/'+$model+'.kml'))+'"') -PassThru
  # 0.19 gate: wait for the reopened window and for its client to stop changing (the app sizes it after
  # the window appears), at most 6 s, instead of reading it 1 s after launch (two intermittent failures
  # with a smaller, unsettled client). The sizes seen are kept in the message.
  $reopened=[IntPtr]::Zero;$until=[DateTime]::UtcNow.AddSeconds(6);$seen=@()
  do{Start-Sleep -Milliseconds 150;$process.Refresh();$reopened=$process.MainWindowHandle}until($reopened -ne [IntPtr]::Zero -or [DateTime]::UtcNow -gt $until)
  $restored=New-Object PresentationUI+RECT;$last=''
  do{Start-Sleep -Milliseconds 250;[PresentationUI]::GetClientRect($reopened,[ref]$restored)|Out-Null;$now=''+$restored.R+'x'+$restored.B
     $stable=($now -eq $last);if(!$stable){$seen+=$now};$last=$now}until(($stable -and $restored.R -gt 0) -or [DateTime]::UtcNow -gt $until)
  Assert ([Math]::Abs($restored.R-$designW*$stored/10000.0) -le 2 -and [Math]::Abs($restored.B-$designH*$stored/10000.0) -le 2) ('Per-model scale restored '+$model+': reopened client '+$restored.R+'x'+$restored.B+', expected '+[int]($designW*$stored/10000.0)+'x'+[int]($designH*$stored/10000.0)+', stored scale '+$stored+', sizes seen '+($seen -join ' -> '))
  [PresentationUI]::SendMessage($reopened,16,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null;$process.WaitForExit(3000)|Out-Null
  Write-Output ('PASS '+$model+' capability menus, paused resize, scale persistence, dialog font')
 }
} finally {
 if($process -and !$process.HasExited){Stop-Process -Id $process.Id}
 foreach($id in $backup.Keys){if($null -eq $backup[$id]){Remove-ItemProperty $key $id -ErrorAction SilentlyContinue}else{Set-ItemProperty $key $id $backup[$id]}}
 $env:APPDATA=$oldData
}

} finally {
 try{Exit-NpRegistryGuard $npGuard -WaitChildren|Out-Null;Remove-Item -LiteralPath $npGuardDir -Recurse -Force -ErrorAction SilentlyContinue;Write-Host 'registry: HKCU\Software\NonpareilPlus restored exactly'}
 catch{Write-Host ('FAIL registry: '+$_.Exception.Message+' (snapshot kept in '+$npGuardDir+')');[Environment]::Exit(3)}
}
