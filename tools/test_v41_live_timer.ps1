param(
 [Parameter(Mandatory=$true)][string]$PlanDirectory,
 [Parameter(Mandatory=$true)][string]$ReferenceDirectory,
 [ValidateSet('41c','41cv','41cx')][string[]]$Models=@('41cv'),
 [ValidateSet('time')][string[]]$Modes=@('time'),
 [switch]$TimingOnly
)
# Disabled before any process, clipboard or registry interaction.
throw 'Live V41 timer testing disabled: durable clipboard backup and sequence ownership repair requires independent review.'
# Requires exclusive use of the Windows test machine; only private copied runtimes launch.
$ErrorActionPreference='Stop'
if(Get-Process V41* -ErrorAction SilentlyContinue){throw 'Existing V41: do not forward a LOD to another owner'}
. (Join-Path $PSScriptRoot 'v41_display_snapshot.ps1')
Add-Type @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public class V41ExamplesUI {
 [DllImport("ntdll.dll")] public static extern int NtSuspendProcess(IntPtr h);
 [DllImport("ntdll.dll")] public static extern int NtResumeProcess(IntPtr h);
 [DllImport("ntdll.dll")] static extern int NtQueryTimerResolution(out uint min,out uint max,out uint current);
 public static uint[] Resolution(){uint a,b,c;int status=NtQueryTimerResolution(out a,out b,out c);if(status!=0)throw new Exception("timer resolution query "+status);return new uint[]{a,b,c};}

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
function Xeq([string]$s){Log "XEQ $s";Key 75;Alpha $s;if($s-eq'HSAVEP'){Start-Sleep -Milliseconds 6000}else{Start-Sleep -Milliseconds 1000};Log ("AFTER XEQ "+$s)}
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
function ClockSnapshot([string]$name){
 $before=[Diagnostics.Stopwatch]::GetTimestamp()
 [V41ExamplesUI]::Command($main,0xE103)
 $after=[Diagnostics.Stopwatch]::GetTimestamp()
 $saved=Get-Content "$casePath\start.lod" -Raw
 Copy-Item "$casePath\start.lod" "$casePath\capture\$name.lod"
 $match=[regex]::Match($saved,'(?im)^:CLOCK_B\s+([0-9]{14})')
 if(!$match.Success){throw 'Missing decimal CLOCK_B'}
 return @{qpc_before=$before;qpc_after=$after;clock_bcd=$match.Groups[1].Value;clock=[decimal]::Parse($match.Groups[1].Value)/100;midpoint=($before/2.0+$after/2.0)/[Diagnostics.Stopwatch]::Frequency;uncertainty=($after-$before)/[double][Diagnostics.Stopwatch]::Frequency/2}
}
function MeasureTimer([string]$mode){
 $a=ClockSnapshot "$mode-before"
 $stopSeconds=0.0
 if($mode-eq'suspend'){
  Start-Sleep -Milliseconds 1000
  $stopped=$false
  try{
   if([V41ExamplesUI]::NtSuspendProcess($p.Handle)-ne0){throw 'Owned process suspend failed'}
   $stopped=$true;$stopStart=[Diagnostics.Stopwatch]::GetTimestamp()
   Start-Sleep -Milliseconds 1500
  }finally{
   if($stopped){if([V41ExamplesUI]::NtResumeProcess($p.Handle)-ne0){throw 'CRITICAL owned process resume failed'};$stopSeconds=([Diagnostics.Stopwatch]::GetTimestamp()-$stopStart)/[double][Diagnostics.Stopwatch]::Frequency}
  }
  Start-Sleep -Milliseconds 1500
 }else{Start-Sleep -Milliseconds 4000}
 $b=ClockSnapshot "$mode-after"
 $hostSeconds=$b.midpoint-$a.midpoint;$clockSeconds=$b.clock-$a.clock
 $errorSeconds=$clockSeconds-$hostSeconds
 $p.Refresh()
 $item=@{before=$a;after=$b;model=$case.model;mode=$mode;host_seconds=$hostSeconds;clock_seconds=$clockSeconds;error_seconds=$errorSeconds;snapshot_uncertainty_seconds=$a.uncertainty+$b.uncertainty;process_stop_seconds=$stopSeconds;strict_50ms_gate=([Math]::Abs($errorSeconds)-le0.05);resolution_100ns=[V41ExamplesUI]::Resolution();priority=$p.PriorityClass.ToString();cpu_total_seconds=$p.TotalProcessorTime.TotalSeconds}
 $script:results+=$item
 Log ($item|ConvertTo-Json -Compress)
}
$hostInfo=@{qpc_frequency=[Diagnostics.Stopwatch]::Frequency;high_resolution=[Diagnostics.Stopwatch]::IsHighResolution;resolution_before_100ns=[V41ExamplesUI]::Resolution();os=[Environment]::OSVersion.ToString();note='Default scheduling; no priority or timer resolution changes by harness. V41 calls timeBeginPeriod itself.'}
$hostInfo|ConvertTo-Json|Set-Content "$PlanDirectory\timer-host.json"
try {
 foreach($case in $selected) {
  $casePath=Join-Path $PlanDirectory $case.name
  foreach($f in Get-ChildItem $ReferenceDirectory -File|Where-Object {$_.Name-eq'V41.exe'-or$_.Extension-in@('.bmp','.fon','.ttf','.dll')}){Copy-Item $f.FullName $casePath}
  foreach($d in Get-ChildItem $ReferenceDirectory -Directory -Filter 'Microsoft.VC*'){Copy-Item $d.FullName $casePath -Recurse}
  Get-FileHash "$casePath\V41.exe","$casePath\MOD\*"|Select-Object Path,Hash|ConvertTo-Json|Set-Content "$casePath\input-hashes.json"
  (Get-Item "$casePath\V41.exe").VersionInfo|Select-Object FileVersion,ProductVersion|ConvertTo-Json|Set-Content "$casePath\version.json"
  Launch;Key 113;Start-Sleep -Milliseconds 1500;Key 8
  Xeq 'STOPSW';TextKeys '0';Xeq 'SETSW';Xeq 'RUNSW';Key 113
  MeasureTimer 'wall';MeasureTimer 'suspend'
  if(!$TimingOnly){
  Key 113;Key 8
  TextKeys '9';Xeq 'SETIME';Alpha 'ALARM';TextKeys '0';Key 13;Key 13;TextKeys '9.01';Xeq 'XYZALM';Xeq 'CLA';Key 113
  [V41ExamplesUI]::Command($main,0xE103)
  $initialSnapshot=Read-NpV41DisplaySnapshot "$casePath\start.lod"
  $initial=$initialSnapshot.text
  if($initialSnapshot.alarm_visible){throw 'Alarm already visible before wait'}
  $alarmStart=[Diagnostics.Stopwatch]::GetTimestamp();$seen=$false;$observations=@()
  do{
   Start-Sleep -Milliseconds 200
   [V41ExamplesUI]::Command($main,0xE103)
   $snapshot=Read-NpV41DisplaySnapshot "$casePath\start.lod"
   $text=$snapshot.text
   $elapsed=([Diagnostics.Stopwatch]::GetTimestamp()-$alarmStart)/[double][Diagnostics.Stopwatch]::Frequency
   $observations+=@{elapsed=$elapsed;text=$text;display_on=$snapshot.display_on;known_ascii=$snapshot.known_ascii;lcd=$snapshot.lcd}
   if($snapshot.alarm_visible){$seen=$true;break}
  }while($elapsed-lt70)
  $observations|ConvertTo-Json|Set-Content "$casePath\capture\alarm-observations.json"
  [V41ExamplesUI]::Command($main,0xE103);Copy-Item "$casePath\start.lod" "$casePath\capture\alarm-final.lod"
  $script:results+=@{model=$case.model;mode='message-alarm';observed=$seen;host_wait_seconds=$elapsed;initial_display=$initial}
  Log "MESSAGE ALARM observed=$seen elapsed=$elapsed"
  }
  CloseOwned
 }
}finally{
 try{CloseOwned}finally{
  if(!$p){
   if(Test-Path HKCU:\Software\V41){Remove-Item HKCU:\Software\V41 -Recurse}
   if($hadRegistry){& reg.exe import $backup|Out-Null;if($LASTEXITCODE){throw 'Registry restore failed'}}
   $registryRestored=$false
   if($hadRegistry){
    $after="$PlanDirectory\user-v41-after-$runId.reg"
    & reg.exe export HKCU\Software\V41 $after /y|Out-Null
    $registryRestored=((Get-FileHash $backup).Hash-eq(Get-FileHash $after).Hash)
   }else{$registryRestored=!(Test-Path HKCU:\Software\V41)}
   @{registry_restored=$registryRestored;clipboard_accessed=$false;owned_process_closed=$true}|ConvertTo-Json|Set-Content "$PlanDirectory\restoration-$runId.json"
   if(!$registryRestored){throw 'User-state restoration verification failed'}
  }
  [V41ExamplesUI]::Resolution()|ConvertTo-Json|Set-Content "$PlanDirectory\resolution-after.json"
  $results|ConvertTo-Json|Set-Content "$PlanDirectory\runtime-results-$runId.json"
 }
}

# Preserve measured failures and return a failing strict acceptance status.
$failed=@($results|Where-Object {($_.mode-eq'message-alarm'-and!$_.observed)-or($_.mode-ne'message-alarm'-and!$_.strict_50ms_gate)})
$perModel=3;if($TimingOnly){$perModel=2}
if($results.Count-ne($selected.Count*$perModel)-or$failed.Count){exit 1}
