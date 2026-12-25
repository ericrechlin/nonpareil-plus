# SPDX-License-Identifier: GPL-2.0-or-later
# On Windows: the Card Library calls each card side by
# the name printed on the card ("BD1-04A" for side 1, "BD1-04A-2" for side 2),
# and the card heading on the calculator uses the same name.
#   test_windows_card_names.ps1 -Root DIR -Output DIR
# DIR is an extracted Windows package (nonpareil.exe, calculators\, cards\).
# Approved local-copy route: own processes only, APPDATA/LOCALAPPDATA redirected,
# the whole HKCU\Software\NonpareilPlus key snapshotted
# and restored exactly (registry_guard.ps1, staged beside this script),
# no clipboard. Reads the list with LVM_GETITEMTEXT in the calculator's own process.
# Writes result.json and PNGs.
param([Parameter(Mandatory=$true)][string]$Root,[Parameter(Mandatory=$true)][string]$Output)
# Gate waits and timing (0.19): ready-condition waits; sleeps and launches by call site when the gate sets NP_GATE_TIMING.
$npDir=Split-Path -Parent $MyInvocation.MyCommand.Path;$npTiming=@((Join-Path $npDir 'gate_timing.ps1'),(Join-Path $npDir 'windows-runtime\gate_timing.ps1'),(Join-Path $npDir '..\tools\windows-runtime\gate_timing.ps1'))|?{Test-Path -LiteralPath $_}|Select-Object -First 1;if(!$npTiming){throw 'gate_timing.ps1 (waits, timing) not found beside this script or in windows-runtime\'};. $npTiming
. (Join-Path $PSScriptRoot 'registry_guard.ps1')   # whole-key HKCU snapshot and exact restore
$npGuard=Enter-NpRegistryGuard -Directory $Output   # before anything can change the key
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;using System.Text;using System.Collections.Generic;using System.Runtime.InteropServices;
public class CardNamesUI {
 [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
 public delegate bool CB(IntPtr h,IntPtr p);
 [DllImport("user32.dll")] static extern bool EnumWindows(CB c,IntPtr p);
 [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h,out uint p);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h,StringBuilder b,int n);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr SendMessage(IntPtr h,uint m,IntPtr w,StringBuilder b);
 [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr h,int id);
 [DllImport("user32.dll")] public static extern IntPtr GetMenu(IntPtr h);
 [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h,out RECT r);
 [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h,IntPtr dc,uint flags);
 public struct RECT{public int L,T,R,B;}
 public static string Text(IntPtr h){var b=new StringBuilder(4096);SendMessage(h,13,(IntPtr)b.Capacity,b);return b.ToString();}
 public static string Class(IntPtr h){var b=new StringBuilder(256);GetClassName(h,b,b.Capacity);return b.ToString();}
 [DllImport("kernel32.dll")] static extern IntPtr OpenProcess(uint access,bool inherit,int pid);
 [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);
 [DllImport("kernel32.dll")] static extern IntPtr VirtualAllocEx(IntPtr p,IntPtr a,UIntPtr size,uint type,uint protect);
 [DllImport("kernel32.dll")] static extern bool VirtualFreeEx(IntPtr p,IntPtr a,UIntPtr size,uint type);
 [DllImport("kernel32.dll")] static extern bool WriteProcessMemory(IntPtr p,IntPtr a,byte[] b,UIntPtr n,out UIntPtr w);
 [DllImport("kernel32.dll")] static extern bool ReadProcessMemory(IntPtr p,IntPtr a,byte[] b,UIntPtr n,out UIntPtr r);
 // A 64-bit LVITEMW in the list's own process (our calculator): iSubItem at 8,
 // state 12, stateMask 16, pszText 24, cchTextMax 32; 88 bytes.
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
}
'@
[CardNamesUI]::SetProcessDPIAware()|Out-Null
$CARD_LIBRARY=172;$WM_COMMAND=273;$WM_CLOSE=16;$BM_CLICK=0xF5
New-Item -ItemType Directory -Force $Output|Out-Null
$results=[ordered]@{status='FAIL';checks=@()}
function Check($name,$ok,$detail=''){$script:results.checks+=[ordered]@{check=$name;pass=[bool]$ok;detail=[string]$detail};if(!$ok){throw ($name+': '+$detail)}}
function Shot($h,$name){$r=New-Object CardNamesUI+RECT;[CardNamesUI]::GetWindowRect($h,[ref]$r)|Out-Null;$b=New-Object Drawing.Bitmap ($r.R-$r.L),($r.B-$r.T);$g=[Drawing.Graphics]::FromImage($b);$dc=$g.GetHdc();[CardNamesUI]::PrintWindow($h,$dc,2)|Out-Null;$g.ReleaseHdc($dc);$g.Dispose();$b.Save((Join-Path $Output $name));$b.Dispose()}
function WaitFor($process,$predicate,$what,$seconds=20){$end=[DateTime]::UtcNow.AddSeconds($seconds);while([DateTime]::UtcNow -lt $end){foreach($h in [CardNamesUI]::Windows($process.Id)){if([CardNamesUI]::IsWindowVisible($h) -and (& $predicate $h)){return $h}};Start-Sleep -Milliseconds 200};throw ('Timed out waiting for '+$what)}
function Rows($list,$owner,$count){
 # Each ListView row's column texts, in column order: Pac, Card, Title, Calculator.
 $out=@()
 for($r=0;$r -lt $count;$r++){$out+=,@{row=$r;cells=@(0..3|ForEach-Object {[CardNamesUI]::ItemText($list,$owner,$r,$_)})}}
 return $out
}
$oldAppData=$env:APPDATA;$oldLocal=$env:LOCALAPPDATA
$env:APPDATA=Join-Path $Output 'appdata';$env:LOCALAPPDATA=Join-Path $Output 'localappdata'
New-Item -ItemType Directory -Force $env:APPDATA,$env:LOCALAPPDATA|Out-Null
$process=$null
try {
 # Since 0.16 the package ships only the adaptive skin (calculators\67-adaptive\67.kml).
 $process=Start-Process (Join-Path $Root 'nonpareil.exe') -ArgumentList ('"'+(Join-Path $Root 'calculators\67-adaptive\67.kml')+'"') -PassThru
 $main=WaitFor $process {param($h)[CardNamesUI]::GetMenu($h) -ne [IntPtr]::Zero} 'the HP-67'
 Wait-Painted $main -What 'launch'|Out-Null   # was a fixed 2 s
 [CardNamesUI]::SendMessage($main,$WM_COMMAND,[IntPtr]$CARD_LIBRARY,[IntPtr]::Zero)|Out-Null
 $window=WaitFor $process {param($h)[CardNamesUI]::Class($h) -eq 'NonpareilCardLibrary'} 'the Card Library'
 $list=[CardNamesUI]::GetDlgItem($window,2100)
 Wait-Until {[int][CardNamesUI]::SendMessage($list,0x1004,[IntPtr]::Zero,[IntPtr]::Zero) -gt 0} -TimeoutMs 3000 -What 'card list filled'|Out-Null   # LVM_GETITEMCOUNT; was 0.5 s
 $count=[int][CardNamesUI]::SendMessage($list,0x1004,[IntPtr]::Zero,[IntPtr]::Zero)   # LVM_GETITEMCOUNT
 $results.list_count=$count;$results.status_line=[CardNamesUI]::Text([CardNamesUI]::GetDlgItem($window,2130))
 Shot $window 'library-open.png'
 $rows=Rows $list $process.Id $count
 Check 'library lists cards' ($count -gt 0 -and $rows.Count -eq $count) ([string]$count+' items, '+[string]$rows.Count+' rows read')
 $loans=@($rows|Where-Object {$_.cells.Count -ge 3 -and $_.cells[2] -like 'Direct Reduction Loans*'})
 Check 'Direct Reduction Loans has two sides' ($loans.Count -eq 2) (($loans|ForEach-Object {$_.cells -join ' | '}) -join ' / ')
 $side1=$loans|Where-Object {$_.cells[2] -like '*(side 1/2)'};$side2=$loans|Where-Object {$_.cells[2] -like '*(side 2/2)'}
 Check 'side 1 is called BD1-04A' ($side1.cells[1] -eq 'BD1-04A') ($side1.cells -join ' | ')
 Check 'side 2 is called BD1-04A-2' ($side2.cells[1] -eq 'BD1-04A-2') ($side2.cells -join ' | ')
 $scan=@($rows|Where-Object {($_.cells -join ' ') -like '*; scan*'})
 Check 'no row uses the old "; scan" form' ($scan.Count -eq 0) ([string]$scan.Count)
 $results.sample=@($rows|Select-Object -First 12|ForEach-Object {$_.cells -join ' | '})
 # Load side 2 and photograph the heading the calculator draws above A-E.
 [CardNamesUI]::Select($list,$process.Id,$side2.row)
 Start-Sleep -Milliseconds 300
 [CardNamesUI]::SendMessage([CardNamesUI]::GetDlgItem($window,2102),$BM_CLICK,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null
 Wait-Until {[CardNamesUI]::Text([CardNamesUI]::GetDlgItem($window,2130)) -like 'Card loaded*'} -TimeoutMs 6000 -What 'card loaded'|Out-Null   # was a fixed 3 s
 $status=[CardNamesUI]::Text([CardNamesUI]::GetDlgItem($window,2130))
 Check 'side 2 loaded' ($status -like 'Card loaded*') $status
 Shot $window 'library.png';Shot $main '67-card-heading.png'
 [CardNamesUI]::SendMessage($window,$WM_CLOSE,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null
 [CardNamesUI]::PostMessage($main,$WM_CLOSE,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null
 $ask=WaitFor $process {param($h)[CardNamesUI]::Class($h) -eq '#32770' -and [CardNamesUI]::Text($h) -eq 'Save Changes'} 'the question at close'
 [CardNamesUI]::SendMessage([CardNamesUI]::GetDlgItem($ask,7),$BM_CLICK,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null   # Don't Save
 $process.WaitForExit(5000)|Out-Null
 Check 'own calculator closed' $process.HasExited
 $results.status='PASS'
} catch {
 $results.error=$_.Exception.Message;Write-Output ('FAIL '+$_.Exception.Message)
} finally {
 if($process -and !$process.HasExited){Stop-Process -Id $process.Id}
 $env:APPDATA=$oldAppData;$env:LOCALAPPDATA=$oldLocal
 $npRegistry='restored exactly';try{Exit-NpRegistryGuard $npGuard -Wait @($process)|Out-Null}catch{$npRegistry='FAIL '+$_.Exception.Message;Write-Host $npRegistry}
 $results.registry=$npRegistry;if($npRegistry -ne 'restored exactly'){$results.status='FAIL'}
 ($results|ConvertTo-Json -Depth 5)|Set-Content -LiteralPath (Join-Path $Output 'result.json') -Encoding UTF8
}
if($results.status -ne 'PASS'){exit 1}
'PASS card names'
