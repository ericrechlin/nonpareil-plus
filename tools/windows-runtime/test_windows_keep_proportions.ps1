# SPDX-License-Identifier: GPL-2.0-or-later
# On Windows: resizing an adaptive face keeps the face's natural (design)
# proportions by default; with View > Keep Proportions off it stretches freely. A bitmap skin always keeps its aspect.
#   test_windows_keep_proportions.ps1 -Root DIR -Output DIR
# DIR holds nonpareil.exe and calculators\ (15c-adaptive). Since 0.16 the package
# ships no bitmap skins: the bitmap check (5) opens the source tree's stock 15C,
# staged by the gate beside this script as bitmap-skins\15c\15c.kml.
#
# The drag is the window's real WM_SIZING handler: the proposed RECT is sent
# with WM_SIZING, as the sizing loop does (Windows marshals it into the
# calculator), and the adjusted RECT is read back and applied.
# The Ctrl decision (Ctrl held keeps proportions when the toggle is off, frees them
# when it is on) is covered on the host by tests/aspect_sizing.c: this script never
# touches the user's keyboard state. No key goes to the desktop or another
# window. Approved local-copy route: own process only, APPDATA/LOCALAPPDATA
# redirected, the whole HKCU\Software\NonpareilPlus key snapshotted and
# restored exactly (registry_guard.ps1, beside this script), no clipboard.
param([Parameter(Mandatory=$true)][string]$Root,[Parameter(Mandatory=$true)][string]$Output)
# Gate waits and timing (0.19): ready-condition waits; sleeps and launches by call site when the gate sets NP_GATE_TIMING.
$npDir=Split-Path -Parent $MyInvocation.MyCommand.Path;$npTiming=@((Join-Path $npDir 'gate_timing.ps1'),(Join-Path $npDir 'windows-runtime\gate_timing.ps1'),(Join-Path $npDir '..\tools\windows-runtime\gate_timing.ps1'))|?{Test-Path -LiteralPath $_}|Select-Object -First 1;if(!$npTiming){throw 'gate_timing.ps1 (waits, timing) not found beside this script or in windows-runtime\'};. $npTiming
. (Join-Path $PSScriptRoot 'registry_guard.ps1')   # whole-key HKCU snapshot and exact restore
. (Join-Path $PSScriptRoot 'face_keys.ps1')        # the face a window shape shows (Select-Face)
$npGuard=Enter-NpRegistryGuard -Directory $Output   # before anything can change the key
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;using System.Text;using System.Runtime.InteropServices;
public class KP {
 [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
 [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h,out RECT r);
 [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h,out RECT r);
 [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h,IntPtr after,int x,int y,int w,int hh,uint f);
 [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h,IntPtr dc,uint flags);
 [DllImport("user32.dll")] public static extern IntPtr GetMenu(IntPtr h);
 [DllImport("user32.dll")] public static extern IntPtr GetSubMenu(IntPtr h,int pos);
 [DllImport("user32.dll")] public static extern int GetMenuItemCount(IntPtr h);
 [DllImport("user32.dll")] public static extern uint GetMenuItemID(IntPtr h,int pos);
 [DllImport("user32.dll")] public static extern uint GetMenuState(IntPtr h,uint id,uint flags);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetMenuString(IntPtr h,uint id,StringBuilder b,int n,uint flags);
 public struct RECT{public int L,T,R,B;}
 public static string MenuText(IntPtr m,int pos){var b=new StringBuilder(512);GetMenuString(m,(uint)pos,b,b.Capacity,0x400);return b.ToString();}
 // WM_SIZING (0x214). Windows marshals its RECT across processes (a system
 // message), so it is passed from this process's memory; returns the RECT
 // as the calculator's handler left it.
 public static int[] Sizing(IntPtr h,int edge,int[] r){
  IntPtr mem=Marshal.AllocHGlobal(16);
  try{
   for(int i=0;i<4;i++)Marshal.WriteInt32(mem,4*i,r[i]);
   SendMessage(h,0x214,(IntPtr)edge,mem);
   return new int[]{Marshal.ReadInt32(mem,0),Marshal.ReadInt32(mem,4),Marshal.ReadInt32(mem,8),Marshal.ReadInt32(mem,12)};
  } finally {Marshal.FreeHGlobal(mem);}
 }
}
'@
[KP]::SetProcessDPIAware()|Out-Null
New-Item -ItemType Directory -Force -Path $Output|Out-Null
$script:checks=@();$script:shots=@()
function Check($name,$ok,$detail){$script:checks+=[ordered]@{check=$name;pass=[bool]$ok;detail="$detail"};if(!$ok){Write-Host "FAIL $name $detail"}}
function WinRect($h){$r=New-Object KP+RECT;[KP]::GetWindowRect($h,[ref]$r)|Out-Null;return @($r.L,$r.T,$r.R,$r.B)}
function Client($h){$c=New-Object KP+RECT;[KP]::GetClientRect($h,[ref]$c)|Out-Null;return @($c.R,$c.B)}
function Apply($h,$r){[KP]::SetWindowPos($h,[IntPtr]::Zero,$r[0],$r[1],$r[2]-$r[0],$r[3]-$r[1],0x14)|Out-Null;Start-Sleep -Milliseconds 600}
function Shot($h,$name){
 Start-Sleep -Milliseconds 500;$c=Client $h
 $b=New-Object Drawing.Bitmap $c[0],$c[1];$g=[Drawing.Graphics]::FromImage($b);$dc=$g.GetHdc()
 [KP]::PrintWindow($h,$dc,3)|Out-Null;$g.ReleaseHdc($dc);$g.Dispose()
 $b.Save((Join-Path $Output $name),[Drawing.Imaging.ImageFormat]::Png);$b.Dispose()
 $script:shots+=[ordered]@{file=$name;client=("{0}x{1}" -f $c[0],$c[1])}}
function ViewItem($h,$prefix){
 $bar=[KP]::GetMenu($h)
 for($i=0;$i -lt [KP]::GetMenuItemCount($bar);$i++){if([KP]::MenuText($bar,$i) -eq '&View'){$view=[KP]::GetSubMenu($bar,$i)}}
 for($j=0;$j -lt [KP]::GetMenuItemCount($view);$j++){$t=[KP]::MenuText($view,$j);if($t.StartsWith($prefix)){return [pscustomobject]@{text=$t;id=[KP]::GetMenuItemID($view,$j);menu=$view}}}
 throw "no View item $prefix"}
function State($h,$item){[KP]::SendMessage($h,0x116,[KP]::GetMenu($h),[IntPtr]::Zero)|Out-Null   # WM_INITMENU
 [KP]::SendMessage($h,0x117,$item.menu,[IntPtr]::Zero)|Out-Null                                    # WM_INITMENUPOPUP refreshes check/enable
 $s=[KP]::GetMenuState($item.menu,$item.id,0);return @{checked=[bool]($s -band 8);grayed=[bool]($s -band 3)}}
function Command($h,$id){[KP]::SendMessage($h,0x111,[IntPtr][int]$id,[IntPtr]::Zero)|Out-Null}   # SendMessage returns once the command is handled (was +700 ms)
# Client aspect of a window rectangle, given the frame measured on the live window.
function Aspect($h,$r){$w=WinRect $h;$c=Client $h;$fw=($w[2]-$w[0])-$c[0];$fh=($w[3]-$w[1])-$c[1];return (($r[2]-$r[0])-$fw)/(($r[3]-$r[1])-$fh)}

$oldApp=$env:APPDATA;$oldLocal=$env:LOCALAPPDATA
$env:APPDATA=Join-Path $Output 'appdata';$env:LOCALAPPDATA=Join-Path $Output 'localappdata'
New-Item -ItemType Directory -Force $env:APPDATA,$env:LOCALAPPDATA|Out-Null
$status='PASS';$process=$null
try {
 # A known starting point: nothing stored, so the toggle is on (the guard restores whatever was there).
 Remove-ItemProperty 'HKCU:\Software\NonpareilPlus' 'KeepProportions' -ErrorAction SilentlyContinue
 $process=Start-Process (Join-Path $Root 'nonpareil.exe') -ArgumentList ('"'+(Join-Path $Root 'calculators\15c-adaptive\15c.kml')+'"') -PassThru
 $h=[IntPtr]::Zero;for($i=0;$i -lt 100 -and $h -eq [IntPtr]::Zero;$i++){Start-Sleep -Milliseconds 200;$process.Refresh();$h=$process.MainWindowHandle}
 Check 'window' ($h -ne [IntPtr]::Zero) 'adaptive 15C opened';Wait-Painted $h -What 'launch'|Out-Null
 $item=ViewItem $h '&Keep Proportions'
 Check 'menu-text' ($item.text -eq '&Keep Proportions (adaptive faces; hold Ctrl to switch)') $item.text
 $s=State $h $item;Check 'menu-default-on' ($s.checked -and !$s.grayed) ("checked={0} grayed={1}" -f $s.checked,$s.grayed)
 Command $h $item.id;$s=State $h $item;Check 'switched-off' (!$s.checked) ''
 Command $h (ViewItem $h '1x Size').id
 $design=Client $h;$natural=$design[0]/$design[1]
 Check 'one-x-size' ($design[0] -gt 0) ("client at 1x Size {0}x{1} (natural aspect {2:N4})" -f $design[0],$design[1],$natural)
 Shot $h 'adaptive-original.png'

 # 1. Toggle off: dragging the bottom edge 250 px down stretches freely.
 $start=WinRect $h;$proposed=@($start[0],$start[1],$start[2],($start[3]+250))
 $free=[KP]::Sizing($h,6,$proposed)
 Check 'off-no-ctrl-free' ((-join $free) -eq (-join $proposed)) ("proposed {0} -> {1}" -f ($proposed -join ','),($free -join ','))
 Apply $h $free;Shot $h 'adaptive-free-stretch.png'
 $c=Client $h;Check 'free-stretch-applied' ([math]::Abs($c[0]/$c[1]-$natural) -gt 0.05) ("client {0}x{1}" -f $c[0],$c[1])

 # 3. Free stretch again, then View > Keep Proportions: the window returns to
 # the natural aspect, the item is checked and the choice is remembered.
 Apply $h $free
 # A window taller than wide shows the portrait face, so Keep Proportions
 # restores the aspect of the face the stretched window shows (face_keys.ps1's
 # Select-Face, as native/face.c np_face_pick), not the 1x Size one.
 $c=Client $h;$shown=Select-Face (Read-AdaptiveSkin (Join-Path $Root 'calculators\15c-adaptive')) $c[0] $c[1]
 $shownAspect=$shown.width/$shown.height
 Command $h $item.id
 $s=State $h $item;Check 'menu-on-checked' ($s.checked) ''
 $c=Client $h;Check 'toggle-on-restores-aspect' ([math]::Abs($c[0]/$c[1]-$shownAspect) -lt 0.01) ("client {0}x{1}, face {2}x{3}" -f $c[0],$c[1],$shown.width,$shown.height)
 Shot $h 'adaptive-keep-on.png'
 $reg=(Get-ItemProperty 'HKCU:\Software\NonpareilPlus' -Name 'KeepProportions' -ErrorAction SilentlyContinue).KeepProportions
 Check 'remembered' ($reg -eq 1) "KeepProportions=$reg"
 # Toggle on: a plain drag keeps.
 $start=WinRect $h;$proposed=@($start[0],$start[1],($start[2]+200),$start[3])
 $k=[KP]::Sizing($h,2,$proposed);$a=Aspect $h $k
 Check 'on-no-ctrl-keeps' ([math]::Abs($a-$shownAspect) -lt 0.01 -and $k[2] -eq $proposed[2]) ("proposed {0} -> {1}, client aspect {2:N4}" -f ($proposed -join ','),($k -join ','),$a)

 # 4. Relaunch: the toggle is still on. Then switch it off again.
 [KP]::SendMessage($h,0x10,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null;if(!$process.WaitForExit(5000)){Stop-Process -Id $process.Id}
 $process=Start-Process (Join-Path $Root 'nonpareil.exe') -ArgumentList ('"'+(Join-Path $Root 'calculators\15c-adaptive\15c.kml')+'"') -PassThru
 $h=[IntPtr]::Zero;for($i=0;$i -lt 100 -and $h -eq [IntPtr]::Zero;$i++){Start-Sleep -Milliseconds 200;$process.Refresh();$h=$process.MainWindowHandle}
 Wait-Painted $h -What 'launch'|Out-Null;$item=ViewItem $h '&Keep Proportions'
 $s=State $h $item;Check 'relaunch-still-on' ($s.checked) ''
 Command $h $item.id;$s=State $h $item;Check 'toggle-off-again' (!$s.checked) ''
 $reg=(Get-ItemProperty 'HKCU:\Software\NonpareilPlus' -Name 'KeepProportions' -ErrorAction SilentlyContinue).KeepProportions
 Check 'remembered-off' ($reg -eq 0) "KeepProportions=$reg"
 [KP]::SendMessage($h,0x10,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null;if(!$process.WaitForExit(5000)){Stop-Process -Id $process.Id}

 # 5. A bitmap skin: the item is grayed and every drag keeps the skin's aspect.
 # Bitmap-only check: since 0.16 the package has no stock 15C, so it is opened
 # by KML path from the staged source-tree skin (bitmap-skins\15c beside this script).
 $bitmapKml=Join-Path $PSScriptRoot 'bitmap-skins\15c\15c.kml'
 Check 'bitmap-skin-staged' (Test-Path -LiteralPath $bitmapKml) $bitmapKml
 $process=Start-Process (Join-Path $Root 'nonpareil.exe') -ArgumentList ('"'+$bitmapKml+'"') -PassThru
 $h=[IntPtr]::Zero;for($i=0;$i -lt 100 -and $h -eq [IntPtr]::Zero;$i++){Start-Sleep -Milliseconds 200;$process.Refresh();$h=$process.MainWindowHandle}
 Wait-Painted $h -What 'launch'|Out-Null;$item=ViewItem $h '&Keep Proportions'
 $s=State $h $item;Check 'bitmap-grayed' ($s.grayed) ''
 Command $h (ViewItem $h '1x Size').id;$skin=Client $h;$skinAspect=$skin[0]/$skin[1]
 $start=WinRect $h;$proposed=@($start[0],$start[1],$start[2],($start[3]+250))
 $b=[KP]::Sizing($h,6,$proposed);$a=Aspect $h $b
 Check 'bitmap-keeps' ([math]::Abs($a-$skinAspect) -lt 0.01) ("client aspect {0:N4} vs skin {1:N4}" -f $a,$skinAspect)
 [KP]::SendMessage($h,0x10,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null;$process.WaitForExit(5000)|Out-Null
} catch {$status='FAIL: '+$_.Exception.Message+' @line '+$_.InvocationInfo.ScriptLineNumber}
finally {
 if($process -and !$process.HasExited){Stop-Process -Id $process.Id}
 $env:APPDATA=$oldApp;$env:LOCALAPPDATA=$oldLocal
 $npRegistry='restored exactly';try{Exit-NpRegistryGuard $npGuard -Wait @($process)|Out-Null}catch{$npRegistry='FAIL '+$_.Exception.Message;Write-Host $npRegistry}
}
if(@($script:checks|?{!$_.pass}).Count -or $npRegistry -ne 'restored exactly'){if($status -eq 'PASS'){$status='FAIL'}}
$exe=(Get-FileHash (Join-Path $Root 'nonpareil.exe') -Algorithm SHA256).Hash.ToLower()
[ordered]@{status=$status;registry=$npRegistry;exe_sha256=$exe;checks=$script:checks;shots=$script:shots;clipboard='not accessed'}|ConvertTo-Json -Depth 5|Set-Content -Encoding UTF8 (Join-Path $Output 'result.json')
Write-Output ("{0}: {1}/{2} checks" -f $status,@($script:checks|?{$_.pass}).Count,$script:checks.Count)
if($status -ne 'PASS'){exit 1}
