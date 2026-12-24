# SPDX-License-Identifier: GPL-2.0-or-later
# Run only against a disposable extracted Windows package; owns its processes.
param([Parameter(Mandatory=$true)][string]$Stage)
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
Set-Location $Stage
Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes
Add-Type @'
using System;using System.Text;using System.Collections.Generic;using System.Runtime.InteropServices;
public class CardUI {
 [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
 [DllImport("user32.dll")] public static extern uint GetClipboardSequenceNumber();
 [DllImport("user32.dll")] public static extern bool IsWindow(IntPtr h);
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
 [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll")] public static extern int GetDlgCtrlID(IntPtr h);
 public static string Text(IntPtr h){var b=new StringBuilder(65536);SendMessage(h,13,(IntPtr)b.Capacity,b);return b.ToString();}
 public static string Class(IntPtr h){var b=new StringBuilder(256);GetClassName(h,b,b.Capacity);return b.ToString();}
 public static IntPtr[] Windows(int pid){var l=new List<IntPtr>();EnumWindows((h,p)=>{uint id;GetWindowThreadProcessId(h,out id);if(id==pid)l.Add(h);return true;},IntPtr.Zero);return l.ToArray();}
 public static IntPtr[] Children(IntPtr parent){var l=new List<IntPtr>();EnumChildWindows(parent,(h,p)=>{l.Add(h);return true;},IntPtr.Zero);return l.ToArray();}
}
'@
[CardUI]::SetProcessDPIAware()|Out-Null
function Assert($yes,$message){if(!$yes){throw $message}}
function Command($h,$id){[CardUI]::SendMessage($h,273,[IntPtr]$id,[IntPtr]::Zero)|Out-Null}
function Shot($h,$name){$r=New-Object CardUI+RECT;[CardUI]::GetWindowRect($h,[ref]$r)|Out-Null;$b=New-Object Drawing.Bitmap ($r.R-$r.L),($r.B-$r.T);$g=[Drawing.Graphics]::FromImage($b);$dc=$g.GetHdc();[CardUI]::PrintWindow($h,$dc,2)|Out-Null;$g.ReleaseHdc($dc);$g.Dispose();$b.Save((Join-Path $Stage $name));$b.Dispose()}



function Window($class) {return [CardUI]::Windows($process.Id)|Where-Object {[CardUI]::Class($_) -eq $class -and [CardUI]::IsWindowVisible($_)}|Select-Object -First 1}
function DialogFile($owner,$command,$file) {
 [CardUI]::PostMessage($owner,273,[IntPtr]$command,[IntPtr]::Zero)|Out-Null
 $until=[DateTime]::UtcNow.AddSeconds(6);$dialog=0
 do {Start-Sleep -Milliseconds 100;$dialog=Window '#32770'}until($dialog -or [DateTime]::UtcNow -gt $until)
 Assert ([bool]$dialog) 'File dialog opened'
 $edit=0
 do {Start-Sleep -Milliseconds 100;$edit=[CardUI]::Children($dialog)|Where-Object {[CardUI]::Class($_) -eq 'Edit' -and [CardUI]::GetDlgCtrlID($_) -in @(1148,1152,1001)}|Select-Object -First 1}until($edit -or [DateTime]::UtcNow -gt $until)
 if(!$edit){[CardUI]::Children($dialog)|ForEach-Object {Write-Output ('dialog '+[CardUI]::GetDlgCtrlID($_)+' '+[CardUI]::Class($_)+' '+[CardUI]::Text($_))}}
 Assert ([bool]$edit) 'File name edit found'
 [CardUI]::SetText($edit,12,[IntPtr]::Zero,$file)|Out-Null
 $closing=$dialog
 [CardUI]::PostMessage($dialog,273,[IntPtr]1,[IntPtr]::Zero)|Out-Null
 $until=[DateTime]::UtcNow.AddSeconds(6)
 do {Start-Sleep -Milliseconds 100;$dialog=Window '#32770'}while($dialog -and [DateTime]::UtcNow -lt $until)
 Assert (!$dialog) 'File dialog accepted'
 $until=[DateTime]::UtcNow.AddSeconds(5)
 while([CardUI]::IsWindow($closing) -and [DateTime]::UtcNow-lt$until){Start-Sleep -Milliseconds 20}
 Assert (![CardUI]::IsWindow($closing)) 'Common dialog destroyed'
 # A queued application command cannot reenter the still-unwinding handler like SendMessage.
 [Windows.Forms.Clipboard]::Clear();$sequence=[CardUI]::GetClipboardSequenceNumber()
 [CardUI]::PostMessage($main,273,[IntPtr]140,[IntPtr]::Zero)|Out-Null
 $until=[DateTime]::UtcNow.AddSeconds(5)
 while([CardUI]::GetClipboardSequenceNumber()-eq$sequence -and [DateTime]::UtcNow-lt$until){Start-Sleep -Milliseconds 20}
 Assert ([CardUI]::GetClipboardSequenceNumber()-ne$sequence) 'Queued command completion marker' 
}
function SelectRow($row) {
 [CardUI]::SendMessage($list,256,[IntPtr]36,[IntPtr]::Zero)|Out-Null
 for($i=0;$i -lt $row;$i++){[CardUI]::SendMessage($list,256,[IntPtr]40,[IntPtr]::Zero)|Out-Null}
 [CardUI]::SendMessage($list,4115,[IntPtr]$row,[IntPtr]::Zero)|Out-Null
}


Add-Type -AssemblyName System.Windows.Forms
$oldData=$env:APPDATA;$env:APPDATA=Join-Path $Stage ('pause-appdata-'+[Guid]::NewGuid().ToString('N'));New-Item -ItemType Directory -Force $env:APPDATA|Out-Null
$oldClip=[Windows.Forms.Clipboard]::GetDataObject();$process=$null
function CopyText {Command $main 140;Start-Sleep -Milliseconds 50;return [Windows.Forms.Clipboard]::GetText()}
function Report {Command $regs 1;Start-Sleep -Milliseconds 50;return [Windows.Forms.Clipboard]::GetText()}
function TypeKey($code) {[CardUI]::SendMessage($main,258,[IntPtr]$code,[IntPtr]::Zero)|Out-Null;Start-Sleep -Milliseconds 100;[CardUI]::SendMessage($main,257,[IntPtr]$code,[IntPtr]::Zero)|Out-Null;Start-Sleep -Milliseconds 250}
function Launch($m){$script:process=Start-Process ./nonpareil.exe -ArgumentList ('"'+(Join-Path $Stage ('faceplates/'+$m+'/'+$m+'.kml'))+'"') -PassThru;Start-Sleep -Seconds 2;$script:main=Window 'NonpareilNative';Assert ([bool]$main) ('Main '+$m)}
function CloseOwn {[CardUI]::PostMessage($main,16,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null;Assert ($process.WaitForExit(3000)) 'Own window closes'}
function Paused {return (([CardUI]::GetMenuState([CardUI]::GetMenu($main),105,0)-band8)-ne0)}
function Pixels($name) {
 $r=New-Object CardUI+RECT;[CardUI]::GetClientRect($main,[ref]$r)|Out-Null
 $scale=[Math]::Min($r.R/$skinW,$r.B/$skinH);$ox=($r.R-$skinW*$scale)/2;$oy=($r.B-$skinH*$scale)/2
 $x=[int]($ox+$lcdX*$scale);$y=[int]($oy+$lcdY*$scale);$w=[int]($lcdW*$scale);$h=[int]($lcdH*$scale)
 $b=New-Object Drawing.Bitmap $r.R,$r.B;$g=[Drawing.Graphics]::FromImage($b);$dc=$g.GetHdc();[CardUI]::PrintWindow($main,$dc,1)|Out-Null;$g.ReleaseHdc($dc);$g.Dispose()
 $crop=$b.Clone((New-Object Drawing.Rectangle $x,$y,$w,$h),[Drawing.Imaging.PixelFormat]::Format32bppArgb)
 $path=Join-Path $Stage ($model+'-'+$name+'.png');$crop.Save($path);$crop.Dispose();$b.Dispose();return (Get-FileHash $path).Hash
}
try {
 foreach($model in @('35','25','31e','10')) {
  $kml=Get-Content -Raw (Join-Path $Stage ('faceplates/'+$model+'/'+$model+'.kml'))
  $global=[regex]::Match($kml,'(?s)global\s+(.*?)\bend').Groups[1].Value;$imageName=[regex]::Match($global,'image\s+"([^"]+)"').Groups[1].Value
  $img=[Drawing.Image]::FromFile((Join-Path $Stage ('faceplates/'+$model+'/'+$imageName)));$skinW=$img.Width;$skinH=$img.Height;$img.Dispose()
  $d=[regex]::Match($kml,'(?s)\bdisplay\s+offset\s+(\d+)\s+(\d+)\s+size\s+(\d+)\s+(\d+)');Assert $d.Success 'LCD rectangle'
  $lcdX=[int]$d.Groups[1].Value;$lcdY=[int]$d.Groups[2].Value;$lcdW=[int]$d.Groups[3].Value;$lcdH=[int]$d.Groups[4].Value
  Launch $model;TypeKey 48;TypeKey 50;if($model-eq'10'){TypeKey 43}else{TypeKey 13};TypeKey 51;TypeKey 43
  Command $main 105;Assert (Paused) 'Paused baseline';$text=CopyText;Assert ($text-match'5') ('Result5 '+$model+' ['+$text+']')
  Command $main 106;$script:regs=Window 'NonpareilLiveRegisters';$baseline=Report;$pixels=Pixels 'before';$state=Join-Path $env:APPDATA ($model+'.nst');DialogFile $main 101 $state
  CloseOwn
  Launch $model;Command $main 105;Assert (Paused) 'Fresh paused';Command $main 106;$script:regs=Window 'NonpareilLiveRegisters'
  foreach($trial in @('fresh','repeat','stale')) {
   if($trial-eq'stale'){Command $main 105;TypeKey 56;Command $main 105;Assert ((CopyText)-ne$text) 'Stale display differs';Pixels 'stale-before'|Out-Null}
   DialogFile $main 102 $state
   Assert (Paused) ($model+' '+$trial+' remains paused');$baseline|Set-Content (Join-Path $Stage 'register-before.txt');(Report)|Set-Content (Join-Path $Stage 'register-after.txt');$got=CopyText;Write-Output ('TEXT '+$model+' '+$trial+' want['+$text+'] got['+$got+']');Pixels ($trial+'-diagnostic')|Out-Null;Assert ($got-eq$text) ($model+' '+$trial+' same display text')
   $actual=Report;if($actual-ne$baseline){$baseline|Set-Content (Join-Path $Stage 'register-before.txt');$actual|Set-Content (Join-Path $Stage 'register-after.txt')}
   Assert ($actual-eq$baseline) ($model+' '+$trial+' identical CPU/register report')
   $hash=Pixels $trial;Assert ($hash-eq$pixels) ($model+' '+$trial+' exact visible LCD pixels')
   Write-Output ('PASS actual Windows '+$model+' '+$trial+' paused state restore: identical LCD pixels/text/all-register report; ['+$text.Trim()+']')
  }
  CloseOwn
 }
}finally{if($process-and!$process.HasExited){$process.Kill();$process.WaitForExit()};$env:APPDATA=$oldData;if($oldClip){[Windows.Forms.Clipboard]::SetDataObject($oldClip,$true)}}

} finally {
 try{Exit-NpRegistryGuard $npGuard -WaitChildren|Out-Null;Remove-Item -LiteralPath $npGuardDir -Recurse -Force -ErrorAction SilentlyContinue;Write-Host 'registry: HKCU\Software\NonpareilPlus restored exactly'}
 catch{Write-Host ('FAIL registry: '+$_.Exception.Message+' (snapshot kept in '+$npGuardDir+')');[Environment]::Exit(3)}
}
