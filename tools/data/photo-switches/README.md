# Photo faceplate switches

The alternate detents come from Eric Rechlin’s switch photos (the file `switches.zip`, supplied by him).
The original ZIP has SHA-256 `e807980f69ed0a44280d2dacb7c016b57edbb8819b54818c602f3c17da7b963b`.

The HP-10's on position (`10-1-1.png`) is his later picture, which shows the
white window of the switch.

The handheld photos and HP-91 use the same pixel grid as their original
faces. The HP-92 and HP-97 alternates were registered to the face using the
fixed panel and printed legends. The HP-95C alternates are the own, from his
corrected HP-95C face set (`95c-face-switches.zip`, SHA-256
`aef615fe8d60a2729ee63a89e9894bb0838dde532432545293421295218def96`), whose
switch crops match this registration; its positions that the face shows are
cropped from his face, as before. That face is `upstream/photos/HP 95C.png`, used as it is.
The crops include each cap, track,
and shadow. The outer pixels blend into the corresponding base face.

In `switches.json`, each model’s `size` is its packaged face size. Each
`box` gives the left, top, right, and bottom crop edges in packaged pixels.
The `images` array uses firmware position order. A null entry crops the
original face at that position, and a PNG entry supplies the alternate.
