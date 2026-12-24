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
public class CardUI {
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
 [DllImport("user32.dll")] static extern IntPtr GetDC(IntPtr h);
 [DllImport("user32.dll")] static extern int ReleaseDC(IntPtr h,IntPtr dc);
 [DllImport("user32.dll")] static extern uint GetSysColor(int index);
 [DllImport("gdi32.dll")] static extern uint GetPixel(IntPtr dc,int x,int y);
 public static bool PreviewRightEdgePainted(IntPtr h) {
  RECT r;if(!GetClientRect(h,out r) || r.R<60)return false;
  IntPtr dc=GetDC(h);
  try {
   uint px=GetPixel(dc,r.R-24,r.B/2);
   return px!=0xffffffff && px!=GetSysColor(15);
  }finally{ReleaseDC(h,dc);}
 }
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
function Shot($h,$name){$r=New-Object CardUI+RECT;[CardUI]::GetWindowRect($h,[ref]$r)|Out-Null;$b=New-Object Drawing.Bitmap ($r.R-$r.L),($r.B-$r.T);$g=[Drawing.Graphics]::FromImage($b);$dc=$g.GetHdc();[CardUI]::PrintWindow($h,$dc,2)|Out-Null;$g.ReleaseHdc($dc);$g.Dispose();$b.Save((Join-Path $PSScriptRoot $name));$b.Dispose()}



function Window($class) {return [CardUI]::Windows($process.Id)|Where-Object {[CardUI]::Class($_) -eq $class -and [CardUI]::IsWindowVisible($_)}|Select-Object -First 1}
function SelectRow($row) {
 [CardUI]::SendMessage($list,256,[IntPtr]36,[IntPtr]::Zero)|Out-Null
 for($i=0;$i -lt $row;$i++){[CardUI]::SendMessage($list,256,[IntPtr]40,[IntPtr]::Zero)|Out-Null}
 [CardUI]::SendMessage($list,4115,[IntPtr]$row,[IntPtr]::Zero)|Out-Null
}
$process=$null;$oldData=$env:APPDATA;$env:APPDATA=Join-Path $PSScriptRoot 'card-appdata';New-Item -ItemType Directory -Force $env:APPDATA|Out-Null
$key='HKCU:\Software\NonpareilPlus\ModelZoom';try {$oldScale=Get-ItemPropertyValue $key '65' -ErrorAction Stop}catch{$oldScale=$null}
# A folder added to cards/ is a collection at the next start: 120 explicitly synthetic UI entries,
# not new pacs. Card Library is a read-only browser (no Add library, labels or export).
$userFolder=Join-Path $PSScriptRoot 'cards/ui-120'
$expected=0
Get-ChildItem (Join-Path $PSScriptRoot 'cards') -Directory|ForEach-Object {
 $m=Join-Path $_.FullName 'manifest.xml'
 if(Test-Path -LiteralPath $m){[xml]$x=Get-Content -Raw -LiteralPath $m;$expected+=@($x.library.card|Where-Object {!$_.kind -or $_.kind -eq 'hp65-prog'}).Count}
}
New-Item -ItemType Directory -Force $userFolder|Out-Null
$cards=0..119|ForEach-Object {'<card><pac>ui</pac><id>ui'+$_+'</id><title>UI fixture '+$_+'</title><file>ui.prog</file><provenance>Synthetic UI scrolling fixture</provenance></card>'}
[IO.File]::WriteAllText((Join-Path $userFolder 'manifest.xml'),('<library version="1"><pac id="ui" name="UI fixture"/>'+($cards -join '')+'</library>'))
$strip=0   # the card shows in the skin's own card band: no client strip
try {
 $process=Start-Process ./nonpareil.exe -ArgumentList ('"'+(Join-Path $PSScriptRoot '65/65.kml')+'"') -PassThru
 Start-Sleep -Seconds 2;$main=Window 'NonpareilNative';Assert ([bool]$main) 'Main window'
 Command $main 172;Start-Sleep -Milliseconds 300;$library=Window 'NonpareilCardLibrary';Assert ([bool]$library) 'Card library window'
 $list=[CardUI]::GetDlgItem($library,2100)
 $rows=[CardUI]::SendMessage($list,4100,[IntPtr]::Zero,[IntPtr]::Zero).ToInt32()
 Assert ($rows -eq $expected+120) ('All HP-65 card sides plus the 120 in cards\ui-120: expected '+($expected+120)+', got '+$rows)
 Assert ([CardUI]::Text([CardUI]::GetDlgItem($library,2130)) -notlike 'Not loaded*') 'Nothing left out of the cards folder'
 foreach($gone in @(2101,2103,2104,2110)){Assert ([CardUI]::GetDlgItem($library,$gone) -eq [IntPtr]::Zero) ('No control '+$gone+' (Add library, Apply labels, Export manifest, label box)')}
 Assert ([CardUI]::Class([CardUI]::GetDlgItem($library,2140)) -eq 'NonpareilCardPreview') 'The selected card is shown in the window'
 Shot $library 'card-library-user-folder.png'
 $search=[CardUI]::GetDlgItem($library,2111)
 [CardUI]::SetText($search,12,[IntPtr]::Zero,'  sTd08a  ') | Out-Null
 Assert ([CardUI]::SendMessage($list,4100,[IntPtr]::Zero,[IntPtr]::Zero).ToInt32() -eq 1) 'Case-insensitive search trims spaces and matches by card ID'
 [CardUI]::SetText($search,12,[IntPtr]::Zero,'unmatched-card-search') | Out-Null
 Assert ([CardUI]::SendMessage($list,4100,[IntPtr]::Zero,[IntPtr]::Zero).ToInt32() -eq 0) 'No rows match'
 [CardUI]::SetText($search,12,[IntPtr]::Zero,'') | Out-Null
 Assert ([CardUI]::SendMessage($list,4100,[IntPtr]::Zero,[IntPtr]::Zero).ToInt32() -eq $rows) 'Clearing search restores the compatible cards'

 [xml]$manifest=Get-Content (Join-Path $PSScriptRoot 'cards/cards-hp65-standard/manifest.xml')
 $index=0;while($index -lt $manifest.library.card.Count -and $manifest.library.card[$index].id -ne 'STD08A'){$index++}
 Assert ($index -lt $manifest.library.card.Count) 'STD08A in Standard manifest'
 $rowCount=[CardUI]::SendMessage($list,4100,[IntPtr]::Zero,[IntPtr]::Zero).ToInt32()
 for($row=0;$row -lt $rowCount;$row++){
  SelectRow $row
  if([CardUI]::Text([CardUI]::GetDlgItem($library,2130)) -eq $manifest.library.card[$index].provenance){break}
 }
 Assert ($row -lt $rowCount) 'STD08A from Standard manifest in list'
 $bounds=New-Object CardUI+RECT;[CardUI]::GetWindowRect($library,[ref]$bounds)|Out-Null
 $width=$bounds.R-$bounds.L;$height=$bounds.B-$bounds.T
 $preview=[CardUI]::GetDlgItem($library,2140)
 foreach($delta in @(240,0)){
  [CardUI]::SetWindowPos($library,[IntPtr]::Zero,0,0,($width+$delta),$height,0x16)|Out-Null
  Start-Sleep -Milliseconds 150
  Assert ([CardUI]::PreviewRightEdgePainted($preview)) 'The card reaches the resized preview edge without selecting another card'
 }

 Command $library 2108
 $range='A'+[char]0x2013+'E'
 Assert ([CardUI]::Text([CardUI]::GetDlgItem($library,2130)).Contains($range)) 'Show Card status preserves the en dash'
 Command $main 110 # Remove Card
 Command $main 105 # load while paused must complete yet retain pause
 $before=New-Object CardUI+RECT;[CardUI]::GetClientRect($main,[ref]$before)|Out-Null
 Command $library 2102
 Assert ([CardUI]::Text([CardUI]::GetDlgItem($library,2130)) -like 'Card loaded*') 'Real STD08A loaded on Windows'
 Assert (([CardUI]::GetMenuState([CardUI]::GetMenu($main),105,0) -band 8) -ne 0) 'Pause retained'
 $after=New-Object CardUI+RECT;[CardUI]::GetClientRect($main,[ref]$after)|Out-Null
 Assert ($after.R -eq $before.R -and $after.B -eq $before.B+$strip) 'Loading a card keeps the window size'
 Shot $main 'card-active-labels.png';Shot $library 'card-library.png'
 # Real firmware/program result using the rendered skin's inverse pointer map.
 [CardUI]::SendMessage($library,16,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null
 Command $main 105
 $kml=Get-Content -Raw (Join-Path $PSScriptRoot '65/65.kml')
 $background=[regex]::Match($kml,'(?s)global\s+(.*?)\bend').Groups[1].Value
 $imageName=[regex]::Match($background,'image\s+"([^"]+)"').Groups[1].Value
 $image=[Drawing.Image]::FromFile((Join-Path $PSScriptRoot ('65/'+$imageName)))
 $skinW=$image.Width;$skinH=$image.Height;$image.Dispose()
 function Press($id) {
  $body=[regex]::Match($kml,('(?s)\bbutton\s+'+$id+'\s+(.*?)\bend')).Groups[1].Value
  $xy=[regex]::Match($body,'offset\s+(\d+)\s+(\d+)');$size=[regex]::Match($body,'size\s+(\d+)\s+(\d+)')
  if($size.Success){$kw=[int]$size.Groups[1].Value;$kh=[int]$size.Groups[2].Value}else{
   $file=[regex]::Match($body,'image\s+"([^"]+)"').Groups[1].Value
   $keyImage=[Drawing.Image]::FromFile((Join-Path $PSScriptRoot ('65/'+$file)));$kw=$keyImage.Width;$kh=$keyImage.Height;$keyImage.Dispose()
  }
  $r=New-Object CardUI+RECT;[CardUI]::GetClientRect($main,[ref]$r)|Out-Null
  $scale=[Math]::Min($r.R/$skinW,($r.B-$strip)/$skinH)
  $x=[int](($r.R-$skinW*$scale)/2+([int]$xy.Groups[1].Value+$kw/2)*$scale)
  $y=[int]($strip+($r.B-$strip-$skinH*$scale)/2+([int]$xy.Groups[2].Value+$kh/2)*$scale)
  $point=[IntPtr](($y -shl 16) -bor $x)
  [CardUI]::SendMessage($main,513,[IntPtr]1,$point)|Out-Null;Start-Sleep -Milliseconds 120
  [CardUI]::SendMessage($main,514,[IntPtr]::Zero,$point)|Out-Null;Start-Sleep -Milliseconds 350
 }
 foreach($id in @(84,73,72,73,13,11)){Press $id;if($id -in @(84,13,11)){Start-Sleep -Seconds 2}}
 Add-Type -AssemblyName System.Windows.Forms
 $savedClipboard=$null;try {$savedClipboard=[Windows.Forms.Clipboard]::GetDataObject()}catch{}
 try {Command $main 140;$display=[Windows.Forms.Clipboard]::GetText();Assert ($display -match '373[.,]15') ('Real STD08A result '+$display)}finally{if($savedClipboard){[Windows.Forms.Clipboard]::SetDataObject($savedClipboard,$true)}}
 Shot $main 'card-STD08A-373-15.png'
 Command $main 172

 # The last row of the combined list is reachable.
 SelectRow ($rows-1);Assert ([CardUI]::Text([CardUI]::GetDlgItem($library,2130)) -ne '') 'Last entry reachable'
 Write-Output ('PASS: Windows '+$expected+' real HP-65 card sides plus a 120-entry folder added to cards, read-only Card Library, STD08A load paused and 212F-to-373.15K via visible keys, last-row selection.')
} finally {
 if($process -and !$process.HasExited){[CardUI]::PostMessage($main,16,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null;if(!$process.WaitForExit(3000)){$process.Kill()}}
 $env:APPDATA=$oldData
 Remove-Item -LiteralPath $userFolder -Recurse -Force -ErrorAction SilentlyContinue
 if($null -eq $oldScale){Remove-ItemProperty $key '65' -ErrorAction SilentlyContinue}else{Set-ItemProperty $key '65' $oldScale}
}

} finally {
 try{Exit-NpRegistryGuard $npGuard -WaitChildren|Out-Null;Remove-Item -LiteralPath $npGuardDir -Recurse -Force -ErrorAction SilentlyContinue;Write-Host 'registry: HKCU\Software\NonpareilPlus restored exactly'}
 catch{Write-Host ('FAIL registry: '+$_.Exception.Message+' (snapshot kept in '+$npGuardDir+')');[Environment]::Exit(3)}
}
