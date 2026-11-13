param([Parameter(Mandatory=$true)][string]$ReferenceDirectory,
 [string]$BuildDirectory='build\win-interop', [string]$CalculatorsDirectory='')
$ErrorActionPreference='Stop'
if(Get-Process -Name V41 -ErrorAction SilentlyContinue){throw 'Close existing V41 before optional reference test'}
$work=Join-Path $env:TEMP ('NPCombo-'+[Guid]::NewGuid().ToString('N'))
$p=$null
$source=Split-Path $PSScriptRoot -Parent
if(!$CalculatorsDirectory){$CalculatorsDirectory=Join-Path $source 'build\all-calculators'}
Add-Type @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public class NPHepaxRamboxReference {
 delegate bool Callback(IntPtr h,IntPtr l);
 [DllImport("user32.dll")] static extern bool EnumWindows(Callback cb,IntPtr l);
 [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h,out uint id);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetClassName(IntPtr h,StringBuilder s,int n);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr h,StringBuilder s,int n);
 [DllImport("user32.dll")] static extern bool EnumChildWindows(IntPtr h,Callback cb,IntPtr l);
 [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll")] public static extern bool EnableWindow(IntPtr h,bool enabled);
 [DllImport("user32.dll")] static extern IntPtr SendMessageTimeout(IntPtr h,uint msg,IntPtr w,IntPtr l,uint flags,uint timeout,out IntPtr result);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,uint msg,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr h,int id);
 [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h,uint msg,IntPtr w,IntPtr l);
 [DllImport("user32.dll",CharSet=CharSet.Ansi,EntryPoint="SendMessageA")] static extern IntPtr ListRead(IntPtr h,uint msg,IntPtr w,StringBuilder text);
 public static string Pages(IntPtr dialog){IntPtr list=GetDlgItem(dialog,263);int count=SendMessage(list,0x18b,IntPtr.Zero,IntPtr.Zero).ToInt32();var result=new StringBuilder();for(int i=0;i<count;i++){var b=new StringBuilder(2048);ListRead(list,0x189,(IntPtr)i,b);result.AppendLine(b.ToString());}return result.ToString();}
 public static IntPtr Dialog(int pid){IntPtr found=IntPtr.Zero;EnumWindows((h,l)=>{uint p;GetWindowThreadProcessId(h,out p);var b=new StringBuilder(256);GetClassName(h,b,256);if(p==pid&&IsWindowVisible(h)&&b.ToString()=="#32770"){found=h;return false;}return true;},IntPtr.Zero);return found;}
 public static bool Save(IntPtr h){IntPtr result;return SendMessageTimeout(h,0x111,(IntPtr)0xE103,IntPtr.Zero,2,10000,out result)!=IntPtr.Zero;}
 public static string DialogText(int pid){var result=new StringBuilder();EnumWindows((h,l)=>{uint p;GetWindowThreadProcessId(h,out p);if(p==pid&&IsWindowVisible(h)){EnumChildWindows(h,(c,x)=>{var b=new StringBuilder(2048);GetWindowText(c,b,2048);if(b.Length>0)result.AppendLine(b.ToString());return true;},IntPtr.Zero);}return true;},IntPtr.Zero);return result.ToString();}
 public static bool Modal(int pid){bool found=false;EnumWindows((h,l)=>{uint p;GetWindowThreadProcessId(h,out p);var b=new StringBuilder(256);GetClassName(h,b,256);if(p==pid&&IsWindowVisible(h)&&b.ToString()=="#32770"){found=true;return false;}return true;},IntPtr.Zero);return found;}
}
'@
try {
 Copy-Item $ReferenceDirectory $work -Recurse
 Copy-Item "$source\$BuildDirectory\np-hepax-rambox-interop.exe" $work
 Copy-Item $CalculatorsDirectory "$work\all-calculators" -Recurse
 foreach($version in @('I','II')) {
  foreach($reverse in @($false,$true)) {
   $order=if($reverse){'HEPAX-first'}else{'RAMBOX-first'}
   $lod="$work\combo-$version-$order.lod"
   $modules=if($reverse){@('Hepax',"WWrambox$version")}else{@("WWrambox$version",'Hepax')}
   $lines=@('$MODULE NUT-CV')+@($modules|ForEach-Object{'$MODULE '+$_})+@(':PC_REG 0000',':sleep_mode 2',':dis_mode 0')
   [IO.File]::WriteAllLines($lod,$lines,[Text.Encoding]::ASCII)
   if(Get-Process -Name V41 -ErrorAction SilentlyContinue){throw 'Existing V41 appeared; refusing launch'}
   $p=Start-Process "$work\V41.exe" -ArgumentList ('"'+$lod+'"') -WorkingDirectory $work -WindowStyle Minimized -PassThru
   try {
    if(!$p.WaitForInputIdle(10000)){throw 'Reference did not become idle'}
    Start-Sleep -Milliseconds 400;$p.Refresh()
    if($p.HasExited-or!$p.MainWindowHandle){throw 'Reference failed to start'}
    $modal=[NPHepaxRamboxReference]::Modal($p.Id)
    if($reverse) {
     $detail=[NPHepaxRamboxReference]::DialogText($p.Id)
     if(!$modal-or$detail-notmatch 'conflict|space'){throw ("Expected collision rejection, got: "+$detail)}
     Write-Output "PASS actual V41 RAMBOX ${version} HEPAX-first: rejected conflicting module placement"
    } else {
     if($modal){throw ("Unexpected module rejection: "+[NPHepaxRamboxReference]::DialogText($p.Id))}
     [NPHepaxRamboxReference]::EnableWindow($p.MainWindowHandle,$false)|Out-Null
     if(![NPHepaxRamboxReference]::Save($p.MainWindowHandle)){throw 'Reference save timed out'}
     $saved=Get-Content $lod -Raw
     if($saved-notmatch ';CPU A Register'-or$saved-notmatch '\$MODULE.*Hepax'-or$saved-notmatch '\$MODULE.*WWrambox'){throw 'Reference did not preserve both module references'}
     Write-Output "PASS actual V41 RAMBOX ${version} RAMBOX-first: HEPAX accepted and configuration saved"
    }
   } finally {if($p-and!$p.HasExited){Stop-Process -Id $p.Id -Force;$p.WaitForExit()};if($p){$p.Dispose();$p=$null}}
  }
 }
 foreach($version in @('I','II')) {
  foreach($hepax in @('Hepax','HepaxAdv')) {
   $case=Join-Path $work "native-$version-$hepax";New-Item -ItemType Directory $case|Out-Null
   Push-Location $case
   try {
    # Sidecars must be beside V41.exe, even though harness scratch files are isolated.
    $lod="$work\native-$version-$hepax.lod";$skin="$work\all-calculators\41cv\41cv.kml"
    & "$work\np-hepax-rambox-interop.exe" $skin export $lod "$work\MOD\WWrambox$version.mod" "$work\MOD\$hepax.mod"
    if($LASTEXITCODE-ne0){throw 'Native combination export failed'}
    & "$work\np-hepax-rambox-interop.exe" $skin verify $lod 7
    if($LASTEXITCODE-ne0){throw 'Native combination baseline failed'}
    # V41 retries MOD/ after ANY load error; mirror files so a placement
    # conflict cannot be masked by a fallback file-not-found diagnostic.
    Copy-Item "$work\*.mod" "$work\MOD" -Force
    if(Get-Process -Name V41 -ErrorAction SilentlyContinue){throw 'Existing V41 appeared; refusing launch'}
    $p=Start-Process "$work\V41.exe" -ArgumentList ('"'+$lod+'"') -WorkingDirectory $work -WindowStyle Minimized -PassThru
    if(!$p.WaitForInputIdle(10000)){throw 'Reference did not become idle'}
    Start-Sleep -Milliseconds 400;$p.Refresh()
    if($p.HasExited-or!$p.MainWindowHandle-or[NPHepaxRamboxReference]::Modal($p.Id)){throw ("Reference combo load failed: "+[NPHepaxRamboxReference]::DialogText($p.Id))}
    # Inspect the actual reference's Page View; native re-import alone could
    # otherwise hide a reference-side relocation error.
    $main=$p.MainWindowHandle
    [NPHepaxRamboxReference]::PostMessage($main,0x111,[IntPtr]172,[IntPtr]0)|Out-Null
    $deadline=[DateTime]::UtcNow.AddSeconds(5)
    do {Start-Sleep -Milliseconds 50;$view=[NPHepaxRamboxReference]::Dialog($p.Id)} until($view-ne[IntPtr]::Zero-or[DateTime]::UtcNow-ge$deadline)
    if(!$view){throw 'Reference Page View did not open'}
    $pages=[NPHepaxRamboxReference]::Pages($view)
    if($pages-notmatch '(?im)^05:.*HEPAX'){throw ("Reference HEPAX was not on page5: "+$pages)}
    Write-Output (($pages-split "`n"|Where-Object{$_-match '^05:'}) -join '')
    [NPHepaxRamboxReference]::SendMessage($view,0x111,[IntPtr]2,[IntPtr]0)|Out-Null
    [NPHepaxRamboxReference]::EnableWindow($main,$false)|Out-Null
    if(![NPHepaxRamboxReference]::Save($p.MainWindowHandle)){throw 'Reference combo save timed out'}
    if((Get-Content $lod -Raw)-notmatch ';CPU A Register'){throw 'Reference did not resave combo'}
    if((Get-Content $lod -Raw)-match '; Nonpareil HEPAX ROM page'){throw 'V41 resave retained stale native-only relocation metadata'}
    Stop-Process -Id $p.Id -Force;$p.WaitForExit();$p.Dispose();$p=$null
    Select-String -Path $lod -Pattern "sleep_mode|dis_mode|HEPAX ROM page"|ForEach-Object{Write-Output $_.Line}
    & "$work\np-hepax-rambox-interop.exe" $skin verify $lod 5
    if($LASTEXITCODE-ne0){throw 'Reference combo changed RAM topology or data'}
    Write-Output "PASS actual V41 $hepax + RAMBOX ${version}: native ROM7 -> reference ROM5, RAM home/words unchanged, foreign9 preserved"
   } finally {Pop-Location;if($p-and!$p.HasExited){Stop-Process -Id $p.Id -Force;$p.WaitForExit()};if($p){$p.Dispose();$p=$null}}
  }
 }
 } catch {
 if($lod-and(Test-Path $lod)){Get-Content $lod|Select-Object -First 8|Write-Output}
 Get-ChildItem $work -File|ForEach-Object{Write-Output $_.Name}
 Get-ChildItem $work -Filter 'HepaxAdv-*.mod'|ForEach-Object{
  $bytes=[IO.File]::ReadAllBytes($_.FullName)
  for($i=0;$i-lt$bytes[696];$i++){$offset=729+8260*$i;Write-Output ("ADV page $i "+[Text.Encoding]::ASCII.GetString($bytes,$offset,20).Trim([char]0)+" metadata="+($bytes[($offset+29)..($offset+35)] -join ','))}
 }

 throw
} finally {if($p-and!$p.HasExited){Stop-Process -Id $p.Id -Force};if(Test-Path $work){Remove-Item $work -Recurse -Force}}
