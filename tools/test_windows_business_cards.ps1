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
 [CardUI]::PostMessage($dialog,273,[IntPtr]1,[IntPtr]::Zero)|Out-Null
 $until=[DateTime]::UtcNow.AddSeconds(6)
 do {Start-Sleep -Milliseconds 100;$dialog=Window '#32770'}while($dialog -and [DateTime]::UtcNow -lt $until)
 Assert (!$dialog) 'File dialog accepted'
}
function SelectRow($row) {
 [CardUI]::SendMessage($list,256,[IntPtr]36,[IntPtr]::Zero)|Out-Null
 for($i=0;$i -lt $row;$i++){[CardUI]::SendMessage($list,256,[IntPtr]40,[IntPtr]::Zero)|Out-Null}
 [CardUI]::SendMessage($list,4115,[IntPtr]$row,[IntPtr]::Zero)|Out-Null
}

# Match the UI's bundled manifest order, deriving counts and row identities
# from actual staged assets instead of freezing a particular pac revision.
$collections=(Get-Content -Raw (Join-Path $PSScriptRoot 'models.json') | ConvertFrom-Json).card_pacs.collections
$allCards=@(foreach($collection in $collections.id) {
 [xml]$catalog=Get-Content -Raw -Encoding UTF8 (Join-Path $PSScriptRoot ('cards/'+$collection+'/manifest.xml'))
 foreach($card in $catalog.library.card){$card}
})
$compatibleCards=@($allCards|Where-Object {$_.kind -eq 'hp67-xml'})
Assert ($compatibleCards.Count -gt 0) 'Bundled HP-67/97 cards exist'
$bd19Index=-1
for($i=0;$i -lt $compatibleCards.Count;$i++){if($compatibleCards[$i].id -eq 'BD19A' -and $compatibleCards[$i].pac -eq 'business'){$bd19Index=$i;break}}
Assert ($bd19Index -ge 0) 'Published BD19A example card exists'
$lastCard=$compatibleCards[-1]

$process=$null;$oldData=$env:APPDATA;$env:APPDATA=Join-Path $PSScriptRoot 'business-appdata';New-Item -ItemType Directory -Force $env:APPDATA|Out-Null
$key='HKCU:\Software\NonpareilPlus\ModelScale';$oldScale=@{}
foreach($model in @('67','97')){try {$oldScale[$model]=Get-ItemPropertyValue $key $model -ErrorAction Stop}catch{$oldScale[$model]=$null}}
Add-Type -AssemblyName System.Windows.Forms
$savedClipboard=$null;try {$savedClipboard=[Windows.Forms.Clipboard]::GetDataObject()}catch{}
try {
 foreach($model in @('67','97')) {
  $process=Start-Process ./nonpareil.exe -ArgumentList ('"'+(Join-Path $PSScriptRoot ($model+'/'+$model+'.kml'))+'"') -PassThru
  Start-Sleep -Seconds 2;$main=Window 'NonpareilNative';Assert ([bool]$main) ('Main '+$model)
  Command $main 172;Start-Sleep -Milliseconds 300;$library=Window 'NonpareilCardLibrary';Assert ([bool]$library) 'Library'
  $list=[CardUI]::GetDlgItem($library,2100)
  Assert ([CardUI]::SendMessage($list,4100,[IntPtr]::Zero,[IntPtr]::Zero).ToInt32() -eq $compatibleCards.Count) ('Compatible catalog count '+$model)
  SelectRow ($compatibleCards.Count-1)
  for($i=0;$i -lt 5;$i++) {
   $keyName=[string][char](65+$i);$label=$lastCard.SelectSingleNode('label[@key="'+$keyName+'"]')
   $expected=if($label){$label.InnerText}else{''}
   $actual=[CardUI]::Text([CardUI]::GetDlgItem($library,2110+$i))
   Assert ($actual.Replace("`r",'') -eq $expected.Replace("`r",'')) ('Last side '+$lastCard.id+' label '+$keyName)
  }
  $toggle=[CardUI]::GetDlgItem($library,2105)
  [CardUI]::SendMessage($toggle,245,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null
  Assert ([CardUI]::SendMessage($list,4100,[IntPtr]::Zero,[IntPtr]::Zero).ToInt32() -eq $allCards.Count) 'All packaged card catalogs visible'
  [CardUI]::SendMessage($toggle,245,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null
  SelectRow $bd19Index
  Assert ([CardUI]::Text([CardUI]::GetDlgItem($library,2110)) -like 'F*f: OL') 'BD19A labels decoded'
  Command $main 105
  Command $library 2102
  Assert ([CardUI]::Text([CardUI]::GetDlgItem($library,2130)) -like 'Card loaded*') ('Business card loaded '+$model)
  Assert (([CardUI]::GetMenuState([CardUI]::GetMenu($main),105,0) -band 8) -ne 0) 'Pause preserved'
  [CardUI]::SendMessage($library,16,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null
  Command $main 105
  Command $main 171 # maximum speed, bounded core still used by actual UI
  $kml=Get-Content -Raw (Join-Path $PSScriptRoot ($model+'/'+$model+'.kml'))
  $background=[regex]::Match($kml,'(?s)global\s+(.*?)\bend').Groups[1].Value
  $imageName=[regex]::Match($background,'image\s+"([^"]+)"').Groups[1].Value
  $image=[Drawing.Image]::FromFile((Join-Path $PSScriptRoot ($model+'/'+$imageName)))
  $skinW=$image.Width;$skinH=$image.Height;$image.Dispose()
 function Press($id) {
  $body=[regex]::Match($kml,('(?s)\bbutton\s+'+$id+'\s+(.*?)\bend')).Groups[1].Value
  $xy=[regex]::Match($body,'offset\s+(\d+)\s+(\d+)');$size=[regex]::Match($body,'size\s+(\d+)\s+(\d+)')
  if($size.Success){$kw=[int]$size.Groups[1].Value;$kh=[int]$size.Groups[2].Value}else{
   $file=[regex]::Match($body,'image\s+"([^"]+)"').Groups[1].Value
   $keyImage=[Drawing.Image]::FromFile((Join-Path $PSScriptRoot ($model+'/'+$file)));$kw=$keyImage.Width;$kh=$keyImage.Height;$keyImage.Dispose()
  }
  $r=New-Object CardUI+RECT;[CardUI]::GetClientRect($main,[ref]$r)|Out-Null
  $scale=[Math]::Min($r.R/$skinW,($r.B-64)/$skinH)
  $x=[int](($r.R-$skinW*$scale)/2+([int]$xy.Groups[1].Value+$kw/2)*$scale)
  $y=[int](64+($r.B-64-$skinH*$scale)/2+([int]$xy.Groups[2].Value+$kh/2)*$scale)
  $point=[IntPtr](($y -shl 16) -bor $x)
  [CardUI]::SendMessage($main,513,[IntPtr]1,$point)|Out-Null;Start-Sleep -Milliseconds 120
  [CardUI]::SendMessage($main,514,[IntPtr]::Zero,$point)|Out-Null;Start-Sleep -Milliseconds 350
 }

  function InputNumber($text) {
   foreach($char in $text.ToCharArray()) {
    [CardUI]::SendMessage($main,258,[IntPtr][int]$char,[IntPtr]::Zero)|Out-Null;Start-Sleep -Milliseconds 100
    [CardUI]::SendMessage($main,257,[IntPtr][int]$char,[IntPtr]::Zero)|Out-Null;Start-Sleep -Milliseconds 100
   }
  }
  InputNumber '12000';Press 11
  InputNumber '13';Press 12
  InputNumber '6.75';Press 13
  InputNumber '0';Press 15;Press 14
  Command $main 140;$display=[Windows.Forms.Clipboard]::GetText().Replace(',','')
  Assert ($display -match '1920[.]00') ('Business break-even example '+$model+': '+$display)
  Shot $main ('business-'+$model+'-1920.png')
  Write-Output ('PASS actual Windows HP-'+$model+' bundled BD19A load, labels, '+$compatibleCards.Count+' compatible/'+$allCards.Count+' total sides, last '+$lastCard.id+', paused transaction, published break-even1920.00 through UI.')
  [CardUI]::PostMessage($main,16,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null
  Assert ($process.WaitForExit(3000)) 'Own window closed'
 }
} finally {
 if($process -and !$process.HasExited){$process.Kill();$process.WaitForExit()}
 $env:APPDATA=$oldData
 foreach($model in @('67','97')){if($null -eq $oldScale[$model]){Remove-ItemProperty $key $model -ErrorAction SilentlyContinue}else{Set-ItemProperty $key $model $oldScale[$model]}}
 if($savedClipboard){[Windows.Forms.Clipboard]::SetDataObject($savedClipboard,$true)}
}

} finally {
 try{Exit-NpRegistryGuard $npGuard -WaitChildren|Out-Null;Remove-Item -LiteralPath $npGuardDir -Recurse -Force -ErrorAction SilentlyContinue;Write-Host 'registry: HKCU\Software\NonpareilPlus restored exactly'}
 catch{Write-Host ('FAIL registry: '+$_.Exception.Message+' (snapshot kept in '+$npGuardDir+')');[Environment]::Exit(3)}
}
