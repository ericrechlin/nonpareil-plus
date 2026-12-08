param(
 [Parameter(Mandatory=$true)][string]$PlanDirectory,
 [Parameter(Mandatory=$true)][string]$ReferenceDirectory,
 [ValidateSet('41c','41cv','41cx')][string[]]$Models=@('41cv'),
 [ValidateSet('advantage','time','hepax')][string[]]$Modes=@('advantage','time','hepax')
)
# Requires exclusive use of the Windows test machine; only private copied runtimes launch.
$ErrorActionPreference='Stop'
if(Get-Process V41* -ErrorAction SilentlyContinue){throw 'Existing V41: do not forward a LOD to another owner'}
Add-Type -AssemblyName System.Windows.Forms
Add-Type @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public class V41ExamplesUI {
 delegate bool Callback(IntPtr h,IntPtr l);
 [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr h,Callback cb,IntPtr l);
 [DllImport("user32.dll")] static extern bool EnumWindows(Callback cb,IntPtr l);
 [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h,out uint id);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h,StringBuilder s,int n);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr h,StringBuilder s,int n);
 [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr h,int id);
 [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll",CharSet=CharSet.Unicode,EntryPoint="SendMessageW")] public static extern IntPtr SetText(IntPtr h,uint m,IntPtr w,string text);
 [DllImport("user32.dll",CharSet=CharSet.Ansi,EntryPoint="SendMessageA")] static extern IntPtr ListRead(IntPtr h,uint m,IntPtr w,StringBuilder text);
 [DllImport("user32.dll")] static extern IntPtr SendMessageTimeout(IntPtr h,uint m,IntPtr w,IntPtr l,uint flags,uint timeout,out IntPtr result);
 public static void Command(IntPtr h,int id){IntPtr r;if(SendMessageTimeout(h,0x111,(IntPtr)id,IntPtr.Zero,2,5000,out r)==IntPtr.Zero)throw new Exception("Command timeout");}
 public static IntPtr Dialog(int pid){IntPtr found=IntPtr.Zero;EnumWindows((h,l)=>{uint p;GetWindowThreadProcessId(h,out p);var b=new StringBuilder(128);GetClassName(h,b,128);if(p==pid&&IsWindowVisible(h)&&b.ToString()=="#32770"){found=h;return false;}return true;},IntPtr.Zero);return found;}
 public static string Title(IntPtr h){var b=new StringBuilder(1024);GetWindowText(h,b,b.Capacity);return b.ToString();}
 public static IntPtr FileEdit(IntPtr h){IntPtr found=IntPtr.Zero;int n=0;EnumChildWindows(h,(c,l)=>{var b=new StringBuilder(128);GetClassName(c,b,128);if(IsWindowVisible(c)&&b.ToString()=="Edit"){found=c;n++;}return true;},IntPtr.Zero);if(n!=1)throw new Exception("Expected one visible filename edit, got "+n);return found;}
 public static string Details(IntPtr h){var b=new StringBuilder();b.AppendLine(Title(h));EnumChildWindows(h,(c,l)=>{b.AppendLine(Title(c));return true;},IntPtr.Zero);return b.ToString();}
 public static string[] Catalog(IntPtr dialog){IntPtr list=GetDlgItem(dialog,127);if(list==IntPtr.Zero)throw new Exception("Missing catalog control");int n=SendMessage(list,0x18b,IntPtr.Zero,IntPtr.Zero).ToInt32();if(n<0||n>1000)throw new Exception("Invalid catalog count");var values=new string[n];for(int i=0;i<n;i++){var b=new StringBuilder(2048);ListRead(list,0x189,(IntPtr)i,b);values[i]=b.ToString();}return values;}
}
'@
$plan=Get-Content "$PlanDirectory\plan.json" -Raw | ConvertFrom-Json
$runId=[DateTime]::UtcNow.ToString("yyyyMMddTHHmmssfff")
$selected=@($plan.cases|Where-Object {$_.model-in$Models-and$_.mode-in$Modes})
if(!$selected.Count){throw 'No requested cases; refusing an empty reference run'}
foreach($c in $selected){
 $directory=Join-Path $PlanDirectory $c.name
 if(Get-ChildItem "$directory\capture" -Filter '*.lod'){throw "Existing captures in $directory; stage a fresh case"}
 foreach($module in Get-ChildItem "$directory\MOD" -File){
  $expected=$plan.inputs.PSObject.Properties[$module.Name].Value
  if(!$expected-or(Get-FileHash $module.FullName).Hash-ne$expected){throw "Unexpected input module hash: $($module.Name)"}
 }
}
$backup="$PlanDirectory\user-v41-before-$runId.reg"
$hadRegistry=Test-Path HKCU:\Software\V41
if($hadRegistry){& reg.exe export HKCU\Software\V41 $backup /y | Out-Null;if($LASTEXITCODE){throw 'Registry backup failed'}}
$clipboard=New-Object Windows.Forms.DataObject
$originalText=[Windows.Forms.Clipboard]::GetText()
$original=[Windows.Forms.Clipboard]::GetDataObject()
if($original){foreach($format in $original.GetFormats($false)){ $clipboard.SetData($format,$false,$original.GetData($format,$false)) }}
$p=$null;$main=[IntPtr]::Zero;$casePath='';$results=@()
function Log($line){$entry=([DateTime]::UtcNow.ToString('o')+' '+$line);Write-Output $entry;Add-Content "$PlanDirectory\runtime.log" $entry}
function Key([int]$vk){
 [V41ExamplesUI]::PostMessage($main,0x100,[IntPtr]$vk,[IntPtr]1)|Out-Null
 Start-Sleep -Milliseconds 100
 [V41ExamplesUI]::PostMessage($main,0x101,[IntPtr]$vk,[IntPtr](-1073741823))|Out-Null
 Start-Sleep -Milliseconds 250
}
function TextKeys([string]$s){Log "INPUT $s";foreach($c in $s.ToUpper().ToCharArray()) {if($c-eq'.'){Key 190}else{Key ([int]$c)}}}
function Alpha([string]$s){Key 116;TextKeys $s;Key 116}
function Xeq([string]$s){Log "XEQ $s";Key 75;Alpha $s;if($s-eq'HSAVEP'){Start-Sleep -Milliseconds 6000}else{Start-Sleep -Milliseconds 1000};[V41ExamplesUI]::Command($main,157);Log ("AFTER XEQ "+$s+" ["+[Windows.Forms.Clipboard]::GetText()+"]")}
function WaitDialog {
 $deadline=[DateTime]::UtcNow.AddSeconds(5)
 do{$d=[V41ExamplesUI]::Dialog($p.Id);if($d-ne[IntPtr]::Zero){return $d};Start-Sleep -Milliseconds 50}while([DateTime]::UtcNow-lt$deadline)
 throw 'Owned dialog not found'
}
function Launch {
 if(Get-Process V41* -ErrorAction SilentlyContinue){throw 'Existing V41 appeared'}
 $script:p=Start-Process "$casePath\V41.exe" -ArgumentList ('"'+$casePath+'\start.lod"') -WorkingDirectory $casePath -PassThru
 if(!$p.WaitForInputIdle(10000)){throw 'V41 startup timeout'}
 Start-Sleep -Milliseconds 1800;$p.Refresh();$script:main=$p.MainWindowHandle
 if($p.HasExited-or!$main){throw 'No owned V41 window'}
 if([V41ExamplesUI]::Dialog($p.Id)-ne[IntPtr]::Zero){throw ('Startup dialog: '+[V41ExamplesUI]::Title([V41ExamplesUI]::Dialog($p.Id)))}
 Log "LAUNCH pid=$($p.Id) path=$($p.Path) title=$([V41ExamplesUI]::Title($main))"
}
function CloseOwned {
 if($p-and!$p.HasExited){[V41ExamplesUI]::PostMessage($main,0x10,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null;if(!$p.WaitForExit(5000)){throw 'Owned V41 did not close; preserve it for diagnosis'}}
 if($p){$p.Dispose();$script:p=$null}
}
function ImportRaw([string]$filename){
 Log "GET USER CODE $filename"
 [V41ExamplesUI]::PostMessage($main,0x111,[IntPtr]153,[IntPtr]::Zero)|Out-Null
 $d=WaitDialog;$edit=[V41ExamplesUI]::FileEdit($d)
 if(!$edit){throw 'File dialog filename control unavailable'}
 [V41ExamplesUI]::SetText($edit,0xC,[IntPtr]::Zero,"$casePath\$filename")|Out-Null
 [V41ExamplesUI]::PostMessage([V41ExamplesUI]::GetDlgItem($d,1),0xf5,[IntPtr]::Zero,[IntPtr]::Zero)|Out-Null
 Start-Sleep -Milliseconds 1000
 $notice=[V41ExamplesUI]::Dialog($p.Id)
 if($notice-ne[IntPtr]::Zero){
  $detail=[V41ExamplesUI]::Details($notice)
  if($detail -match 'Non-native HP41 User Code file detected!' -and $detail -match 'Do you want to continue\?'){
   Log 'REFERENCE DIFFERENCE: confirmed exact non-native RAW normalization prompt'
   [V41ExamplesUI]::PostMessage($notice,0x111,[IntPtr]6,[IntPtr]::Zero)|Out-Null
   Start-Sleep -Milliseconds 1000
  }
 }
 if([V41ExamplesUI]::Dialog($p.Id)-ne[IntPtr]::Zero){throw ('User-code dialog/error did not close: '+[V41ExamplesUI]::Details([V41ExamplesUI]::Dialog($p.Id)))}
}
function Capture([string]$name){
 Start-Sleep -Milliseconds 1500
 $item=$case.checkpoints|Where-Object name -eq $name
 if(!$item){throw "Unknown checkpoint $name"}
 [V41ExamplesUI]::Command($main,157)
 $text=[Windows.Forms.Clipboard]::GetText()
 [IO.File]::WriteAllText("$casePath\capture\$name.txt",$text,[Text.UTF8Encoding]::new($false))
 [V41ExamplesUI]::Command($main,0xE103)
 Copy-Item "$casePath\start.lod" "$casePath\capture\$name.lod"
 $saved=Get-Content "$casePath\capture\$name.lod" -Raw
 foreach($property in $item.ram.PSObject.Properties){
  $pattern='(?im)^:RAM\s+'+$property.Name+'\s+((?:[0-9a-f]{2}\s+){6}[0-9a-f]{2})'
  $match=[regex]::Match($saved,$pattern)
  $actual=($match.Groups[1].Value -replace '\s','').ToLower()
  if(!$match.Success-or$actual-ne$property.Value){throw "RAM $($property.Name) expected $($property.Value), got $actual at $name"}
 }
 if($item.PSObject.Properties.Name-contains'display'){
  if($text.Trim()-cne$item.display){throw "Text expected [$($item.display)] got [$text] at $name"}
 }
 if($item.catalog_empty){
  [V41ExamplesUI]::PostMessage($main,0x111,[IntPtr]154,[IntPtr]::Zero)|Out-Null
  $d=WaitDialog;$entries=[V41ExamplesUI]::Catalog($d)
  @{items=@($entries)}|ConvertTo-Json|Set-Content "$casePath\capture\$name.catalog.json"
  [V41ExamplesUI]::PostMessage($d,0x111,[IntPtr]2,[IntPtr]::Zero)|Out-Null
  Start-Sleep -Milliseconds 200
  if($entries.Count){throw "Main memory not empty at $name : $entries"}
 }
 Log "MATCH $($case.name)/$name text=[$text]"
 $script:results+=@{case=$case.name;checkpoint=$name;result='MATCH';utc=[DateTime]::UtcNow.ToString('o')}
}
try {
 foreach($case in $selected) {
  $casePath=Join-Path $PlanDirectory $case.name
  foreach($f in Get-ChildItem $ReferenceDirectory -File|Where-Object {$_.Name-eq'V41.exe'-or$_.Extension-in@('.bmp','.fon','.ttf','.dll')}){Copy-Item $f.FullName $casePath}
  foreach($d in Get-ChildItem $ReferenceDirectory -Directory -Filter 'Microsoft.VC*'){Copy-Item $d.FullName $casePath -Recurse}
  Get-FileHash "$casePath\V41.exe","$casePath\MOD\*"|Select-Object Path,Hash|ConvertTo-Json|Set-Content "$casePath\input-hashes.json"
  (Get-Item "$casePath\V41.exe").VersionInfo|Select-Object FileVersion,ProductVersion|ConvertTo-Json|Set-Content "$casePath\version.json"
  Launch;Key 113;Start-Sleep -Milliseconds 1500;Key 8
  if($case.mode-eq'advantage'){
   Xeq 'HEXIN';TextKeys 'FA407';Key 13;Capture 'hex'
   TextKeys '6';Xeq 'ROTXY';Capture 'rotate'
   Xeq 'BININ';TextKeys '100100';Key 107;Capture 'sum'
   TextKeys '25';Xeq 'AND';Capture 'and'
   Xeq 'OCTVIEW';Capture 'octal'
  }elseif($case.mode-eq'time'){
   Xeq 'MDY';TextKeys '5.211927';Key 13;TextKeys '10.041958';Xeq 'DDAYS';Capture 'days'
   TextKeys '7.311981';Xeq 'DOW';Capture 'weekday'
   Key 8;Xeq 'STOPSW';TextKeys '1.234567';Xeq 'SETSW';Xeq 'RCLSW';Capture 'stopped'
  }else{
   Key 113;Key 113;ImportRaw 'published-tst.raw'
   Alpha 'TST';Xeq 'HSAVEP';Xeq 'CLP';Alpha 'TST';Xeq 'CLA';Xeq 'TST';Capture 'stored'
   CloseOwned;Launch;Xeq 'CLA';Xeq 'TST';Capture 'restored'
   ImportRaw 'published-edited.raw';Alpha 'TST';Xeq 'HSAVEP';Xeq 'CLP';Alpha 'TST';Xeq 'CLA';Xeq 'TST';Start-Sleep -Milliseconds 2500;Capture 'edited'
   Alpha 'TST';Xeq 'PRIVATE';Xeq 'COPY';Alpha 'TST';Capture 'private'
   Key 8;Xeq 'CLA';Xeq 'TST';Start-Sleep -Milliseconds 2500;Capture 'private-run'
   Alpha 'TST';Xeq 'HPURFL';Xeq 'CLA';Xeq 'TST';Capture 'purged'
  }
  CloseOwned
 }
}finally{
 try{CloseOwned}finally{
  if(!$p){
   if(Test-Path HKCU:\Software\V41){Remove-Item HKCU:\Software\V41 -Recurse}
   if($hadRegistry){& reg.exe import $backup|Out-Null;if($LASTEXITCODE){throw 'Registry restore failed'}}
   [Windows.Forms.Clipboard]::SetDataObject($clipboard,$true)
   $clipboardRestored=([Windows.Forms.Clipboard]::GetText()-ceq$originalText)
   $registryRestored=$false
   if($hadRegistry){
    $after="$PlanDirectory\user-v41-after-$runId.reg"
    & reg.exe export HKCU\Software\V41 $after /y|Out-Null
    $registryRestored=((Get-FileHash $backup).Hash-eq(Get-FileHash $after).Hash)
   }else{$registryRestored=!(Test-Path HKCU:\Software\V41)}
   @{registry_restored=$registryRestored;clipboard_text_restored=$clipboardRestored;owned_process_closed=$true}|ConvertTo-Json|Set-Content "$PlanDirectory\restoration-$runId.json"
   if(!$registryRestored-or!$clipboardRestored){throw 'User-state restoration verification failed'}
  }
  $results|ConvertTo-Json|Set-Content "$PlanDirectory\runtime-results-$runId.json"
 }
}
