#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Fetch the application-pac manuals and reference archives into pacs/.

Checksums are verified so the tree is reproducible; run from the checkout
root. --users-library also fetches the HP Users' Library Solutions books
(USERS_LIBRARY) and the HP-41 application pac manuals (HP41_PACS), and verifies
the PRIVATE ones, which have no public URL. Sources and licensing are documented in pacs/CATALOG.md and each
directory's README.
"""
import hashlib
import sys
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

FILES = {
    "pacs/manuals-hp67-97/67-standard.pdf": ("hp67-pac-standard-en.pdf", "cb6003c270100f04848457acdf415722aef48a9ea5cd45cb7adfeaccf0540027"),
    # HP-67/97 pac manuals (literature.hpcalc.org community scans)
    "pacs/manuals-hp67-97/67-business.pdf": ("hp6797-pac-business-en.pdf", "06a1318eb9dc0c1679851edf62309af82c32f7fb42ab9376767a853f3f8d4db6"),
    "pacs/manuals-hp67-97/67-civil.pdf": ("hp6797-pac-civileng-en.pdf", "06cadc80728c2d639af6ff93c4d995411e897dc0b93b9dc71b144ee3070cd84a"),
    "pacs/manuals-hp67-97/67-clinical.pdf": ("hp6797-pac-clinical-en.pdf", "c1b039315cf6908a0c574bcb8ad4d822942d2117e7dfb2d94c176eb430b9e768"),
    "pacs/manuals-hp67-97/67-ee.pdf": ("hp6797-pac-eleceng-en.pdf", "3e79cf55901f5ebb8542445410e085285f829c478a469b680d10236e61d7a5e6"),
    "pacs/manuals-hp67-97/67-games.pdf": ("hp6797-pac-games-en.pdf", "95bbd7a707ab174e01b8d70694d44bede764653c0d449f1a60baa61a83431042"),
    "pacs/manuals-hp67-97/67-math.pdf": ("hp6797-pac-math-en.pdf", "7f64927104070d8b2e4af8be60bb0d0cfb936634871262e9127a7d6994bb9d58"),
    "pacs/manuals-hp67-97/67-me.pdf": ("hp6797-pac-mecheng-en.pdf", "c5bb97019b19803aa39bdc7ceb34dbd80f5b6b4d961f2337425ea7b43ce4d658"),
    "pacs/manuals-hp67-97/67-navigation.pdf": ("hp6797-pac-navigation-en.pdf", "9cb296eea72544623992d47f3c5490de06b2e5d0abbdc143238ac3acfcbe33d3"),
    "pacs/manuals-hp67-97/67-stat.pdf": ("hp6797-pac-stat-en.pdf", "bad9a56dbddcec09319012650aa76f3a36f84c9a5ae5dcabe9e1e1cdb35f4650"),
    "pacs/manuals-hp67-97/67-surveying.pdf": ("hp6797-pac-surveying-en.pdf", "0616c6a1df86bf2b2d2a94973fb8220725268dd46bf670d17d91c98c86207b9e"),
    # HP-97 Standard Pac Rev C (pinned in ../pacs/cards-hp97-standard/provenance.json).
    # (The Internet Archive Rev D scan with the card wallet, once SD-12B's second source, is no longer pinned: its card
    # is on page 12-01, PDF 82, of 67-standard above, the copy, 2026-11-17.)
    "pacs/manuals-hp67-97/97-standard.pdf": ("hp97-pac-standard-en.pdf", "eb5e8f80c6babe2d10206da355fd20841316157a5f3d1ba02d8cfda0e393bedb"),
    # HP-65 pac manuals
    "pacs/manuals-hp65/65-standard.pdf": ("hp65-pac-standard-en.pdf", "c85bea9017473f8cb707bb21b1e6901e263792e58fb6b3da3a8867ae23e0643d"),
    "pacs/manuals-hp65/65-standard-rev674.pdf": ("hp65-pac-standard-en-rev674.pdf", "897cd305a882900e122d15254996d30b6cd2ed92bb162b719ce8eb07afbf899e"),   # the Rev 6/74 printing (44 pages: 2026-11-17 Answer 3, STD 01B on page 8)
    "pacs/manuals-hp65/65-math1.pdf": ("hp65-pac-math1-en.pdf", "0b2520dfc9a7c30d70171867e5478ee18882ac4318ec18bc0673cf077b94dba6"),
    "pacs/manuals-hp65/65-math2.pdf": ("hp65-pac-math2-en.pdf", "aecf5a20ce9768eff0e1b646e82e2b93ba286207e6baec5e00b1e85b4a8f3cfa"),
    "pacs/manuals-hp65/65-stat1.pdf": ("hp65-pac-stat1-en.pdf", "bb080e55bd4d3119c0640603f91cd70226bee4cf54bfc96a299880f563e905e1"),
    "pacs/manuals-hp65/65-stat2.pdf": ("hp65-pac-stat2-en.pdf", "9e4a39a3c12c13550fc7f63a680937680a2b2b5f7f66738a94ffb3f3ad066915"),
    "pacs/manuals-hp65/65-ee1.pdf": ("hp65-pac-ee1-en.pdf", "bb156a5cd94def4c29c39898a7ff93b659385821d83724462192951a3f05b6da"),
    "pacs/manuals-hp65/65-ee2.pdf": ("hp65-pac-ee2-en.pdf", "2a2e7db1535233338d7dde9abe88db3b38ff90949a98618c883cd5772cd5e8f1"),
    "pacs/manuals-hp65/65-finance.pdf": ("hp65-pac-finance-en.pdf", "e3d6c6ddb1eebc401d009b31bee3a414ff9cec38912631a6c4d8e203ce92304c"),
    "pacs/manuals-hp65/65-navigation.pdf": ("hp65-pac-navigation-en.pdf", "443d9403c60f21da10bd507268a61a82835567cba500d8b0723887d616b9ee9c"),
    "pacs/manuals-hp65/65-aviation.pdf": ("hp65-pac-aviation-en.pdf", "86a7f522f838d454c5eb503f2e62f039bc79af3bc402699bc0090c65c56faf1d"),
    "pacs/manuals-hp65/65-chemical.pdf": ("hp65-pac-chemical-en.pdf", "acfcde1ff57b7a8ef86dd45ae6345b3dbc1434661b0f2bcc5ff20883e0533d67"),
    "pacs/manuals-hp65/65-machinedesign.pdf": ("hp65-pac-machine-en.pdf", "250983d13cfa8a27e843740d81eacc945f6ffebc5887b7e880a9c40d9f45d67f"),
    "pacs/manuals-hp65/65-medical.pdf": ("hp65-pac-medical-en.pdf", "01d4c57905f8e42cb132e9166a6e9857d1dfa37ab068be8c81e194bdf75454b9"),
    "pacs/manuals-hp65/65-stress.pdf": ("hp65-pac-stress-en.pdf", "1300f309d001a7c06192d2bcf8d5c31380610fcc24598bcef75ce7462c967e4d"),
    "pacs/manuals-hp65/65-surveying.pdf": ("hp65-pac-surveying-en.pdf", "f6dc2f9ebd44e0e426ec1482e5c5dadc4021b4e0e692bceeaecddb38ce53300a"),
}


# HP Users' Library Solutions books: the Program Library's HP-67/97
# and HP-41 books, keyed in by the program loader. Not needed by the card-art build;
# fetched with --users-library. literature.hpcalc.org community scans, used with
# the authorisation on file.
USERS_LIBRARY = {
    # HP-67/97 (42 books)
    "pacs/manuals-ul-6797/hp6797-ul-aero.pdf": ("hp6797-ul-aero.pdf", "db7ab3744538dcfccc2b623f195323e745544f2eb11edb97d5081fb917e38738"),
    "pacs/manuals-ul-6797/hp6797-ul-aircraft.pdf": ("hp6797-ul-aircraft.pdf", "5815e31e0b1a1ac2c01253ce0909c69f74f31f149a2547b0705aadd196ba7830"),
    "pacs/manuals-ul-6797/hp6797-ul-anesthesia.pdf": ("hp6797-ul-anesthesia.pdf", "4f53a6251b76d0fdc42913e70093814628cf1e5596766434a9360ebb07d76bd7"),
    "pacs/manuals-ul-6797/hp6797-ul-antennas.pdf": ("hp6797-ul-antennas.pdf", "7104d1e970cb11028132fb98cb220b097cc192cdf068c299c81cf1f18a5d8f9b"),
    "pacs/manuals-ul-6797/hp6797-ul-astrology.pdf": ("hp6797-ul-astrology.pdf", "91bcdf7c168d286430e9ebcb963b21f7a09044c4fde8be6986840599c2472b0a"),
    "pacs/manuals-ul-6797/hp6797-ul-avigation.pdf": ("hp6797-ul-avigation.pdf", "0631d7fcb426e66cefcca8f8b2ae0e92785353244d1b9505a854c2783b2ad1bf"),
    "pacs/manuals-ul-6797/hp6797-ul-beams.pdf": ("hp6797-ul-beams.pdf", "a8883a6af4edebb1a4f3ac3e1ee39ae2e4fb166b38490e997f639ba98353fc5c"),
    "pacs/manuals-ul-6797/hp6797-ul-biology.pdf": ("hp6797-ul-biology.pdf", "51472d27799153cde8e41211d8e2affe6ba5c777ddb02ca8d82f355fc26ecaa4"),
    "pacs/manuals-ul-6797/hp6797-ul-butterworth.pdf": ("hp6797-ul-butterworth.pdf", "0b8bcfe2efc5e40647a907e944513e1a8e5ee9bf7191af1690c74d92de172af7"),
    "pacs/manuals-ul-6797/hp6797-ul-calendars.pdf": ("hp6797-ul-calendars.pdf", "bb38dcfbd52b9b213c4471385bdc66018e9fb3a99856b0db4112ed3c9486c393"),
    "pacs/manuals-ul-6797/hp6797-ul-cardiac.pdf": ("hp6797-ul-cardiac.pdf", "26386ea48311e2af864c6592458ad0a1cee6e8c36079d121c21599f18f022be4"),
    "pacs/manuals-ul-6797/hp6797-ul-chemistry.pdf": ("hp6797-ul-chemistry.pdf", "89e0df71290d74562604c65af123254e552447cb188df3539c4b625add11682c"),
    "pacs/manuals-ul-6797/hp6797-ul-cogo.pdf": ("hp6797-ul-cogo.pdf", "16ebc23397155233c5f85a344bd912879dc5ade401892f2599022447a96a049f"),
    "pacs/manuals-ul-6797/hp6797-ul-control.pdf": ("hp6797-ul-control.pdf", "93e87d0ae1f2effdaf28e0a2df6f22e7134d784f3596dc7eb32305ca1ef92a23"),
    "pacs/manuals-ul-6797/hp6797-ul-earth.pdf": ("hp6797-ul-earth.pdf", "bd51caa0f29263865b460fbe960da41826b6bd6a4a1c1b4e96030f39dc7b9448"),
    "pacs/manuals-ul-6797/hp6797-ul-eelab.pdf": ("hp6797-ul-eelab.pdf", "eda137f837b7c1e24fa51d8d9bcc23a5e9c64697cfba551247ac176e52da1b63"),
    "pacs/manuals-ul-6797/hp6797-ul-energy.pdf": ("hp6797-ul-energy.pdf", "92b4e123d9922ee1962cc97c0402088707b90f1b817561e2a564321f6f147044"),
    "pacs/manuals-ul-6797/hp6797-ul-forestry.pdf": ("hp6797-ul-forestry.pdf", "ce14ad8d51635eb3203bea9d2b37650c1ace3364c94e765d8e6477cd92648f72"),
    "pacs/manuals-ul-6797/hp6797-ul-games.pdf": ("hp6797-ul-games.pdf", "312dfd0753023785b4714531c188c4940bcd0308f6d577460579e19a420bd800"),
    "pacs/manuals-ul-6797/hp6797-ul-games2.pdf": ("hp6797-ul-games2.pdf", "f8e147b71a796263854b3ee1c8e0a5d4cd7a9e1bdf3602bc6c0f8d5cd28f3dda"),
    "pacs/manuals-ul-6797/hp6797-ul-geometry.pdf": ("hp6797-ul-geometry.pdf", "a7bd10699a2b59aaae09e83246f4c3084c7796f9b0102ea1150079005404131d"),
    "pacs/manuals-ul-6797/hp6797-ul-highmath.pdf": ("hp6797-ul-highmath.pdf", "eece0670a67f62778b3bffdf92b73b392ac3b6129d02e73448722e2d9fd49d9a"),
    "pacs/manuals-ul-6797/hp6797-ul-homeconstruct.pdf": ("hp6797-ul-homeconstruct.pdf", "a8cfc263074ee903c70d27db5edb1ce3ec070fc6829831116b88cc2e97142b69"),
    "pacs/manuals-ul-6797/hp6797-ul-homemanage.pdf": ("hp6797-ul-homemanage.pdf", "536e1009bab5dcdbd4b879e265d021719c2fc73c13976e33a74dbd04cc32c1f9"),
    "pacs/manuals-ul-6797/hp6797-ul-industrial.pdf": ("hp6797-ul-industrial.pdf", "cc977818ead058c114ae7d6f30551ffdfdb61d7f6555222bba8119052a88e44a"),
    "pacs/manuals-ul-6797/hp6797-ul-marketing.pdf": ("hp6797-ul-marketing.pdf", "bb852f7934767d894e8c713cdf8a4391f48e0ca7ba7bca9ff0d80ae64ffc7ee1"),
    "pacs/manuals-ul-6797/hp6797-ul-medical.pdf": ("hp6797-ul-medical.pdf", "bd9588eee55eec8895733364d5a3ec2d7e201f016ae35926273a517927acb0c3"),
    "pacs/manuals-ul-6797/hp6797-ul-optics.pdf": ("hp6797-ul-optics.pdf", "e47371beae013348fe803e460c1625e0dd9b39e079384fdd75d6a5399205dc50"),
    "pacs/manuals-ul-6797/hp6797-ul-options.pdf": ("hp6797-ul-options.pdf", "6d58ad1a80507732fd11250fbaf71ae8ce26fc4c8ed22545beb7d2035319ac3c"),
    "pacs/manuals-ul-6797/hp6797-ul-photo.pdf": ("hp6797-ul-photo.pdf", "fb985801112a9e073c1552159e56e171d95188ac5db17aec88c4cedd1d8b7f01"),
    "pacs/manuals-ul-6797/hp6797-ul-physics.pdf": ("hp6797-ul-physics.pdf", "025f825d80f15fe0054c59f23cb0289b185d84fb427962e6766d247f1979a2ea"),
    "pacs/manuals-ul-6797/hp6797-ul-pmbonds.pdf": ("hp6797-ul-pmbonds.pdf", "829fa2e8106fa76226dbef7103498725d425546e4d053453fa92a8b08f318f92"),
    "pacs/manuals-ul-6797/hp6797-ul-pulmonary.pdf": ("hp6797-ul-pulmonary.pdf", "ab13fc3e286a4a96cc095fea27748a7499a457bf926cf216323575297655a3fd"),
    "pacs/manuals-ul-6797/hp6797-ul-realestate.pdf": ("hp6797-ul-realestate.pdf", "858b8708e6ff14b5c5cce5ff3f3d9974f666fc919fd0563336c3e7199f0116f4"),
    "pacs/manuals-ul-6797/hp6797-ul-reliability.pdf": ("hp6797-ul-reliability.pdf", "532b6cbbcd1b68219c1418d845d8630991579884a4243fc7e7c992da2f9ddec4"),
    "pacs/manuals-ul-6797/hp6797-ul-smallbusiness.pdf": ("hp6797-ul-smallbusiness.pdf", "83a96ae44804ab7e6429b505f9a95bfefaab1456da1131011fe0b86d738a2eba"),
    "pacs/manuals-ul-6797/hp6797-ul-space.pdf": ("hp6797-ul-space.pdf", "a7fa54b53f5de9e9ed489285d1b853abd44f595e4b9af627cf599b27f1165f59"),
    "pacs/manuals-ul-6797/hp6797-ul-taxes.pdf": ("hp6797-ul-taxes.pdf", "c2dd9c69bda4c50da1e42efe3d4253d839e8f43325633c83e2fe44bf5dab5ee9"),
    "pacs/manuals-ul-6797/hp6797-ul-taxes1978.pdf": ("hp6797-ul-taxes1978.pdf", "10b32222bc0fc6889d3108c9b69743490e7c55de00e3f77299ae652552a7728e"),
    "pacs/manuals-ul-6797/hp6797-ul-taxes1979.pdf": ("hp6797-ul-taxes1979.pdf", "e4b4abe85b0e03eadbfa716a6c34f8667cf6ec639f72ebeb14a45ba5549c797a"),
    "pacs/manuals-ul-6797/hp6797-ul-teststat.pdf": ("hp6797-ul-teststat.pdf", "a0bb771a149c8943579e6c97ecac0d47e897076e5975d33446b011b59273ce94"),
    "pacs/manuals-ul-6797/hp6797-ul-thermal.pdf": ("hp6797-ul-thermal.pdf", "3c61cefa806faa27206bd94af94546cb1de082a78519886840b4cfc47b90c7db"),
    # HP-41 (36 English books, Applied Statistics I in French, Special Collections SC-2 and SC-5)
    "pacs/manuals-ul-41/hp41-ul-antennas-en.pdf": ("hp41-ul-antennas-en.pdf", "011c8c794cff1437660839f6d776003360ce8d4daed8ab0abe6bf5f3e5063fff"),
    "pacs/manuals-ul-41/hp41-ul-appliedstat1-fr.pdf": ("hp41-ul-appliedstat1-fr.pdf", "558d92a9076599648fe19cc22899184070b5f0f4dc3166561f8fb4338705c0b7"),
    "pacs/manuals-ul-41/hp41-ul-appliedstat2-en.pdf": ("hp41-ul-appliedstat2-en.pdf", "af91a074798e2145c0df343418133239d1e35c31e6c1b7d185c778f9ecf4cc81"),
    "pacs/manuals-ul-41/hp41-ul-business-en.pdf": ("hp41-ul-business-en.pdf", "92f47b818997131e51c834f5051ab7b3343be528cbb15a8fb1c3d2bcfab4a675"),
    "pacs/manuals-ul-41/hp41-ul-calendars-en.pdf": ("hp41-ul-calendars-en.pdf", "ad2f954574079f37c81cc049943026229c527622bb120f068b3d2f1e395666f9"),
    "pacs/manuals-ul-41/hp41-ul-cardiac-en.pdf": ("hp41-ul-cardiac-en.pdf", "c04a039291828bc2095e29fe9450c5ef813978808883088ad35b8314689c4d35"),
    "pacs/manuals-ul-41/hp41-ul-chemical-en.pdf": ("hp41-ul-chemical-en.pdf", "e5bbfbe0706b7e7586fb52db96370082359f01d9c7178186245c1b261c9cc271"),
    "pacs/manuals-ul-41/hp41-ul-chemistry-en.pdf": ("hp41-ul-chemistry-en.pdf", "5379c2f0e43bfeb3f66136ce4eacee4c6f689d18f06750b9383d2a21722b286b"),
    "pacs/manuals-ul-41/hp41-ul-civil-en.pdf": ("hp41-ul-civil-en.pdf", "9deb426e15811fd3e15f52266d0d71267f68f9fad60e828a9681076839a8b666"),
    "pacs/manuals-ul-41/hp41-ul-control-en.pdf": ("hp41-ul-control-en.pdf", "9a32fcb0e1162cb554d095e8f77766f3f9e19a16032c09089607269fd1e3cf71"),
    "pacs/manuals-ul-41/hp41-ul-electrical-en.pdf": ("hp41-ul-electrical-en.pdf", "964748ba53db1f03e2621f36ff63ec2e52023a8958ddc82b9f5af3c551418ea5"),
    "pacs/manuals-ul-41/hp41-ul-fluid-en.pdf": ("hp41-ul-fluid-en.pdf", "a79bc7e8286806c2334934b22e1f8ef0a4e36e41fcfc6430b21b82bbd34efbab"),
    "pacs/manuals-ul-41/hp41-ul-games-en.pdf": ("hp41-ul-games-en.pdf", "e55c509bd3d7515cbbdbb8818da1a824cde039024b3f7cd79d67071c2069fce8"),
    "pacs/manuals-ul-41/hp41-ul-games2-en.pdf": ("hp41-ul-games2-en.pdf", "81fd3389aea413d738ca285a3727b6cfedf6ed5b02fa960d23d0e7432861847b"),
    "pacs/manuals-ul-41/hp41-ul-geometry-en.pdf": ("hp41-ul-geometry-en.pdf", "12c4e5f40a444c999a8c8a893d197df7f3855d2dd204bb6865f511701df3af5f"),
    "pacs/manuals-ul-41/hp41-ul-highlevelmath-en.pdf": ("hp41-ul-highlevelmath-en.pdf", "05bc9d2089f5708d024f99511b51868492e622d25e126298035fdb75c480443f"),
    "pacs/manuals-ul-41/hp41-ul-homeconst-en.pdf": ("hp41-ul-homeconst-en.pdf", "44d78f6d6c156da79de234a7d0ce619dd6a1633f49788bd11a9639ac1df8c819"),
    "pacs/manuals-ul-41/hp41-ul-hvac-en.pdf": ("hp41-ul-hvac-en.pdf", "5af21b0e4e074172e2633ef07f826b3d80a6e1e6f02e6673ad6e870bdad3664a"),
    "pacs/manuals-ul-41/hp41-ul-lendlease-en.pdf": ("hp41-ul-lendlease-en.pdf", "3810e00081fef86d62d0999a58bbebe5c4cafc120d0f49eb316617228b71e051"),
    "pacs/manuals-ul-41/hp41-ul-mechanical-en.pdf": ("hp41-ul-mechanical-en.pdf", "630f14f34c26201242a36c5e52f22ef7e146bd3579bbc57b3a3a031e3dbbdd5f"),
    "pacs/manuals-ul-41/hp41-ul-optometry1-en.pdf": ("hp41-ul-optometry1-en.pdf", "41ad018d0147895501970f25b522a1bbf6edc256c99dc5fadc1bfea4a947be7e"),
    "pacs/manuals-ul-41/hp41-ul-optometry2-en.pdf": ("hp41-ul-optometry2-en.pdf", "f640138134e41fe62f64266f9c8042b812f7637d634bd268c8189966bb64b7cf"),
    "pacs/manuals-ul-41/hp41-ul-physics-en.pdf": ("hp41-ul-physics-en.pdf", "b48b498f40a5680d816e88925e6af9cf650c6d69671bcf2e4e9eab603f2b0eb3"),
    "pacs/manuals-ul-41/hp41-ul-realestate-en.pdf": ("hp41-ul-realestate-en.pdf", "45391978a0f602282ed0a4688a0eca618d0f244d56a9e7ab96377014d0689f00"),
    "pacs/manuals-ul-41/hp41-ul-sc2-civil.pdf": ("hp41-ul-sc2-civil.pdf", "561e9321f95938aa5c9122e7c08da39a2a3bda6649316dc3947e4a3dc40d8385"),
    "pacs/manuals-ul-41/hp41-ul-sc5-survey.pdf": ("hp41-ul-sc5-survey.pdf", "993c8917e2778da0297c3fb9bf4fdde03794f78c8cb5919a4b761b951a60ef33"),
    "pacs/manuals-ul-41/hp41-ul-smallbusiness-en.pdf": ("hp41-ul-smallbusiness-en.pdf", "966ca261b54aa703d40fd495ca5c926c23317533b9f47828fbe8aa1e77513f6f"),
    "pacs/manuals-ul-41/hp41-ul-solar-en.pdf": ("hp41-ul-solar-en.pdf", "3e9ebcc6bd08854bb535d8f916c92de3ade55747e68f941bea067dd00a90d937"),
    "pacs/manuals-ul-41/hp41-ul-structanalysis-en.pdf": ("hp41-ul-structanalysis-en.pdf", "df4f4b67e061367feebf6730675a39c629e3f65cc3be46570354f7288e37f7ef"),
    "pacs/manuals-ul-41/hp41-ul-structdesign-en.pdf": ("hp41-ul-structdesign-en.pdf", "400023f8d450db3c9b50a9b8a8b2728af9810fbccfcff795861c7829def27408"),
    "pacs/manuals-ul-41/hp41-ul-surveying-en.pdf": ("hp41-ul-surveying-en.pdf", "006804c0c3326e6323d28d9bf115fdb1aa8e71b2cef96ba1d219ebcc48e70ee8"),
    "pacs/manuals-ul-41/hp41-ul-taxes1979-en.pdf": ("hp41-ul-taxes1979-en.pdf", "8ecd000003c206677b52d25d771a847b447e5e79ff8d143c089bc50ae554a22e"),
    "pacs/manuals-ul-41/hp41-ul-taxes1980-en.pdf": ("hp41-ul-taxes1980-en.pdf", "815934ff997aac4a028b2ff23500a0e77c2e5d52836c054ba00f791c54f3bc6e"),
    "pacs/manuals-ul-41/hp41-ul-taxes1981-en.pdf": ("hp41-ul-taxes1981-en.pdf", "bde54e452189a97ad3a5b611aa3171d50305bf8122159dbbeb7ec0240e48994d"),
    "pacs/manuals-ul-41/hp41-ul-taxes1982-en.pdf": ("hp41-ul-taxes1982-en.pdf", "3ed17a7a3b2b2a3da01ff9779fb43f744202cb8cb665971469beb0852b56f7f4"),
    "pacs/manuals-ul-41/hp41-ul-taxes1983-en.pdf": ("hp41-ul-taxes1983-en.pdf", "0a6d7a43914ad2df8bb5f1b50376acd9410cfa4f3893e988e3c42e948d2cf7d6"),
    "pacs/manuals-ul-41/hp41-ul-taxes1984-en.pdf": ("hp41-ul-taxes1984-en.pdf", "abcdc6cc22c51c7bf3e8dd3860f7afcff497dc1330aabeed9c3701c59a297051"),
    "pacs/manuals-ul-41/hp41-ul-teststat-en.pdf": ("hp41-ul-teststat-en.pdf", "ebffb16cd7c7b86f2bf561080a0362ac713e74b080846377bd33fdc9976560c0"),
    "pacs/manuals-ul-41/hp41-ul-time-en.pdf": ("hp41-ul-time-en.pdf", "a801545587ce14b870f21b0b9bab769d13a83bec0fb67d900c3fd48809948047"),
}

# HP-41 application pac manuals: their worked examples are run on the
# emulated 41 with the pac module plugged in; the Standard Applications Manual's
# listings join the Program Library. Fetched with --users-library.
HP41_PACS = {
    "pacs/manuals-hp41-pacs/hp41-pac-advantage-en.pdf": ("hp41-pac-advantage-en.pdf", "f0c7a630e413c0f79c5ad815719a3a49223437d53c5255815551a2b1fee741e5"),
    "pacs/manuals-hp41-pacs/hp41-pac-aviation-en.pdf": ("hp41-pac-aviation-en.pdf", "e0e5b70a014a0ea6ce8fb76677deb7adde18731961239bcb5ea6f9c4a0d21508"),
    "pacs/manuals-hp41-pacs/hp41-pac-circuit-en.pdf": ("hp41-pac-circuit-en.pdf", "e028e52897a96f9ba037e467f7cdd8ee96c07986a3fb21453ca150e829f37ffd"),
    "pacs/manuals-hp41-pacs/hp41-pac-clinical-en.pdf": ("hp41-pac-clinical-en.pdf", "21734b3583b8a3a8cb175978b24dee6f3e5ae23f952e251ab0ac40b4caf3dc7e"),
    "pacs/manuals-hp41-pacs/hp41-pac-financial-en.pdf": ("hp41-pac-financial-en.pdf", "c3767eb872c3010a4cb3b98a03332a27276b41faae2a4d933850faef29919df3"),
    "pacs/manuals-hp41-pacs/hp41-pac-games-en.pdf": ("hp41-pac-games-en.pdf", "635d53801f97ee3fdb076372e738e47c54b7ae225f2a9cbf48088bd3634534ed"),
    "pacs/manuals-hp41-pacs/hp41-pac-home-en.pdf": ("hp41-pac-home-en.pdf", "e43e522ca3e23ade0e3a4537eb6f4db0d63c9617073f970d3d08fc37d5fa5b2c"),
    "pacs/manuals-hp41-pacs/hp41-pac-machine-en.pdf": ("hp41-pac-machine-en.pdf", "20cbb2db0a1ab9a61bcb967f5f369079259c4cfbff0e0be5f5709e36ade703a6"),
    "pacs/manuals-hp41-pacs/hp41-pac-math-en.pdf": ("hp41-pac-math-en.pdf", "a7d527e83998e164444f83c82d56d6c0359fef9ab62c0b37f9177e4fbe813f5a"),
    "pacs/manuals-hp41-pacs/hp41-pac-navigation-en.pdf": ("hp41-pac-navigation-en.pdf", "b63af509315e8c1b4ca98b3ee25bb26efc24cb74734fb255fa41500275786c9f"),
    "pacs/manuals-hp41-pacs/hp41-pac-petroleum-en.pdf": ("hp41-pac-petroleum-en.pdf", "b39fee029e65d295d505e9fb20bb7fd594b438b405d29047f3670d147344fae1"),
    "pacs/manuals-hp41-pacs/hp41-pac-realestate-en.pdf": ("hp41-pac-realestate-en.pdf", "a11562a62c5995fb39f0ac2d4411fa7672212cfc82288a8dce20d18b6d1fa9d9"),
    "pacs/manuals-hp41-pacs/hp41-pac-securities-en.pdf": ("hp41-pac-securities-en.pdf", "79398272e8299f92892b612ebfed5e897ec97a9b5b39ac4f81bd9631045c0bc5"),
    "pacs/manuals-hp41-pacs/hp41-pac-stat-en.pdf": ("hp41-pac-stat-en.pdf", "5fa33dc0c91b9aff41314438700fc8e558844b0e01a7f4e5ae55ff148122b60c"),
    "pacs/manuals-hp41-pacs/hp41-pac-stress-en.pdf": ("hp41-pac-stress-en.pdf", "3c9034226047c0609740509d118f2f8cb0f709cf88e92b8a9fec89cdde680fc7"),
    "pacs/manuals-hp41-pacs/hp41-pac-structural-en.pdf": ("hp41-pac-structural-en.pdf", "994bd0910c038d673d222e51d9c7e564b8694cfa2975ec6f80af6cab6e4b140b"),
    "pacs/manuals-hp41-pacs/hp41-pac-surveying-en.pdf": ("hp41-pac-surveying-en.pdf", "0810fa40200848352dacdf104b8d4f48a074fba5b6567274da321bf1b7527633"),
    "pacs/manuals-hp41-pacs/hp41-pac-thermal-en.pdf": ("hp41-pac-thermal-en.pdf", "d3ca89dd63ff5fa8bc57511d722802e8581dc24b0518e96dea2db09d4608750d"),
    "pacs/manuals-hp41-pacs/hp41-standard-en.pdf": ("hp41-standard-en.pdf", "5d6762ce5f4d6bcf00149ca35ac864de727aba30bbeb7bc10ae7eed649c5e10e"),
}

# Manuals with no public URL: verified when present, never downloaded.
# HP-11C/12C/15C/16C books for the Program Library (157): the literature site at hpcalc.org, fetched with --voyager.
# The scans are the community ones (11C, 12C); the 15c and 16c are HP's own Collector's Edition PDFs.
VOYAGER = {
    "pacs/manuals-voyager/hp11c-sh-en.pdf": ("hp11c-sh-en.pdf", "5d875a5cc97e436b30da804822d3304aa874d931a4859964560fcd882c15d4f0"),
    "pacs/manuals-voyager/hp12c-sh-en.pdf": ("hp12c-sh-en.pdf", "9a3ea0da3c3c34c395b595da5918ee6c44df6b59021b087a709ce3665aa61cca"),
    "pacs/manuals-voyager/hp12c-realestate-en.pdf": ("hp12c-realestate-en.pdf", "464e7448b2197bb041b397ff0153fc02b513d93ac26399f3e2ab4b228c09a4c4"),
    "pacs/manuals-voyager/hp12c-leasing-en.pdf": ("hp12c-leasing-en.pdf", "bd5447cec27e6edab55d4ad8f6e87b50ad474fc1d124e869343c8ad6114e3cf4"),
    "pacs/manuals-voyager/hp15c-ce-afh-en.pdf": ("https://literature.hpcalc.org/official/hp15c-ce-afh-en.pdf", "96df8b77bbabba32155dde224c4a5fc44eefd8e7967d391ce6edf880db874efc"),
    "pacs/manuals-voyager/hp16c-ce-oh-en.pdf": ("https://literature.hpcalc.org/official/hp16c-ce-oh-en.pdf", "51d32ee22863d07c80c21ad8b7599287baf4822ca9f6be5138d5b85fb1ad0780"),
}

# The HP-95C Applications and HP-55 Mathematics/Statistics books for the Program
# Library (225/226): the literature site at hpcalc.org, fetched with --libraries.
# Community scans (the 95C book's listings print the printer's mnemonics; the
# 55 books' listings print the calculator's own display codes).
LIBRARIES = {
    "pacs/manuals-95c/hp95c-apps-en.pdf": ("https://literature.hpcalc.org/community/hp95c-apps-en.pdf",
                                           "0af18ff0f8a514932609506809aa10529b33d579faef71c4a774aa3babad553f"),
    "pacs/manuals-hp55/hp55-math-en.pdf": ("https://literature.hpcalc.org/community/hp55-math-en.pdf",
                                           "2aca00a6c4f8ad97c154844a985ce1e94e5aa97c345a24a31b3ea1e2ac66d3c8"),
    "pacs/manuals-hp55/hp55-stat-en.pdf": ("https://literature.hpcalc.org/community/hp55-stat-en.pdf",
                                           "305811761fbfb47e6007a12c9d1c5d50a80c7426720306dbe7de9f18161b6f7c"),
}
PRIVATE = {
    # HP-41 Applied Statistics I in English (00041-90246): Eric Rechlin's own scan, sent
    # 2026-11-16 to replace the members-only hp41.org copy (authorised; the public
    # literature.hpcalc.org copy is the French edition, 00041-90166).
    "pacs/manuals-ul-41/hp41-applied-statistics-1-en-eric.pdf": ("not public; ask the maintainers for it", "34976aa6074cbbc0be54370c182b6bb95819555e00906507f94a6cc535f1f0f5"),
}


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as f:
        for block in iter(lambda: f.read(1 << 16), b""):
            digest.update(block)
    return digest.hexdigest()


def main() -> int:
    failed = 0
    wanted = dict(FILES)
    if "--voyager" in sys.argv[1:]:
        wanted.update(VOYAGER)
    if "--libraries" in sys.argv[1:]:
        wanted.update(LIBRARIES)
    if "--users-library" in sys.argv[1:]:
        wanted.update(USERS_LIBRARY)
        wanted.update(HP41_PACS)
        for local, (where, expected) in sorted(PRIVATE.items()):
            target = ROOT / local
            if not target.is_file():
                print(f"MISSING {local}: {where}")
                failed += 1
            elif sha256(target) != expected:
                print(f"FAILED {local}: checksum mismatch (existing file preserved)")
                failed += 1
            else:
                print(f"verified {local}")
    for local, (remote, expected) in sorted(wanted.items()):
        target = ROOT / local
        if target.is_file():
            if sha256(target) == expected:
                print(f"verified {local}")
            else:
                print(f"FAILED {local}: checksum mismatch (existing file preserved)")
                failed += 1
            continue
        url = remote if remote.startswith("https://") else "https://literature.hpcalc.org/community/" + remote
        target.parent.mkdir(parents=True, exist_ok=True)
        import tempfile
        temporary = None
        try:
            with tempfile.NamedTemporaryFile(dir=target.parent, delete=False) as f:
                temporary = Path(f.name)
            urllib.request.urlretrieve(url, temporary)
            if sha256(temporary) != expected:
                raise ValueError("checksum mismatch")
            temporary.replace(target)
            print(f"verified {local}")
        except Exception as ex:
            print(f"FAILED {local}: {ex}")
            failed += 1
        finally:
            if temporary is not None:
                temporary.unlink(missing_ok=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
