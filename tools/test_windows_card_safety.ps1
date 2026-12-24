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
 [DllImport("user32.dll")] public static extern bool IsWindowEnabled(IntPtr h);
 public static string Text(IntPtr h){var b=new StringBuilder(65536);SendMessage(h,13,(IntPtr)b.Capacity,b);return b.ToString();}
 public static string Class(IntPtr h){var b=new StringBuilder(256);GetClassName(h,b,b.Capacity);return b.ToString();}
 // ListView rows are read and selected in the calculator's own process (as
 // tools/windows-runtime/test_windows_card_names.ps1 does): a 64-bit LVITEMW,
 // iSubItem at 8, state 12, stateMask 16, pszText 24, cchTextMax 32.
 [DllImport("kernel32.dll")] static extern IntPtr OpenProcess(uint access,bool inherit,int pid);
 [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);
 [DllImport("kernel32.dll")] static extern IntPtr VirtualAllocEx(IntPtr p,IntPtr a,UIntPtr size,uint type,uint protect);
 [DllImport("kernel32.dll")] static extern bool VirtualFreeEx(IntPtr p,IntPtr a,UIntPtr size,uint type);
 [DllImport("kernel32.dll")] static extern bool WriteProcessMemory(IntPtr p,IntPtr a,byte[] b,UIntPtr n,out UIntPtr w);
 [DllImport("kernel32.dll")] static extern bool ReadProcessMemory(IntPtr p,IntPtr a,byte[] b,UIntPtr n,out UIntPtr r);
 static byte[] Item(int sub,uint state,uint mask,long text,int max){var b=new byte[96];
  BitConverter.GetBytes(sub).CopyTo(b,8);BitConverter.GetBytes(state).CopyTo(b,12);BitConverter.GetBytes(mask).CopyTo(b,16);
  BitConverter.GetBytes(text).CopyTo(b,24);BitConverter.GetBytes(max).CopyTo(b,32);return b;}
 public static string ItemText(IntPtr list,int pid,int row,int col){
  IntPtr p=OpenProcess(0x0038,false,pid);if(p==IntPtr.Zero)throw new Exception("OpenProcess");
  IntPtr mem=VirtualAllocEx(p,IntPtr.Zero,(UIntPtr)4096,0x3000,0x04);UIntPtr n;
  try{var item=Item(col,0,0,mem.ToInt64()+512,256);WriteProcessMemory(p,mem,item,(UIntPtr)item.Length,out n);
   int len=(int)SendMessage(list,0x1073,(IntPtr)row,mem);var text=new byte[512];
   ReadProcessMemory(p,(IntPtr)(mem.ToInt64()+512),text,(UIntPtr)512,out n);
   return Encoding.Unicode.GetString(text,0,Math.Max(0,Math.Min(len,255))*2);}
  finally{VirtualFreeEx(p,mem,UIntPtr.Zero,0x8000);CloseHandle(p);}}
 public static void Select(IntPtr list,int pid,int row){
  IntPtr p=OpenProcess(0x0038,false,pid);IntPtr mem=VirtualAllocEx(p,IntPtr.Zero,(UIntPtr)4096,0x3000,0x04);UIntPtr n;
  try{var item=Item(0,3,3,0,0);WriteProcessMemory(p,mem,item,(UIntPtr)item.Length,out n);   // LVIS_SELECTED|LVIS_FOCUSED
   SendMessage(list,0x102B,(IntPtr)row,mem);}   // LVM_SETITEMSTATE
  finally{VirtualFreeEx(p,mem,UIntPtr.Zero,0x8000);CloseHandle(p);}}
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
 Assert ([bool]$edit) 'File name edit found'
 [CardUI]::SetText($edit,12,[IntPtr]::Zero,$file)|Out-Null
 [CardUI]::PostMessage($dialog,273,[IntPtr]1,[IntPtr]::Zero)|Out-Null
 $until=[DateTime]::UtcNow.AddSeconds(6)
 do {Start-Sleep -Milliseconds 100;$dialog=Window '#32770'}while($dialog -and [DateTime]::UtcNow -lt $until)
 Assert (!$dialog) 'File dialog accepted'
}
# Card Library is a read-only browser of the cards folder: no label boxes, no Add library or
# Export manifest, and browsing, switching the drawing and text, All models and a model change
# write nothing. A folder whose manifest can't be read is named in the status line and the rest
# still load. Rows are found by the printed card name (Card column) and title.
function SelectCard($name,$title) {
 $count=[int][CardUI]::SendMessage($list,0x1004,[IntPtr]::Zero,[IntPtr]::Zero)   # LVM_GETITEMCOUNT
 for($row=0;$row -lt $count;$row++){
  if([CardUI]::ItemText($list,$process.Id,$row,1) -eq $name -and [CardUI]::ItemText($list,$process.Id,$row,2) -eq $title){
   [CardUI]::Select($list,$process.Id,$row);Start-Sleep -Milliseconds 400
   Write-Output ('selected '+$name+' ('+$title+') at row '+$row+' of '+$count);return}}
 throw ('card '+$name+' not in the list ('+$count+' rows)')
}
function Status {return [CardUI]::Text([CardUI]::GetDlgItem($library,2130))}
function Rows {return [int][CardUI]::SendMessage($list,0x1004,[IntPtr]::Zero,[IntPtr]::Zero)}
function CardHashes {
 Get-ChildItem (Join-Path $PSScriptRoot 'cards') -Recurse -File|Sort-Object FullName|ForEach-Object {$_.FullName+' '+(Get-FileHash -LiteralPath $_.FullName).Hash}
}
$broken=Join-Path $PSScriptRoot 'cards/zz-broken'
$process=$null;$oldData=$env:APPDATA;$env:APPDATA=Join-Path $PSScriptRoot 'card-safety-appdata';New-Item -ItemType Directory -Force $env:APPDATA|Out-Null
$key='HKCU:\Software\NonpareilPlus\ModelZoom';try {$oldScale=Get-ItemPropertyValue $key '65' -ErrorAction Stop}catch{$oldScale=$null}
try {$old67Scale=Get-ItemPropertyValue $key '67' -ErrorAction Stop}catch{$old67Scale=$null}
try {
 New-Item -ItemType Directory -Force $broken|Out-Null
 [IO.File]::WriteAllText((Join-Path $broken 'manifest.xml'),'<library version="1"><pac id="broken"')
 $hashes=CardHashes
 $process=Start-Process ./nonpareil.exe -ArgumentList ('"'+(Join-Path $PSScriptRoot '65/65.kml')+'"') -PassThru
 Start-Sleep -Seconds 2;$main=Window 'NonpareilNative';Command $main 172;Start-Sleep -Milliseconds 300
 $library=Window 'NonpareilCardLibrary';$list=[CardUI]::GetDlgItem($library,2100)
 Write-Output ('status at open: '+(Status))
 Assert ((Status) -like "*zz-broken (manifest.xml can't be read)*") 'The unreadable manifest is named'
 Assert ((Rows) -gt 0) 'The other collections still load'
 $controls=[CardUI]::Children($library)|ForEach-Object {[CardUI]::Class($_)+' '+[CardUI]::Text($_)}
 Assert (!($controls|Where-Object {$_ -like 'Edit *'})) 'No label boxes'
 foreach($gone in @('Add library...','Apply labels','Export manifest...')){Assert (!($controls -contains ('Button '+$gone))) ('No '+$gone)}
 SelectCard 'STD 08A' 'Temperature Conversion'
 $preview=[CardUI]::GetDlgItem($library,2140)
 foreach($i in 1..2){[CardUI]::SendMessage($preview,513,[IntPtr]1,[IntPtr]0x00200020)|Out-Null;Start-Sleep -Milliseconds 200}   # drawing -> text -> drawing
 Assert ([CardUI]::GetDlgItem($library,2107) -eq [IntPtr]::Zero) 'Card pictures checkbox removed'
 Shot $library 'safety-library.png'
 $compatible=Rows
 [CardUI]::SendMessage([CardUI]::GetDlgItem($library,2105),245,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null;Start-Sleep -Milliseconds 300   # All models
 Assert ((Rows) -gt $compatible) 'All models lists the HP-67/97 cards too'
 SelectCard 'BD1-19A' 'Break-Even Analysis'
 Assert (![CardUI]::IsWindowEnabled([CardUI]::GetDlgItem($library,2102))) 'Load card is off for another model''s card'
 DialogFile $main 100 (Join-Path $PSScriptRoot '67/67.kml')
 Command $main 172
 SelectCard 'BD1-19A' 'Break-Even Analysis'
 Assert ([CardUI]::IsWindowEnabled([CardUI]::GetDlgItem($library,2102))) 'Load card is on for the HP-67'
 [CardUI]::PostMessage($main,16,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null;Assert ($process.WaitForExit(5000)) 'Closed'
 $after=CardHashes
 Assert (!(Compare-Object $hashes $after)) 'No file in the cards folder changed'
 Write-Output 'PASS Windows read-only Card Library: no label boxes, Add library or Export manifest; an unreadable manifest named while the rest load; drawing/text switch, All models and a model change write nothing to the cards folder.'
} finally {
 if($process -and !$process.HasExited){[CardUI]::PostMessage($main,16,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null;if(!$process.WaitForExit(3000)){$process.Kill()}}
 $env:APPDATA=$oldData
 Remove-Item -LiteralPath $broken -Recurse -Force -ErrorAction SilentlyContinue
 if($null -eq $oldScale){Remove-ItemProperty $key '65' -ErrorAction SilentlyContinue}else{Set-ItemProperty $key '65' $oldScale}
 if($null -eq $old67Scale){Remove-ItemProperty $key '67' -ErrorAction SilentlyContinue}else{Set-ItemProperty $key '67' $old67Scale}
}

} finally {
 try{Exit-NpRegistryGuard $npGuard -WaitChildren|Out-Null;Remove-Item -LiteralPath $npGuardDir -Recurse -Force -ErrorAction SilentlyContinue;Write-Host 'registry: HKCU\Software\NonpareilPlus restored exactly'}
 catch{Write-Host ('FAIL registry: '+$_.Exception.Message+' (snapshot kept in '+$npGuardDir+')');[Environment]::Exit(3)}
}
