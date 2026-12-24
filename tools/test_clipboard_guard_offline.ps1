# SPDX-License-Identifier: GPL-2.0-or-later
# OFFLINE ONLY: fake in-memory adapter; no Forms, user32, GUI or clipboard calls.
param([string]$Root=(Split-Path $PSScriptRoot -Parent))
$ErrorActionPreference='Stop'
. (Join-Path $Root 'tools/clipboard_guard.ps1')
. (Join-Path $Root 'tools/v41_display_snapshot.ps1')
$work=Join-Path ([IO.Path]::GetTempPath()) ('np-offline-clipboard-'+[Guid]::NewGuid().ToString('N'))
[void][IO.Directory]::CreateDirectory($work)
$passed=0
function Check($ok,$message){if(!$ok){throw $message}}
function Reject([scriptblock]$action){$caught=$false;try{& $action}catch{$caught=$true};Check $caught 'Expected failure'}
function Payload([string]$text){return ,@(@{Name='CF_UNICODETEXT';Bytes=[Text.Encoding]::Unicode.GetBytes($text+[char]0)})}
function Fingerprint($formats){return ((ConvertTo-NpClipboardPayload @{Formats=$formats})|ConvertTo-Json -Depth 8 -Compress)}
function Fake($formats) {
 $state=@{Sequence=1;Owner='original-owner';Formats=$formats;Writes=0;Race=$false;ThrowWrite=$false;ThrowAfter=$false;Verify=$true}
 $snapshot={return @{Sequence=$state.Sequence;Owner=$state.Owner;Formats=$state.Formats}}.GetNewClosure()
 $exchange={param($request)
  if($state.Race){$state.Sequence++;$state.Owner='external';$state.Formats=@(@{Name='CF_TEXT';Bytes=[byte[]](117,115,101,114,0)});$state.Race=$false}
  if($request.Sequence-ne$state.Sequence-or$request.Owner-cne$state.Owner){return @{Applied=$false}}
  if($state.ThrowWrite){throw 'Adapter ownership uncertain'}
  $state.Writes++;$state.Sequence++;$state.Owner=$request.WriteId;$state.Formats=$request.Formats
  if($state.ThrowAfter){throw 'Adapter threw after mutation'}
  return @{Applied=$true;Verified=$state.Verify;Sequence=$state.Sequence;Owner=$state.Owner}
 }.GetNewClosure()
 return @{State=$state;Adapter=@{Snapshot=$snapshot;CompareExchange=$exchange}}
}
function Pass($name){$script:passed++;Write-Output ('PASS '+$name)}
try {
 $formats=Payload 'original';$formats+=@{Name='CF_TEXT';Bytes=[byte[]](111,114,105,103,0)};$formats+=@{Name='CF_OEMTEXT';Bytes=[byte[]](111,0)};$formats+=@{Name='CF_LOCALE';Bytes=[byte[]](9,4,0,0)};$formats+=@{Name='HTML Format';Bytes=[Text.Encoding]::UTF8.GetBytes('<b>original</b>')};$formats+=@{Name='Rich Text Format';Bytes=[Text.Encoding]::ASCII.GetBytes('{\rtf1 original}')}
 $fake=Fake $formats;$original=Fingerprint $formats
 $g=New-NpClipboardGuard $fake.Adapter $work
 Check (Test-Path (Join-Path $g.Directory 'backup.json')) 'Durable backup before write'
 Check ($fake.State.Writes-eq0) 'Backup mutated clipboard'
 Set-NpClipboardGuarded $g (Payload 'owned')
 Check ((Restore-NpClipboardGuard $g)-eq'restored_verified') 'Restore receipt'
 Check ((Fingerprint $fake.State.Formats)-ceq$original) 'All supported byte formats restored'
 Pass 'supported-format durable backup and verified exact byte restoration'
 $empty=Fake @();$g=New-NpClipboardGuard $empty.Adapter $work;Set-NpClipboardGuarded $g (Payload 'test');$null=Restore-NpClipboardGuard $g;Check (@($empty.State.Formats).Count-eq0) 'Empty restore';Pass 'empty clipboard restoration'
 foreach($bad in @(@{Name='CF_BITMAP';Bytes=[byte[]](1)},@{Name='CF_UNICODETEXT';Bytes='lazy object'},@{Name='CF_TEXT';Bytes=[byte[]](1)})) {
  $f=Fake @($bad);Reject {New-NpClipboardGuard $f.Adapter $work};Check ($f.State.Writes-eq0) 'Unsupported mutation'
 };Pass 'unsupported/unserializable/malformed content fails before mutation'
 $f=Fake (Payload 'original');Reject {New-NpClipboardGuard $f.Adapter $work -Persist {param($p,$b)throw 'Disk full'}};Check ($f.State.Writes-eq0) 'Persistence failure wrote clipboard';Pass 'preflight persistence failure prevents mutation'
 $f=Fake (Payload 'original');$g=New-NpClipboardGuard $f.Adapter $work;$f.State.Race=$true;Reject {Set-NpClipboardGuarded $g (Payload 'test')};Check ($f.State.Owner-eq'external'-and$f.State.Writes-eq0) 'Concurrent writer overwritten';Pass 'atomic adapter rejects external change at mutation boundary'
 $f=Fake (Payload 'original');$g=New-NpClipboardGuard $f.Adapter $work;Set-NpClipboardGuarded $g (Payload 'test');$f.State.Sequence++;$f.State.Owner='new-user';$f.State.Formats=Payload 'newer'
 Check ((Restore-NpClipboardGuard $g)-eq'external_change_preserved') 'External cleanup result';Check ($f.State.Owner-eq'new-user'-and$f.State.Writes-eq1) 'Cleanup overwrote newer user';Pass 'cleanup preserves newer clipboard sequence and owner'
 $f=Fake (Payload 'original');$g=New-NpClipboardGuard $f.Adapter $work;[IO.File]::WriteAllText((Join-Path $g.Directory 'backup.json'),'corrupt');Reject {Set-NpClipboardGuarded $g (Payload 'test')};Check ($f.State.Writes-eq0) 'Corrupt backup allowed write';Pass 'backup corruption blocks mutation'
 $f=Fake (Payload 'original');$g=New-NpClipboardGuard $f.Adapter $work;$f.State.ThrowWrite=$true;Reject {Set-NpClipboardGuarded $g (Payload 'test')};Reject {Restore-NpClipboardGuard $g};Check ($g.Phase-eq'write_uncertain') 'Uncertain operation mislabeled clean';Pass 'uncertain adapter failure retains recovery status and declines automatic cleanup'
 $f=Fake (Payload 'original');$g=New-NpClipboardGuard $f.Adapter $work;$f.State.ThrowAfter=$true;Reject {Set-NpClipboardGuarded $g (Payload 'temporary')};Check ($f.State.Writes-eq1) 'Failure fixture did not mutate';$f.State.Sequence++;$f.State.Owner='new-user';$f.State.Formats=Payload 'newer';Reject {Restore-NpClipboardGuard $g};Check ($f.State.Owner-eq'new-user'-and$f.State.Writes-eq1) 'Uncertain cleanup overwrote user';Check ((Fingerprint (Read-NpClipboardBackup $g))-ceq(Fingerprint (Payload 'original'))) 'Durable original unavailable after uncertain write';Pass 'exception after mutation retains durable original and never overwrites later user data'
 $f=Fake (Payload 'original');$null=Invoke-NpClipboardSession $f.Adapter $work {param($g)Set-NpClipboardGuarded $g (Payload 'temporary')};Check ((Fingerprint $f.State.Formats)-ceq(Fingerprint (Payload 'original'))) 'Normal finally restore';Pass 'normal session cleanup'
 $f=Fake (Payload 'original');Reject {Invoke-NpClipboardSession $f.Adapter $work {param($g)Set-NpClipboardGuarded $g (Payload 'temporary');throw 'Action failed'}};Check ((Fingerprint $f.State.Formats)-ceq(Fingerprint (Payload 'original'))) 'Exception cleanup';Pass 'action exception still restores owned clipboard'
 $f=Fake (Payload 'original');$calls=@{n=0};$persist={param($p,$b)$calls.n++;if($calls.n-eq4){throw 'Post-write journal failure'};Write-NpClipboardDurable $p $b}.GetNewClosure()
 $g=New-NpClipboardGuard $f.Adapter $work -Persist $persist;Reject {Set-NpClipboardGuarded $g (Payload 'temporary')};Check $g.Owned 'Lost write receipt';$null=Restore-NpClipboardGuard $g;Check ((Fingerprint $f.State.Formats)-ceq(Fingerprint (Payload 'original'))) 'Post-write failure recoverable';Pass 'post-write persistence failure keeps receipt and durable recovery'
 $f=Fake (Payload 'original');$g=New-NpClipboardGuard $f.Adapter $work;Set-NpClipboardGuarded $g (Payload 'temporary');$f.State.Verify=$false;Reject {Restore-NpClipboardGuard $g};Check ($g.Phase-eq'restore_unverified') 'False verified restore';Pass 'failed verification never claims restored'
 $f=Fake (Payload 'original');$called=@{yes=$false};Reject {Invoke-NpClipboardSession @{Snapshot={throw 'Read failed'};CompareExchange=$f.Adapter.CompareExchange} $work {param($g)$called.yes=$true}};Check (!$called.yes-and$f.State.Writes-eq0) 'Snapshot failure reached action';Pass 'snapshot failure never invokes action or mutation'
 $f=Fake (Payload 'original');Reject {Invoke-NpClipboardSession $f.Adapter $work {param($g)throw 'Before first write'}};Check ($f.State.Writes-eq0) 'Pre-write exception mutated clipboard';Pass 'pre-write action exception cleans up without writing'
 $f=Fake (Payload 'original');$g=New-NpClipboardGuard $f.Adapter $work;$f.State.Owner='different-owner';Reject {Set-NpClipboardGuarded $g (Payload 'test')};Check ($f.State.Writes-eq0) 'Owner mismatch ignored';Pass 'owner mismatch rejects even with identical sequence'
 $f=Fake @(@{Name='CF_TEXT';Bytes=[byte[]]::new(4194305)});Reject {New-NpClipboardGuard $f.Adapter $work};Check ($f.State.Writes-eq0) 'Oversized mutation';$f=Fake @(@{Name='CF_TEXT';Bytes=[byte[]](0)},@{Name='CF_TEXT';Bytes=[byte[]](0)});Reject {New-NpClipboardGuard $f.Adapter $work};Pass 'oversized and duplicate formats rejected'
 $f=Fake (Payload 'original');$calls=@{n=0};$persist={param($p,$b)$calls.n++;if($calls.n-eq2){throw 'First journal write failed'};Write-NpClipboardDurable $p $b}.GetNewClosure();Reject {New-NpClipboardGuard $f.Adapter $work -Persist $persist};Check ($f.State.Writes-eq0) 'Missing initial recovery journal allowed mutation';Pass 'initial journal failure prevents all mutation'
 foreach($model in @('41c','41cv','41cx')) {
  $path=Join-Path $Root ('tests/fixtures/v41-display/'+$model+'-alarm.lod');$x=Read-NpV41DisplaySnapshot $path;Check ($x.alarm_visible-and$x.text.Trim()-ceq'ALARM') 'Historical actual LCD snapshot'
 };Pass 'actual C/CV/CX alarm LCD snapshots agree with historical observations'
 $fixture=[IO.File]::ReadAllText((Join-Path $Root 'tests/fixtures/v41-display/41cv-alarm.lod'));$path=Join-Path $work 'lcd.lod'
 [IO.File]::WriteAllText($path,($fixture-replace ':dis_mode 1',':dis_mode 0'));Check (!(Read-NpV41DisplaySnapshot $path).alarm_visible) 'Disabled display alarm false positive'
 [IO.File]::WriteAllText($path,($fixture-replace ':DIS_A_REG 1C12D0000000',':DIS_A_REG 000000000000')+"`n;ALPHA RAM still contains ALARM`n");Check (!(Read-NpV41DisplaySnapshot $path).alarm_visible) 'ALPHA substituted for LCD';Pass 'display-disabled and ALPHA-only content cannot satisfy visible alarm'
 [IO.File]::WriteAllText($path,$fixture+":dis_mode 1`n");Reject {Read-NpV41DisplaySnapshot $path};[IO.File]::WriteAllText($path,($fixture-replace '1C12D0000000','XYZ'));Reject {Read-NpV41DisplaySnapshot $path};[IO.File]::WriteAllText($path,$fixture+":DIS_A_REG`n");Reject {Read-NpV41DisplaySnapshot $path};Pass 'duplicate and malformed LCD fields rejected'
 $script=[IO.File]::ReadAllText((Join-Path $Root 'tools/test_v41_live_timer.ps1'))
 Check ($script-notmatch 'Windows.Forms.Clipboard|Command\(\$main,157\)|GetDataObject|SetDataObject') 'Live script retains clipboard access'
 $tokens=$null;$errors=$null;$ast=[Management.Automation.Language.Parser]::ParseInput($script,[ref]$tokens,[ref]$errors);Check (!$errors) 'Timer syntax';Check ($ast.EndBlock.Statements[0]-is[Management.Automation.Language.ThrowStatementAst]) 'Live-run prohibition removed';Pass 'timer retains unconditional first-statement guard and contains no clipboard calls'
 Write-Output ("OFFLINE ONLY: $passed groups passed; no host clipboard or GUI API was called")
}finally{Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue}
