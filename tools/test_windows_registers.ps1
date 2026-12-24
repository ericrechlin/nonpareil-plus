# SPDX-License-Identifier: GPL-2.0-or-later
# Actual Win32 modeless-register acceptance. Own process and disposable state only.
param([Parameter(Mandatory=$true)][string]$Exe,
      [Parameter(Mandatory=$true)][string]$Models,
      [string]$Evidence=(Join-Path $env:TEMP 'np-register-evidence'))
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
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;using System.Text;using System.Runtime.InteropServices;
public class RegisterUI {
 public delegate bool CB(IntPtr h,IntPtr p);
 [DllImport("user32.dll")] static extern bool EnumWindows(CB cb,IntPtr p);
 [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h,out uint p);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h,StringBuilder b,int n);
 [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr h,int id);
 [DllImport("user32.dll")] public static extern IntPtr GetMenu(IntPtr h);
 [DllImport("user32.dll")] public static extern uint GetMenuState(IntPtr h,uint id,uint flags);
 [DllImport("user32.dll")] public static extern bool IsWindowEnabled(IntPtr h);
 [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h,IntPtr after,int x,int y,int width,int height,uint flags);
 [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h,out RECT r);
 [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h,IntPtr dc,uint flags);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr SendMessageTimeout(IntPtr h,uint m,IntPtr w,IntPtr l,uint flags,uint ms,out IntPtr result);
 public struct RECT {public int L,T,R,B;}
 public static IntPtr Find(int pid,string name){IntPtr found=IntPtr.Zero;EnumWindows((h,p)=>{uint id;GetWindowThreadProcessId(h,out id);var b=new StringBuilder(128);GetClassName(h,b,b.Capacity);if(id==pid&&b.ToString()==name){found=h;return false;}return true;},IntPtr.Zero);return found;}
 public static void Send(IntPtr h,uint m,long w,long l){IntPtr r;if(SendMessageTimeout(h,m,(IntPtr)w,(IntPtr)l,2,5000,out r)==IntPtr.Zero)throw new Exception("Window message timeout");}
 public static string Text(IntPtr h){IntPtr p=Marshal.AllocHGlobal(65536);try{Send(h,13,32768,p.ToInt64());return Marshal.PtrToStringUni(p);}finally{Marshal.FreeHGlobal(p);}}
 public static void SetText(IntPtr h,string s){IntPtr p=Marshal.StringToHGlobalUni(s);try{Send(h,12,0,p.ToInt64());}finally{Marshal.FreeHGlobal(p);}}
}
'@
[RegisterUI]::SetProcessDPIAware()|Out-Null
function Assert($v,$s){if(!$v){throw $s}}
function Command($h,$id){[RegisterUI]::Send($h,273,$id,0)}
function Tap($key,$scan){[RegisterUI]::Send($main,258,$key,($scan-shl 16));Start-Sleep -Milliseconds 180;[RegisterUI]::Send($main,257,$key,($scan-shl 16));Start-Sleep -Milliseconds 300}
function ReadRow($i){[RegisterUI]::Text([RegisterUI]::GetDlgItem($regs,1000+$i))}
function CopyReport {Command $regs 1;Start-Sleep -Milliseconds 100;return [Windows.Forms.Clipboard]::GetText()}
function Shot($h,$name){$r=New-Object RegisterUI+RECT;[RegisterUI]::GetWindowRect($h,[ref]$r)|Out-Null;$b=New-Object Drawing.Bitmap ($r.R-$r.L),($r.B-$r.T);$g=[Drawing.Graphics]::FromImage($b);$dc=$g.GetHdc();[RegisterUI]::PrintWindow($h,$dc,2)|Out-Null;$g.ReleaseHdc($dc);$g.Dispose();$b.Save((Join-Path $Evidence $name));$b.Dispose()}
$work=Join-Path $env:TEMP ('np-reg-'+[Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $work,$Evidence|Out-Null
Copy-Item $Exe (Join-Path $work 'nonpareil.exe')
Copy-Item (Join-Path $Models '41cv') $work -Recurse
Copy-Item (Join-Path $Models '15c') $work -Recurse
$oldData=$env:APPDATA;$env:APPDATA=Join-Path $work 'appdata'
New-Item -ItemType Directory -Force $env:APPDATA|Out-Null
$recent=Join-Path $env:APPDATA 'NonpareilPlus';New-Item -ItemType Directory -Force $recent|Out-Null
(Join-Path $work '15c/15c.kml')|Set-Content (Join-Path $recent 'recent.cfg') -Encoding ASCII
$oldClipboard=[Windows.Forms.Clipboard]::GetDataObject()
$p=$null
try {
 $p=Start-Process (Join-Path $work 'nonpareil.exe') -ArgumentList ('"'+(Join-Path $work '41cv/41cv.kml')+'"') -PassThru
 $main=[IntPtr]::Zero
 for($i=0;$i-lt 100;$i++){Start-Sleep -Milliseconds 100;$main=[RegisterUI]::Find($p.Id,'NonpareilNative');if($main-ne[IntPtr]::Zero){break}}
 Assert ($main-ne[IntPtr]::Zero) 'Calculator window missing'
 Start-Sleep -Seconds 2
 Tap 8 14;Tap 8 14
 $menu=[RegisterUI]::GetMenu($main)
 Assert (([RegisterUI]::GetMenuState($menu,105,0)-band 8)-eq 0) 'Calculator started paused'
 Command $main 106;Start-Sleep -Milliseconds 400
 $regs=[RegisterUI]::Find($p.Id,'NonpareilLiveRegisters')
 Assert ($regs-ne[IntPtr]::Zero) 'Structured register window missing'
 Assert ([RegisterUI]::IsWindowEnabled($main)) 'Registers unexpectedly modal'
 Assert (([RegisterUI]::GetMenuState($menu,105,0)-band 8)-eq 0) 'Opening paused calculator'
 Tap 50 3;Tap 13 28;Tap 51 4;Tap 43 13
 Start-Sleep -Milliseconds 400
 Assert ((ReadRow 3)-eq '05000000000000') ('Live arithmetic X is not5: '+(ReadRow 3))
 $report=CopyReport
 Assert ($report-match '(?s)\r\nT = .*\r\nZ = .*\r\nY = .*\r\nX = .*\r\n\r\nLast X = ') 'Stack order/separate Last X incorrect'
 Assert ($report-match 'stack\[3\].*\(return\)') 'Hardware return stack missing'
 $report|Set-Content (Join-Path $Evidence 'running-registers.txt')
 Write-Output 'PASS modeless live arithmetic, T/Z/Y/X, separate Last X, hardware stack, plaintext copy'
 # Dirty text survives timer ticks while firmware continues to run.
 $x=[RegisterUI]::GetDlgItem($regs,1003)
 [RegisterUI]::SetText($x,'nothex');Start-Sleep -Milliseconds 450
 Assert ((ReadRow 3)-eq 'nothex') 'Timer overwrote pending edit'
 Command $regs 10003
 Assert ([RegisterUI]::Text([RegisterUI]::GetDlgItem($regs,3))-match 'rejected') 'Invalid edit accepted'
 Assert ((CopyReport)-match 'X = 0x05000000000000') 'Rejected edit mutated X'
 [RegisterUI]::SetText($x,'07000000000000');Command $regs 10003;Start-Sleep -Milliseconds 300
 Assert ((CopyReport)-match 'X = 0x07000000000000') 'Valid X edit failed'
 Assert (([RegisterUI]::GetMenuState($menu,105,0)-band 8)-eq 0) 'Editing changed running state'
 # Continuing arithmetic consumes edited X; no reset or unrelated state replacement.
 Tap 13 28;Tap 51 4;Tap 43 13
 Assert ((CopyReport)-match 'X = 0x01000000000001') 'Edited X did not participate in 7+3=10'
 Write-Output 'PASS dirty edit preservation, rejected edit, valid running edit and subsequent arithmetic'
 Command $main 105
 Assert (([RegisterUI]::GetMenuState($menu,105,0)-band 8)-ne 0) 'Pause command failed'
 $before=CopyReport;Start-Sleep -Milliseconds 500;$after=CopyReport
 Assert ($before-eq $after) 'Refreshing registers advanced paused simulator'
 Command $main 107;Start-Sleep -Milliseconds 150
 Assert (([RegisterUI]::GetMenuState($menu,105,0)-band 8)-ne 0) 'Step unexpectedly resumed'
 [RegisterUI]::SetText($x,'09000000000000');Command $regs 10003
 Assert (([RegisterUI]::GetMenuState($menu,105,0)-band 8)-ne 0) 'Editing resumed paused simulator'
 Assert ((CopyReport)-match 'X = 0x09000000000000') 'Paused edit failed'
 Shot $regs 'register-window.png'
 Write-Output 'PASS paused refresh/step/edit preserves pause state'
 [RegisterUI]::Send($regs,16,0,0);Command $main 106;Start-Sleep -Milliseconds 150
 Assert (([RegisterUI]::GetMenuState($menu,105,0)-band 8)-ne 0) 'Reopening changed pause state'
 Write-Output 'PASS close/reopen lifecycle'
 $regs=[RegisterUI]::Find($p.Id,'NonpareilLiveRegisters')
 [RegisterUI]::SetText([RegisterUI]::GetDlgItem($regs,1003),'DEADBEEF')
 Command $main 161;Start-Sleep -Milliseconds 500
 $report=CopyReport
 Assert ($report.StartsWith('Registers: 15c')) 'Model switch did not rebuild register metadata'
 Assert ((ReadRow 3)-ne 'DEADBEEF') 'Pending edit leaked into new calculator'
 Assert ($report-notmatch 'DEADBEEF') 'Stale edit mutated new model'
 Write-Output 'PASS model switch rebuilds metadata and discards stale edits'
 [RegisterUI]::SetWindowPos($regs,[IntPtr]::Zero,0,0,900,300,6)|Out-Null
 [RegisterUI]::Send($regs,277,7,0);Start-Sleep -Milliseconds 150
 $label=[RegisterUI]::Text([RegisterUI]::GetDlgItem($regs,20000))
 [RegisterUI]::SetWindowPos($regs,[IntPtr]::Zero,0,0,900,760,6)|Out-Null
 Start-Sleep -Milliseconds 150
 Assert ([RegisterUI]::Text([RegisterUI]::GetDlgItem($regs,20000))-eq $label) 'Resize rebound an edit control to another register'
 Write-Output 'PASS resizing at bottom retains row identity'
} finally {
 if($p -and !$p.HasExited){Stop-Process -Id $p.Id}
 $env:APPDATA=$oldData
 if($oldClipboard){[Windows.Forms.Clipboard]::SetDataObject($oldClipboard,$true)}else{[Windows.Forms.Clipboard]::Clear()}
 Remove-Item -LiteralPath $work -Recurse -Force
}

} finally {
 try{Exit-NpRegistryGuard $npGuard -WaitChildren|Out-Null;Remove-Item -LiteralPath $npGuardDir -Recurse -Force -ErrorAction SilentlyContinue;Write-Host 'registry: HKCU\Software\NonpareilPlus restored exactly'}
 catch{Write-Host ('FAIL registry: '+$_.Exception.Message+' (snapshot kept in '+$npGuardDir+')');[Environment]::Exit(3)}
}
