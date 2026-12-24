# SPDX-License-Identifier: GPL-2.0-or-later
# Adaptive face: Windows live-resize runtime check.
#
#   powershell.exe -NoProfile -NonInteractive -File test_windows_adaptive.ps1 -Stage DIR -Output DIR [-Model 15c]
#   (-Model: a Voyager, 41c, 41cv, 41cx or 01; see $profiles below)
#
# DIR (Stage) holds nonpareil.exe and calculators\ with
# <model>-adaptive\ (KML, face, fonts, NCD), e.g. an extracted release ZIP.
# nonpareil.exe starts with no calculator; the skin is opened the way a user
# does, from File > Choose Calculator, which must list
# its own KML title ("<name> Adaptive") as the model's first (default) entry.
# 0.19 (no stock <model>\ folder is shipped; one skin per model,
# its faces chosen by window shape): the stock-title check "right after the
# model's entry" became "the model's first entry, exactly '<title> (<model>)'";
# clicks use the face the app shows at that client size (face_keys.ps1:
# Select-Face), since a tall client such as 558x600 shows the Voyagers'
# portrait face and a wide one the HP-41s' landscape face.
# The stage is copied to a fresh folder under %TEMP% (the
# approved local-copy route); the child's APPDATA/LOCALAPPDATA are redirected
# there and the HKCU ModelScale value for the model is backed up and restored. Only
# processes and windows this script starts are touched; the clipboard is never
# accessed. Writes result.json and client-area PNGs (PrintWindow, client only).
param([Parameter(Mandatory=$true)][string]$Stage,[Parameter(Mandatory=$true)][string]$Output,[string]$Model='15c')
# Gate waits and timing (0.19): ready-condition waits; sleeps and launches by call site when the gate sets NP_GATE_TIMING.
$npDir=Split-Path -Parent $MyInvocation.MyCommand.Path;$npTiming=@((Join-Path $npDir 'gate_timing.ps1'),(Join-Path $npDir 'windows-runtime\gate_timing.ps1'),(Join-Path $npDir '..\tools\windows-runtime\gate_timing.ps1'))|?{Test-Path -LiteralPath $_}|Select-Object -First 1;if(!$npTiming){throw 'gate_timing.ps1 (waits, timing) not found beside this script or in windows-runtime\'};. $npTiming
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
# Face key geometry (staged beside this script, or found in tools\windows-runtime).
$faceKeys=@((Join-Path $PSScriptRoot 'face_keys.ps1'),(Join-Path $PSScriptRoot 'windows-runtime\face_keys.ps1'))|?{Test-Path -LiteralPath $_}|Select-Object -First 1
if(!$faceKeys){throw 'face_keys.ps1 not found beside this script or in tools\windows-runtime'}
. $faceKeys
try {
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;using System.Runtime.InteropServices;
public class UI {
 [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
 [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h,IntPtr after,int x,int y,int w,int hh,uint flags);
 [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h,out RECT r);
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h,out RECT r);
 [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h,IntPtr dc,uint flags);
 [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll")] public static extern IntPtr GetMenu(IntPtr h);
 [DllImport("user32.dll")] public static extern IntPtr GetSubMenu(IntPtr m,int pos);
 [DllImport("user32.dll")] public static extern int GetMenuItemCount(IntPtr m);
 [DllImport("user32.dll")] public static extern uint GetMenuItemID(IntPtr m,int pos);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetMenuStringW(IntPtr m,uint item,System.Text.StringBuilder s,int n,uint flags);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetWindowTextW(IntPtr h,System.Text.StringBuilder s,int n);
 public struct RECT{public int L,T,R,B;}
}
'@
[UI]::SetProcessDPIAware()|Out-Null
$script:checks=@();$script:shots=@()
function Check($name,$ok,$detail){$script:checks+=[ordered]@{check=$name;pass=[bool]$ok;detail="$detail"};if(!$ok){Write-Host "FAIL $name $detail"}}

$work=Join-Path $env:TEMP ("np-adaptive-"+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $work|Out-Null
Copy-Item -Recurse -Path (Join-Path $Stage '*') -Destination $work
New-Item -ItemType Directory -Force -Path $Output|Out-Null
$appdata=Join-Path $work 'appdata';$local=Join-Path $work 'localappdata'
New-Item -ItemType Directory -Path $appdata,$local|Out-Null
$regPath='HKCU:\Software\NonpareilPlus\ModelScale'
$saved=$null;if(Test-Path $regPath){$saved=(Get-ItemProperty -Path $regPath -Name $Model -ErrorAction SilentlyContinue).$Model}

# Key rectangles in design units, from the face itself.
# The skin's name is its KML title, e.g. "15C Adaptive".
$label=(Get-Content -Encoding UTF8 (Join-Path $work ('calculators\'+$Model+'-adaptive\'+$Model+'.kml'))|?{$_ -match '^\s*title\s+"([^"]*)"'}|Select-Object -First 1) -replace '^\s*title\s+"([^"]*)".*','$1'
# The face the skin opens with is the first one its KML names (a second one is
# the other orientation); Click below lays out whichever face the app
# shows at the client size (Select-Face).
$faceNames=@(Get-Content -Encoding UTF8 (Join-Path $work ('calculators\'+$Model+'-adaptive\'+$Model+'.kml'))|?{$_ -match '^\s*face\s+"([^"]*)"'}|%{$_ -replace '^\s*face\s+"([^"]*)".*','$1'})
$faceFile=Join-Path $work ('calculators\'+$Model+'-adaptive\'+$faceNames[0])
Check 'first-face-file' ($faceNames.Count -ge 1 -and $faceNames.Count -le 2 -and (Test-Path -LiteralPath $faceFile)) ($faceNames -join ',')
$face=Get-Content $faceFile
$keys=@{};$design=$null;$aspect=@(1.0,1.0)
foreach($line in $face){$t=$line -split '\s+'
 if($t[0] -eq 'size'){$design=@([double]$t[1],[double]$t[2])}
 if($t[0] -eq 'aspect'){$aspect=@([double]$t[1],[double]$t[2])}
 if($t[0] -eq 'key'){$keys[[int]$t[1]]=@([double]$t[2],[double]$t[3],[double]$t[4],[double]$t[5])}}
# Per model: key count, design width, ON (none: starts on), the keys of
# CLEAR 2 ENTER 3 + and of 3 + (as tools/test_web_adaptive.py's PROFILE). The
# Voyagers by default; the HP-41s start on (MEMORY LOST, which <- clears); the
# HP-01 is algebraic and always on (C 2 + 3 +, then 3 +).
$voyager=@{count=39;width=558;on=41;five=@(35,38,36,39,40);eight=@(39,40)}
$hp41=@{count=39;width=327;on=$null;five=@(44,73,41,74,61);eight=@(74,61)}
$profiles=@{'41c'=$hp41;'41cv'=$hp41;'41cx'=$hp41;'01'=@{count=28;width=444;on=$null;five=@(57,12,31,11,31);eight=@(11,31)}}
$prof=if($profiles.ContainsKey($Model)){$profiles[$Model]}else{$voyager}
Check 'face-keys' ($keys.Count -eq $prof.count -and $design[0] -eq $prof.width) "$($keys.Count) keys, design $design"
$skin=Read-AdaptiveSkin (Join-Path $work ('calculators\'+$Model+'-adaptive'));$script:face=$skin.faces[0]

$proc=$null
try {
 $psi=New-Object Diagnostics.ProcessStartInfo (Join-Path $work 'nonpareil.exe')
 $psi.WorkingDirectory=$work;$psi.UseShellExecute=$false
 $psi.EnvironmentVariables['APPDATA']=$appdata;$psi.EnvironmentVariables['LOCALAPPDATA']=$local
 $proc=[Diagnostics.Process]::Start($psi)
 $h=[IntPtr]::Zero
 for($i=0;$i -lt 100 -and $h -eq [IntPtr]::Zero;$i++){Start-Sleep -Milliseconds 200;$proc.Refresh();$h=$proc.MainWindowHandle}
 Check 'window' ($h -ne [IntPtr]::Zero) 'main window appeared'
 Wait-Painted $h -What 'launch'|Out-Null

 # 0. File > Choose Calculator lists each model at its default adaptive face.
 function MenuText($m,$i){$b=New-Object Text.StringBuilder 512;[UI]::GetMenuStringW($m,[uint32]$i,$b,512,0x400)|Out-Null;return $b.ToString()}
 $file=[UI]::GetSubMenu([UI]::GetMenu($h),0);$known=[IntPtr]::Zero
 for($i=0;$i -lt [UI]::GetMenuItemCount($file);$i++){if((MenuText $file $i) -eq '&Choose Calculator'){$known=[UI]::GetSubMenu($file,$i)}}
 Check 'known-menu' ($known -ne [IntPtr]::Zero) 'File > Choose Calculator'
 [UI]::SendMessage($h,0x117,$known,[IntPtr]0)|Out-Null   # WM_INITMENUPOPUP: rescan
 $entries=@();for($i=0;$i -lt [UI]::GetMenuItemCount($known);$i++){$entries+=,@((MenuText $known $i),[UI]::GetMenuItemID($known,$i))}
 # The prepared catalog gives the same family shown on Web and Android.
 $catalog=(Get-Content -Raw -Encoding UTF8 (Join-Path $work 'calculators/models.json') | ConvertFrom-Json).models
 $family=($catalog|Where-Object id -eq $Model).platform
 $expected="$label ($family)"
 $titles=@($entries|%{$_[0]});$at=[array]::IndexOf($titles,$expected)
 Check 'known-lists-adaptive' ($at -ge 0) ("{0} entries; '{1}' at {2}" -f $titles.Count,$expected,$at)
 $modelLabels=@($titles|Where-Object {$_.StartsWith("$label (")})
 Check 'known-adaptive-model-default' ($modelLabels.Count -eq 1 -and $modelLabels[0] -ceq $expected) "'$expected' is the only menu entry for this title"
 $script:known=[ordered]@{label=$label;position=$at;entries=$titles}
 if($at -ge 0){[UI]::PostMessage($h,0x111,[IntPtr]$entries[$at][1],[IntPtr]0)|Out-Null}   # WM_COMMAND
 $title='';for($i=0;$i -lt 50 -and $title -notmatch [regex]::Escape($label);$i++){Start-Sleep -Milliseconds 200
  $b=New-Object Text.StringBuilder 512;[UI]::GetWindowTextW($h,$b,512)|Out-Null;$title=$b.ToString()}
 Check 'opened-from-known-menu' ($title -match [regex]::Escape($label)) "window title '$title'"
 Wait-Painted $h -What 'opened'|Out-Null

 function ClientSize(){$c=New-Object UI+RECT;[UI]::GetClientRect($h,[ref]$c)|Out-Null;return @($c.R,$c.B)}
 function SetClient($cw,$ch){
  for($k=0;$k -lt 3;$k++){
   $o=New-Object UI+RECT;[UI]::GetWindowRect($h,[ref]$o)|Out-Null;$c=ClientSize
   [UI]::SetWindowPos($h,[IntPtr]::Zero,0,0,($o.R-$o.L)+$cw-$c[0],($o.B-$o.T)+$ch-$c[1],0x0016)|Out-Null # NOMOVE|NOZORDER|NOACTIVATE
   if(Wait-Until {$c=ClientSize;$c[0] -eq $cw -and $c[1] -eq $ch} -TimeoutMs 1500 -What 'client size'){break}}
  return ClientSize}
 function Click($code,$cw,$ch){
  # Centre of the key in the stretched layout of the face shown at this client
  # (0.19: the face is picked by shape); past the face's aspect limits
  # it is letterboxed and centred, as native/face.c np_face_resolve does.
  $c=ClientSize;$cw=$c[0];$ch=$c[1]   # the actual client rect (the size asked for is checked above)
  $script:face=Select-Face $skin $cw $ch $script:face
  $lp=Get-PointParam (Get-FaceKeyPoint $script:face $code $cw $ch)
  [UI]::PostMessage($h,0x201,[IntPtr]1,$lp)|Out-Null;Start-Sleep -Milliseconds 120
  [UI]::PostMessage($h,0x202,[IntPtr]0,$lp)|Out-Null;Start-Sleep -Milliseconds 150}   # shots wait for the frame (was 0.45 s)
 function Shot($name){
  Wait-Painted $h -What 'shot'|Out-Null   # was a fixed 0.7 s
  $c=ClientSize;$b=New-Object Drawing.Bitmap $c[0],$c[1];$g=[Drawing.Graphics]::FromImage($b);$dc=$g.GetHdc()
  $ok=[UI]::PrintWindow($h,$dc,3);$g.ReleaseHdc($dc);$g.Dispose()  # PW_CLIENTONLY|PW_RENDERFULLCONTENT
  $path=Join-Path $Output $name;$b.Save($path,[Drawing.Imaging.ImageFormat]::Png);$b.Dispose()
  $script:shots+=[ordered]@{file=$name;client=("{0}x{1}" -f $c[0],$c[1]);printwindow=$ok}}

 # 1. Free resizing: any client shape is accepted (no aspect lock) and the
 #    face is re-laid out; key clicks land at the stretched key centres.
 $c=SetClient 900 350;Check 'client-900x350' ($c[0] -eq 900 -and $c[1] -eq 350) "$c"
 Shot 'before-900x350.png'
 if($prof.on -ne $null){Click $prof.on 900 350;Wait-Painted $h -What 'after ON'|Out-Null}   # ON
 foreach($k in $prof.five){Click $k 900 350}       # CLEAR 2 ENTER 3 +
 Shot 'win32-900x350.png'
 $c=SetClient 558 600;Check 'client-558x600' ($c[0] -eq 558 -and $c[1] -eq 600) "$c"
 foreach($k in $prof.eight){Click $k 558 600}      # 3 +  -> 8
 Shot 'win32-558x600.png'
 foreach($size in @(@(558,350),@(1116,700),@(300,188))){
  $c=SetClient $size[0] $size[1];Check ("client-{0}x{1}" -f $size[0],$size[1]) ($c[0] -eq $size[0] -and $c[1] -eq $size[1]) "$c"
  Shot ("win32-{0}x{1}.png" -f $size[0],$size[1])}
 # 2. Live drag-resize cost seen from outside: 20 alternating sizes.
 $sw=[Diagnostics.Stopwatch]::StartNew()
 for($i=0;$i -lt 20;$i++){$cw=if($i%2){1280}else{1920};$ch=if($i%2){800}else{1080}
  $o=New-Object UI+RECT;[UI]::GetWindowRect($h,[ref]$o)|Out-Null;$cc=ClientSize
  [UI]::SetWindowPos($h,[IntPtr]::Zero,0,0,($o.R-$o.L)+$cw-$cc[0],($o.B-$o.T)+$ch-$cc[1],0x0016)|Out-Null}
 $sw.Stop();$per=$sw.Elapsed.TotalMilliseconds/20
 Check 'resize-responsive' ($per -lt 100) ("{0:N1} ms per synchronous resize+repaint" -f $per)
 $c=SetClient 1116 700;Shot 'win32-1116x700-after-drags.png'
 Check 'still-running' (!$proc.HasExited) 'process alive'
} finally {
 if($proc -and !$proc.HasExited){$proc.CloseMainWindow()|Out-Null;if(!$proc.WaitForExit(5000)){$proc.Kill()}}
 if($saved -ne $null){Set-ItemProperty -Path $regPath -Name $Model -Value $saved -Type DWord}
 elseif(Test-Path $regPath){Remove-ItemProperty -Path $regPath -Name $Model -ErrorAction SilentlyContinue}
 $exe=Get-FileHash (Join-Path $work 'nonpareil.exe') -Algorithm SHA256
 [ordered]@{model=$Model;known_calculators=$script:known;exe_sha256=$exe.Hash;checks=$script:checks;shots=$script:shots;
   passed=@($script:checks|?{$_.pass}).Count;total=$script:checks.Count}|ConvertTo-Json -Depth 5|Set-Content (Join-Path $Output 'result.json')
 Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue
}
Write-Host ("{0}/{1} checks pass" -f @($script:checks|?{$_.pass}).Count,$script:checks.Count)

} finally {
 try{Exit-NpRegistryGuard $npGuard -WaitChildren|Out-Null;Remove-Item -LiteralPath $npGuardDir -Recurse -Force -ErrorAction SilentlyContinue;Write-Host 'registry: HKCU\Software\NonpareilPlus restored exactly'}
 catch{Write-Host ('FAIL registry: '+$_.Exception.Message+' (snapshot kept in '+$npGuardDir+')');[Environment]::Exit(3)}
}
