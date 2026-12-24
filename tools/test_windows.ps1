# SPDX-License-Identifier: GPL-2.0-or-later
param([string]$BuildDirectory = "build\win64", [switch]$AllModels)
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
$ErrorActionPreference = 'Stop'
$source = Split-Path $PSScriptRoot -Parent
$work = Join-Path $env:TEMP ('NonpareilNative-tests-' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $work | Out-Null
# Every calculator this script starts gets its own APPDATA/LOCALAPPDATA (this
# process's environment, inherited by its children), so the user's settings,
# saved states and autosaves are neither read nor written.
$env:APPDATA=Join-Path $work 'appdata';$env:LOCALAPPDATA=Join-Path $work 'localappdata'
New-Item -ItemType Directory -Force $env:APPDATA,$env:LOCALAPPDATA | Out-Null
Copy-Item "$source\$BuildDirectory\nonpareil.exe" $work -Force
Copy-Item "$source\$BuildDirectory\np-native-test.exe" $work -Force
Copy-Item "$source\build\calculators" $work -Recurse -Force
Set-Location $work
foreach ($model in @('11c','12c','15c','16c')) {
  & "$work\np-native-test.exe" "$work\calculators\$model\$model.kml"
  if ($LASTEXITCODE -ne 0) { throw "$model Windows integration test failed: $LASTEXITCODE" }
}
if ($AllModels) {
  Copy-Item "$source\$BuildDirectory\np-model-test.exe" $work -Force
  Copy-Item "$source\$BuildDirectory\np-peripheral-test.exe" $work -Force
  Copy-Item "$source\build\all-calculators" $work -Recurse -Force
  foreach($test in @('np-extended-test','np-module-test','np-program-test','np-extended15-test','np-memory-module-test','np-audio-test','np-hpil-test','np-hpil-tcp-test','np-state-test','np-infrared-test','np-lod-test','np-module-placement-test','np-timer-test','np-debugger-test','np-mnemonics-test','np-hp65-test','np-hp65-card-test','np-trace-test','np-breakpoint-test','np-memory-edit-test','np-module-info-test','np-dump-test','np-thermal-udp-test','np-hpil-serial-test','np-thermal-serial-test','np-ncd-errors-test','np-kml-commands-test','np-module-persistence-test','np-rambox-test','np-hepax-rambox-test','np-hp25c-test','np-pick-state-test')) { Copy-Item "$source\$BuildDirectory\$test.exe" $work -Force }
  Copy-Item "$source\ncd\41c\82143a.mod" $work -Force
  Copy-Item "$source\roms\41-modules\HPIL.MOD" $work -Force
  Copy-Item "$source\roms\41-modules\IR-PRINT.MOD" $work -Force
  foreach($skin in Get-ChildItem "$work\all-calculators\*\*.kml") {
    & "$work\np-model-test.exe" $skin.FullName
    if($LASTEXITCODE -ne 0){throw "Model test failed: $($skin.Name)"}
    & "$work\np-debugger-test.exe" $skin.FullName
    if($LASTEXITCODE -ne 0){throw "Debugger test failed: $($skin.Name)"}
  }
  & "$work\np-hp65-test.exe" "$work\all-calculators\65\65.kml"
  if($LASTEXITCODE -ne 0){throw 'HP-65 program test failed'}
  foreach($model in @('65','11c')) {
    & "$work\np-hp65-card-test.exe" "$work\all-calculators\$model\$model.kml"
    if($LASTEXITCODE -ne 0){throw "HP-65 card test failed: $model"}
  }
  foreach($model in @('35','35-early','25','55','65','67','15c','16c','41cv')) {
    & "$work\np-mnemonics-test.exe" "$work\all-calculators\$model\$model.kml"
    if($LASTEXITCODE -ne 0){throw "Mnemonic test failed: $model"}
  }
  foreach($model in @('67','97','19c','91','92')) {
    & "$work\np-peripheral-test.exe" "$work\all-calculators\$model\$model.kml"
    if($LASTEXITCODE -ne 0){throw "Peripheral test failed: $model"}
  }
  & "$work\np-extended-test.exe" "$work\all-calculators\16c-extended\16c-extended.kml"
  if($LASTEXITCODE -ne 0){throw 'Extended memory test failed'}
  & "$work\np-module-test.exe" "$work\all-calculators\41cv\41cv.kml" "$work\82143a.mod"
  if($LASTEXITCODE -ne 0){throw 'Module test failed'}
  & "$work\np-program-test.exe" "$work\all-calculators\41cv\41cv.kml"
  if($LASTEXITCODE -ne 0){throw 'RAW program test failed'}
  & "$work\np-extended15-test.exe" "$work\all-calculators\15c-192\15c-192.kml"
  if($LASTEXITCODE -ne 0){throw '15C extended storage test failed'}
  & "$work\np-memory-module-test.exe" "$work\all-calculators\41c\41c.kml"
  if($LASTEXITCODE -ne 0){throw 'HP-41 memory modules test failed'}
  & "$work\np-infrared-test.exe" "$work\all-calculators\41cv\41cv.kml" "$work\IR-PRINT.MOD"
  if($LASTEXITCODE -ne 0){throw 'Infrared printer and UDP test failed'}
  & "$work\np-state-test.exe" "$work\all-calculators\41cv\41cv.kml"
  if($LASTEXITCODE -ne 0){throw 'Checked state restore failed'}
  & "$work\np-module-placement-test.exe" "$work\all-calculators\41cv\41cv.kml"
  if($LASTEXITCODE -ne 0){throw 'Module placement test failed'}
  & "$work\np-timer-test.exe" "$work\all-calculators\41cx\41cx.kml"
  if($LASTEXITCODE -ne 0){throw 'Timer continuity test failed'}
  foreach($model in @('41c','41cv','41cx')) {
    & "$work\np-lod-test.exe" "$work\all-calculators\$model\$model.kml"
    if($LASTEXITCODE -ne 0){throw "V41 LOD test failed: $model"}
  }
  & "$work\np-audio-test.exe" "$work\all-calculators\41cv\41cv.kml"
  if($LASTEXITCODE -ne 0){throw 'HP-41 audio test failed'}
  foreach($test in @('np-hpil-test','np-hpil-tcp-test')) {
    & "$work\$test.exe" "$work\all-calculators\41cv\41cv.kml" "$work\HPIL.MOD"
    if($LASTEXITCODE -ne 0){throw "HP-IL test failed: $test"}
  }
  foreach($model in @('35','25','67','41cv','41cx')) {
    & "$work\np-breakpoint-test.exe" "$work\all-calculators\$model\$model.kml"
    if($LASTEXITCODE -ne 0){throw "Breakpoint test failed: $model"}
  }
  foreach($model in @('35','25','15c','41cv')) {
    & "$work\np-trace-test.exe" "$work\all-calculators\$model\$model.kml"
    if($LASTEXITCODE -ne 0){throw "Trace test failed: $model"}
  }
  foreach($model in @('41cx','15c')) {
    & "$work\np-memory-edit-test.exe" "$work\all-calculators\$model\$model.kml"
    if($LASTEXITCODE -ne 0){throw "Memory editor test failed: $model"}
  }
  & "$work\np-module-info-test.exe" "$work\all-calculators\41cv\41cv.kml" "$work\HPIL.MOD"
  if($LASTEXITCODE -ne 0){throw 'Module report test failed'}
  foreach($model in @('41c','41cv','41cx','15c')) {
    & "$work\np-dump-test.exe" "$work\all-calculators\$model\$model.kml"
    if($LASTEXITCODE -ne 0){throw "DM41 dump test failed: $model"}
  }
  foreach($test in @('np-ncd-errors-test','np-kml-commands-test')) {
    & "$work\$test.exe" "$work\all-calculators\15c\15c.kml"
    if($LASTEXITCODE -ne 0){throw "$test failed"}
  }
  foreach($model in @('41c','41cv','41cx')) {
    foreach($test in @('np-rambox-test','np-hepax-rambox-test')) {
      & "$work\$test.exe" "$work\all-calculators\$model\$model.kml"
      if($LASTEXITCODE -ne 0){throw "$test $model failed"}
    }
  }
  foreach($model in @('25','25c')) {
    & "$work\np-hp25c-test.exe" "$work\all-calculators\$model\$model.kml"
    if($LASTEXITCODE -ne 0){throw "Continuous-memory $model failed"}
  }
  foreach($model in @('19c','91','92','97')) {
    & "$work\np-pick-state-test.exe" "$work\all-calculators\$model\$model.kml"
    if($LASTEXITCODE -ne 0){throw "PICK state $model failed"}
  }
  & "$work\np-module-persistence-test.exe" "$work\all-calculators\41cv\41cv.kml"
  if($LASTEXITCODE -ne 0){throw 'Module title/timer persistence failed'}
  & "$work\np-thermal-udp-test.exe" "$work\all-calculators\41cv\41cv.kml" "$work\82143a.mod"
  if($LASTEXITCODE -ne 0){throw 'Thermal printer UDP test failed'}
  & "$work\np-hpil-serial-test.exe" "$work\all-calculators\41cv\41cv.kml" "$work\HPIL.MOD"
  if($LASTEXITCODE -ne 0){throw 'PIL-Box serial API test failed'}
  & "$work\np-thermal-serial-test.exe" "$work\all-calculators\41cv\41cv.kml" "$work\82143a.mod"
  if($LASTEXITCODE -ne 0){throw 'Thermal serial API test failed'}
}
Add-Type @'
using System;
using System.Runtime.InteropServices;
public class NPWindow {
 [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
 [DllImport("user32.dll", CharSet=CharSet.Ansi)] public static extern IntPtr FindWindow(string cls,string title);
 [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr w,int id);
 [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
 [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
 [DllImport("user32.dll", CharSet=CharSet.Ansi, EntryPoint="SendMessageA")] static extern IntPtr WriteText(IntPtr h,uint message,IntPtr zero,string text);
 public static bool SetWindowText(IntPtr h,string text){return WriteText(h,12,IntPtr.Zero,text)!=IntPtr.Zero;}
 [DllImport("user32.dll", CharSet=CharSet.Ansi, EntryPoint="SendMessageA")] static extern IntPtr ReadText(IntPtr h,uint message,IntPtr size,System.Text.StringBuilder text);
 [DllImport("user32.dll")] static extern IntPtr GetWindow(IntPtr h,uint cmd);
 [DllImport("user32.dll")] public static extern bool EnableWindow(IntPtr h,bool enable);
 delegate bool WindowCallback(IntPtr h,IntPtr l);
 [DllImport("user32.dll")] static extern bool EnumWindows(WindowCallback callback,IntPtr l);
 [DllImport("user32.dll")] public static extern IntPtr GetMenu(IntPtr h);
 [DllImport("user32.dll")] public static extern uint GetMenuState(IntPtr h,uint id,uint flags);
 [DllImport("user32.dll")] public static extern bool IsWindowEnabled(IntPtr h);
 public static string ListText(IntPtr h,int index) {var b=new System.Text.StringBuilder(256);ReadText(h,0x189,(IntPtr)index,b);return b.ToString();}
 public static string Text(IntPtr h) {var b=new System.Text.StringBuilder(65536);ReadText(h,13,(IntPtr)b.Capacity,b);return b.ToString();}
 [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr h,WindowCallback callback,IntPtr l);
 [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h,System.Text.StringBuilder b,int n);
 // A window's text plus that of its EDIT and LISTBOX children. Since 0.12
 // the listings (RAM, Disassembly, module reports) are tool
 // windows whose text lives in such a child, not in the window itself.
 public static string Content(IntPtr h) {var all=new System.Text.StringBuilder(Text(h));
  EnumChildWindows(h,(c,l)=>{var k=new System.Text.StringBuilder(64);GetClassName(c,k,64);string cls=k.ToString();
   if(cls=="Edit")all.Append("\n").Append(Text(c));
   else if(cls=="ListBox"){int n=SendMessage(c,0x18B,IntPtr.Zero,IntPtr.Zero).ToInt32();for(int i=0;i<n;i++)all.Append("\n").Append(ListText(c,i));}
   return true;},IntPtr.Zero);return all.ToString();}
 public static IntPtr OwnedText(IntPtr owner,string part) {IntPtr found=IntPtr.Zero;EnumWindows((h,l)=>{if(GetWindow(h,4)==owner && Content(h).Contains(part)){found=h;return false;}return true;},IntPtr.Zero);return found;}
 public struct RECT {public int Left,Top,Right,Bottom;}
}
'@
[NPWindow]::SetProcessDPIAware() | Out-Null
Add-Type -AssemblyName System.Drawing
$p = Start-Process "$work\nonpareil.exe" -ArgumentList ('"' + "$work\calculators\15c\15c.kml" + '"') -PassThru
try {
  if (!$p.WaitForInputIdle(10000)) { throw 'Window did not become idle' }
  Start-Sleep -Seconds 3
  $p.Refresh(); $h=$p.MainWindowHandle
  if($p.MainWindowTitle -notlike "*15C*"){throw "Calculator did not open: $($p.MainWindowTitle)"}
  if ($h -eq 0) { throw 'No main window' }
  [NPWindow]::EnableWindow($h,$false) | Out-Null
  [NPWindow]::SendMessage($h,0x201,[IntPtr]1,[IntPtr](30 -bor (310 -shl 16))) | Out-Null
  Start-Sleep -Milliseconds 200
  [NPWindow]::SendMessage($h,0x202,[IntPtr]0,[IntPtr](30 -bor (310 -shl 16))) | Out-Null
  Start-Sleep -Milliseconds 400
  foreach($key in @(8,50,13,51,43)) {
    [NPWindow]::SendMessage($h,0x102,[IntPtr]$key,[IntPtr]0) | Out-Null
    Start-Sleep -Milliseconds 200
    [NPWindow]::SendMessage($h,0x101,[IntPtr]$key,[IntPtr]0) | Out-Null
    Start-Sleep -Milliseconds 200
  }
  $r=New-Object NPWindow+RECT
  [NPWindow]::GetWindowRect($h,[ref]$r) | Out-Null
  $bitmap=New-Object Drawing.Bitmap(($r.Right-$r.Left),($r.Bottom-$r.Top))
  $graphics=[Drawing.Graphics]::FromImage($bitmap); $dc=$graphics.GetHdc()
  try { if(![NPWindow]::PrintWindow($h,$dc,2)){throw 'PrintWindow failed'} } finally {$graphics.ReleaseHdc($dc)}
  New-Item -ItemType Directory -Force "$source\build\native"|Out-Null   # absent in a fresh checkout or a staged copy
  $bitmap.Save("$source\build\native\windows-host.png",[Drawing.Imaging.ImageFormat]::Png)
  $graphics.Dispose();$bitmap.Dispose()
  Write-Output "WINDOWS_GUI_CAPTURE=$source\build\native\windows-host.png"
  # Since 2b4d880c command 106 opens the Registers editor; the decoded stack is
  # Tools > RAM and HP-41 Stack (MEMORY, 118), where the 15C's register 004 is X.
  [NPWindow]::SendMessage($h,0x111,[IntPtr]118,[IntPtr]0) | Out-Null
  Start-Sleep -Milliseconds 200
  $inspector=[NPWindow]::OwnedText($h,'RAM registers')
  if($inspector -eq [IntPtr]::Zero -or [NPWindow]::Content($inspector) -notmatch '\bX\s+5\.0000') {
    throw 'Windows touch/keyboard arithmetic did not produce X=5.0000'
  }
  [NPWindow]::SendMessage($h,0x111,[IntPtr]107,[IntPtr]0) | Out-Null
  if($p.HasExited){throw 'GUI exited during debugger commands'}
  Write-Output 'WINDOWS_GUI_ALIVE_AFTER_DEBUG_AND_STEP'
  [NPWindow]::SendMessage($h,0x111,[IntPtr]130,[IntPtr]0) | Out-Null
  $dis=[NPWindow]::OwnedText($h,'=>')
  if($dis -eq [IntPtr]::Zero){throw 'Disassembly listing missing live PC marker'}
  # Since ed54f990 the dialects are Settings > Disassembler radio buttons (30-33).
  foreach($dialect in 0..3) {
    [NPWindow]::SendMessage($h,0x111,[IntPtr]173,[IntPtr]0) | Out-Null
    $settings=[NPWindow]::OwnedText($h,'Settings');if(!$settings){throw 'Settings window missing'}
    for($i=0;$i -lt 4;$i++){[NPWindow]::SendMessage([NPWindow]::GetDlgItem($settings,30+$i),0xF1,[IntPtr][int]($i -eq $dialect),[IntPtr]0) | Out-Null}
    [NPWindow]::SendMessage($settings,0x111,[IntPtr]1,[IntPtr]0) | Out-Null
    if([NPWindow]::Content($dis) -notmatch '=>'){throw "Dialect $dialect lost disassembly"}
  }
  [NPWindow]::SendMessage($h,0x111,[IntPtr]131,[IntPtr]0) | Out-Null
  $edit=[NPWindow]::OwnedText($h,'Edit Register')
  if($edit -eq [IntPtr]::Zero){throw 'Register editor missing'}
  [NPWindow]::SetWindowText([NPWindow]::GetDlgItem($edit,5),'1234567890abcd') | Out-Null
  [NPWindow]::SendMessage($h,0x111,[IntPtr]105,[IntPtr]0) | Out-Null # Resume before register write.
  [NPWindow]::SendMessage($edit,0x111,[IntPtr]6,[IntPtr]0) | Out-Null
  if(([NPWindow]::GetMenuState([NPWindow]::GetMenu($h),105,0) -band 8) -eq 0){throw 'Register edit did not update owner Pause checkmark'}
  if([NPWindow]::Text([NPWindow]::GetDlgItem($edit,4)) -ne '0x1234567890ABCD'){throw ("Register write did not update readback: " + [NPWindow]::Text([NPWindow]::GetDlgItem($edit,4)) + "; " + [NPWindow]::Text([NPWindow]::GetDlgItem($edit,7)))}
  foreach($invalid in @('100000000000000','-1','XYZ')) {
    [NPWindow]::SetWindowText([NPWindow]::GetDlgItem($edit,5),$invalid) | Out-Null
    [NPWindow]::SendMessage($edit,0x111,[IntPtr]6,[IntPtr]0) | Out-Null
    if([NPWindow]::Text([NPWindow]::GetDlgItem($edit,4)) -ne '0x1234567890ABCD'){throw 'Invalid register value altered state'}
  }
  [NPWindow]::SendMessage($edit,0x10,[IntPtr]0,[IntPtr]0) | Out-Null
  [NPWindow]::SendMessage($dis,0x10,[IntPtr]0,[IntPtr]0) | Out-Null
  Write-Output 'WINDOWS_DISASSEMBLY_FOUR_DIALECTS_REGISTER_WRITE_VALIDATION'

  [NPWindow]::SendMessage($h,0x111,[IntPtr]121,[IntPtr]0) | Out-Null
  $bp=[NPWindow]::OwnedText($h,'Breakpoints')
  if($bp -eq [IntPtr]::Zero){throw 'Breakpoint window did not open'}
  [NPWindow]::SendMessage($bp,0x111,[IntPtr]2,[IntPtr]0) | Out-Null
  [NPWindow]::SendMessage($bp,0x111,[IntPtr]3,[IntPtr]0) | Out-Null
  foreach($address in @('0000','1#0000')) {
    [NPWindow]::SetWindowText([NPWindow]::GetDlgItem($bp,1),$address) | Out-Null
    [NPWindow]::SendMessage($bp,0x111,[IntPtr]2,[IntPtr]0) | Out-Null
  }
  $list=[NPWindow]::GetDlgItem($bp,5)
  if([NPWindow]::SendMessage($list,0x18b,[IntPtr]0,[IntPtr]0).ToInt32() -ne 2){throw 'Wildcard and bank-specific breakpoint did not coexist'}
  [NPWindow]::SendMessage($list,0x186,[IntPtr]0,[IntPtr]0) | Out-Null
  [NPWindow]::SendMessage($bp,0x111,[IntPtr]6,[IntPtr]0) | Out-Null
  if([NPWindow]::ListText($list,0) -notmatch 'disabled'){throw 'Breakpoint enable control failed'}
  [NPWindow]::SendMessage($bp,0x111,[IntPtr]7,[IntPtr]0) | Out-Null
  if([NPWindow]::SendMessage($list,0x18b,[IntPtr]0,[IntPtr]0).ToInt32() -ne 1){throw 'Removing wildcard lost specific-bank breakpoint'}
  [NPWindow]::SendMessage($bp,0x111,[IntPtr]3,[IntPtr]0) | Out-Null
  [NPWindow]::SendMessage($bp,0x10,[IntPtr]0,[IntPtr]0) | Out-Null
  Write-Output 'WINDOWS_BREAKPOINT_CONTROLS_OPEN_SET_CLEAR_CLOSE'
  [NPWindow]::SendMessage($h,0x111,[IntPtr]142,[IntPtr]0) | Out-Null
  $trace=[NPWindow]::OwnedText($h,'Instruction Trace')
  if($trace -eq [IntPtr]::Zero){throw 'Instruction Trace window did not open'}
  [NPWindow]::SendMessage($h,0x111,[IntPtr]186,[IntPtr]0) | Out-Null
  $stepn=[NPWindow]::OwnedText($h,'Step Multiple Instructions')
  if($stepn -eq [IntPtr]::Zero){throw 'Step Multiple Instructions window did not open'}
  [NPWindow]::SetWindowText([NPWindow]::GetDlgItem($stepn,1),'10') | Out-Null
  [NPWindow]::SendMessage($stepn,0x111,[IntPtr]2,[IntPtr]0) | Out-Null
  if([NPWindow]::Text([NPWindow]::GetDlgItem($stepn,3)) -notmatch 'Stepped .*paused'){throw 'Multi-step result missing'}
  foreach($id in 10..15){if([NPWindow]::GetDlgItem($trace,$id) -eq [IntPtr]::Zero){throw 'Trace option missing'}}
  [NPWindow]::SendMessage($trace,0x111,[IntPtr]4,[IntPtr]0) | Out-Null
  [NPWindow]::SendMessage($trace,0x10,[IntPtr]0,[IntPtr]0) | Out-Null
  [NPWindow]::SendMessage($stepn,0x10,[IntPtr]0,[IntPtr]0) | Out-Null
  Write-Output 'WINDOWS_BANK_BREAKPOINT_LIST_MULTISTEP_TRACE_CONTROLS'

  [NPWindow]::SendMessage($h,0x111,[IntPtr]127,[IntPtr]0) | Out-Null
  $ir=[NPWindow]::OwnedText($h,'Infrared Printer UDP')
  if($ir -eq [IntPtr]::Zero){throw 'Infrared window did not open'}
  if([NPWindow]::GetDlgItem($ir,2) -eq [IntPtr]::Zero){throw 'Infrared port field missing'}
  [NPWindow]::SendMessage($ir,0x10,[IntPtr]0,[IntPtr]0) | Out-Null
  Write-Output 'WINDOWS_INFRARED_CONTROLS_OPEN_CLOSE'
} finally {
  if(!$p.HasExited){[NPWindow]::SendMessage($p.MainWindowHandle,0x10,[IntPtr]0,[IntPtr]0) | Out-Null; $p.WaitForExit(5000) | Out-Null}
}
# HP-41 reports and structured edits use a separate disposable calculator.
Copy-Item "$source\build\all-calculators\41cv" $work -Recurse -Force
$p=Start-Process "$work\nonpareil.exe" -ArgumentList ('"'+$work+'\41cv\41cv.kml"') -WorkingDirectory $work -PassThru
try {
  if(!$p.WaitForInputIdle(10000)){throw 'HP-41 GUI did not become idle'}
  $p.Refresh();$h=$p.MainWindowHandle
  if(!$h){throw 'HP-41 GUI window missing'}
  [NPWindow]::EnableWindow($h,$false)|Out-Null
  [NPWindow]::SendMessage($h,0x111,[IntPtr]151,[IntPtr]0)|Out-Null
  $report=[NPWindow]::OwnedText($h,'CHECKSUM:')
  if(!$report -or [NPWindow]::Content($report) -notmatch '\(Correct\)'){throw 'HP-41 module checksum report missing'}
  [NPWindow]::SendMessage($h,0x111,[IntPtr]150,[IntPtr]0)|Out-Null
  if([NPWindow]::Content($report) -notmatch '00:'){throw 'HP-41 page view missing OS'}
  [NPWindow]::SendMessage($report,0x10,[IntPtr]0,[IntPtr]0)|Out-Null
  # Reload via this process's MRU while its breakpoint inspector remains open.
  [NPWindow]::SendMessage($h,0x111,[IntPtr]121,[IntPtr]0)|Out-Null
  $bp=[NPWindow]::OwnedText($h,'Breakpoints')
  [NPWindow]::SendMessage($bp,0x111,[IntPtr]2,[IntPtr]0)|Out-Null
  $list=[NPWindow]::GetDlgItem($bp,5)
  if([NPWindow]::SendMessage($list,0x18b,[IntPtr]0,[IntPtr]0).ToInt32() -ne 1){throw 'Reload regression setup lacks breakpoint'}
  [NPWindow]::SendMessage($list,0x186,[IntPtr]0,[IntPtr]0)|Out-Null
  [NPWindow]::SendMessage($h,0x111,[IntPtr]160,[IntPtr]0)|Out-Null
  if([NPWindow]::SendMessage($list,0x18b,[IntPtr]0,[IntPtr]0).ToInt32() -ne 0){throw 'Reload left stale breakpoint list'}
  [NPWindow]::SendMessage($bp,0x10,[IntPtr]0,[IntPtr]0)|Out-Null
  Write-Output 'WINDOWS_BREAKPOINT_LIST_REFRESH_AFTER_RELOAD'
  [NPWindow]::SendMessage($h,0x111,[IntPtr]152,[IntPtr]0)|Out-Null
  $mem=[NPWindow]::OwnedText($h,'Memory Editor')
  if(!$mem){throw 'HP-41 memory editor missing'}
  [NPWindow]::SendMessage($h,0x111,[IntPtr]105,[IntPtr]0)|Out-Null # Resume
  foreach($id in @(14,15,12,14)) {
    [NPWindow]::SendMessage($mem,0x111,[IntPtr]$id,[IntPtr]0)|Out-Null
    if(([NPWindow]::GetMenuState([NPWindow]::GetMenu($h),105,0) -band 8) -ne 0){throw 'Read-only memory control paused execution'}
    [NPWindow]::SendMessage($h,0x111,[IntPtr]105,[IntPtr]0)|Out-Null
    if(([NPWindow]::GetMenuState([NPWindow]::GetMenu($h),105,0) -band 8) -eq 0){throw 'Read-only memory control silently changed Run state'}
    [NPWindow]::SendMessage($h,0x111,[IntPtr]105,[IntPtr]0)|Out-Null

  }
  [NPWindow]::SetWindowText([NPWindow]::GetDlgItem($mem,1),'003')|Out-Null
  [NPWindow]::SetWindowText([NPWindow]::GetDlgItem($mem,2),'1234567890ABCD')|Out-Null
  [NPWindow]::SendMessage($mem,0x111,[IntPtr]4,[IntPtr]0)|Out-Null
  if(([NPWindow]::GetMenuState([NPWindow]::GetMenu($h),105,0) -band 8) -eq 0){throw 'Memory edit did not update Pause checkmark'}
  [NPWindow]::SetWindowText([NPWindow]::GetDlgItem($mem,2),'0')|Out-Null
  [NPWindow]::SendMessage($mem,0x111,[IntPtr]3,[IntPtr]0)|Out-Null
  if([NPWindow]::Text([NPWindow]::GetDlgItem($mem,2)) -ne '1234567890ABCD'){throw 'HP-41 raw RAM readback differs'}
  [NPWindow]::SetWindowText([NPWindow]::GetDlgItem($mem,7),'ABCDEFGHIJKLMNOPQRSTUVWX')|Out-Null
  [NPWindow]::SendMessage($mem,0x111,[IntPtr]9,[IntPtr]0)|Out-Null
  if([NPWindow]::Text([NPWindow]::GetDlgItem($mem,20)) -notmatch 'ALPHA: "ABCDEFGHIJKLMNOPQRSTUVWX"'){throw 'HP-41 ALPHA report differs'}
  [NPWindow]::SetWindowText([NPWindow]::GetDlgItem($mem,5),'00')|Out-Null
  [NPWindow]::SendMessage($mem,0x111,[IntPtr]6,[IntPtr]0)|Out-Null
  if([NPWindow]::Text([NPWindow]::GetDlgItem($mem,20)) -notmatch 'Flags set: 0(?:\s|$)'){throw 'HP-41 flag set failed'}
  [NPWindow]::SendMessage($mem,0x111,[IntPtr]8,[IntPtr]0)|Out-Null
  if([NPWindow]::Text([NPWindow]::GetDlgItem($mem,20)) -match 'Flags set: 0(?:\s|$)'){throw 'HP-41 flag clear failed'}
  [NPWindow]::SendMessage($mem,0x111,[IntPtr]14,[IntPtr]0)|Out-Null
  if([NPWindow]::Text([NPWindow]::GetDlgItem($mem,20)) -notmatch 'HP-41 RAM blocks'){throw 'RAM block report missing'}
  [NPWindow]::SendMessage([NPWindow]::GetDlgItem($mem,15),0xF1,[IntPtr]0,[IntPtr]0)|Out-Null
  [NPWindow]::SendMessage($mem,0x111,[IntPtr]15,[IntPtr]0)|Out-Null
  if([NPWindow]::Text([NPWindow]::GetDlgItem($mem,20)) -match 'zero registers hidden'){throw 'RAM hide-zero control failed'}
  [NPWindow]::SendMessage($mem,0x10,[IntPtr]0,[IntPtr]0)|Out-Null
  Write-Output 'WINDOWS_HP41_MODULE_PAGES_MEMORY_ALPHA_FLAGS'
  foreach($command in @(154,155)) {
    [NPWindow]::SendMessage($h,0x111,[IntPtr]$command,[IntPtr]0)|Out-Null
    $title=if($command -eq 154){'PIL-Box Serial Connection'}else{'82143A Serial Connection'}
    $serial=[NPWindow]::OwnedText($h,$title)
    if(!$serial -or ![NPWindow]::GetDlgItem($serial,1) -or ![NPWindow]::GetDlgItem($serial,2)){throw 'Serial controls missing'}
    [NPWindow]::SendMessage($serial,0x111,[IntPtr]4,[IntPtr]0)|Out-Null
    [NPWindow]::SendMessage($serial,0x10,[IntPtr]0,[IntPtr]0)|Out-Null
  }
  Write-Output 'WINDOWS_SERIAL_DIALOGS_OPEN_DISCONNECT_CLOSE'
} finally {
  if($p -and !$p.HasExited){Stop-Process -Id $p.Id -Force}
}

# A minimal real RAW program imported by the shared LOD loader makes the
# Program Memory test independent of keyboard timing or an empty calculator catalog.
Copy-Item "$work\41cv" "$work\calculators\41cv" -Recurse -Force
Copy-Item "$source\ncd\41c\82143a.mod" "$work\82143a.mod" -Force
[IO.File]::WriteAllBytes("$work\catalog.raw",[byte[]]@(0xc0,0,0xf7,0,78,80,84,69,83,84,0x12,0x83,0x13,0x40,0xc0,0,0x0d))
[IO.File]::WriteAllText("$work\catalog.lod",('$MODULE NUT-CV'+"`r`n"+'$MODULE 82143a'+"`r`n"+'$GET catalog'+"`r`n"),[Text.Encoding]::ASCII)
$p=Start-Process "$work\nonpareil.exe" -ArgumentList ('"'+$work+'\catalog.lod"') -WorkingDirectory $work -PassThru
try {
  if(!$p.WaitForInputIdle(10000)){throw 'Catalog fixture startup did not become idle'}
  Start-Sleep -Milliseconds 500
  $p.Refresh();$h=$p.MainWindowHandle
  if(!$h -or $p.MainWindowTitle -notlike '*41CV*'){throw 'Catalog fixture did not load'}
  # The Registers editor (106, since 2b4d880c) shows live values and leaves
  # Run/Pause unchanged; the RAM (118) and Disassembly (130) listings pause.
  [NPWindow]::SendMessage($h,0x111,[IntPtr]106,[IntPtr]0)|Out-Null
  if(([NPWindow]::GetMenuState([NPWindow]::GetMenu($h),105,0) -band 8) -ne 0){throw 'Registers editor paused the calculator'}
  foreach($command in @(118,130)) {
    # Each inspector pauses a running calculator and updates its menu.
    if(([NPWindow]::GetMenuState([NPWindow]::GetMenu($h),105,0) -band 8) -ne 0){[NPWindow]::SendMessage($h,0x111,[IntPtr]105,[IntPtr]0)|Out-Null}
    [NPWindow]::SendMessage($h,0x111,[IntPtr]$command,[IntPtr]0)|Out-Null
    if(([NPWindow]::GetMenuState([NPWindow]::GetMenu($h),105,0) -band 8) -eq 0){throw "Inspector $command did not check Pause"}
  }
  # Program Memory (188) lists the RAW fixture's program, as the retired HP-41 Program Catalog
  # did; its Program list is control 2308.
  [NPWindow]::SendMessage($h,0x111,[IntPtr]188,[IntPtr]0)|Out-Null
  $memory=[NPWindow]::OwnedText($h,'Program Memory')
  if(!$memory){throw 'Program Memory did not open'}
  if([NPWindow]::Text([NPWindow]::GetDlgItem($memory,2308)) -notmatch 'NPTEST'){throw 'Program Memory lacks the real RAW fixture'}
  [NPWindow]::SendMessage($memory,0x10,[IntPtr]0,[IntPtr]0)|Out-Null
  Write-Output 'WINDOWS_PROGRAM_MEMORY_LISTS_RAW_FIXTURE'
  foreach($mode in @(156,158,157,158)) {
    [NPWindow]::SendMessage($h,0x111,[IntPtr]$mode,[IntPtr]0)|Out-Null
    [NPWindow]::SendMessage($h,0x117,[NPWindow]::GetMenu($h),[IntPtr]0)|Out-Null
    foreach($entry in @(156,157,158)) {
      $checked=([NPWindow]::GetMenuState([NPWindow]::GetMenu($h),$entry,0) -band 8) -ne 0
      if($checked -ne ($entry -eq $mode)){throw 'Printer mode menu failed to reflect physical switch'}
    }
  }
  Write-Output 'WINDOWS_82143A_MAN_NORM_TRACE_MODE_MENU'

} finally {if($p -and !$p.HasExited){Stop-Process -Id $p.Id -Force}}

} finally {
 try{Exit-NpRegistryGuard $npGuard -WaitChildren|Out-Null;Remove-Item -LiteralPath $npGuardDir -Recurse -Force -ErrorAction SilentlyContinue;Write-Host 'registry: HKCU\Software\NonpareilPlus restored exactly'}
 catch{Write-Host ('FAIL registry: '+$_.Exception.Message+' (snapshot kept in '+$npGuardDir+')');[Environment]::Exit(3)}
 # This script's copy of the build (after the guard has waited for its children).
 if($work -and (Test-Path -LiteralPath $work)){Set-Location ([IO.Path]::GetTempPath());Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue}
}
