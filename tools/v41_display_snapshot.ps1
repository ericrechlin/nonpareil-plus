# SPDX-License-Identifier: GPL-3.0-only
# Pure, bounded decoder for V41's saved LCD registers; no clipboard/GUI APIs.
function Read-NpV41DisplaySnapshot([string]$Path) {
 $stream=[IO.File]::OpenRead($Path)
 try {$reader=[IO.BinaryReader]::new($stream);$bytes=$reader.ReadBytes(4194305)}finally{$stream.Dispose()}
 if($bytes.Length-gt4194304){throw 'V41 snapshot exceeds 4 MiB'}
 $text=[Text.Encoding]::UTF8.GetString($bytes)
 $values=@{}
 foreach($name in @('DIS_A_REG','DIS_B_REG','DIS_C_REG','dis_mode')) {
  $matches=[regex]::Matches($text,'(?im)^:'+ $name +'\b([^\r\n]*)$')
  if($matches.Count-ne1){throw "Missing/duplicate V41 LCD field $name"}
  $v=$matches[0].Groups[1].Value.Split(';')[0].Trim()
  $pattern=if($name-eq'dis_mode'){'^[01]$'}else{'^[0-9A-Fa-f]{12}$'}
  if($v-notmatch$pattern){throw "Invalid V41 LCD field $name"};$values[$name]=$v
 }
 $on=$values.dis_mode-eq'1';$display='';$known=$true
 # HP41File.cpp WriteRegXFormat writes index11 first. HP41Graphics.cpp
 # GetLCD/GetDisplay consume index11 first: C<<6 | (B&3)<<4 | A.
 for($i=0;$i-lt12;$i++) {
  $a=[Convert]::ToInt32($values.DIS_A_REG.Substring($i,1),16)
  $b=[Convert]::ToInt32($values.DIS_B_REG.Substring($i,1),16)
  $c=[Convert]::ToInt32($values.DIS_C_REG.Substring($i,1),16)
  if($c-gt1){throw 'V41 LCD C field is not a single-bit character bank'}
  $code=($c-shl6)-bor(($b-band3)-shl4)-bor$a
  $ch=if($code-ge1-and$code-le26){[string][char](64+$code)}elseif($code-eq32){' '}elseif($code-ge48-and$code-le57){[string][char]$code}elseif($code-eq45){'-'}else{$known=$false;'?'}
  $display+=$ch
  $punct=($b-band12)-shr2
  if($punct){$display+=@('','.',':',',')[$punct]}
 }
 if(!$on){$display='';$known=$true}
 return [pscustomobject]@{display_on=$on;text=$display;known_ascii=$known;alarm_visible=($on-and$known-and$display.Trim()-ceq'ALARM');lcd=$values}
}
