# SPDX-License-Identifier: GPL-2.0-or-later
# Choose Calculator now lists each adaptive face after its model, so KnownIndex counts those entries.
# 0.19 gate: the package ships only calculators\<id>-adaptive\<id>.kml (one skin per model,
# no button lines, no background PNG): keys and the display rectangle come from the face (face_keys.ps1, staged
# beside this script), laid out for the window's actual client rect; KnownIndex follows np_known_scan.
# Choose Calculator resume + the UTF-8 Module Information check.
# Derived from the first runtime checks: menu separators, icons, fonts, listing windows,
# PNG paper export, embedded paper scaling, Step
# One Instruction, Paste Stack label.
# Own processes/windows only; bounded waits; child APPDATA/LOCALAPPDATA redirected;
# HKCU ModelScale values backed up and restored, and the whole HKCU\Software\NonpareilPlus key snapshotted
# and restored exactly (registry_guard.ps1, staged beside this script);
# the clipboard is never accessed.
param([Parameter(Mandatory=$true)][string]$Root,[Parameter(Mandatory=$true)][string]$Output)
# Gate waits and timing (0.19): ready-condition waits; sleeps and launches by call site when the gate sets NP_GATE_TIMING.
$npDir=Split-Path -Parent $MyInvocation.MyCommand.Path;$npTiming=@((Join-Path $npDir 'gate_timing.ps1'),(Join-Path $npDir 'windows-runtime\gate_timing.ps1'),(Join-Path $npDir '..\tools\windows-runtime\gate_timing.ps1'))|?{Test-Path -LiteralPath $_}|Select-Object -First 1;if(!$npTiming){throw 'gate_timing.ps1 (waits, timing) not found beside this script or in windows-runtime\'};. $npTiming
. (Join-Path $PSScriptRoot 'registry_guard.ps1')   # whole-key HKCU snapshot and exact restore
. (Join-Path $PSScriptRoot 'face_keys.ps1')        # adaptive face key geometry
$npGuard=Enter-NpRegistryGuard -Directory $Output   # before anything can change the key
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;using System.Text;using System.Collections.Generic;using System.Runtime.InteropServices;
public class UI {
 [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
 public delegate bool CB(IntPtr h,IntPtr p);
 [DllImport("user32.dll")] static extern bool EnumWindows(CB c,IntPtr p);
 [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr h,CB c,IntPtr p);
 [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h,out uint p);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h,StringBuilder b,int n);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr h,StringBuilder b,int n);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr SendMessage(IntPtr h,uint m,IntPtr w,StringBuilder b);
 [DllImport("user32.dll",CharSet=CharSet.Unicode,EntryPoint="SendMessageW")] public static extern IntPtr SetText(IntPtr h,uint m,IntPtr w,string b);
 [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern int GetDlgCtrlID(IntPtr h);
 [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr h,int id);
 [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h,IntPtr after,int x,int y,int width,int height,uint flags);
 [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h,out RECT r);
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h,out RECT r);
 [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h,IntPtr dc,uint flags);
 [DllImport("user32.dll")] public static extern IntPtr GetMenu(IntPtr h);
 [DllImport("user32.dll")] public static extern IntPtr GetSubMenu(IntPtr h,int pos);
 [DllImport("user32.dll")] public static extern int GetMenuItemCount(IntPtr h);
 [DllImport("user32.dll")] public static extern uint GetMenuItemID(IntPtr h,int pos);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetMenuString(IntPtr h,uint id,StringBuilder b,int n,uint flags);
 [DllImport("user32.dll")] public static extern IntPtr GetClassLongPtr(IntPtr h,int index);
 [DllImport("user32.dll")] public static extern bool DrawIconEx(IntPtr dc,int x,int y,IntPtr icon,int w,int h,uint step,IntPtr brush,uint flags);
 [DllImport("user32.dll")] public static extern int GetSystemMetrics(int i);
 [DllImport("user32.dll")] public static extern bool IsWindowUnicode(IntPtr h);
 public struct RECT{public int L,T,R,B;}
 public static string GetText(IntPtr h){int n=(int)SendMessage(h,0x0E,IntPtr.Zero,IntPtr.Zero);var b=new StringBuilder(n+2);SendMessage(h,0x0D,(IntPtr)(n+1),b);return b.ToString();}
 public static string Text(IntPtr h){var b=new StringBuilder(4096);GetWindowText(h,b,b.Capacity);return b.ToString();}
 public static string Class(IntPtr h){var b=new StringBuilder(256);GetClassName(h,b,b.Capacity);return b.ToString();}
 public static string MenuText(IntPtr m,int pos){var b=new StringBuilder(512);GetMenuString(m,(uint)pos,b,b.Capacity,0x400);return b.ToString();}
 public static IntPtr[] Windows(int pid){var l=new List<IntPtr>();EnumWindows((h,p)=>{uint id;GetWindowThreadProcessId(h,out id);if(id==pid)l.Add(h);return true;},IntPtr.Zero);return l.ToArray();}
 public static IntPtr[] Children(IntPtr parent){var l=new List<IntPtr>();EnumChildWindows(parent,(h,p)=>{l.Add(h);return true;},IntPtr.Zero);return l.ToArray();}
}
'@
[UI]::SetProcessDPIAware()|Out-Null
function Assert($yes,$message){if(!$yes){throw $message}}
function Command($h,$id){[UI]::SendMessage($h,273,[IntPtr]$id,[IntPtr]::Zero)|Out-Null}   # SendMessage returns once the command is handled (was +300 ms)
$script:records=@();$script:notes=@();$script:checks=@()
function Check($name,$ok,$detail){$script:checks+=[ordered]@{check=$name;pass=[bool]$ok;detail="$detail"};Assert $ok ("FAIL "+$name+": "+$detail)}
function Shot($h,$name){
 Wait-Painted $h -What 'shot'|Out-Null   # was a fixed 0.7 s
 $r=New-Object UI+RECT;[UI]::GetWindowRect($h,[ref]$r)|Out-Null
 $b=New-Object Drawing.Bitmap ($r.R-$r.L),($r.B-$r.T);$g=[Drawing.Graphics]::FromImage($b);$dc=$g.GetHdc()
 [UI]::PrintWindow($h,$dc,2)|Out-Null;$g.ReleaseHdc($dc);$g.Dispose()
 $path=Join-Path $Output $name;$b.Save($path,[Drawing.Imaging.ImageFormat]::Png);$b.Dispose()
 $c=New-Object UI+RECT;[UI]::GetClientRect($h,[ref]$c)|Out-Null
 $script:records+=[ordered]@{file=$name;client=("{0}x{1}" -f $c.R,$c.B)}
}
function Chars($h,$text){foreach($ch in $text.ToCharArray()){[UI]::SendMessage($h,258,[IntPtr][int]$ch,[IntPtr]::Zero)|Out-Null;Start-Sleep -Milliseconds 250;[UI]::SendMessage($h,257,[IntPtr][int]$ch,[IntPtr]::Zero)|Out-Null;Start-Sleep -Milliseconds 600}}
function Press($h,$dir,$model,$id){
 # The adaptive KML has no button lines; key $id is the face's "key" rectangle, laid out
 # for the window's actual client rect (face_keys.ps1). Posted to the app's own window only.
 $skin=Read-AdaptiveSkin (Join-Path $dir ('calculators/'+$model+'-adaptive'))
 $r=New-Object UI+RECT;[UI]::GetClientRect($h,[ref]$r)|Out-Null
 $pt=Get-PointParam (Get-FaceKeyPoint (Select-Face $skin $r.R $r.B) ([int]$id) $r.R $r.B)
 [UI]::PostMessage($h,0x201,[IntPtr]1,$pt)|Out-Null;Start-Sleep -Milliseconds 150;[UI]::PostMessage($h,0x202,[IntPtr]::Zero,$pt)|Out-Null;Start-Sleep -Milliseconds 500
}
function Fractional($h,$factor){
 $c=New-Object UI+RECT;[UI]::GetClientRect($h,[ref]$c)|Out-Null;$w=New-Object UI+RECT;[UI]::GetWindowRect($h,[ref]$w)|Out-Null
 [UI]::SetWindowPos($h,[IntPtr]::Zero,0,0,($w.R-$w.L)+[int]($c.R*($factor-1)),($w.B-$w.T)+[int]($c.B*($factor-1)),6)|Out-Null;Start-Sleep -Milliseconds 500
}
function Settings($scaling){ # precomputed np_window_settings v2 records (TITLE|MENU, dialect 0)
 $dir=Join-Path $script:appdata 'NonpareilPlus';New-Item -ItemType Directory -Force $dir|Out-Null
 Copy-Item -LiteralPath (Join-Path $PSScriptRoot ('settings-'+$scaling+'.bin')) (Join-Path $dir 'settings-v1.bin') -Force
}
function Launch($exe,$kml){
 # Start every launch at the skin's 1x size: the shell persists each model's scale on close.
 foreach($m in $models){Remove-ItemProperty 'HKCU:\Software\NonpareilPlus\ModelScale' $m -ErrorAction SilentlyContinue}
 $script:process=if($kml){Start-Process $exe -ArgumentList @('"'+$kml+'"') -PassThru}else{Start-Process $exe -PassThru}
 $until=[DateTime]::UtcNow.AddSeconds(10);$main=[IntPtr]::Zero
 do{Start-Sleep -Milliseconds 200;$main=[UI]::Windows($script:process.Id)|Where-Object {[UI]::Class($_) -eq 'NonpareilNative' -and [UI]::IsWindowVisible($_)}|Select-Object -First 1}until($main -or [DateTime]::UtcNow -gt $until)
 Assert ([bool]$main) 'main window';Wait-Painted $main -What 'launch'|Out-Null;return $main
}
function Close($main){ # a changed calculator asks: Don't Save
 [UI]::PostMessage($main,16,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null;$end=[DateTime]::UtcNow.AddSeconds(5)
 while(!$script:process.HasExited -and [DateTime]::UtcNow -lt $end){
  foreach($h in [UI]::Windows($script:process.Id)){if([UI]::Class($h) -eq '#32770' -and [UI]::Text($h) -eq 'Save Changes'){[UI]::SendMessage($h,273,[IntPtr]7,[IntPtr]::Zero)|Out-Null}}
  Start-Sleep -Milliseconds 200}
 if(!$script:process.HasExited){Stop-Process -Id $script:process.Id};$script:process=$null}
function Owned($class,$title){
 $until=[DateTime]::UtcNow.AddSeconds(6);$h=$null
 do{$h=[UI]::Windows($script:process.Id)|Where-Object {[UI]::Class($_) -eq $class -and [UI]::IsWindowVisible($_) -and (!$title -or [UI]::Text($_) -like $title)}|Select-Object -First 1;if(!$h){Start-Sleep -Milliseconds 100}}until($h -or [DateTime]::UtcNow -gt $until)
 return $h
}
function MenuAudit($main,$label){
 $menu=[UI]::GetMenu($main);$out=@()
 foreach($top in 0..([UI]::GetMenuItemCount($menu)-1)){
  $sub=[UI]::GetSubMenu($menu,$top);$items=@()
  for($i=0;$i -lt [UI]::GetMenuItemCount($sub);$i++){
   $text=[UI]::MenuText($sub,$i);$id=[UI]::GetMenuItemID($sub,$i)
   $items+=$(if($text -eq '' -and $id -eq 0){'-'}else{$text})
  }
  $seq=($items|ForEach-Object {if($_ -eq '-'){'-'}else{'x'}}) -join ''
  $bad=$seq.StartsWith('-') -or $seq.EndsWith('-') -or $seq.Contains('--')
  Check ("menu separators "+$label+" "+[UI]::MenuText($menu,$top)) (!$bad) ($items -join ' | ')
  $out+=[ordered]@{model=$label;menu=[UI]::MenuText($menu,$top);items=$items}
 }
 return $out
}
function FontFace($hwnd){$f=[UI]::SendMessage($hwnd,0x31,[IntPtr]::Zero,[IntPtr]::Zero);if($f -eq [IntPtr]::Zero){return '(system)'};$font=[Drawing.Font]::FromHfont($f);$n=$font.Name;$font.Dispose();return $n}
function IconShot($icon,$size,$name){
 $b=New-Object Drawing.Bitmap $size,$size;$g=[Drawing.Graphics]::FromImage($b);$g.Clear([Drawing.Color]::FromArgb(255,200,200,200));$dc=$g.GetHdc()
 [UI]::DrawIconEx($dc,0,0,$icon,$size,$size,0,[IntPtr]::Zero,3)|Out-Null;$g.ReleaseHdc($dc);$g.Dispose()
 $path=Join-Path $Output $name;$b.Save($path,[Drawing.Imaging.ImageFormat]::Png);$b.Dispose();return (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash
}

# The display rectangle is the face's "display X Y W H" line (design units), mapped to
# client pixels the way np_face_resolve lays the face out (stretch, letterbox past "aspect").
function DisplayRect($h,$model){
 $skin=Read-AdaptiveSkin (Join-Path $cal ($model+'-adaptive'))
 $c=New-Object UI+RECT;[UI]::GetClientRect($h,[ref]$c)|Out-Null;$cw=$c.R;$ch=$c.B
 $face=Select-Face $skin $cw $ch
 $d=@([IO.File]::ReadAllLines($face.path)|?{$_ -match '^\s*display\s'}|Select-Object -First 1) -split '\s+'|?{$_}
 Assert ($d.Count -ge 5) ('no display line in '+$face.path)
 $sx=$cw/$face.width;$sy=$ch/$face.height
 if($sx/$sy -gt $face.aspect[1]){$sx=$sy*$face.aspect[1]}elseif($sx/$sy -lt $face.aspect[0]){$sy=$sx/$face.aspect[0]}
 $ox=($cw-$face.width*$sx)/2;$oy=($ch-$face.height*$sy)/2
 $x=[int][math]::Floor($ox+[double]$d[1]*$sx);$y=[int][math]::Floor($oy+[double]$d[2]*$sy)
 $w=[math]::Min([int][math]::Ceiling([double]$d[3]*$sx),$cw-$x);$hh=[math]::Min([int][math]::Ceiling([double]$d[4]*$sy),$ch-$y)
 return @($x,$y,$w,$hh)
}
function DisplayCrop($h){$d=DisplayRect $h '15c';return ClientCrop $h $d[0] $d[1] $d[2] $d[3]}
function ClientCrop($h,$x,$y,$w,$hh){ # client-coordinate crop of the client area
 $r=New-Object UI+RECT;[UI]::GetWindowRect($h,[ref]$r)|Out-Null
 $b=New-Object Drawing.Bitmap ($r.R-$r.L),($r.B-$r.T);$g=[Drawing.Graphics]::FromImage($b);$dc=$g.GetHdc()
 [UI]::PrintWindow($h,$dc,1)|Out-Null;$g.ReleaseHdc($dc);$g.Dispose()  # PW_CLIENTONLY
 $c=New-Object UI+RECT;[UI]::GetClientRect($h,[ref]$c)|Out-Null
 $ms=New-Object IO.MemoryStream;$crop=$b.Clone((New-Object Drawing.Rectangle $x,$y,$w,$hh),$b.PixelFormat);$crop.Save($ms,[Drawing.Imaging.ImageFormat]::Png);$crop.Dispose();$b.Dispose()
 return [Convert]::ToBase64String((New-Object Security.Cryptography.SHA256Managed).ComputeHash($ms.ToArray()))
}
function KnownSkin($d,$m){(Test-Path (Join-Path $d.FullName ($m+'.kml'))) -and (Test-Path (Join-Path $d.FullName ($m+'.ncd')))}
function KnownIndex($model){
 # Choose Calculator order (native/win32_calculators.h np_known_scan): by model id;
 # per model its adaptive skin first (<id>-adaptive\<id>.kml, the default, no stock skin needed),
 # then a stock skin (<id>\<id>.kml), then another skin (<model>-<skin>\<model>.kml, not
 # -landscape/-portrait/-portrait-adaptive); ties by path. The model's entry is its adaptive skin.
 $items=@()
 foreach($d in Get-ChildItem $cal -Directory){$n=$d.Name
  if($n -cnotmatch '^[0-9A-Za-z_-]{1,63}$'){continue}
  if($n -match '^(.+)-adaptive$'){if(KnownSkin $d $Matches[1]){$items+=,@($Matches[1],0,$d.FullName)};continue}
  if(KnownSkin $d $n){$items+=,@($n,1,$d.FullName);continue}
  for($i=$n.IndexOf('-');$i -gt 0;$i=$n.IndexOf('-',$i+1)){$skin=$n.Substring($i+1)
   if($skin -in @('landscape','portrait','portrait-adaptive')){continue}
   if(KnownSkin $d $n.Substring(0,$i)){$items+=,@($n.Substring(0,$i),2,$d.FullName);break}}}
 $keys=[string[]]@($items|ForEach-Object {$_[0]+[char]0+$_[1]+[char]0+$_[2]});[Array]::Sort($keys,[StringComparer]::Ordinal)
 for($i=0;$i -lt $keys.Count;$i++){if($keys[$i].StartsWith($model+[char]0+'0'+[char]0,[StringComparison]::Ordinal)){return $i}}
 return -1
}
function Dialog($title,$seconds){
 $until=[DateTime]::UtcNow.AddSeconds($seconds);$d=$null
 do{Start-Sleep -Milliseconds 150;$d=[UI]::Windows($script:process.Id)|Where-Object {[UI]::Class($_) -eq '#32770' -and [UI]::IsWindowVisible($_) -and (!$title -or [UI]::Text($_) -eq $title)}|Select-Object -First 1}until($d -or [DateTime]::UtcNow -gt $until)
 return $d
}
function DialogText($d){($([UI]::Children($d)|Where-Object {[UI]::Class($_) -eq 'Static'}|ForEach-Object {[UI]::Text($_)}) -join ' | ')}
function SaveAs($main,$id,$target){
 [UI]::PostMessage($main,273,[IntPtr]$id,[IntPtr]::Zero)|Out-Null;$d=Dialog $null 8;Check ('file dialog for command '+$id) ([bool]$d) ''
 $all=[UI]::Children($d);$name=$all|Where-Object {[UI]::Class($_) -eq 'Edit' -and [UI]::GetDlgCtrlID($_) -eq 1001}|Select-Object -First 1
 [UI]::SetText($name,0x0C,[IntPtr]::Zero,$target)|Out-Null
 $ok=$all|Where-Object {[UI]::GetDlgCtrlID($_) -eq 1 -and [UI]::Class($_) -eq 'Button'}|Select-Object -First 1;[UI]::SendMessage($ok,245,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null
 Wait-Until {!([UI]::IsWindowVisible($d))} -TimeoutMs 5000 -What 'save dialog closed'|Out-Null   # was 1.2 s
}
New-Item -ItemType Directory -Force $Output|Out-Null
$models=@('15c','35','41cv')
$scaleKey='HKCU:\Software\NonpareilPlus\ModelScale';$stateKey='HKCU:\Software\NonpareilPlus\LastState'
$backup=@{};foreach($k in @($scaleKey,$stateKey)){foreach($m in $models){try{$backup[$k+'|'+$m]=(Get-ItemPropertyValue $k $m -ErrorAction Stop)}catch{$backup[$k+'|'+$m]=$null}}}
$oldApp=$env:APPDATA;$oldLocal=$env:LOCALAPPDATA
$script:appdata=Join-Path $Output 'child-appdata';$local=Join-Path $Output 'child-localappdata'
New-Item -ItemType Directory -Force $script:appdata,$local|Out-Null;$env:APPDATA=$script:appdata;$env:LOCALAPPDATA=$local
$exe=Join-Path $Root 'nonpareil.exe';$cal=Join-Path $Root 'calculators'
$status='PASS';$script:process=$null
try {
 foreach($m in $models){Remove-ItemProperty $stateKey $m -ErrorAction SilentlyContinue}
 # The stock KML's display block is gone; the crop is the face's display rectangle
 # at the window's actual client size (DisplayRect), recorded per launch below.
 # Fresh 15C reference display
 Settings 'ask-exitsave';$main=Launch $exe (Join-Path $cal '15c-adaptive/15c.kml');Press $main $Root '15c' '41';Wait-Painted $main -What 'after ON'|Out-Null
 $script:notes+=('15c display rect (client px) '+((DisplayRect $main '15c') -join ','))
 $fresh=DisplayCrop $main;Shot $main '15c-fresh.png'
 Chars $main "123`r456";Wait-Painted $main -What 'after keys'|Out-Null;$before=DisplayCrop $main;Shot $main '15c-before-close.png'
 Check '15C display changed by typing' ($before -ne $fresh) ''
 Close $main
 $auto=Get-ChildItem (Join-Path $local 'NonpareilPlus\Autosave') -Filter '*-15c.nst' -ErrorAction SilentlyContinue
 Check 'AutoSaveOnExit wrote a 15c recovery autosave' (@($auto).Count -ge 1) (($auto|ForEach-Object Name) -join ',')
 $index=KnownIndex '15c';Check 'Choose Calculator index of 15c' ($index -ge 0) $index
 # Ask -> Yes resumes
 $main=Launch $exe $null;[UI]::PostMessage($main,273,[IntPtr](30000+$index),[IntPtr]::Zero)|Out-Null
 $d=Dialog 'Choose Calculator' 8;Check 'Ask policy prompts' ([bool]$d) '';$text=DialogText $d;$script:notes+=('ask prompt: '+$text)
 Check 'prompt names the recovery autosave' ($text -like '*Recovery autosave*' -and $text -like '*-15c.nst*') $text
 Shot $d 'known-ask-prompt.png'
 [UI]::SendMessage($d,273,[IntPtr]6,[IntPtr]::Zero)|Out-Null  # IDYES
 Wait-Until {(DisplayCrop $main) -eq $before} -TimeoutMs 5000 -What 'resumed display'|Out-Null   # was a fixed 1.5 s
 $resumed=DisplayCrop $main;Shot $main '15c-resumed.png'
 Check 'Yes resumes: display equals the pre-close display (456)' ($resumed -eq $before) ''
 Close $main
 # Ask -> No starts fresh. Without exit-save: with it, closing this fresh
 # calculator would itself become the model's newest state (correctly).
 Settings 'ask';$main=Launch $exe $null;[UI]::PostMessage($main,273,[IntPtr](30000+$index),[IntPtr]::Zero)|Out-Null
 $d=Dialog 'Choose Calculator' 8;Check 'Ask policy prompts again' ([bool]$d) ''
 [UI]::SendMessage($d,273,[IntPtr]7,[IntPtr]::Zero)|Out-Null  # IDNO
 Wait-Until {!([UI]::IsWindowVisible($d))} -TimeoutMs 5000 -What 'prompt closed'|Out-Null;Wait-Painted $main -What 'opened'|Out-Null
 Press $main $Root '15c' '41';Wait-Painted $main -What 'after ON'|Out-Null;$no=DisplayCrop $main;Shot $main '15c-no-fresh.png'
 Check 'No starts a new calculator' ($no -eq $fresh) ''
 Close $main
 # Always resume: no prompt
 Settings 'resume-exitsave';$main=Launch $exe $null;[UI]::PostMessage($main,273,[IntPtr](30000+$index),[IntPtr]::Zero)|Out-Null
 $d=Dialog 'Choose Calculator' 3;Check 'Always resume: no prompt' (!$d) ''
 $until=[DateTime]::UtcNow.AddSeconds(5);do{Start-Sleep -Milliseconds 300;$always=DisplayCrop $main}until($always -eq $before -or [DateTime]::UtcNow -gt $until)
 Shot $main '15c-always-resume.png'
 $script:notes+=('autosaves before always-resume: '+((Get-ChildItem (Join-Path $local 'NonpareilPlus\Autosave') -Filter '*.nst'|Sort-Object LastWriteTimeUtc|ForEach-Object {$_.Name+'@'+$_.LastWriteTimeUtc.ToString('HH:mm:ss.fff')}) -join ', '))
 Check 'Always resume restores the pre-close display' ($always -eq $before) '';Close $main
 # Always fresh: no prompt
 Settings 'fresh-exitsave';$main=Launch $exe $null;[UI]::PostMessage($main,273,[IntPtr](30000+$index),[IntPtr]::Zero)|Out-Null
 $d=Dialog 'Choose Calculator' 3;Check 'Always fresh: no prompt' (!$d) '';Wait-Painted $main -What 'opened'|Out-Null
 Press $main $Root '15c' '41';Wait-Painted $main -What 'after ON'|Out-Null;$f2=DisplayCrop $main;Check 'Always fresh starts a new calculator' ($f2 -eq $fresh) '';Close $main
 # User state: Save State As on the HP-35 is remembered and offered
 Settings 'ask';$main=Launch $exe (Join-Path $cal '35-adaptive/35.kml');Chars $main '7';Wait-Painted $main -What 'after keys'|Out-Null
 $userState=Join-Path $Output 'my-35.nst';SaveAs $main 101 $userState
 Wait-Until {Test-Path $userState} -TimeoutMs 6000 -What 'state file written'|Out-Null;Check 'user state saved' (Test-Path $userState) ''   # 0.19 final: the app writes the file after the dialog closes
 $remembered=(Get-ItemPropertyValue $stateKey '35' -ErrorAction SilentlyContinue);Check 'LastState remembers the user state' ($remembered -eq $userState) $remembered
 Close $main
 $main=Launch $exe $null;[UI]::PostMessage($main,273,[IntPtr](30000+(KnownIndex '35')),[IntPtr]::Zero)|Out-Null
 $d=Dialog 'Choose Calculator' 8;$text=DialogText $d;$script:notes+=('35 prompt: '+$text)
 Check 'prompt offers the user state' ($text -like '*Your saved state*' -and $text -like '*my-35.nst*') $text
 [UI]::SendMessage($d,273,[IntPtr]2,[IntPtr]::Zero)|Out-Null  # IDCANCEL
 Wait-Until {!([UI]::IsWindowVisible($d))} -TimeoutMs 5000 -What 'prompt closed'|Out-Null
 Check 'Cancel keeps no calculator open' ([UI]::Text($main) -eq 'Nonpareil+') ([UI]::Text($main))
 Close $main
 # --- HP-41 Module Information with a UTF-8 FAT name (test module) ---
 Settings 'ask';$main=Launch $exe (Join-Path $cal '41cv-adaptive/41cv.kml')   # Adaptive skin
 [UI]::PostMessage($main,273,[IntPtr]117,[IntPtr]::Zero)|Out-Null;$d=Dialog $null 8;Check 'Load HP-41 Module dialog' ([bool]$d) ''
 Wait-Until {@([UI]::Children($d)).Count -gt 0} -What 'dialog filled'|Out-Null;$all=[UI]::Children($d)   # was 0.5 s
 $name=$all|Where-Object {[UI]::Class($_) -eq 'Edit' -and [UI]::GetDlgCtrlID($_) -eq 1001}|Select-Object -First 1
 if(!$name){$combo=$all|Where-Object {[UI]::GetDlgCtrlID($_) -eq 1148}|Select-Object -First 1;if($combo){$name=[UI]::Children($combo)|Where-Object {[UI]::Class($_) -eq 'Edit'}|Select-Object -First 1}}
 $script:notes+=('open dialog children: '+(@($all|ForEach-Object {[UI]::Class($_)+'#'+[UI]::GetDlgCtrlID($_)}) -join ','))
 Check 'Open dialog file name box' ([bool]$name) ''
 [UI]::SetText($name,0x0C,[IntPtr]::Zero,(Join-Path $PSScriptRoot 'module-utf8.mod'))|Out-Null
 $ok=$all|Where-Object {[UI]::GetDlgCtrlID($_) -eq 1 -and [UI]::Class($_) -eq 'Button'}|Select-Object -First 1;[UI]::SendMessage($ok,245,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null
 Check 'no module error box' (!(Dialog 'Modules' 1)) ''   # 0.19 polling: Dialog already waits 1 s for an error box
 Command $main 151;$info=Owned 'NonpareilListing' 'HP-41 Module Information';Check 'Module Information window' ([bool]$info) ''
 $edit=[UI]::GetDlgItem($info,1);$report=[UI]::GetText($edit)
 [IO.File]::WriteAllText((Join-Path $Output 'module-information.txt'),$report,[Text.Encoding]::UTF8)
 Check 'report has the Latin-1 header as Unicode' ($report.Contains((@('Caf',[char]0xE9,' Pac ',[char]0xA9) -join ''))) ''
 Check 'report has the MCODE FAT name with Sigma, micro, up arrow' ($report.Contains((@([char]0x3A3,'A',[char]0xB5,[char]0x2191,'BCDE') -join ''))) ''
 Check 'report has the USER CODE label x-bar, not-equal, Sigma' ($report.Contains((@('x',[char]0x304,[char]0x2260,[char]0x3A3) -join ''))) ''
 Check 'Module Information edit is a Unicode window' ([UI]::IsWindowUnicode($edit)) ''
 $face=FontFace $edit;Check 'Module Information font' ($face -in @('Consolas','Courier New')) $face
 Shot $info 'module-information-utf8.png'
 Command $main 150;$pages=Owned 'NonpareilListing' 'HP-41 ROM Page View';Shot $pages 'rom-page-view-utf8.png'
 Close $main
}catch{$status='FAIL: '+$_.Exception.Message+' @line '+$_.InvocationInfo.ScriptLineNumber+': '+$_.InvocationInfo.Line.Trim()}
finally{
 if($script:process -and !$script:process.HasExited){Stop-Process -Id $script:process.Id}
 foreach($e in $backup.GetEnumerator()){$k,$m=$e.Key.Split('|');if($null -eq $e.Value){Remove-ItemProperty $k $m -ErrorAction SilentlyContinue}else{Set-ItemProperty $k $m $e.Value}}
 $npRegistry='restored exactly';try{Exit-NpRegistryGuard $npGuard -Wait @($script:process)|Out-Null}catch{$npRegistry='FAIL '+$_.Exception.Message;Write-Host $npRegistry}
 if($npRegistry -ne 'restored exactly'){$status='FAIL';$script:notes+=$npRegistry}
 $env:APPDATA=$oldApp;$env:LOCALAPPDATA=$oldLocal
}
[ordered]@{status=$status;registry=$npRegistry;checks=$script:checks;records=$script:records;notes=$script:notes;clipboard='not accessed'}|ConvertTo-Json -Depth 5|Set-Content -Encoding UTF8 (Join-Path $Output 'result.json')
Write-Output $status
