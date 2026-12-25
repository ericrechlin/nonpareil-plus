# SPDX-License-Identifier: GPL-2.0-or-later
# Program Library window on Windows: Tools > Program Library is
# offered only on loader-supported models; each model sees only its own books
# and listings; a listing is keyed in through the calculator's keyboard after
# the CLEAR PRGM question and verified.
#   test_windows_program_library.ps1 -Root DIR -Output DIR
# DIR is an extracted Windows package (nonpareil.exe, calculators\, programs\).
# Approved local-copy route: own processes and windows only, APPDATA and
# LOCALAPPDATA redirected, the HKCU ModelScale values it can change backed up
# and restored, the whole HKCU\Software\NonpareilPlus key snapshotted and
# restored exactly (registry_guard.ps1, staged beside this script), no
# clipboard. Writes result.json and screenshots to -Output.
param([Parameter(Mandatory=$true)][string]$Root,[Parameter(Mandatory=$true)][string]$Output)
# Gate waits and timing (0.19): ready-condition waits; sleeps and launches by call site when the gate sets NP_GATE_TIMING.
$npDir=Split-Path -Parent $MyInvocation.MyCommand.Path;$npTiming=@((Join-Path $npDir 'gate_timing.ps1'),(Join-Path $npDir 'windows-runtime\gate_timing.ps1'),(Join-Path $npDir '..\tools\windows-runtime\gate_timing.ps1'))|?{Test-Path -LiteralPath $_}|Select-Object -First 1;if(!$npTiming){throw 'gate_timing.ps1 (waits, timing) not found beside this script or in windows-runtime\'};. $npTiming
. (Join-Path $PSScriptRoot 'registry_guard.ps1')   # whole-key HKCU snapshot and exact restore
$npGuard=Enter-NpRegistryGuard -Directory $Output   # before anything can change the key
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;using System.Text;using System.Collections.Generic;using System.Runtime.InteropServices;
public class ProgramLibraryUI {
 [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
 public delegate bool CB(IntPtr h,IntPtr p);
 [DllImport("user32.dll")] static extern bool EnumWindows(CB c,IntPtr p);
 [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr h,CB c,IntPtr p);
 [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h,out uint p);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h,StringBuilder b,int n);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr SendMessage(IntPtr h,uint m,IntPtr w,StringBuilder b);
 [DllImport("user32.dll",CharSet=CharSet.Unicode,EntryPoint="SendMessageW")] public static extern IntPtr SendString(IntPtr h,uint m,IntPtr w,string b);
 [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr h,int id);
 [DllImport("user32.dll")] public static extern IntPtr GetMenu(IntPtr h);
 [DllImport("user32.dll")] public static extern uint GetMenuState(IntPtr h,uint id,uint flags);
 [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h,out RECT r);
 [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h,IntPtr dc,uint flags);
 public struct RECT{public int L,T,R,B;}
 public static string Text(IntPtr h){var b=new StringBuilder(65536);SendMessage(h,13,(IntPtr)b.Capacity,b);return b.ToString();}
 public static string Class(IntPtr h){var b=new StringBuilder(256);GetClassName(h,b,b.Capacity);return b.ToString();}
 public static IntPtr[] Windows(int pid){var l=new List<IntPtr>();EnumWindows((h,p)=>{uint id;GetWindowThreadProcessId(h,out id);if(id==pid)l.Add(h);return true;},IntPtr.Zero);return l.ToArray();}
 public static IntPtr[] Children(IntPtr parent){var l=new List<IntPtr>();EnumChildWindows(parent,(h,p)=>{l.Add(h);return true;},IntPtr.Zero);return l.ToArray();}
}
'@
[ProgramLibraryUI]::SetProcessDPIAware()|Out-Null
$PROGRAM_LIBRARY=183;$WM_COMMAND=273;$WM_CLOSE=16;$WM_KEYDOWN=256;$WM_SETFOCUS=7
$CB_GETCOUNT=0x146;$CB_SELECTSTRING=0x14D;$CBN_SELCHANGE=1;$LVM_GETITEMCOUNT=0x1004;$BM_CLICK=0xF5
New-Item -ItemType Directory -Force $Output|Out-Null
$results=[ordered]@{status='FAIL';models=@();notes=@()}
function Assert($yes,$message){if(!$yes){throw $message}}
function Shot($h,$name){$r=New-Object ProgramLibraryUI+RECT;[ProgramLibraryUI]::GetWindowRect($h,[ref]$r)|Out-Null;$b=New-Object Drawing.Bitmap ($r.R-$r.L),($r.B-$r.T);$g=[Drawing.Graphics]::FromImage($b);$dc=$g.GetHdc();[ProgramLibraryUI]::PrintWindow($h,$dc,2)|Out-Null;$g.ReleaseHdc($dc);$g.Dispose();$b.Save((Join-Path $Output $name));$b.Dispose()}
function WaitFor($process,$predicate,$what,$seconds=20){$end=[DateTime]::UtcNow.AddSeconds($seconds);while([DateTime]::UtcNow -lt $end){foreach($h in [ProgramLibraryUI]::Windows($process.Id)){if([ProgramLibraryUI]::IsWindowVisible($h) -and (& $predicate $h)){return $h}};Start-Sleep -Milliseconds 200};throw ('Timed out waiting for '+$what)}
function Dialog($process,$what,$seconds=60,$except=[IntPtr]::Zero){WaitFor $process {param($h)$h -ne $except -and [ProgramLibraryUI]::Class($h) -eq '#32770' -and [ProgramLibraryUI]::Text($h) -eq 'Program Library'} $what $seconds}
function DialogText($dialog){([ProgramLibraryUI]::Children($dialog)|Where-Object {[ProgramLibraryUI]::Class($_) -eq 'Static'}|ForEach-Object {[ProgramLibraryUI]::Text($_)}) -join "`n"}
function Press($dialog,$id){[ProgramLibraryUI]::SendMessage([ProgramLibraryUI]::GetDlgItem($dialog,$id),$BM_CLICK,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null}

# Expected per model: books and listings the window must offer (np-program-library-test's counts),
# and what to key in: a book, how many rows down, and the title the details pane must show.
$cases=@(
 [ordered]@{model='29c';books=10;listings=135;book='HP-19C/HP-29C Solutions: Games';down=3;title='Roulette';note="Corrected from HP's printed listing";steps=67},
 [ordered]@{model='19c';books=10;listings=136;book='HP-19C/HP-29C Solutions: Finance';down=0;title='Direct Reduction 19C';note=''},
 [ordered]@{model='25c';books=1;listings=55;book='HP-25 Applications Programs';down=0;title='';note=''},
 [ordered]@{model='33c';books=5;listings=71;book=$null},
 [ordered]@{model='34c';books=3;listings=29;book=$null},
 [ordered]@{model='38c';books=4;listings=36;book='HP-38E/38C Personal Finance Applications';down=4;title='Bond Purchased';remark='As printed by HP';note='as HP printed it'},
 [ordered]@{model='65';books=0;listings=0;book=$null})

$key='HKCU:\Software\NonpareilPlus\ModelScale'
$backup=@{};foreach($c in $cases){try{$backup[$c.model]=(Get-ItemPropertyValue $key $c.model -ErrorAction Stop)}catch{$backup[$c.model]=$null}}
& reg.exe export 'HKCU\Software\NonpareilPlus' (Join-Path $Output 'hkcu-before.reg') /y *> $null
$oldAppData=$env:APPDATA;$oldLocal=$env:LOCALAPPDATA
$env:APPDATA=Join-Path $Output 'appdata';$env:LOCALAPPDATA=Join-Path $Output 'localappdata'
New-Item -ItemType Directory -Force $env:APPDATA,$env:LOCALAPPDATA|Out-Null
$process=$null
try {
 Assert (Test-Path (Join-Path $Root 'programs\library.xml')) 'No programs\library.xml beside nonpareil.exe'
 foreach($c in $cases) {
  $m=$c.model
  # Since 0.16 the package ships only the adaptive skins: calculators\<m>-adaptive\<m>.kml.
  $process=Start-Process (Join-Path $Root 'nonpareil.exe') -ArgumentList ('"'+(Join-Path $Root ('calculators\'+$m+'-adaptive\'+$m+'.kml'))+'"') -PassThru
  $main=WaitFor $process {param($h)[ProgramLibraryUI]::GetMenu($h) -ne [IntPtr]::Zero} ('calculator window '+$m)
  # The capability menus are rebuilt once the calculator is up: wait until they
  # offer either the Program Library or the card library (each model here has one).
  function Has($id){[ProgramLibraryUI]::GetMenuState([ProgramLibraryUI]::GetMenu($main),$id,0) -ne [uint32]::MaxValue}
  $end=[DateTime]::UtcNow.AddSeconds(15)
  while(!(Has $PROGRAM_LIBRARY) -and !(Has 172) -and [DateTime]::UtcNow -lt $end){Start-Sleep -Milliseconds 200}
  $offered=Has $PROGRAM_LIBRARY
  $record=[ordered]@{model=$m;menu=$offered}
  if($c.books -eq 0) {
   Assert (!$offered) ('Program Library offered on '+$m)
  } else {
   Assert $offered ('Program Library not offered on '+$m)
   [ProgramLibraryUI]::SendMessage($main,$WM_COMMAND,[IntPtr]$PROGRAM_LIBRARY,[IntPtr]::Zero)|Out-Null
   $window=WaitFor $process {param($h)[ProgramLibraryUI]::Class($h) -eq 'NonpareilProgramLibrary'} 'Program Library window'
   $books=[ProgramLibraryUI]::GetDlgItem($window,2200);$list=[ProgramLibraryUI]::GetDlgItem($window,2201)
   $info=[ProgramLibraryUI]::GetDlgItem($window,2202);$status=[ProgramLibraryUI]::GetDlgItem($window,2204)
   $record.books=[int][ProgramLibraryUI]::SendMessage($books,$CB_GETCOUNT,[IntPtr]::Zero,[IntPtr]::Zero)
   $record.status=[ProgramLibraryUI]::Text($status)
   $expected=('{0} book{1}, {2} listings for this calculator.' -f $c.books,$(if($c.books -eq 1){''}else{'s'}),$c.listings)
   Assert ($record.books -eq $c.books -and $record.status.StartsWith($expected)) ($m+': '+$record.books+' books; status "'+$record.status+'", expected "'+$expected+'"')
   if($c.book) {
    Assert ([int][ProgramLibraryUI]::SendString($books,$CB_SELECTSTRING,[IntPtr](-1),$c.book) -ge 0) ('No book '+$c.book)
    [ProgramLibraryUI]::SendMessage($window,$WM_COMMAND,[IntPtr](2200 -bor ($CBN_SELCHANGE -shl 16)),$books)|Out-Null
    $record.rows=[int][ProgramLibraryUI]::SendMessage($list,$LVM_GETITEMCOUNT,[IntPtr]::Zero,[IntPtr]::Zero)
    [ProgramLibraryUI]::SendMessage($list,$WM_SETFOCUS,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null
    for($i=0;$i -lt $c.down;$i++){[ProgramLibraryUI]::SendMessage($list,$WM_KEYDOWN,[IntPtr]0x28,[IntPtr]::Zero)|Out-Null}
    Start-Sleep -Milliseconds 300
    $record.details=[ProgramLibraryUI]::Text($info)
    if($c.title){Assert ($record.details.StartsWith($c.title)) ($m+': details show "'+$record.details.Split("`r")[0]+'"')}
    if($c.note){Assert ($record.details.Contains($c.note)) ($m+': no correction note in the details')}
    # The stored step count is in the details (and the Size column).
    if($c.steps){Assert ($record.details.Contains('Steps: '+$c.steps)) ($m+': no step count in the details')}
    if($c.remark){Assert ($record.details.Contains('Remark: '+$c.remark)) ($m+': no remark in the details')}
    Shot $window ($m+'-program-library.png')
    [ProgramLibraryUI]::PostMessage($window,$WM_COMMAND,[IntPtr]2203,[IntPtr]::Zero)|Out-Null
    $question=Dialog $process 'the CLEAR PRGM question'
    $record.question=DialogText $question
    Assert ($record.question.Contains('CLEAR PRGM')) ($m+': unexpected question "'+$record.question+'"')
    Shot $question ($m+'-clear-prgm-question.png')
    Start-Sleep -Milliseconds 300
    # IDYES: clear program memory first; press again until the question has closed.
    $end=[DateTime]::UtcNow.AddSeconds(10)
    while([ProgramLibraryUI]::IsWindowVisible($question) -and [DateTime]::UtcNow -lt $end){Press $question 6;Start-Sleep -Milliseconds 500}
    Assert (![ProgramLibraryUI]::IsWindowVisible($question)) ($m+': the CLEAR PRGM question did not close')
    $answer=Dialog $process 'the load result' 180 $question
    $record.result=DialogText $answer
    Shot $main ($m+'-calculator-after-load.png');Shot $answer ($m+'-load-result.png')
    Assert ($record.result.Contains('Loaded and verified')) ($m+': load result "'+$record.result+'"')
    # Dismiss with its one button, whatever control id the system gave it.
    Start-Sleep -Milliseconds 300
    $end=[DateTime]::UtcNow.AddSeconds(10)
    while([ProgramLibraryUI]::IsWindowVisible($answer) -and [DateTime]::UtcNow -lt $end){
     foreach($button in [ProgramLibraryUI]::Children($answer)|Where-Object {[ProgramLibraryUI]::Class($_) -eq 'Button'}){
      [ProgramLibraryUI]::SendMessage($button,$BM_CLICK,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null;break}
     Start-Sleep -Milliseconds 500}
    Assert (![ProgramLibraryUI]::IsWindowVisible($answer)) ($m+': the load result did not close')
   } else { Shot $window ($m+'-program-library.png') }
   [ProgramLibraryUI]::SendMessage($window,$WM_CLOSE,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null
  }
  [ProgramLibraryUI]::PostMessage($main,$WM_CLOSE,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null
  # A program that was loaded is a change: Don't Save.
  $end=[DateTime]::UtcNow.AddSeconds(5)
  while(!$process.HasExited -and [DateTime]::UtcNow -lt $end){
   foreach($h in [ProgramLibraryUI]::Windows($process.Id)){if([ProgramLibraryUI]::Class($h) -eq '#32770' -and [ProgramLibraryUI]::Text($h) -eq 'Save Changes'){Press $h 7}}
   Start-Sleep -Milliseconds 200}
  $process.WaitForExit(5000)|Out-Null;Assert $process.HasExited ('Own calculator '+$m+' did not close')
  $results.models+=$record
  Write-Output ('PASS '+$m+': '+$(if($record.menu){$record.status}else{'no Program Library (not a loader model)'}))
 }
 $results.status='PASS'
} catch {
 $results.notes+=$_.Exception.Message
 Write-Output ('FAIL '+$_.Exception.Message)
} finally {
 if($process -and !$process.HasExited){Stop-Process -Id $process.Id}
 foreach($id in $backup.Keys){if($null -eq $backup[$id]){Remove-ItemProperty $key $id -ErrorAction SilentlyContinue}else{Set-ItemProperty $key $id $backup[$id]}}
 $env:APPDATA=$oldAppData;$env:LOCALAPPDATA=$oldLocal
 & reg.exe export 'HKCU\Software\NonpareilPlus' (Join-Path $Output 'hkcu-after.reg') /y *> $null
 $npRegistry='restored exactly';try{Exit-NpRegistryGuard $npGuard -Wait @($process)|Out-Null}catch{$npRegistry='FAIL '+$_.Exception.Message;Write-Host $npRegistry}
 $results.registry=$npRegistry;if($npRegistry -ne 'restored exactly'){$results.status='FAIL'}
 ($results|ConvertTo-Json -Depth 5)|Set-Content -LiteralPath (Join-Path $Output 'result.json') -Encoding UTF8
}
if($results.status -ne 'PASS'){exit 1}
