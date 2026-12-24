# Survey of the HP-41 overlay images

Provenance: the overlay images, 61 images in three folders. The
attribution is in the overlay's `.nov` file (doc/native/overlay-format.md).

Quality is one of **sharp**, **readable**, **partly readable**, **unreadable**, judged as follows.

* The 640x920 PNG files are digital renders with transparent key cutouts. They were traced by
  a program (deterministic, no human eye): every one of them traces cleanly, so the
  judgement rests on the traced word heights and measured edge contrast inside the traced boxes.
  Most renders are sharp; the three marked *readable* fall short on contrast (LNAP, HP-41 Z Keys)
  or word height (HYDRACOMP).
* The photographs and the two PDF pages cannot be traced that way. Each was looked at through a
  vision-model probe (legible/unreadable legend counts plus defects). No photograph is *sharp*;
  "readable" means the probe found the legends legible with the listed defects, "partly readable"
  means the probe could not read a noticeable share of the small legends. These grades are weaker
  evidence than the render grades; anything converted from a photo gets its legends checked key by
  key against the module documentation before it is drawn.
* The two PDFs contain no bitmap at all (`pdfimages -list` is empty), only vector drawing with
  embedded fonts, so they are sharp at any size.

Menu placement follows the images: the three folders become the three View > Overlay submenus, and the
three loose PNG files are the top-level items Alpha, Alarm Catalog and Stopwatch that the menu names
(Default and Browse... have no source file). Alarm Catalog and Stopwatch relabel only 9-10 keys;
the "full sheet" wording below means the file draws the complete keyboard, not how many keys it
relabels - the per-file counts are given for the Application Pacs.

## Top level

| File | Type | Resolution | Quality | Coverage | sha256 | Notes |
|---|---|---|---|---|---|---|
| Alarm Catalog.png | PNG | 640x920 | sharp | full sheet; complete keyboard render | `d999bc5c81b931f905ca750da23bb202510d4570d49d7d2f00dabbfe872ef0f4` | top level — Alarm Catalog; converted |
| Alpha.png | PNG | 640x920 | sharp | full sheet; complete keyboard render | `14c533dc83faa8dbee3e8a1567b66a889d5a97c66c54856ff1814bc006f12d13` | top level — Alpha; converted |
| Stopwatch.png | PNG | 640x920 | sharp | full sheet; complete keyboard render | `a83864d58dff306226c5ec1330e2631f85abded52f10ead8f88a04bcc4008a5e` | top level — Stopwatch; converted |

## Submenu: Application Pacs

| File | Type | Resolution | Quality | Coverage | sha256 | Notes |
|---|---|---|---|---|---|---|
| Advantage Pac - TVM.png | PNG | 640x920 | sharp | full sheet; relabels 7 of 35 keys | `d741900f91ffc3895b7057f4c64666cb92d37aa70174b9792f6fba2438bfa757` |**done**: `nui/overlays/41/application-pacs/advantage-tvm.nov` |
| Circuit Analysis Pac - GNAP.png | PNG | 640x920 | sharp | full sheet; relabels 12 of 35 keys | `01a8497ce14769c0fa5de5b7bdb35d8720c00f7b0cea6a90f7009ea72fd4cc55` |**done**: `nui/overlays/41/application-pacs/circuit-gnap.nov` |
| Circuit Analysis Pac - LNAP.png | PNG | 640x920 | readable | full sheet; relabels 11 of 35 keys | `74b3288f63a8c88de1533a42b4d484f49a656acb2a81afffdc693df5ceef0246` |lowest text contrast of the renders (median edge contrast 104/255); **done**: `nui/overlays/41/application-pacs/circuit-lnap.nov` |
| Clinical Lab Pac - BSTAT CHI TSTAT.png | PNG | 640x920 | sharp | full sheet; relabels 24 of 35 keys | `51dd7f691bb883a06fb9d0224813aba43fb0f3b5c72748cc44c6e7915ebc0f28` |**done**: `nui/overlays/41/application-pacs/clinical-lab-bstat-chi-tstat.nov` |
| Financial Pac - BOND.png | PNG | 640x920 | sharp | full sheet; relabels 14 of 35 keys | `7407353cb372effa5b7a6a317044d33e903fe18270cae6c37ae12e1d13df07b3` |**done**: `nui/overlays/41/application-pacs/financial-bond.nov` |
| Financial Pac - MONEY.png | PNG | 640x920 | sharp | full sheet; relabels 25 of 35 keys | `5f47a4422bed7f73aa4f3933e2a29da41c406305419040152559a81023b8a13f` |**done**: `nui/overlays/41/application-pacs/financial-money.nov` |
| Games Pac - CRAPS.png | PNG | 640x920 | sharp | full sheet; relabels 4 of 35 keys | `767324f45582a9cac2f2aeefe77aa566465f5504a66757008a1aaeeb1b4cc31f` |**done**: `nui/overlays/41/application-pacs/games-craps.nov` |
| Games Pac - PINBALL.png | PNG | 640x920 | sharp | full sheet; relabels 7 of 35 keys | `e2010727c12209cd6901389f3309c1798fb1a12bf77cbca45a904f338deb9ea6` |**done**: `nui/overlays/41/application-pacs/games-pinball.nov` |
| Games Pac - SUBHUNT.png | PNG | 640x920 | sharp | full sheet; relabels 5 of 35 keys | `0d47e6d3ce86079a71a762d509e60a30b91eb84311006d5042277056dc1f62e4` |**done**: `nui/overlays/41/application-pacs/games-subhunt.nov` |
| Games Pac - SWAR.png | PNG | 640x920 | sharp | full sheet; relabels 10 of 35 keys | `3483e37c69c2d9bcbeb40fba8b9047fcade34086b213eacd4abb55c6134084ac` |legends sit in the row gaps below the keys rather than above them; **done**: `nui/overlays/41/application-pacs/games-swar.nov` |
| Home Mgt Pac - BUDGET.jpg | JPEG | 415x635 | partly readable | full sheet (photograph) | `ba1de35ae42fc664fb12a577bd8031ae39d8acf0b420a2f794c4ea4ce1af69ba` |photo, 415x635, skew and glare; lowest resolution in this folder; some small legends not recoverable; **done**: `nui/overlays/41/application-pacs/home-mgt-budget.nov` |
| Home Mgt Pac - FINANCE.jpg | JPEG | 415x630 | partly readable | full sheet (photograph) | `22563e7a819f9d869d75d81b295817782f60f6d45a67b9425c6b39c9fa870e29` |photo, 415x630, skew and glare; some small legends not recoverable; **done**: `nui/overlays/41/application-pacs/home-mgt-finance.nov` |
| Home Mgt Pac - STOCKS.png | PNG | 640x920 | sharp | full sheet; relabels 6 of 35 keys | `1792b3ff2daaaabaff4dd320fb49814a773144b064c6b737c81c6a5d8310417d` |**done**: `nui/overlays/41/application-pacs/home-mgt-stocks.nov` |
| Home Mgt Pac - TRAVEL.png | PNG | 640x920 | sharp | full sheet; relabels 6 of 35 keys | `dbee032de86b02759ad9b93529c4a8e58f865f9946e072b9e1e59e6b17c4b014` |**done**: `nui/overlays/41/application-pacs/home-mgt-travel.nov` |
| Math Pac - INTG.png | PNG | 640x920 | sharp | full sheet; relabels 28 of 35 keys | `c05a128ba4da808a8b62e467db7f36bde6f118b8f3e0ca8c87e02e9aee7d3e95` |**done**: `nui/overlays/41/application-pacs/math-intg.nov` |
| Math Pac - TRANS.png | PNG | 640x920 | sharp | full sheet; relabels 29 of 35 keys | `e989d418a14f4039d8ca2a0802b98c9ad6d2a7ed3d5af910fd68625df2799fe3` |**done**: `nui/overlays/41/application-pacs/math-trans.nov` |
| Real Estate Pac.png | PNG | 640x920 | sharp | full sheet; relabels 16 of 35 keys | `4f4c94e7958115404620cf13c129dd2ef6eef2664ca6d7fe78f0c774cff57e3b` |**done**: `nui/overlays/41/application-pacs/real-estate.nov` |
| Securities Pac - BONDS.png | PNG | 640x920 | sharp | full sheet; relabels 12 of 35 keys | `e68f41991d8cd5a894f75796d03a294a361871c20811da9042f91dbacb6d78ac` |**done**: `nui/overlays/41/application-pacs/securities-bonds.nov` |
| Securities Pac - CALL.png | PNG | 640x920 | sharp | full sheet; relabels 8 of 35 keys | `1181aece4ccfed4ea3f41a2fc2da49bd4489f91c76799c3541a6eb4d3171b733` |**done**: `nui/overlays/41/application-pacs/securities-call.nov` |
| Securities Pac - STOCK.png | PNG | 640x920 | sharp | full sheet; relabels 8 of 35 keys | `5cc832f8917e0d276f3c9affc3f4dc370bdefc5c2653734d29395f558f40112e` |**done**: `nui/overlays/41/application-pacs/securities-stock.nov` |
| Stress Analysis Pac - COLUMN.png | PNG | 640x920 | sharp | full sheet; relabels 16 of 35 keys | `c6937248f619327c925a53eaba632d48b6b35db946a32f6f72dc15d427cb902d` |**done**: `nui/overlays/41/application-pacs/stress-column.nov` |
| Stress Analysis Pac - SODER.png | PNG | 640x920 | sharp | full sheet; relabels 12 of 35 keys | `1d7cc93da0d3a3a26accc09c6693992a74970300201aa8b5ae6abeb8c5415a9d` |**done**: `nui/overlays/41/application-pacs/stress-soder.nov` |
| Structural Pac - COLSI.png | PNG | 640x920 | sharp | full sheet; relabels 15 of 35 keys | `34506a88e20233f18fe930f0fd1f41db478f9b703c7d6071f1d7d92c119a4eff` |**done**: `nui/overlays/41/application-pacs/structural-colsi.nov` |
| Structural-Stress Pac - SECTION.png | PNG | 640x920 | sharp | full sheet; relabels 11 of 35 keys | `7f5d45bd718fb6d029eff067a5be5f7ef97d002af88ca63dde5bacb71fcac488` |**done**: `nui/overlays/41/application-pacs/structural-stress-section.nov` |
| Structural-Stress Pac - SIMPLE.png | PNG | 640x920 | sharp | full sheet; relabels 19 of 35 keys | `c3ee7cb537fd343d53a4523f4fe64a402997c7145fef940e0fcd9ed6d478142e` |the one render whose edge frame is near-black (#151312) instead of gold; **done**: `nui/overlays/41/application-pacs/structural-stress-simple.nov` |
| Structural-Stress Pac - VECTOR.png | PNG | 640x920 | sharp | full sheet; relabels 18 of 35 keys | `bd603eacfcbcc95e055d1f133d23d2faf79fa6602a54cfedec6c377e2e7bc3d6` |**done**: `nui/overlays/41/application-pacs/structural-stress-vector.nov` |
| Survey Pac - CURVE.png | PNG | 640x920 | sharp | full sheet; relabels 28 of 35 keys | `bc88e7599f99fabe0bcf0f0090e5c2562b4c50c437bd63abfa7c99e5b089f761` |**done**: `nui/overlays/41/application-pacs/survey-curve.nov` |
| Survey Pac - TRAV.png | PNG | 640x920 | sharp | full sheet; relabels 27 of 35 keys | `79fabe9544d024fce124ea2cb751f56246e6c7ae02eb5797bb3c3b046ba50376` |**done**: `nui/overlays/41/application-pacs/survey-trav.nov` |

## Submenu: Other HP Modules

| File | Type | Resolution | Quality | Coverage | sha256 | Notes |
|---|---|---|---|---|---|---|
| Diagnostic Module.jpg | JPEG | 1024x1474 | readable | full sheet (photograph) | `e9794107a8030caa80d66636f03648b5e7a8d6433fd391482a10a7044644fc6f` | straight-on photo filling the frame; skew and glare reported |
| Plotter Module.jpeg | JPEG | 1024x1474 | readable | partial (photograph) | `494ebb181d08bc52fdd9779a199c9ca5dbf8293ff8ebbfabf981efc68ab69865` | relabels only some keys; glare |

## Submenu: 3rd Party

| File | Type | Resolution | Quality | Coverage | sha256 | Notes |
|---|---|---|---|---|---|---|
| 3D Vector Calculator.jpg | JPEG | 1280x1746 | readable | partial (photograph) | `260f7d6e2f64bc8ccbcbfe297465d7b5f0362d8809d2a195a24e390a624852dc` | skew, glare |
| AECROM Program Generator.jpg | JPEG | 1024x1515 | readable | full (photograph) | `fbf45b7339d4c6400fcf5c0c6aeed2969850e64e893784327147d57c60622908` | skew, glare |
| Assember.jpeg | JPEG | 1024x1515 | readable | full (photograph) | `aa485ae38c4b53c6ba1b0841b887629084545898f3e7faca790cbc7d03a4262d` | file name probably means "Assembler" |
| Auto-Complete XEQ+.jpg | JPEG | 1024x1542 | readable | full (photograph) | `f445081475fd795e31d5b8effdc582cd22cc530b405ee0c7caee3310d87f7818` | skew, glare, blur |
| CCD Module.png | PNG | 640x920 | sharp | full sheet; dense (87 traced words) | `4a42792dfa19901c7c0452ac246fd867a843afb4a13222650f95f190d1a399d1` |  |
| David Assembler.png | PNG | 640x920 | sharp | full sheet | `9fff5b16fb45edd9285d4074e34ba187032cb40553951e53d7f2a06c10a37a2b` |  |
| ED Keyboard.png | PNG | 640x920 | sharp | full sheet | `3009b8b57bbdef8cccdea0dca447b24e67df57f87c7e7c3ab9b7a169a04a16fb` |  |
| Formula Eval.jpg | JPEG | 1024x1542 | readable | partial (photograph) | `4e66bee7ec55d579f9eccdda4e619e89b32f4901d7c9dbd4d958bb79e681ee64` | glare, skew |
| Forth.png | PNG | 640x920 | sharp | full sheet | `7064686f8f74795a90098b13e073f585a92de9cd9c18671979c9cb25252547f7` |  |
| HEPAX - Classic.jpeg | JPEG | 1280x1649 | partly readable | full (photograph) | `53839646de0e104faa0fb5848dff4e2555a497096cf1339d4b6bf3db973c45c4` | about half the small legends unreadable; skew, glare, blur |
| HEPAX - HEXEDIT.jpeg | JPEG | 1280x1768 | readable | full (photograph) | `bcfd736b437717cd6a4f7d137bca247fa8ea4e354ab80cb9460c8e9e2b35b73f` | glare |
| HEPAX - RAMED.jpeg | JPEG | 1280x1655 | readable | partial (photograph) | `275ae4e6a862e4921af154c72ce7f1736c6f77f3cd2944107571ee5875f14bf1` | glare |
| HP-16C Emulator (Classic).jpg | JPEG | 1024x1474 | readable | partial (photograph) | `8f66822537bc8b6a24b235f3871176ee3fd41b5e123fe7061143be9918de5776` | glare |
| HP-16C Emulator (Martin-McClure).pdf | PDF (vector) | 227x312 pt, 1 page | sharp | full | `6e18a66834b5aeac4f2c5dd5a8ed08df9987bb326b2bc582b8fe509dd7511b5f` | one-page vector PDF with embedded fonts (no bitmap); renders crisp at any size |
| HP-41 Z Keys.png | PNG | 640x920 | readable | full sheet; dense (106 traced words) | `f20039b67ae349daf5e84474d1927bfa83dd9aea4ebeddbaf3ba586904e2b586` | median edge contrast 117/255; the densest render, smaller and lower-contrast legends |
| HYDRACOMP.png | PNG | 640x920 | readable | full sheet | `6cb7002ad77c3b46f8eb9ee933b0c3916087e80973868bc917c2e22790c76d6a` | smallest text of the renders (median word height 9 px) |
| NAVCOM.png | PNG | 640x920 | sharp | full sheet | `03b94c10f17369bc1d3687b761186ae0230f04cf50e29928d9db5ecf6c4674ce` |  |
| POWERCL - Launcher.jpg | JPEG | 1024x1442 | readable | full (photograph) | `ef0ba6b7931a52f4be71b73d9b829a603553bccd80da6b8ccc04086785540da4` | skew, glare |
| PolynROM.jpg | JPEG | 1024x1542 | readable | full (photograph) | `0018dda55c32fdb2cad3e4f61e34fc9cfe2765228db97183c77a694c3d1fc205` | glare |
| Polynomial Calculator.pdf | PDF (vector) | 227x312 pt, 1 page | sharp | full | `0b020cc218e05a806c2b8ded550b5d133ae78af07b70449a879c13e1960640cc` | one-page vector PDF with embedded fonts (no bitmap); renders crisp at any size |
| SGS Redwood Gas Calc.png | PNG | 640x920 | sharp | full sheet | `ce1e909db58a46696cca53e30c646c4953b64d4fb10d86ecb6f8b7f00353b7a3` |  |
| SandMath-2.jpg | JPEG | 1280x1746 | partly readable | full (photograph) | `f1a9c4b8fd5a6d17d3fd0f03ff97143c4a947eee950d4c3af74adad49388eef2` | about half the small legends unreadable; skew, glare, blur |
| SandMath-IV.png | PNG | 640x920 | sharp | full sheet; dense (87 traced words) | `4e967b543c0ecb8c936e8cd0040c9cce6485955c75033eb3efc6b1ad8cedbc66` |  |
| SandMath.jpg | JPEG | 1024x1474 | readable | full (photograph) | `cedfd510aa7c782e93e5b412a71d145536d34356b9b8a4ce6bc68c18a9b946f6` | glare |
| SandMatrix.jpg | JPEG | 1024x1515 | readable | partial (photograph) | `83c6a428aced3b0cb2118bd12f7e9daf5eaeec6c1ae36c498b93c18e04a9c2cc` | glare |
| Warp Core.jpg | JPEG | 1024x1542 | readable | full (photograph) | `6c3a893a69e82c825f3f6e38adcb8fb30cabeeb633970303af7f1243e106ade3` | cleanest photograph of the set; no defects reported |
| ZENROM - MCED.jpg | JPEG | 1280x1790 | readable | partial (photograph) | `863f1f5ef460c0f43d5cf586b24ddc901c465e7b593c233f06d4816a865eed5d` |  |
| ZENROM - USER Alpha Keyboard.jpg | JPEG | 1280x1746 | readable | partial (photograph) | `e4ce19bcdb0887bf63c774a8522f2ff20e4ec91465e583fd138776705845fde1` | glare |

Application Pacs status: all 28 sheets are converted; each row above names its `.nov`, and
`application-pacs/README.md` there records how each was read. Batch order used: the 26 sharp renders first,
LNAP (readable) with extra care, and the two Home Mgt photographs last, where every legend
turned out to be readable.
