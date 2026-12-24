# SPDX-License-Identifier: GPL-2.0-or-later
# The 82160A HP-IL module in the Windows HP-41 Modules window: runtime check.
#
#   powershell.exe -NoProfile -NonInteractive -File test_windows_hpil_module.ps1 -Stage DIR -Output DIR
#
# DIR (Stage) holds nonpareil.exe and faceplates\ with 41cx-adaptive\ and modules\
# (0.19: the packages ship only adaptive skins since 0.16, so the 41CX is
# opened from faceplates\41cx-adaptive\41cx.kml; title "41CX Adaptive").
# On a fresh 41CX, every port's Load/Replace list offers "HP 82160A HP-IL Module"
# (native/hp41_ports.c np_standard_modules). Loading it into port 3 from that
# list plugs it in (the port shows it, the status says so, Virtual HP-IL
# becomes available), and no other port offers it any more. The stage is
# copied to a fresh folder under %TEMP% (the approved local-copy route); the
# child's APPDATA/LOCALAPPDATA are redirected there, and
# HKCU\Software\NonpareilPlus is snapshotted and restored exactly
# (registry_guard.ps1). Only the process and windows this script starts are
# touched; the clipboard is never accessed. Writes result.json and a PNG of
# the Modules window.
param([Parameter(Mandatory=$true)][string]$Stage,[Parameter(Mandatory=$true)][string]$Output)
$npGuardScript=@((Join-Path $PSScriptRoot 'registry_guard.ps1'),(Join-Path $PSScriptRoot 'windows-runtime\registry_guard.ps1'),
 (Join-Path $PSScriptRoot '..\tools\windows-runtime\registry_guard.ps1'))|?{Test-Path -LiteralPath $_}|Select-Object -First 1
if(!$npGuardScript){throw 'registry_guard.ps1 not found beside this script or in tools\windows-runtime'}
. $npGuardScript
$npGuardDir=Join-Path ([IO.Path]::GetTempPath()) ('np-registry-guard-'+[guid]::NewGuid().ToString('N'))
$npGuard=Enter-NpRegistryGuard -Directory $npGuardDir
try {
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;using System.Runtime.InteropServices;using System.Text;using System.Collections.Generic;
public class UI {
 [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
 [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr SendMessage(IntPtr h,uint m,IntPtr w,StringBuilder l);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr h,int id);
 [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h,out RECT r);
 [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h,IntPtr dc,uint flags);
 [DllImport("user32.dll")] public static extern IntPtr GetMenu(IntPtr h);
 [DllImport("user32.dll")] public static extern IntPtr GetSubMenu(IntPtr m,int pos);
 [DllImport("user32.dll")] public static extern int GetMenuItemCount(IntPtr m);
 [DllImport("user32.dll")] public static extern uint GetMenuItemID(IntPtr m,int pos);
 [DllImport("user32.dll")] public static extern uint GetMenuState(IntPtr h,uint id,uint flags);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetMenuStringW(IntPtr m,uint item,StringBuilder s,int n,uint flags);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetWindowTextW(IntPtr h,StringBuilder s,int n);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetClassNameW(IntPtr h,StringBuilder s,int n);
 [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h,out uint pid);
 public delegate bool EnumProc(IntPtr h,IntPtr l);
 [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc f,IntPtr l);
 public struct RECT{public int L,T,R,B;}
 public static string Text(IntPtr h){var b=new StringBuilder(1024);GetWindowTextW(h,b,1024);return b.ToString();}
 // The first visible top-level window of one process with this class.
 public static IntPtr Find(uint pid,string cls){IntPtr r=IntPtr.Zero;EnumWindows((h,l)=>{uint p;GetWindowThreadProcessId(h,out p);
   if(p==pid&&IsWindowVisible(h)){var c=new StringBuilder(128);GetClassNameW(h,c,128);if(c.ToString()==cls){r=h;return false;}}return true;},IntPtr.Zero);return r;}
 // The command id of the menu item with this text, anywhere in the menu.
 public static uint MenuId(IntPtr m,string text){for(int i=0;i<GetMenuItemCount(m);i++){IntPtr s=GetSubMenu(m,i);
   if(s!=IntPtr.Zero){uint r=MenuId(s,text);if(r!=0)return r;continue;}
   var b=new StringBuilder(256);GetMenuStringW(m,(uint)i,b,256,0x400);if(b.ToString()==text)return GetMenuItemID(m,i);}return 0;}
 public static List<string> Items(IntPtr combo){var l=new List<string>();int n=(int)SendMessage(combo,0x146,IntPtr.Zero,IntPtr.Zero);
   for(int i=0;i<n;i++){var b=new StringBuilder(256);SendMessage(combo,0x148,(IntPtr)i,b);l.Add(b.ToString());}return l;}
}
'@
[UI]::SetProcessDPIAware()|Out-Null
$script:checks=@()
function Check($name,$ok,$detail){$script:checks+=[ordered]@{check=$name;pass=[bool]$ok;detail="$detail"};if(!$ok){Write-Host "FAIL $name $detail"}}
$ModuleLabel='HP 82160A HP-IL Module'  # (PowerShell names are case-insensitive: not $hpil)

$work=Join-Path $env:TEMP ("np-hpil-module-"+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $work|Out-Null
Copy-Item -Recurse -Path (Join-Path $Stage '*') -Destination $work
New-Item -ItemType Directory -Force -Path $Output|Out-Null
$appdata=Join-Path $work 'appdata';$local=Join-Path $work 'localappdata'
New-Item -ItemType Directory -Path $appdata,$local|Out-Null
$proc=$null
try {
 $psi=New-Object Diagnostics.ProcessStartInfo (Join-Path $work 'nonpareil.exe')
 $psi.Arguments='"'+(Join-Path $work 'faceplates\41cx-adaptive\41cx.kml')+'"';$psi.WorkingDirectory=$work;$psi.UseShellExecute=$false
 $psi.EnvironmentVariables['APPDATA']=$appdata;$psi.EnvironmentVariables['LOCALAPPDATA']=$local
 $proc=[Diagnostics.Process]::Start($psi);$h=[IntPtr]::Zero
 for($i=0;$i -lt 100 -and $h -eq [IntPtr]::Zero;$i++){Start-Sleep -Milliseconds 200;$proc.Refresh();$h=$proc.MainWindowHandle}
 $t='';for($i=0;$i -lt 50 -and $t -notmatch '41CX';$i++){Start-Sleep -Milliseconds 200;$t=[UI]::Text($h)}
 Check '41cx-opened' ($t -match '41CX') "window title '$t'"
 Start-Sleep -Milliseconds 1500
 $menu=[UI]::GetMenu($h)
 # Virtual HP-IL is offered only with an HP-IL module (absent or greyed before).
 $modules=[UI]::MenuId($menu,'HP-41 Modules...');$il=[UI]::MenuId($menu,'Virtual HP-IL...')
 Check 'modules-menu-found' ($modules -ne 0) "Modules $modules"
 Check 'virtual-hpil-unavailable-before' ($il -eq 0 -or ([UI]::GetMenuState($menu,$il,0) -band 3) -ne 0) "id $il" 
 [UI]::PostMessage($h,0x111,[IntPtr]$modules,[IntPtr]::Zero)|Out-Null
 $w=[IntPtr]::Zero;for($i=0;$i -lt 30 -and $w -eq [IntPtr]::Zero;$i++){Start-Sleep -Milliseconds 200;$w=[UI]::Find([uint32]$proc.Id,'NonpareilModules')}
 Check 'modules-window' ($w -ne [IntPtr]::Zero) ''
 $before=@{}
 for($p=1;$p -le 4;$p++){
  $label=[UI]::Text([UI]::GetDlgItem($w,200+$p));$items=[UI]::Items([UI]::GetDlgItem($w,210+$p));$before[$p]=$items
  Check "port$p-offers-hpil" ($items -contains $ModuleLabel) ("'{0}': {1}" -f $label,($items -join ' | '))}
 # Choose it in port 3 and press Load.
 $combo=[UI]::GetDlgItem($w,213);$at=[array]::IndexOf([string[]]$before[3],$ModuleLabel)
 [UI]::SendMessage($combo,0x14E,[IntPtr]$at,[IntPtr]::Zero)|Out-Null
 [UI]::PostMessage($w,0x111,[IntPtr]223,[IntPtr]::Zero)|Out-Null   # MW_LOAD + 3, BN_CLICKED
 Start-Sleep -Milliseconds 1000
 $dialog=[UI]::Find([uint32]$proc.Id,'#32770');$asked=''
 if($dialog -ne [IntPtr]::Zero){$asked=[UI]::Text($dialog);[UI]::PostMessage($dialog,0x111,[IntPtr]6,[IntPtr]::Zero)|Out-Null;Start-Sleep -Milliseconds 1500}  # IDYES
 $label=''
 for($i=0;$i -lt 20 -and $label -ne $ModuleLabel;$i++){Start-Sleep -Milliseconds 200;$label=[UI]::Text([UI]::GetDlgItem($w,203))}
 Check 'port3-holds-hpil' ($label -eq $ModuleLabel) "port 3 '$label'$(if($asked){"; confirmed '$asked'"})"
 $status=[UI]::Text([UI]::GetDlgItem($w,310))
 Check 'status-says-plugged-in' ($status -like "*$ModuleLabel is in port 3*") $status
 foreach($p in 1,2,4){$items=[UI]::Items([UI]::GetDlgItem($w,210+$p))
  Check "port$p-no-second-hpil" (!($items -contains $ModuleLabel)) ($items -join ' | ')}
 Check 'no-error-dialog' ([UI]::Find([uint32]$proc.Id,'#32770') -eq [IntPtr]::Zero) ''
 $menu=[UI]::GetMenu($h);$il=[UI]::MenuId($menu,'Virtual HP-IL...')
 Check 'virtual-hpil-available-after' ($il -ne 0 -and ([UI]::GetMenuState($menu,$il,0) -band 3) -eq 0) ('id {0} state 0x{1:X}' -f $il,$(if($il){[UI]::GetMenuState($menu,$il,0)}else{0}))
 $c=New-Object UI+RECT;[UI]::GetClientRect($w,[ref]$c)|Out-Null
 $b=New-Object Drawing.Bitmap $c.R,$c.B;$g=[Drawing.Graphics]::FromImage($b);$dc=$g.GetHdc();[UI]::PrintWindow($w,$dc,1)|Out-Null;$g.ReleaseHdc($dc);$g.Dispose()
 $b.Save((Join-Path $Output 'hpil-modules-window.png'),[Drawing.Imaging.ImageFormat]::Png);$b.Dispose()
 Check 'still-running' (!$proc.HasExited) 'process alive'
} finally {
 if($proc -and !$proc.HasExited){$proc.CloseMainWindow()|Out-Null;if(!$proc.WaitForExit(5000)){$proc.Kill()}}
 $exe=Get-FileHash (Join-Path $work 'nonpareil.exe') -Algorithm SHA256
 [ordered]@{exe_sha256=$exe.Hash;checks=$script:checks;passed=@($script:checks|?{$_.pass}).Count;total=$script:checks.Count}|
   ConvertTo-Json -Depth 5|Set-Content (Join-Path $Output 'result.json')
 Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue
}
Write-Host ("{0}/{1} checks pass" -f @($script:checks|?{$_.pass}).Count,$script:checks.Count)

} finally {
 try{Exit-NpRegistryGuard $npGuard -WaitChildren|Out-Null;Remove-Item -LiteralPath $npGuardDir -Recurse -Force -ErrorAction SilentlyContinue;Write-Host 'registry: HKCU\Software\NonpareilPlus restored exactly'}
 catch{Write-Host ('FAIL registry: '+$_.Exception.Message+' (snapshot kept in '+$npGuardDir+')');[Environment]::Exit(3)}
}
