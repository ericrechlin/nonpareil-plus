# SPDX-License-Identifier: GPL-2.0-or-later
# Key geometry of an adaptive skin, for harnesses that press keys by posting
# mouse messages to the app's own window (the user's standing rule: no real
# pointer, no focus). Dot-source it:  . (Join-Path $PSScriptRoot 'face_keys.ps1')
#
# Since 0.16 the packages ship only adaptive skins, whose KML has no button
# lines: the keys are the face's ("key CODE X Y W H" in design pixels). The
# app lays the face out for its client area as native/face.c does:
#   np_face_pick     a window wider than tall shows the landscape face, a taller
#                    one the portrait face; a square one keeps the current face;
#   np_face_resolve  the face stretched to the client, letterboxed and centred
#                    past its aspect limits ("aspect MIN MAX").
# Nothing here starts, moves or focuses a window.

function Read-FaceFile([string]$path) {
  $f = [ordered]@{ path = $path; width = 0; height = 0; aspect = @(1.0, 1.0); keys = @{} }
  foreach ($line in [IO.File]::ReadAllLines($path)) {
    $t = $line.Trim() -split '\s+'
    if ($t[0] -eq 'size') { $f.width = [double]$t[1]; $f.height = [double]$t[2] }
    elseif ($t[0] -eq 'aspect') { $f.aspect = @([double]$t[1], [double]$t[2]) }
    elseif ($t[0] -eq 'key') { $f.keys[[int]$t[1]] = @([double]$t[2], [double]$t[3], [double]$t[4], [double]$t[5]) }
  }
  if ($f.width -le 0 -or $f.keys.Count -eq 0) { throw "not a face with keys: $path" }
  return $f
}

# The faces an adaptive skin's KML names, in its order (the first opens).
function Read-AdaptiveSkin([string]$skinDir) {
  $kml = Get-ChildItem -LiteralPath $skinDir -Filter '*.kml' | Select-Object -First 1
  if (!$kml) { throw "no KML in $skinDir" }
  $names = @(Get-Content -LiteralPath $kml.FullName | ? { $_ -match '^\s*face\s+"([^"]+)"' } | % { $matches[1] })
  if ($names.Count -eq 0) { throw "$($kml.FullName) is not an adaptive skin (no face line)" }
  return [ordered]@{ kml = $kml.FullName; faces = @($names | % { Read-FaceFile (Join-Path $skinDir $_) }) }
}

# The face the app shows at a client of cw x ch ($current: the face shown
# before, the first one when the skin has just opened).
function Select-Face($skin, [int]$cw, [int]$ch, $current = $null) {
  $faces = $skin.faces
  if (!$current) { $current = $faces[0] }
  if ($faces.Count -lt 2 -or $cw -eq $ch) { return $current }
  $wide = $cw -gt $ch
  $match = @($faces | ? { ($_.width -gt $_.height) -eq $wide })
  if ($match.Count) { return $match[0] }
  return $current
}

# Client point (x, y) of the centre of key $code on $face laid out at cw x ch.
function Get-FaceKeyPoint($face, [int]$code, [int]$cw, [int]$ch) {
  if (!$face.keys.ContainsKey($code)) { throw "no key $code on $($face.path)" }
  $r = $face.keys[$code]
  $sx = $cw / $face.width; $sy = $ch / $face.height
  if ($sx / $sy -gt $face.aspect[1]) { $sx = $sy * $face.aspect[1] }
  elseif ($sx / $sy -lt $face.aspect[0]) { $sy = $sx / $face.aspect[0] }
  $ox = ($cw - $face.width * $sx) / 2; $oy = ($ch - $face.height * $sy) / 2
  return @([int][math]::Round($ox + ($r[0] + $r[2] / 2) * $sx), [int][math]::Round($oy + ($r[1] + $r[3] / 2) * $sy))
}

# The lParam of a mouse message at client point (x, y).
function Get-PointParam([int[]]$point) {
  return [IntPtr](($point[1] -shl 16) -bor ($point[0] -band 0xffff))
}
