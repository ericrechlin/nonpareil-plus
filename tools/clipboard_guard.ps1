# SPDX-License-Identifier: GPL-2.0-or-later
# Adapter-only guard. This file never loads or calls a host clipboard API.
# Adapter Snapshot and CompareExchange must lock the clipboard for their entire
# operation. See doc/native/clipboard-guard.md before implementing a live adapter.
function Get-NpClipboardHash([byte[]]$Bytes) {
 $sha=[Security.Cryptography.SHA256]::Create()
 try{return ([BitConverter]::ToString($sha.ComputeHash($Bytes))).Replace('-','').ToLowerInvariant()}finally{$sha.Dispose()}
}
function ConvertTo-NpClipboardPayload($Snapshot) {
 $allowed=@('CF_TEXT','CF_UNICODETEXT','CF_OEMTEXT','CF_LOCALE','HTML Format','Rich Text Format')
 $items=@();$seen=@{};$total=0
 if(@($Snapshot.Formats).Count-gt16){throw 'Clipboard has more than16 formats'}
 foreach($f in @($Snapshot.Formats)) {
  if(!$f-or$f.Name-cnotin$allowed-or$seen.ContainsKey($f.Name)){throw 'Unsupported or duplicate clipboard format'}
  if($f.Bytes-isnot[byte[]]){throw 'Clipboard format must be eagerly serialized raw bytes'}
  $length=$f.Bytes.Length;$total+=$length
  if($length-gt4194304-or$total-gt8388608){throw 'Clipboard byte limit exceeded'}
  if($f.Name-eq'CF_UNICODETEXT'-and($length-lt2-or$length%2-or$f.Bytes[$length-1]-ne0-or$f.Bytes[$length-2]-ne0)){throw 'Invalid UTF16 clipboard terminator'}
  if($f.Name-in@('CF_TEXT','CF_OEMTEXT')-and($length-lt1-or$f.Bytes[$length-1]-ne0)){throw 'Invalid clipboard text terminator'}
  if($f.Name-eq'CF_LOCALE'-and$length-ne4){throw 'Invalid CF_LOCALE size'}
  $seen[$f.Name]=$true
  $items+=@{Name=$f.Name;Base64=[Convert]::ToBase64String($f.Bytes);SHA256=Get-NpClipboardHash $f.Bytes}
 }
 return ,$items
}
function ConvertFrom-NpClipboardPayload($Items) {
 $formats=@()
 foreach($item in @($Items)) {
  if($item.Base64.Length-gt5592408){throw 'Clipboard encoded format exceeds bound'}
  $bytes=[Convert]::FromBase64String($item.Base64)
  if((Get-NpClipboardHash $bytes)-cne$item.SHA256){throw 'Clipboard backup data hash mismatch'}
  $formats+=@{Name=$item.Name;Bytes=$bytes}
 }
 $null=ConvertTo-NpClipboardPayload @{Formats=$formats}
 return ,$formats
}
function Write-NpClipboardDurable([string]$Path,[byte[]]$Bytes) {
 $tmp=$Path+'.'+[Guid]::NewGuid().ToString('N')+'.tmp'
 try {
  $stream=[IO.FileStream]::new($tmp,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::None,4096,[IO.FileOptions]::WriteThrough)
  try{$stream.Write($Bytes,0,$Bytes.Length);$stream.Flush($true)}finally{$stream.Dispose()}
  if([IO.File]::Exists($Path)){[IO.File]::Replace($tmp,$Path,[NullString]::Value)}else{[IO.File]::Move($tmp,$Path)}
 }finally{if([IO.File]::Exists($tmp)){[IO.File]::Delete($tmp)}}
}
function Save-NpClipboardJournal($Guard,[string]$Phase) {
 $doc=@{version=1;run_id=$Guard.Id;phase=$Phase;backup_sha256=$Guard.BackupHash;original_sequence=$Guard.OriginalSequence;original_owner=$Guard.OriginalOwner;owned=$Guard.Owned;expected_sequence=$Guard.Sequence;expected_owner=$Guard.Owner;updated_utc=[DateTime]::UtcNow.ToString('o')}
 $bytes=[Text.Encoding]::UTF8.GetBytes(($doc|ConvertTo-Json -Depth 8))
 & $Guard.Persist (Join-Path $Guard.Directory 'recovery.json') $bytes
 $Guard.Phase=$Phase
}
function New-NpClipboardGuard($Adapter,[string]$BackupRoot,[scriptblock]$Persist=${function:Write-NpClipboardDurable}) {
 if(!$Adapter.Snapshot-or!$Adapter.CompareExchange){throw 'Atomic clipboard adapter required'}
 $snapshot=& $Adapter.Snapshot
 if($null-eq$snapshot.Sequence-or$snapshot.Sequence-isnot[ValueType]-or$snapshot.Sequence-lt0-or$snapshot.Sequence-gt[uint32]::MaxValue-or[string]::IsNullOrEmpty([string]$snapshot.Owner)-or([string]$snapshot.Owner).Length-gt256){throw 'Snapshot needs sequence and owner identity'}
 $payload=ConvertTo-NpClipboardPayload $snapshot
 $id=[Guid]::NewGuid().ToString('N');$dir=Join-Path $BackupRoot $id
 [void][IO.Directory]::CreateDirectory($dir)
 # Backups may contain sensitive text. Grant only current user and SYSTEM.
 $acl=[Security.AccessControl.DirectorySecurity]::new();$acl.SetAccessRuleProtection($true,$false)
 foreach($sid in @([Security.Principal.WindowsIdentity]::GetCurrent().User,[Security.Principal.SecurityIdentifier]::new('S-1-5-18'))) {
  $rule=[Security.AccessControl.FileSystemAccessRule]::new($sid,'FullControl','ContainerInherit,ObjectInherit','None','Allow');$acl.AddAccessRule($rule)
 }
 [IO.Directory]::SetAccessControl($dir,$acl)
 $doc=@{version=1;run_id=$id;sequence=$snapshot.Sequence;owner=$snapshot.Owner;formats=$payload}
 $bytes=[Text.Encoding]::UTF8.GetBytes(($doc|ConvertTo-Json -Depth 8))
 $guard=@{Id=$id;Directory=$dir;Adapter=$Adapter;Persist=$Persist;BackupHash=Get-NpClipboardHash $bytes;OriginalSequence=$snapshot.Sequence;OriginalOwner=$snapshot.Owner;Sequence=$snapshot.Sequence;Owner=$snapshot.Owner;Owned=$false;Phase='initializing'}
 & $Persist (Join-Path $dir 'backup.json') $bytes
 Save-NpClipboardJournal $guard 'backed_up'
 return $guard
}
function Read-NpClipboardBackup($Guard) {
 $path=Join-Path $Guard.Directory 'backup.json';$file=Get-Item -LiteralPath $path
 if($file.Length-gt12582912){throw 'Clipboard backup exceeds bound'}
 $bytes=[IO.File]::ReadAllBytes($path)
 if((Get-NpClipboardHash $bytes)-cne$Guard.BackupHash){throw 'Clipboard backup file hash mismatch'}
 $doc=[Text.Encoding]::UTF8.GetString($bytes)|ConvertFrom-Json
 if($doc.version-ne1-or$doc.run_id-cne$Guard.Id){throw 'Clipboard backup identity mismatch'}
 return ,(ConvertFrom-NpClipboardPayload $doc.formats)
}
function Restore-NpClipboardGuard($Guard) {
 if(!$Guard){return 'not_started'}
 if($Guard.Phase-eq'restore_unverified'){throw 'Restore remains unverified; reviewed recovery required'}
 if(!$Guard.Owned-and$Guard.Phase-in@('restored_verified','external_change_preserved','no_owned_write')){return $Guard.Phase}
 if(!$Guard.Owned-and$Guard.Phase-eq'write_uncertain'){throw 'Uncertain write ownership; preserve durable backup for reviewed recovery'}
 if(!$Guard.Owned){Save-NpClipboardJournal $Guard 'no_owned_write';return 'no_owned_write'}
 $formats=Read-NpClipboardBackup $Guard
 Save-NpClipboardJournal $Guard 'restore_intent'
 $receipt=& $Guard.Adapter.CompareExchange @{Sequence=$Guard.Sequence;Owner=$Guard.Owner;Formats=$formats;WriteId=($Guard.Id+'/restore')}
 if(!$receipt.Applied){$Guard.Owned=$false;Save-NpClipboardJournal $Guard 'external_change_preserved';return 'external_change_preserved'}
 # Atomic adapter receipt must verify all requested bytes/formats while locked.
 if(!$receipt.Verified){Save-NpClipboardJournal $Guard 'restore_unverified';throw 'Clipboard restore was not verified; durable backup retained'}
 $Guard.Owned=$false;$Guard.Sequence=$receipt.Sequence;$Guard.Owner=$receipt.Owner
 Save-NpClipboardJournal $Guard 'restored_verified';return 'restored_verified'
}
function Set-NpClipboardGuarded($Guard,$Formats) {
 if($Guard.Phase-in@('external_change_preserved','restored_verified','restore_unverified','write_uncertain','no_owned_write')){throw 'Clipboard session is closed'}
 $payload=ConvertTo-NpClipboardPayload @{Formats=$Formats}
 $formats=ConvertFrom-NpClipboardPayload $payload
 # Verify recoverability before every replacement, not only at session start.
 $null=Read-NpClipboardBackup $Guard
 Save-NpClipboardJournal $Guard 'write_intent'
 try {
  $receipt=& $Guard.Adapter.CompareExchange @{Sequence=$Guard.Sequence;Owner=$Guard.Owner;Formats=$formats;WriteId=$Guard.Id}
 }catch{Save-NpClipboardJournal $Guard 'write_uncertain';throw}
 if(!$receipt.Applied){$Guard.Owned=$false;Save-NpClipboardJournal $Guard 'external_change_preserved';throw 'Clipboard changed externally; write declined'}
 $Guard.Owned=$true;$Guard.Sequence=$receipt.Sequence;$Guard.Owner=$receipt.Owner
 if(!$receipt.Verified){Save-NpClipboardJournal $Guard 'write_uncertain';throw 'Clipboard write unverified; retain backup for reviewed recovery'}
 Save-NpClipboardJournal $Guard 'owned_write_verified'
}
function Invoke-NpClipboardSession($Adapter,[string]$BackupRoot,[scriptblock]$Action) {
 $guard=$null;$failure=$null;$cleanup=$null
 try {$guard=New-NpClipboardGuard $Adapter $BackupRoot;& $Action $guard}catch{$failure=$_}
 finally{if($guard){try{$null=Restore-NpClipboardGuard $guard}catch{$cleanup=$_}}}
 if($failure-or$cleanup){throw "Clipboard session failed: action=[$failure] cleanup=[$cleanup]"}
 return $guard
}
