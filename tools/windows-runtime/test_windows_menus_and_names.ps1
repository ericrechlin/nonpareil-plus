# SPDX-License-Identifier: GPL-2.0-or-later
# 0.15 list, Win32 runtime checks of the shipped executable:
#   4  Edit menu: Copy Display as Text Ctrl+Shift+C, as Image Ctrl+Alt+C (no "Ctrl alone");
#   5  Tools menu item and window title "Card Library";
#   12 HP-41 module names: "HP 82143A Printer" ("HP " before every HP part number);
#   13 Settings smooth scaling: Lanczos, Halftone, Nearest neighbor.
# Stage $Root with nonpareil.exe and calculators/ (67-adaptive, 41cx-adaptive, modules; since 0.16
# the package ships only the adaptive skins). Own processes and
# windows only; bounded waits; child APPDATA/LOCALAPPDATA redirected; HKCU ModelScale
# values backed up and restored, and the whole HKCU\Software\NonpareilPlus key snapshotted
# and restored exactly (registry_guard.ps1, staged beside this script); no keystrokes are sent and the clipboard is never accessed.
param([Parameter(Mandatory=$true)][string]$Root,[Parameter(Mandatory=$true)][string]$Output)
# Gate waits and timing (0.19): ready-condition waits; sleeps and launches by call site when the gate sets NP_GATE_TIMING.
$npDir=Split-Path -Parent $MyInvocation.MyCommand.Path;$npTiming=@((Join-Path $npDir 'gate_timing.ps1'),(Join-Path $npDir 'windows-runtime\gate_timing.ps1'),(Join-Path $npDir '..\tools\windows-runtime\gate_timing.ps1'))|?{Test-Path -LiteralPath $_}|Select-Object -First 1;if(!$npTiming){throw 'gate_timing.ps1 (waits, timing) not found beside this script or in windows-runtime\'};. $npTiming
. (Join-Path $PSScriptRoot 'registry_guard.ps1')   # whole-key HKCU snapshot and exact restore
$npGuard=Enter-NpRegistryGuard -Directory $Output   # before anything can change the key
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;using System.Text;using System.Collections.Generic;using System.Runtime.InteropServices;
public class UX {
 [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
 public delegate bool CB(IntPtr h,IntPtr p);
 [DllImport("user32.dll")] static extern bool EnumWindows(CB c,IntPtr p);
 [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h,out uint p);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h,StringBuilder b,int n);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr h,StringBuilder b,int n);
 [DllImport("user32.dll",CharSet=CharSet.Unicode,EntryPoint="SendMessageW")] static extern IntPtr SendText(IntPtr h,uint m,IntPtr w,StringBuilder b);
 [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr h,int id);
 [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h,out RECT r);
 [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h,IntPtr dc,uint flags);
 [DllImport("user32.dll")] public static extern IntPtr GetMenu(IntPtr h);
 [DllImport("user32.dll")] public static extern IntPtr GetSubMenu(IntPtr h,int pos);
 [DllImport("user32.dll")] public static extern int GetMenuItemCount(IntPtr h);
 [DllImport("user32.dll")] public static extern uint GetMenuItemID(IntPtr h,int pos);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetMenuString(IntPtr h,uint id,StringBuilder b,int n,uint flags);
 public struct RECT{public int L,T,R,B;}
 public static string Text(IntPtr h){var b=new StringBuilder(1024);GetWindowText(h,b,b.Capacity);return b.ToString();}
 public static string Class(IntPtr h){var b=new StringBuilder(256);GetClassName(h,b,b.Capacity);return b.ToString();}
 public static string MenuText(IntPtr m,int pos){var b=new StringBuilder(512);GetMenuString(m,(uint)pos,b,b.Capacity,0x400);return b.ToString();}
 public static string[] Combo(IntPtr c){int n=(int)SendMessage(c,0x146,IntPtr.Zero,IntPtr.Zero);var l=new List<string>();
  for(int i=0;i<n;i++){var b=new StringBuilder(512);SendText(c,0x148,(IntPtr)i,b);l.Add(b.ToString());}return l.ToArray();}
 public static IntPtr[] Windows(int pid){var l=new List<IntPtr>();EnumWindows((h,p)=>{uint id;GetWindowThreadProcessId(h,out id);if(id==pid)l.Add(h);return true;},IntPtr.Zero);return l.ToArray();}
}
'@
[UX]::SetProcessDPIAware()|Out-Null
New-Item -ItemType Directory -Force $Output|Out-Null
$script:checks=@()
function Check($name,$ok,$detail){$script:checks+=[ordered]@{check=$name;pass=[bool]$ok;detail="$detail"};if(!$ok){throw ("FAIL "+$name+": "+$detail)}}
function Wait-Window($process,$class){
 for($i=0;$i -lt 100;$i++){foreach($h in [UX]::Windows($process.Id)){if([UX]::Class($h) -eq $class -and [UX]::IsWindowVisible($h)){return $h}};Start-Sleep -Milliseconds 100}
 throw ("no "+$class+" window")
}
function Shot($h,$name){
 Wait-Painted $h -What 'shot'|Out-Null   # was a fixed 0.5 s
 $r=New-Object UX+RECT;[UX]::GetWindowRect($h,[ref]$r)|Out-Null
 $b=New-Object Drawing.Bitmap ($r.R-$r.L),($r.B-$r.T);$g=[Drawing.Graphics]::FromImage($b);$dc=$g.GetHdc()
 [UX]::PrintWindow($h,$dc,2)|Out-Null;$g.ReleaseHdc($dc);$g.Dispose()
 $b.Save((Join-Path $Output $name),[Drawing.Imaging.ImageFormat]::Png);$b.Dispose()
}
function Menu-Items($main){ # every item of every top-level menu: @{menu;text;id}
 $bar=[UX]::GetMenu($main);$items=@()
 for($i=0;$i -lt [UX]::GetMenuItemCount($bar);$i++){
  $top=[UX]::MenuText($bar,$i);$sub=[UX]::GetSubMenu($bar,$i)
  for($j=0;$j -lt [UX]::GetMenuItemCount($sub);$j++){$items+=[pscustomobject]@{menu=$top;text=[UX]::MenuText($sub,$j);id=[UX]::GetMenuItemID($sub,$j)}}
 }
 return $items
}
function Command($main,$id){[UX]::PostMessage($main,273,[IntPtr][int]$id,[IntPtr]::Zero)|Out-Null}
function Close($h){[UX]::PostMessage($h,16,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null;Start-Sleep -Milliseconds 400}
function Start-Model($model){
 # The model's skin is its adaptive one, calculators/<model>-adaptive/<model>.kml.
 $p=Start-Process (Join-Path $Root 'nonpareil.exe') -ArgumentList ('"'+(Join-Path $Root ('calculators/'+$model+'-adaptive/'+$model+'.kml'))+'"') -PassThru
 $script:started+=$p;return $p
}
function Stop-Model($p,$main){Close $main;if(!$p.WaitForExit(5000)){Stop-Process -Id $p.Id -Force}}

$script:started=@();$oldData=$env:APPDATA;$oldLocal=$env:LOCALAPPDATA
$env:APPDATA=Join-Path $Root 'ux-appdata';$env:LOCALAPPDATA=Join-Path $Root 'ux-localappdata'
New-Item -ItemType Directory -Force $env:APPDATA,$env:LOCALAPPDATA|Out-Null
$key='HKCU:\Software\NonpareilPlus\ModelScale';$saved=@{}
foreach($m in '67','41cx'){try{$saved[$m]=Get-ItemPropertyValue $key $m -ErrorAction Stop}catch{$saved[$m]=$null}}
try {
 # HP-67: Edit menu, Card Library, Settings.
 $p=Start-Model '67';$main=Wait-Window $p 'NonpareilNative';Wait-Painted $main -What 'launch'|Out-Null
 $items=Menu-Items $main
 $edit=@($items|Where-Object{$_.menu -eq '&Edit'})
 $text=@($edit|Where-Object{$_.text -like 'Copy Display as &Text*'});$image=@($edit|Where-Object{$_.text -like 'Copy Display as &Image*'})
 Check 'edit-copy-text' ($text.Count -eq 1 -and $text[0].text.EndsWith("`tCtrl+Shift+C")) ($text.text -join ' | ')
 Check 'edit-copy-image' ($image.Count -eq 1 -and $image[0].text.EndsWith("`tCtrl+Alt+C")) ($image.text -join ' | ')
 Check 'edit-no-ctrl-alone' (-not ($edit|Where-Object{$_.text -match 'Ctrl alone'})) (($edit.text) -join ' | ')
 $library=@($items|Where-Object{$_.text -eq 'Card Library...'})
 Check 'menu-application-pac-library' ($library.Count -eq 1) (($items|Where-Object{$_.text -match 'Librar'}).text -join ' | ')
 Check 'menu-no-old-name' (-not ($items|Where-Object{$_.text -match 'Application-pac'})) ''
 Command $main $library[0].id;$window=Wait-Window $p 'NonpareilCardLibrary'
 Check 'window-title' ([UX]::Text($window) -eq 'Card Library') ([UX]::Text($window))
 Shot $window 'application-pac-library.png';Close $window
 $settingsItem=@($items|Where-Object{$_.text -eq '&Settings...'});Command $main $settingsItem[0].id
 $settings=Wait-Window $p 'NonpareilSettings'
 $scaling=[UX]::Combo([UX]::GetDlgItem($settings,40))
 Check 'settings-scaling-labels' (($scaling -join '|') -eq 'Lanczos|Halftone|Nearest neighbor') ($scaling -join '|')
 Shot $settings 'settings-scaling.png';Close $settings
 $edit|ForEach-Object{$_.text}|Set-Content -Encoding UTF8 (Join-Path $Output 'edit-menu.txt')
 Stop-Model $p $main

 # HP-41CX: module names offered for each port.
 $p=Start-Model '41cx';$main=Wait-Window $p 'NonpareilNative';Wait-Painted $main -What 'launch'|Out-Null
 $items=Menu-Items $main
 $modulesItem=@($items|Where-Object{$_.text -eq 'HP-41 Modules...'});Check 'menu-modules' ($modulesItem.Count -eq 1) ''
 Command $main $modulesItem[0].id;$modules=Wait-Window $p 'NonpareilModules'
 $names=@();for($port=1;$port -le 4;$port++){$names+=[UX]::Combo([UX]::GetDlgItem($modules,210+$port))}
 $names=$names|Sort-Object -Unique
 $names|Set-Content -Encoding UTF8 (Join-Path $Output 'module-names.txt')
 Check 'module-82143a' ($names -contains 'HP 82143A Printer') ($names -join ' | ')
 Check 'module-hp-prefix-only-before-part-numbers' (-not ($names|Where-Object{$_ -like 'HP *' -and $_ -notlike 'HP 8*' -and $_ -notlike 'HP 0*' -and $_ -notlike 'HP 5*'})) ($names -join ' | ')
 Shot $modules 'hp41-modules.png';Close $modules
 Stop-Model $p $main
} finally {
 foreach($p in $script:started){if(!$p.HasExited){Stop-Process -Id $p.Id -Force}}
 $env:APPDATA=$oldData;$env:LOCALAPPDATA=$oldLocal
 foreach($m in '67','41cx'){if($null -eq $saved[$m]){Remove-ItemProperty $key $m -ErrorAction SilentlyContinue}else{Set-ItemProperty $key $m $saved[$m]}}
 $npRegistry='restored exactly';try{Exit-NpRegistryGuard $npGuard -Wait @($script:started)|Out-Null}catch{$npRegistry='FAIL '+$_.Exception.Message;Write-Host $npRegistry}
 $script:checks+=[ordered]@{check='hkcu-restored';pass=($npRegistry -eq 'restored exactly');detail=$npRegistry}
 $script:checks|ConvertTo-Json -Depth 3|Set-Content -Encoding UTF8 (Join-Path $Output 'checks.json')
}
$failed=@($script:checks|Where-Object{!$_.pass}).Count
"{0} checks, {1} failed" -f $script:checks.Count,$failed
