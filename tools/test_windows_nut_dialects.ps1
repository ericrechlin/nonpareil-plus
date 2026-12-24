# SPDX-License-Identifier: GPL-2.0-or-later
param([string]$BuildDirectory='build\win-dialect',[string]$ModelsDirectory='android\app\src\main\assets\calculators',[string]$EvidenceDirectory="$env:TEMP\np-nut-dialect-evidence")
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
$source=Split-Path $PSScriptRoot -Parent
$work=Join-Path $env:TEMP ('np-nut-dialects-'+[Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $work,$EvidenceDirectory|Out-Null
Copy-Item "$source\$BuildDirectory\nonpareil.exe" $work
foreach($model in @('41cv','16c')){Copy-Item "$source\$ModelsDirectory\$model" "$work\$model" -Recurse}
Add-Type @'
using System;using System.Text;using System.Runtime.InteropServices;
public class NutUI {
 delegate bool Callback(IntPtr h,IntPtr l);
 [DllImport("user32.dll")] static extern bool EnumWindows(Callback cb,IntPtr l);
 [DllImport("user32.dll")] static extern IntPtr GetWindow(IntPtr h,uint cmd);
 [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr h,int id);
 [DllImport("user32.dll")] public static extern IntPtr GetMenu(IntPtr h);
 [DllImport("user32.dll")] static extern int GetMenuItemCount(IntPtr h);
 [DllImport("user32.dll")] static extern IntPtr GetSubMenu(IntPtr h,int index);
 [DllImport("user32.dll")] static extern uint GetMenuItemID(IntPtr h,int index);
 public static uint ItemState(IntPtr menu,uint id){for(int i=0;i<GetMenuItemCount(menu);i++){if(GetMenuItemID(menu,i)==id)return GetMenuState(menu,(uint)i,0x400);IntPtr sub=GetSubMenu(menu,i);if(sub!=IntPtr.Zero){uint state=ItemState(sub,id);if(state!=0xffffffff)return state;}}return 0xffffffff;}
 [DllImport("user32.dll")] public static extern uint GetMenuState(IntPtr h,uint id,uint flags);
 [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll",CharSet=CharSet.Ansi,EntryPoint="SendMessageA")] static extern IntPtr TextMessage(IntPtr h,uint m,IntPtr w,string text);
 [DllImport("user32.dll",CharSet=CharSet.Ansi,EntryPoint="SendMessageA")] static extern IntPtr ReadText(IntPtr h,uint m,IntPtr w,StringBuilder text);
 [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h,IntPtr dc,uint flags);
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h,out RECT r);
 public struct RECT {public int Left,Top,Right,Bottom;}
 public static string Text(IntPtr h){var b=new StringBuilder(65536);ReadText(h,13,(IntPtr)b.Capacity,b);return b.ToString();}
 // The Disassembly Listing is a tool window whose LISTBOX
 // (id 1) holds one instruction per item, the PC row starting with "=>".
 public static string Lines(IntPtr frame){IntPtr list=GetDlgItem(frame,1);int n=SendMessage(list,0x18B,IntPtr.Zero,IntPtr.Zero).ToInt32();
  var all=new StringBuilder();for(int i=0;i<n;i++){var b=new StringBuilder(1024);ReadText(list,0x189,(IntPtr)i,b);all.Append(b).Append("\r\n");}return all.ToString();}
 public static void SetText(IntPtr h,string text){TextMessage(h,12,IntPtr.Zero,text);}
 public static int FindCombo(IntPtr h,string text){return TextMessage(h,0x158,(IntPtr)(-1),text).ToInt32();}
 public static IntPtr Owned(IntPtr owner,string text){IntPtr found=IntPtr.Zero;EnumWindows((h,l)=>{if(GetWindow(h,4)==owner&&Text(h).Contains(text)){found=h;return false;}return true;},IntPtr.Zero);return found;}
}
'@
Add-Type -AssemblyName System.Drawing
function Register([IntPtr]$editor,[string]$name,[int]$value){
 $combo=[NutUI]::GetDlgItem($editor,2);$index=[NutUI]::FindCombo($combo,$name)
 if($index-lt0){throw "Register missing: $name"}
 [NutUI]::SendMessage($combo,0x14e,[IntPtr]$index,[IntPtr]0)|Out-Null
 [NutUI]::SendMessage($editor,0x111,[IntPtr](2-bor(1-shl16)),$combo)|Out-Null
 [NutUI]::SetText([NutUI]::GetDlgItem($editor,3),'0')
 [NutUI]::SetText([NutUI]::GetDlgItem($editor,5),$value.ToString('X'))
 [NutUI]::SendMessage([NutUI]::GetDlgItem($editor,6),0xf5,[IntPtr]0,[IntPtr]0)|Out-Null
 if([NutUI]::Text([NutUI]::GetDlgItem($editor,7))-ne'Register written.'){throw 'Register setup failed'}
}
# Since ed54f990 the four dialects are radio buttons in Settings > Disassembler
# (ids 30-33), no longer Tools menu items (132-135); OK applies the choice and
# refreshes the Disassembly Listing. OK also saves the settings file, so the
# calculator gets its own APPDATA/LOCALAPPDATA.
function Dialect([IntPtr]$h,[int]$d){
 [NutUI]::SendMessage($h,0x111,[IntPtr]173,[IntPtr]0)|Out-Null
 $settings=[NutUI]::Owned($h,'Settings');if($settings-eq[IntPtr]::Zero){throw 'No Settings window'}
 for($i=0;$i-lt4;$i++){[NutUI]::SendMessage([NutUI]::GetDlgItem($settings,30+$i),0xF1,[IntPtr][int]($i-eq$d),[IntPtr]0)|Out-Null}   # BM_SETCHECK
 [NutUI]::SendMessage($settings,0x111,[IntPtr]1,[IntPtr]0)|Out-Null   # IDOK
 if([NutUI]::Owned($h,'Settings')-ne[IntPtr]::Zero){throw "Settings did not accept dialect $d"}
}
$oldApp=$env:APPDATA;$oldLocal=$env:LOCALAPPDATA
$env:APPDATA=Join-Path $work 'appdata';$env:LOCALAPPDATA=Join-Path $work 'localappdata'
New-Item -ItemType Directory -Force $env:APPDATA,$env:LOCALAPPDATA|Out-Null
$all=@();$p=$null
try{
 foreach($model in @('41cv','16c')){
  $cases=if($model-eq'41cv'){@(@(0x94,0x330),@(0x233,0x1a0),@(0xa,0x284),@(0xbd0,0x30))}else{@(@(0xac,0x330),@(0x383,0x1a0),@(0x91,0x284),@(0x34b,0x30))}
  $xml=New-Object System.Xml.XmlDocument;$xml.XmlResolver=$null;$xml.Load("$work\$model\$model.ncd")
  foreach($case in $cases){$address='0x'+$case[0].ToString('x4');$node=$xml.SelectSingleNode("//memory[@addr_space='inst' and @banks='0']/loc[@addr='$address']");if(!$node-or[Convert]::ToInt32($node.data.Substring(2),16)-ne$case[1]){throw "Stock ROM mismatch $model $address"}}
  $p=Start-Process "$work\nonpareil.exe" -ArgumentList ('"'+"$work\$model\$model.kml"+'" /console') -WorkingDirectory $work -PassThru
  if(!$p.WaitForInputIdle(15000)){throw 'GUI not idle'};Start-Sleep -Milliseconds 700;$p.Refresh();$h=$p.MainWindowHandle
  if($h-eq[IntPtr]::Zero){throw 'No calculator window'}
  [NutUI]::SendMessage($h,0x111,[IntPtr]131,[IntPtr]0)|Out-Null;$editor=[NutUI]::Owned($h,'Edit Register');if($editor-eq[IntPtr]::Zero){throw 'No register editor'}
  [NutUI]::SendMessage($h,0x111,[IntPtr]130,[IntPtr]0)|Out-Null;$dis=[NutUI]::Owned($h,'Disassembly Listing');if($dis-eq[IntPtr]::Zero){throw 'No disassembly window'}
  foreach($case in $cases){
   Register $editor 'inst_state' 0;Register $editor 'active_bank' 0;Register $editor 'pc' $case[0]
   $expected=switch($case[1]){0x330 {@('cxisa','CXISA','FETCHS&X','RDROM')} 0x1a0 {@('clr abc','CLRABC','A=B=C=0','ABC=0')} 0x284 {@('s=0 7','S7=0','CLRF 7','CF 7')} 0x30 {if($model-eq'16c'){@('disp blink','disp blink','disp blink','disp blink')}else{@('romblk','ROMBLK','ROMBLK','ROMBLK')}}}
   foreach($dialect in @(1,2,3,0)){
    Dialect $h $dialect
    $text=[NutUI]::Lines($dis);$row=@($text-split"`r?`n"|Where-Object{$_-match'^=>'})[0]
    $pattern='^=>\s+0x'+$case[0].ToString('X4')+'\s+(?:[0-9a-fA-F]+:\s+)?'+$case[1].ToString('x3')+'\s+'+[regex]::Escape($expected[$dialect])+'\s*$'
    if($row-cnotmatch$pattern){throw "Wrong dialect $model $dialect [$row] expected $pattern"}
    $pauseState=[NutUI]::ItemState([NutUI]::GetMenu($h),105)
    if($pauseState-eq[uint32]::MaxValue-or($pauseState-band8)-eq0){throw 'Fixture unexpectedly running'}
    $all+=@{model=$model;address=$case[0];word=$case[1];dialect=$dialect;row=$row}
    [IO.File]::WriteAllText((Join-Path $EvidenceDirectory "$model-$($case[0].ToString('x4'))-$dialect.txt"),$text)
    Write-Output "PASS $model dialect=$dialect $row"
   }
  }
  # Only this isolated process is closed; never run the forced PC.
  $p.CloseMainWindow()|Out-Null;if(!$p.WaitForExit(5000)){$p.Kill();$p.WaitForExit(5000)|Out-Null};$p=$null
 }
 $all|ConvertTo-Json -Depth 5|Set-Content (Join-Path $EvidenceDirectory 'rows.json')
 Write-Output "PASS actual Win32 Settings dialect selections: $($all.Count)"
}finally{if($p-and!$p.HasExited){$p.Kill();$p.WaitForExit(5000)|Out-Null};$env:APPDATA=$oldApp;$env:LOCALAPPDATA=$oldLocal;Remove-Item $work -Recurse -Force}

} finally {
 try{Exit-NpRegistryGuard $npGuard -WaitChildren|Out-Null;Remove-Item -LiteralPath $npGuardDir -Recurse -Force -ErrorAction SilentlyContinue;Write-Host 'registry: HKCU\Software\NonpareilPlus restored exactly'}
 catch{Write-Host ('FAIL registry: '+$_.Exception.Message+' (snapshot kept in '+$npGuardDir+')');[Environment]::Exit(3)}
}
