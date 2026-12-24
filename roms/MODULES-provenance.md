# HP-41 modules

These are the modules the HP-41 Modules window offers: HP's modules first,
then the third-party modules. Each file is unchanged from its source. Its
embedded notices remain intact, and it is not relicensed by Nonpareil+.

## HP modules

The HP modules are copied unchanged from the MOD directory of V41R9O-Source.zip
(https://hp.giesselink.com/V41/V41R9O-Source.zip, SHA-256
`36cf4d72a7a45102497528c70e1191b1423d571945839cff5e8abd840abb8f2a`), except
82143a.mod, which comes from Eric Smith's Nonpareil. They retain their embedded
Hewlett-Packard copyright and warranty notices. Redistribution of the memory,
extended functions and time module ROMs is authorized by the rights holders.
The Modules window identifies each module by the PartNumber field of its MOD
header.

| File | Part | Module | SHA-256 |
| --- | --- | --- | --- |
| CARD-RDR.MOD | 82104A | Card Reader | `24dc77383994f2e1cced78f699c3f46ebc33fb4a71772bae2abbcbcb7b20daff` |
| MEM.MOD | 82106A | Memory Module | `d63d6eee0667ba8de11e35ea2507bc1b852918690ec26a804f28d222727e933e` |
| 82143a.mod | 82143A | Printer | `5ca75ec77a4fe2497c176a38c28dd991c3fa36b7bb70c11d505230723015e35e` |
| WAND.MOD | 82153A | Barcode Wand | `142b56d5d3426a004bfc21c3512c3f0495668818de08d78798a34f9ab79d6aaa` |
| HPIL.MOD | 82160A | HP-IL Module | `bc8b4d10c323709ebbeb5ff0bcce6e45c4e6ad7893e115509793d201cc4044c7` |
| QUADMEM.MOD | 82170A | Quad Memory Module | `809d1220e7b3ab960762462b8ef7e58058a9374039fc38adf69366639dffb471` |
| EXT-FUNS.MOD | 82180A | Extended Functions/Memory Module | `af35b78af3918c2dab031a05866f9ea1536708ddb67536ce62315668aafef135` |
| EXT-MEM.MOD | 82181A | Extended Memory Module | `3653603a71b8f1d14b9038ee88d18b9be23f1b7b3848a4113fd27b954ef30b56` |
| TIME.MOD | 82182A | Time Module | `fb05def52a3e042a74d786ab2f3ed4c1edbaa343b7329108853e25ae92a545df` |
| PLOTTER.MOD | 82184A | Plotter Module | `fe8162c28e3b295622765d6c7bc6bc29d71139f30d35d405254937690204b47c` |
| IR-PRINT.MOD | 82242A | Infrared Printer Module | `354b7a51f4c635eae15da1869e8abe24444b5089d271e0e668f3f7f5d9ac8f85` |

## HP application pacs

The 18 HP-41 application pacs and the Standard Applications Pac are copied
unchanged from the same MOD directory of V41R9O-Source.zip, but for the Math
Pac: MATH.MOD is revision 1D, converted to a MOD file by tools/hp41_rom2mod.py
from MATH-1D.ROM of systemyde's 41CL ROM images (see "Third-party modules"),
with V41's header but the revision (V41 has 1C). The modules are
publicly distributed with V41. Part numbers and revisions are the MOD headers'.
The Math Pac's header gives 5061-5261, a ROM number, not an 00041-150xx pac
number.

| File | Part | Title (MOD header) | SHA-256 |
| --- | --- | --- | --- |
| ADVANTAGE.MOD | 00041-15055 | Advantage Pac (rev. B) | `c494564ab816fdaeefab3adb3b1fa74f2253b678f9e8272589163e7afe0e0763` |
| AVIATION.MOD | 00041-15018 | Aviation Pac (rev. A) | `be831affbd71e98f0b9e33be610ee8e6343b845af4707283bf80d4775acf32c3` |
| CIRCUIT.MOD | 00041-15006 | Circuit Analysis Pac (rev. A) | `299820ce71a9fb5023aaf7821080813468569b6680ee150634070407c84a4d05` |
| CLINICAL.MOD | 00041-15024 | Clinical Lab & Nuclear Medicine Pac (rev. A) | `9c1b29a08d52a31c80e05b2af5ab7c8ef13c216d6aa747b3c8be5114faa45868` |
| FINANCE.MOD | 00041-15004 | Financial Decisions Pac (rev. B) | `ea7c35cddbdb98bc936eee738ed5655900479ea623909cb14eada8a2c49ad325` |
| GAMES.MOD | 00041-15022 | Games Pac (rev. A) | `ae5d14fb877c14323b3ae5c5175876acac499863c7073cc47d85648ec5e63ebc` |
| HOME-MGT.MOD | 00041-15023 | Home Management Pac (rev. A) | `d8f0efb44f8e5d93bda98237df8ba923e36fbbd1a57399d6f1fec75744972b1c` |
| MACHINE.MOD | 00041-15020 | Machine Design Pac (rev. A) | `73ca5a95fdab70833e833e26dd94502fa1f0d0ad23eced87af837d8b4410a0cd` |
| MATH.MOD | 5061-5261 | Math Pac (rev. D) | `48a0795a771c883e2a3423180d05138fdd58e7aea7adc358e4b40adf1084b03c` |
| NAVIGATION.MOD | 00041-15017 | Navigation Pac (rev. B) | `b4ab586f816eeced4fc249ce2ccea78014c0d5cdb71208741abd57bacb15f4c9` |
| PETROLEUM.MOD | 00041-15039 | Petroleum Fluids Pac (rev. A) | `1085b408612d341f7facb02005aa53658dca8a041e5b5e4e16ccd549df6e2283` |
| REAL-ESTATE.MOD | 00041-15016 | Real Estate Pac (rev. A) | `bc87e06eb09dad8b9db0b5bba51cb1e4efa7392edaa608d7e94238ce3e15683c` |
| SECURITIES.MOD | 00041-15026 | Securities Pac (rev. A) | `be771d026bb8e1e5394347f1e112074cb188e8c41bb9b5f624880fb91cca3219` |
| STANDARD.MOD | 00041-15001 | Standard Applications Pac (rev. C) | `82692a8df8eb20f08403a7b421a34b871bf9a92a479d49c6d44501ca019863f2` |
| STAT.MOD | 00041-15002 | Stat Pac (rev. B) | `086cb69834beac663cc994aa2fe327c4214eb6a8666917e812f7c1a8b59c860c` |
| STRESS.MOD | 00041-15027 | Stress Analysis Pac (rev. A) | `3f6e34bff04f71d60175d29ca0e403309af27259f10a897b99e158f5e1343549` |
| STRUCTURAL.MOD | 00041-15021 | Structural Analysis Pac (rev. BA) | `fdef030d81c5fe396c6ff3b3e62fb1ea6ec64bf13f4b666cfcd2d6380b30bc24` |
| SURVEY.MOD | 00041-15005 | Surveying Pac (rev. B) | `3af8b99b0997cc2e819abcbbba39a6e39994bf34d0f31883d33e6aef5171f68c` |
| THERMAL.MOD | 00041-15019 | Thermal & Transport Science Pac (rev. A) | `abdbc94b85ddedbea9d644d2616aacd40b8d0767a1f10342527ad93c0a8ded7b` |

## Third-party modules

Most third-party modules come from hp41.org's module library
(http://www.hp41.org/LibView.cfm?Command=List&CategoryID=75), each file
unchanged but for DISASM4E.MOD, IEC287.MOD, MORTAR.MOD and PLAY1C.MOD: the
library has them as ROM images (DISASM4E.ROM, iec287.rom, MORTAR.ROM and
PLAY1C.ROM, their SHA-256 in roms/41-modules/rom-conversions.tsv), and they
are those images converted to MOD files by tools/hp41_rom2mod.py, their ROM
words unchanged, with a header taken from hp41.org's listing of the module.

The three HEPAX memory variants are absent from the hp41.org module list.
The 8K expansion, HEP-MEM.MOD, comes directly from the V41 R9O distribution.
The HEP-2MEM.MOD and HepaxAdv.mod attachments supplied from hp41.org
match the corresponding V41 R9O distribution files byte for byte. The
browser gives each file's path in that distribution.

More modules come from systemyde's 41CL ROM images, set 261128
(https://www.systemyde.com/hp41/files.html), the ROM images the HP-41CL
loads: 174 modules converted to MOD files by tools/hp41_rom2mod.py from those
images, their ROM words unchanged (but for the HEPAX Periodic Table's, which
keep the low ten bits of each word, those the HP-41 reads: 17 words of its
images have higher bits set), and a newer revision of four bundled
modules (MATH.MOD 1D, NEXT.MOD 2C, SUDOKU.MOD 1C and TVM_1E.MOD 1G, which
keep their file names). roms/41-modules/rom-conversions.tsv gives each
module's images, in page order, and the SHA-256 of their words; a filler page
of zeros or ones, and the empty second half of a 16K image, are left out.
Their headers give the module's name, version and author. Three are HP's own,
the Automatic Start and Cassette Duplication Module, the Extended I/O Module
and the Service Module (a diagnostic ROM, fixed at page 4): they are listed
in this table, and with HP's modules in the browser.

Of the other modules in hp41.org's library, roms/41-modules/not-bundled.tsv lists those
Nonpareil+ leaves out, with the reason (most need hardware it does not
emulate: the HP-41CL board, Eramco's MLDL and RAM Storage Unit, the
ProtoCODER, EPROM programmers, the NoV modules; three hold the same ROM as a
bundled module); the HP-41 Modules Browser does not list them.

The table follows the Modules window's order. Title, version, part number,
author, copyright and license are as each file's MOD header gives them (the
author of SIM.MOD, TDS, and of FORECAST.MOD, William Finnegan Associates,
where the header gives none), and the original licensing terms apply.

| File | Displayed as | Title (MOD header) | Version | Part number | Author; copyright; license | Pages | SHA-256 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| AUTOSTRT.MOD | HP Automatic Start and Cassette Duplication Module | HP Automatic Start & Cassette Duplication Module | 1A | | Hewlett Packard; (none); (none) | 1 ROM | `68190f9395270ea8d09afce70de9d7ee5a223777c7509a325ad2b47e173cc2ac` |
| EXTIO-1A.MOD | HP Extended I/O Module | HP Extended I/O Module | 1A | | Hewlett Packard; (none); (none) | 1 ROM | `2a89b073c074f00d217ce4cef226a401377bbeba69ad6e76ae6acd41125b715e` |
| SERVICE.MOD | HP Service Module (diagnostic ROM) | HP Service Module (diagnostic ROM) |  | | Hewlett-Packard; (none); (none) | 1 ROM (fixed at page 4) | `e107fa9cb00d3f5f69447c3e42cd4dcbbb951f65e9dadf7b560b47feb14a7b7a` |
| MORTAR120.MOD | 120mm Mortar | 120mm Mortar |  | | (none); (none); (none) | 4 ROM: two pages, banks 1-2 (bank-switched) | `ce555625184de19538dd9feabd00c6fcfd89ddaa2d4147241ab23f8d9714dd40` |
| SYSDEMO.MOD | 41 SYSTEM DEMO ROM | HP41 System Demo | 4L | | hp , Sylvain Cote, and others.; 1986 HP Co.; GNU General Public License | 4 ROM | `81ea0e56a4ece26b2107ec8f36ecde5c5b3117c0820bbc9d493673b7aef0c8e3` |
| 41ENS.MOD | 41-ENS | 41-ENS |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `f75f8bda904c658f22069231740ee29c1dd859bb6f54a881432199ae35e7d10a` |
| 41Z_BS_2X2.MOD | 41Z Complex | 41Z DeLuxe BS2x2 | 44F | 2024.09.08 | Angel Martin; 2013-2024 Angel Martin; GNU General Public License | 4 ROM: two pages, banks 1-2 (bank-switched) | `199a4695ff8ae9db947306be2f5d0f12eacb70fd7c660b638080ea70b5bd99f0` |
| ABRAFRACT.MOD | Abrasive Formulations Module | Abrasive Formulations V1.1 | 1A | | Abrafrac Ltd.; (none); (none) | 2 ROM: lower and upper page of a port | `75bb7a19a51de063f8b2a13c95a683c65aee00ebffc7fa0063021c3f4bcb415d` |
| ACTION_GMS.MOD | Action Games ROM | ACTION GAMES - II | 1B | | Diverse as listed; 2016 Ángel Martin; GNU General Public License | 2 ROM: lower and upper page of a port | `337e3280cd7278f540bcd180bc3fb7bd7e17f226791eb85aa614c180416c6a96` |
| AD_ASTRA.MOD | Ad Astra | Ad Astra |  | | (none); (none); (none) | 1 ROM | `41c3954b8228de636e3659706b0eb3ea3fa42d987af03a250a8502838edecb88` |
| ADV-APP.MOD | Advantage Application | Advantage Application ROM | | | Various Grapevine Publications (compiled by Jean-François Garnier); Grapevine Publications; "Reproduced by Permission" | 1 ROM | `7c9fb3807898bd53a92d8d2335065783177cd8945f6f2fbaced0c91d04704c4a` |
| ADVTGMTH.MOD | Advantage Math ROM - Extensions to the SandMatrix, part I | Advantage Math Apps V2b | 1F | 21.01.2020 | Angel Martin; Angel Martin; GNU | 1 ROM | `4d5dd37558d903bf5255ef6a36e5241a8f6df5eef9af324ddb9364baf29fe2eb` |
| ADVT_1.MOD | Adventure Games ROM Part 1: DUNGEON | ADVENTURE_Part #1 | 2C | | Ángel Martin and others as noted; 2010 Ángel Martin; GNU General Public License | 4 ROM: a lower and an upper page, then two more in file order | `fed199fb1bb5bdc38c92a8cd67b8f7728d0e1f97f921ff07a6e9b5af8978d8ff` |
| ADVT_2.MOD | Adventure Games ROM Part 2: ADVENTURE | ADVENTURE_Part #2 | 2B | | Ángel Martin and others as noted; 2010 Ángel Martin; GNU General Public License | 4 ROM, pages in file order | `cb4f5a81eb41ad893b06fb539384ff33b3ebabda7394a5f4941255d23fc55fc6` |
| ADVENTURE.MOD | Adventure ROM | ADVENTURES | C | | Ángel Martin and others as noted; 2010 Ángel Martin; GNU General Public License | 7 ROM: a lower and an upper page, then five more in file order | `e0f51159299c5102c46ab78ccd1910847efd83f7db3026e90d1799fe402ca612` |
| AECROM.MOD | AECROM | AECROM Module | | | Redshift Software; Redshift Software; GNU General Public License | 2 ROM | `757f0a84586a0183ad3c17d2e0248cb0815c0c07b997a8e478856c300ddac936` |
| AECROM-II.mod | AECROM-II | AECROM-II Module | | | Redshift Software; Redshift Software; GNU General Public License | 2 ROM: lower and upper page of a port | `3eb4057d3d2a4f4a47f2de2df25bc82bc9294147a15ecf2f5d4652bfbbfa056d` |
| AFDC1.MOD | AFDC1 (Morzen System ROM) | AFDC1 (Morzen System ROM) |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `a1859f5b78ce32ad363313b48a3dd020dad4d26e84f9ea889f35e98b6949dc61` |
| AFDC2.MOD | AFDC2 | AFDC2 |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `27ded6cf7481a37bdba0b5e8ec988ce105528741c4a4150f1e8a0bc29223c3e3` |
| FOR_FEE.MOD | AirCon Loads & Water Well Strata | AirCon Loads & Water Well Strata |  | | (none); (none); (none) | 1 ROM | `ebaa6bafe0f5620dcde2254e20a4d8ba0cd63b0250f917bbbb3fcc53aaa497b4` |
| ALGEBRA.MOD | Algebra | Algebra Module | C | | Angel Martin and others as noted; 2003-2011 Angel Martin; GNU General Public License | 2 ROM: lower and upper page of a port | `9b90ff76300e17bc0cd60e475d7e2b3702d4d5e9f5cc64c6e468c04e6a9cea0c` |
| ALPHA44.MOD | Alpha #4 | ALPHA 44 - 2x FATs | C | | Angel Martin and others as noted; 2012 Angel Martin; GNU General Public License | 1 ROM | `44fcb9f3b36fdf4aa9c17a9de3552812ee7ad6a8a8f3c94a45e4921e5918ff24` |
| ALPHA.MOD | Alpha ROM | ALPHA ROM | | | Ángel Martin and others as noted; 2007 Ángel Martin; GNU General Public License | 1 ROM | `93affbd56aae902cc8133e006bd3ce802aefdefcc2517d5d15e7897bd1aef083` |
| AMASTRO.mod | AMASTRO ROM | AMASTRO.ROM | 1A | | Geir Isene; Geir Isene; GNU Public License version 2 | 1 ROM | `db8995588d9ac3211035090a8e6bc218ece5a5d4f187422a5cbb5d0b7f11aa2f` |
| OSX_BS4X-P6.MOD | AMC_OS/X BS4 Module (Port 6) | AMC OS/X Module - p6 - BS4 | R51 | 26.04.2021 | W&W and others as noted; 2010-2020 'Angel Martin; GNU General Public License | 4 ROM: one page, banks 1-4 (bank-switched) | `5bba449523732ffaa27eeb67140b9509347423d4a52473f6800fe967d5b39ce1` |
| OSX_BS4X-P7.MOD | AMC_OS/X BS4 Module (Port 7) | AMC OS/X Module - 4P7 -BS4 | R51 | 26.04.2021 | W&W and others as noted; 2010-2020 'Angel Martin; GNU General Public License | 4 ROM: one page, banks 1-4 (bank-switched) | `1d9a758777091494f86bfe1e1da08b87096073ffa7d0031c5ee10e9bb0b54a18` |
| ANCHORAGE.mod | Anchorage Module | ANCHORAGE | 1A | | Jean-Marc Baillard; 2019 Jean-Marc Baillard; GNU | 1 ROM | `d9b5dae054c0173ff2390fa2b34ab7e0707190ba3d8cf5786e265689dd301515` |
| ANGELZ.MOD | Angel's ZEPROM | Angel's ZEPROM |  | | Ángel Martin; (none); (none) | 2 ROM: lower and upper page of a port | `f64a87c191bf331ce9b94b79d4f645387687f30d620ab9be09ea11bf4f859d21` |
| GOSMANN.MOD | Anwenderhandbuch HP-41C/CV | Anwenderhandbuch HP-41C/CV |  | | Karl-Heinz Gosmann; (none); (none) | 1 ROM | `a9eaf9f9ba99a1a390b91bf83876871d30cf90ac141240fb9230041b42775021` |
| HP41AOS.MOD | AOS ROM | hp-41 AOS 1B | 1B | 2022.12.19 | Diverse Authors; (none); GNU General Public License | 1 ROM | `eda19c761b3688e8ca9359f48a577e1770dd5e6d0b6ad6e960fe770a4501dfcb` |
| AP550-2.MOD | AP550-A2 Targeting | AP550-A2 Targeting |  | | (none); (none); (none) | 1 ROM | `e6aa64fbb0b4081cc553e434e7595e7e45bf2b537a1c781e50fdc0f97e8b59c9` |
| AP550-3.MOD | AP550-A3 Targeting | AP550-A3 Targeting |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `6d56866a242c21f47b16a8e496b8169961e25490a2477f0cba65d4db76f2c81a` |
| SERIES.MOD | Areas, Sums & Series ROM | Sums, Series and Areas - SSA ROM | 1B | | JM Baillard & Ángel Martin; 2016 Ángel Martin; (none) | 1 ROM | `2bbb948964e58e567c4fc35d8e881961306f6901bd53fe7819c5c74c943ce470` |
| L119.MOD | Artillery Fire Data Computer Howitzer L119 (AFDC-L119) | AFDC-L119 Artillery Fire Data Computer |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `f281b463cb275860feefdbd61efa2e74e7626a9aaf5ee0d5d8b775bdc8ec5e18` |
| ASSEMBLER3.MOD | Assembler 3 (ZEPROM) | Assembler 3 | | | (none) | 1 ROM | `42a054e833e9fac7b6de80b9f335c8b3dd9ddf1f7b2d6b4d5b3e93344b0114f1` |
| ASSEMBLER4.MOD | Assembler 4 | Assembler 4 | | | (none) | 1 ROM | `d4e76cfb4de15b62163df79362b780b8d7bc3f5c98735a66026f6f3e1185cf70` |
| ASTRO1.MOD | ASTRO*ROM | ASTRO*ROM | 1B | | Elgin, Knowles & Senne, Inc.; (none); (none) | 1 ROM | `9b3e6bb140521926f2e773c6be516788a5279740b9180255330b5226bc3f9e11` |
| ASTRO10000.mod | ASTRO-10000 | ASTRO10000 | 2A | | Jean-Marc Baillard; 2018 Jean-Marc Baillard; "GNU" | 2 ROM; the second is named "outside Page (MC)" (ID `@@-@@`) | `d99439a311ebf581713da7a6efceb6b00fa6350cf8d2db9c33334e7e67bcc016` |
| ASTRO2010.MOD | ASTRO2010 ROM | ASTRO 2010 | A | | Jean-Marc Baillard; 2010 JM Baillard; GNU General Public License | 3 ROM: a lower and an upper page, then 1 more in file order | `88e88abb805fc61a6a862d0c00ace1253dab7d4170d095fafac993a7895b4f67` |
| ASTROLOGY.MOD | Astrology | Astrology ROM | | | (none) | 1 ROM | `0f6f3ed893bd57f1b4d1841ebd304fd0b9930701a4b70a7d85a150d4b57e62b4` |
| ASTROREFR.mod | ASTROREFR Module | ASTROREFR | 1A | | Jean-Marc Baillard; 2018 Jean-Marc Baillard; GNU | 1 ROM | `baa2c7ab4bdd1350e3cfca1a52d2ddd0f6d481f270b7787ff96edbccd40aae33` |
| ASTROUI.MOD | ASTROUI ROM | ASTRO U/I | | | Geir Isene & Others; 2010 Ángel Martin; GNU General Public License | 1 ROM | `2262fdd55ef4ca42a13bd8238f5e982f3dc1ce1f48686b9b6390e1c389f73d2b` |
| AUTOFINANCE.MOD | AutoFinance Module | Auto Finance | | | (none) | 1 ROM | `2900a92a6a80834fed80907250fed6cd71c907bf8380686e96b24e64261df783` |
| APAC.MOD | Aviation PAC 1982 for P-3B/C Orion | Aviation PAC 1982 for P-3B/C Orion | | | (none); IDI; (none) | 4 ROM, pages in file order | `f25f2b16c30c68ebf1545fdc4733afd89b85086febd6f390722bd5079905cbf2` |
| BALLIST.MOD | Ballistics programs | Ballistics programs | 1A | | (none); (none); (none) | 1 ROM | `472e3e958805106c408392fb7dc9c720d8286317e512f7c3927721eeea41d6ae` |
| BBS.MOD | Banken Beratung Service | Banken Beratung Service |  | | (none); (none); (none) | 4 ROM | `8633ff7ac658e5246743267e8d83d648aecc78ff9d62d27b295f61490da68abc` |
| BASIC.MOD | Basic & Word Processor Module | Basic and Word ROM | 1B | | Per Liedberg and others; (none); GNU General Public License | 1 ROM | `8ddf6e7f71e58aa58c56925802cf15675439b4e9c5ad89e6c41831ba653e9cc7` |
| BSH.MOD | Bausparkasse Schwabisch Hall | Bausparkasse Schwabisch Hall | 1A | | Bausparkasse Schwäbisch H.; (none); (none) | 4 ROM | `d4ff8dca611cd504c562e954a1881c82ef17a5a3cdd4e33218ee66d6fa4e01df` |
| BGUG_IDC.MOD | BCMC Blood/Urine Glucose ROM | BCMC Blood/Urine Glucose ROM |  | | Better Control Medical Comp.; (none); (none) | 1 ROM | `64646b9c2312441be35c6bb58de21baff48363a2db1d1ee399f7b2cc0a91fe94` |
| ML-IDC.MOD | BCMC Insulin Diagnostic Computer ROM | BCMC Insulin Diagnostic Computer ROM |  | | Better Control Medical Comp.; (none); (none) | 2 ROM: lower and upper page of a port | `3c9cd318b3c11902a8b0787eedcc2ac84518de1249023c18cced0879a08cb737` |
| BCMW.MOD | BCMW Module | BCMW | | | (none) | 2 ROM: lower and upper page of a port | `9ecf3870e61ec35675471ebe506abf5668f8c85539bf99c0b25095d3bf8db4aa` |
| BEECHCRAFT.MOD | Beechcraft Module | Aviation ROM | | | Beechcraft; (none); (none) | 1 ROM | `484a9e49a98578f4d375077ec00d108f57b84ab8b9cd1f60cc34ca908357cf97` |
| BESSEL_8K.MOD | Bessel Functions Module | BESSEL ROM | D | | Angel Martin & JM Baillard; 2011 Angel Martin; GNU General Public License | 2 ROM: lower and upper page of a port | `4e2331f2f04a420ae9186dd54fcb9b2799dfb1e272df082aaf87e78d3a7c8672` |
| BJ1B.MOD | Blackjack | Blackjack | 1B | | (none); (none); (none) | 1 ROM | `22fe927602175b75eaaf1c652d6247540780b2af9afcd13511f75218f3e85b4b` |
| MAX2E.MOD | Blackjack MAX | Blackjack MAX | 2E | | (none); (none); (none) | 1 ROM | `607df7c69b7d15b7c3137222c9672ea8d57eab3197978987a579778e3a9baf66` |
| BLDROM.MOD | BLDROM | BLDROM | 1D | | William D. Wilder; William D. Wilder; Permission granted to post on hp41.org | 1 ROM | `3cf3b0cd63f7c9c8cdbab8d7f0a23593ff848ec992f6322c1a4a42750c0dc715` |
| YACHT.MOD | Bobby Schenk's Yacht Module | Bobby Schenk's Yacht Module |  | | Delius Klasing Verlag; (none); (none) | 2 ROM: lower and upper page of a port | `3cf5560186b88a7d21adef69df6e29904cfe43153b66cbf5427dcc8c7a9a1c8c` |
| BOEING-B52.MOD | Boeing-B52 Module | Boeing B52 ROM | | | (none) | 2 ROM | `75543bfc8cfea6d5aff3fcd7c696ada522bcec4b07e17fb0f37238c982df94a6` |
| boost.mod | Boost41 | Boost | 0B | | Håkan Thörngren; Håkan Thörngren; MIT | 2 ROM: one page, banks 1-2 (bank-switched) | `8b5bb08e12e413309b283f77d150f2a1c5c4d57ea6622f721fc02b8f5db84acb` |
| BUDER1.MOD | Buderus Heating Design I | Buderus Heating Design I |  | | MW Software; (none); (none) | 2 ROM: lower and upper page of a port | `d980ccc5d04e5e8f0c3c6bde8e74938337618014ddc1b0f6e3f52204f642c7d9` |
| BUDER2.MOD | Buderus Heating Design II | Buderus Heating Design II |  | | MW Software; (none); (none) | 2 ROM: lower and upper page of a port | `0494745c546854b71361171b83fd209ce99b99f4d98af7f3fac1624bf63088ed` |
| BUDER3.MOD | Buderus Heating Design III | Buderus Heating Design III |  | | MW Software; (none); (none) | 1 ROM | `37e8314f70b46df2748e7b5e0df4461a853f7717b653686d8123209e41191f2a` |
| KACHELN.MOD | Buderus Kachelufen | Buderus Kachelufen |  | | MW Software; (none); (none) | 2 ROM: lower and upper page of a port | `f31bcfef93ee6632195d96bbee1b30e4233b169e23888f04b565cca6643a99d9` |
| BUFFER.MOD | Bufferland ROM | BUFFER ROM | | | Ángel Martin and others as noted; 20Q0 Ángel Martin; GNU General Public License | 1 ROM | `15924ade535972cbd06bf8b3c063015a0e3404c76235670b39a8158537ac23a0` |
| BVS-1.MOD | Business Valuation | Business Valuation |  | | Pictorial RomPower; (none); (none) | 1 ROM | `aad2d3a5c5b7f4092b1c1398aeaade0133aee613921777820b42e6fe5dba0eb7` |
| C141B.MOD | C141B-FSC | C141B-FSC |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `c458a2e0d64b68b14a067013dbf6ed2a670319d6cdb71b76d3893094597559bf` |
| CAB41.MOD | CAB41 Module | CAB41 | | | Carl Schenck AG; (none); (none) | 2 ROM: lower and upper page of a port | `7c3daf865180af912d2f0b5a0f4a449d3c58f1283fb7fa7872b5156279b05f5c` |
| DST12.MOD | CalTrans Survey | CalTrans Survey | 1V | | (none); (none); (none) | 3 ROM | `1c15ed98a0ebbecdeb0c1388f1ba0830ced3937ae1eadd89e820b7548dde0396` |
| CMA-1.MOD | Capital Management | Capital Management |  | | Pictorial RomPower; (none); (none) | 1 ROM | `56b9c88949efe33767e3471dd7b221cc44f4ff82c5f9054dc020a902255e35d9` |
| CIPW.MOD | Cation Norm | Cation Norm |  | | (none); (none); (none) | 1 ROM | `5d60146bc539ce9006119eef0c1415125a11c891353082db74d120bdcfa258df` |
| CCD.MOD | CCD | CCD Module | B | | W&W Software Products GmbH; W&W Software Products GmbH; GNU General Public License | 2 ROM | `09af4ee3ebd2fb086d75397794f33af2d31f9902db4f01b21fc6562c20580a6a` |
| CCDADV.MOD | CCD Advanced Pac | Advanced CCD Pack | | | Ángel Martin and Others as noted; 1984 Ángel Martin; (none) | 1 ROM | `9f3946d3559ff1522fad64ab5cab9f39a2abc7ff8d2534d42db1e19ce9140796` |
| CCDAPPS.MOD | CCD Manual examples | CCD Manual examples |  | | (none); (none); (none) | 1 ROM | `9a8f29e2dbc00f6a73a4264d812631d0e6fe35034cf1eb01523f313ad28d86eb` |
| CCD-OSX.MOD | CCD OS/X | CCD OS/X Module | D | | W&W Software Products GmbH; W&W Software Products GmbH; GNU General Public License | 1 ROM | `fa7ff1dbdf61d3de803c3d1307df25d18e20822c0924e43cc602ac301390967c` |
| CHAOS.MOD | Chaos ROM | CHAOS 101 | 1B | 2022.09.15 | A. Martin, JM Baillard & Others; 2020 Angel Martin; GNU General Public License | 1 ROM | `194534ad1f5c2b9ead6d6a9caf07dd5a3459e13fddca0c70e56713a47fe73265` |
| CHEMIST2.MOD | Chemistry-2 | Chemistry-2 |  | | (none); (none); (none) | 1 ROM | `5cf331b56d6da3e0811a7cb1f8c94e6e23b81bf9dc23ffb0f0e60536e1a97ccc` |
| CHESS.MOD | Chess | hp41 Chess Module V3 | V3+ | 27.01.2020 | Claude Roeltgen, V. Albillo & Others; 2010 Angel Martin; GNU General Public License | 2 ROM: lower and upper page of a port | `1d9daee5d21300bc2194153b1202325bcea905f88182d39880d0b921da50529c` |
| CIVUSER.MOD | CIVUSER Module | Civil Engineering Solutions Book | 1B | | Hewlett-Packard & Grapevine; 2014 Ángel Martin; (none) | 2 ROM: lower and upper page of a port | `6101c70c26267677cb80dbd648d6f07d53fd0da379b126077d872ff4a1c5e07b` |
| CMT-200.MOD | CMT-200 ROM | CMT-200 Data Acquisition and Control System | 1A | | Corvallis MicroTechnology, Inc.; (none); (none) | 1 ROM | `1d26f8da03090b94020f4b987130f76cea76a2c84d1cacbd010a6a0953e0a5ba` |
| CMT-300.MOD | CMT-300 ROM | CMT-300 | | | Corvallis MicroTechnology, Inc.; (none); (none) | 2 ROM: lower and upper page of a port | `f9fa12967073e965777ae3c525711258c1e4a729551ca93db4e6c1762c3c491b` |
| COCKTAIL41.mod | COCKTAIL41 | COCKTAIL41 | 2A | | Jean-Marc Baillard; 2022 Jean-Marc Baillard; GNU | 2 ROM | `500d9019ddde5fb1f3e08c663e22d90ba2b8486854f0f5bfa829137c5fa7bab7` |
| CPXMTRX.MOD | Complex Matrix ROM | Complex Matrix ROM | 1G | 01.11.2020 | Angel Martin; Angel Martin; GNU | 1 ROM | `de1fdf24b186461e23dfb363ddecd1453d9ed955ab68d2b46f1f9897fecbc4cf` |
| 4WINS.MOD | Connect Four Game | Connect Four Game |  | | (none); (none); (none) | 1 ROM | `9955a52e900849dac2361dce2f69d1d0018c2a70cdaad1d6c3fbb4d9c752603b` |
| CONTOUR.MOD | Contour | Contour |  | | (none); (none); (none) | 1 ROM | `9ea944c8dda281289b1b152e50e5effca322ab0225e8ce1285f2478b50977e9e` |
| REGULA.MOD | Control Systems (from German book) | Control Systems (from German book) | 1D 2D | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `2430f947ee0f0deaa66b825dfa6b4b83b6cc3d95e22e89cadeadaddc25bfbd6f` |
| COUNTRIES.MOD | Countries ROM | Country Capitals ROM | 1B | | Ángel Martin; 2015 Ángel Martin; (none) | 1 ROM | `1c1793d7fb7b8f9a69e01f155c1c57bbb80f0ac5b660afcd2e81eca0f3bacd21` |
| CRYPTO41.MOD | CRYPTO41 Module | Cryptography ROM | 1D | | Ángel Martin and Others; 2015 Ángel Martin; (none) | 1 ROM | `8c8a6996ce6c2f523430acaac8ca22da7996ef4fdeb316337acb7bbafd6c5c4b` |
| CURVEFIT.MOD | Curve Fitting Module | Curve Fitting Module | 2F | | Angel Martin and others as noted; 2010 Angel Martin; GNU General Public License | 2 ROM: lower and upper page of a port | `d9d8a00bf8977f6d40cb76392ee60a9e96475b50ce9245790cafdf5aeaf7256b` |
| CVPAK.MOD | Cv-PAK Module | CV-PAK | | | Michael G. Hadaway; Michael G. Hadaway; ALL RIGHTS RESERVED | 2 ROM | `6cea0e7eeab22c235ae527900c3d549144a83459d797da9286bb4924d1341898` |
| CVLENG.MOD | CVLENG Module | Civil Engineering Solutions Book | 1B | | Hewlett-Packard & Grapevine; 2014 Ángel Martin; (none) | 1 ROM | `42e722351134b15f50aa77e0b314daa2edb6ccbf30699bb903f225ccfb6a0792` |
| DAVID.MOD | David Assembler | David Assembler | 2C | 84081B | David A. van Leeuwen; 1984-2003 David A. van Leeuwen; GNU General Public License | 2 ROM (the second, "Labels", holds label data) | `8833f6839f0ff55a81b2f2064187bc18c37d6a06304734b0b306f93b0b81c9e3` |
| DURPRG14.MOD | Dekra Umfall Rechner - Accident Forensics 1-4 | Dekra Umfall Rechner - Accident Forensics 1-4 |  | | (none); (none); (none) | 4 ROM | `9f13f2e117a5143204dededa5e69fd63b876516d3a711786948d919e79dbe79e` |
| DURPRG57.MOD | Dekra Umfall Rechner - Accident Forensics 5-7 | Dekra Umfall Rechner - Accident Forensics 5-7 |  | | (none); (none); (none) | 3 ROM | `3dc76025aca556b2b1ae3cb81fd261bb21567c79eca4f63a3ef9154e75ad1b81` |
| KRAUS.MOD | Der HP-41 C/CV in Handwerk und Industrie | Der HP-41 C/CV in Handwerk und Industrie |  | | Karlheinz Kraus; (none); (none) | 2 ROM: lower and upper page of a port | `43903f6e9cd0d282194ff72b8ff4ef5198cebe0cdae7bac6a7787944d54feabc` |
| DERIVE41.mod | DERIVE41 | DERIVE41 | 2A | | Jean-Marc Baillard; 2018 Jean-Marc Baillard; GNU | 1 ROM | `2ba29b2b488ebb563c0732b6c74f3507e6dcab646bdbf466f877143430df552e` |
| DERIVE41+.mod | DERIVE41+ | DERIVE41+ | 2A | | Jean-Marc Baillard; 2018 Jean-Marc Baillard; GNU | 2 ROM | `c35aa1da77cfada4432adae9b95a04853af7a1d7e67630ac7cd9cc87b04a9de0` |
| DERIVITGR.mod | DERIVITGR module | DERIVITGR | 2A | | Jean-Marc Baillard; 2018 Jean-Marc Baillard; GNU | 2 ROM | `a818edebe788a4d2fda60b08614e68ef2737735d0c419efd3cd98a729bdc9d3f` |
| DIAMOND.MOD | Diamond Module | Diamond ROM | | | (none) | 1 ROM | `ad30c0e04a924fd5d21de3c8649f941e3c1a9177d5173ad5ac6e5aa8c4204c7d` |
| DIFFEQTN.MOD | Differential Equations ROM | Differential Equations | 1B | | J-M Baillard; 2012 JM Baillard; GNU General Public License | 2 ROM: lower and upper page of a port | `2a0a9998156f3eff5e48f44d00ce710ed33b076312136641b52fa8b8289f16a0` |
| DIFFGEO1.mod | DIFFGEO1 Module | DIFFGEO1 | 2A | | Jean-Marc Baillard; 2016 Jean-Marc Baillard; GNU | 1 ROM | `90ab2c3bb60ad93f39009693025c0eb41bd27ecd150e7010032883a7bce013b5` |
| DIFFGEO2.mod | DIFFGEO2 Module | DIFFGEO2 | 2A | | Jean-Marc Baillard; 2016 Jean-Marc Baillard; GNU | 1 ROM | `11359c66d7133bd39cd4cf5018d344700fbbdf690c9929df8911f3283faa573f` |
| DIFFGEOM.mod | DIFFGEOM Module | DIFFGEOM | 2A | | Jean-Marc Baillard; 2016 Jean-Marc Baillard; GNU | 1 ROM | `bbfdef80e63bef717c9ebfdbf6e8fd35c8602841f70d1c653e9a281df1ddc53a` |
| DIGITPAC.MOD | DIGITPAC ROM | Digital PAC | | | Ángel Martin and others as noted; 20Q0 Ángel Martin; GNU General Public License | 1 ROM | `3361bef9a16a0acac2acca67bc1e764376700e4ac835f078ef4bcad5e941c3bd` |
| DISASM4E.MOD | DISASM | DISASM 4E | 4E | | William Doug Wilder; (none); (none) | 1 ROM | `b969e212272aeb603d8018ea042693eb1206bfc0a86d356b61f2d9a5914e223e` |
| DIST7.MOD | District 7 Survey | District 7 Survey |  | | (none); (none); (none) | 4 ROM | `3e5e88d64b099025d3bd7fad93505848692c9b288a9b029ac9193bb47cbf8c44` |
| PAPERS2.MOD | Diverse Engineering Papers | Diverse Engineering Papers |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `bf4e6459c67d1a24a0c5dad25094c3148b439e4fb362989ebb4ce6f1b9f0f549` |
| DIVINATION.mod | DIVINATION Module | DIVINATION | 1A | | Jean-Marc Baillard; 2018 Jean-Marc Baillard; GNU | 1 ROM | `7ec3d8b744ac621b7e8cfa5829e58ffb13523493e21a9369f341e910cad87afe` |
| DIVER.MOD | Diving | Diving | 1A | | (none); (none); (none) | 1 ROM | `e9ae181ed370ed06bb45e4ee5e2d5c526de6b6e7317d024fe7285ca018fce500` |
| DRP16K.MOD | Drilling Rig Platform | Drilling Rig Platform |  | | (none); (none); (none) | 4 ROM | `8a59330a0eb132324ec448a04fd54ad06d174e2eaf27cdd16809db70e4945305` |
| DSTAT.mod | DSTAT ROM | DSTAT.ROM | 1B | | Geir Isene; Geir Isene; GNU Public License version 2 | 1 ROM | `c9b8368ebb187a68627cf5b1f4036933715f3fdf8ab278fd40e2962a944b9136` |
| DBLDOWN.MOD | Dual Numbers Applications | Dual Numbers Applications |  | | (none); (none); (none) | 1 ROM | `00dbd02c0860f46fe5c5d40a4940ae5788ce491a82bbfdebb6d6f71bddf5bfcb` |
| DUAL_APP.MOD | Dual Stack Applications | Dual Stack Applications |  | | (none); (none); (none) | 1 ROM | `8ae39d53cf4615e61fd022205434b0fc50e46d8f7f3b08bf242be867f6085a40` |
| DYERKA.MOD | Dyerka Module | Test ROM 1 | | | (none) | 1 ROM | `cdec484fcd0f19425313e084e72ce7e0264e6ad9ce6ee7d4eb072aa223ca796c` |
| E-6A.MOD | E-6A W&B | E-6A W&B |  | | (none); (none); (none) | 4 ROM | `ef574ad54d98f306c1b90faa2597c0bb80effcbe10811c40a89e2ab36240f244` |
| FILTERS.MOD | EE Filters Module | OpAMP & Filters Module | 1B | 14.02.2020 | S. Vorkoetter, T. Mickelson & others; 2015-2020 Ángel Martin; (none) | 2 ROM: lower and upper page of a port | `9f59885de4ac1768f74436e552fe0604237f7b36e335200e054f8047700f02b2` |
| ELLIPSOID.mod | Ellipsoid Module | ELLIPSOID | 1A | | Jean-Marc Baillard; Jean-Marc Baillard 2017; GNU | 1 ROM | `19f948b37cc0563524683eab5811344ce337738d30aafc1bd6b51e5822049ab8` |
| ELLIPSREF.mod | Ellipsoidal Refraction Module | ELLIPSREF | 1A | | Jean-Marc Baillard; 2018 Jean-Marc Baillard; GNU | 1 ROM | `73965e660d03f96a599b780a7274fd7180ec2c2168de2197167ce0be0633a857` |
| ELIPAPPS.MOD | Elliptic Applications | Elliptic Integrals ROM | 1C | | JM Baillard & Ángel Martin; 2015 Ángel Martin; (none) | 1 ROM | `8c061ad8ff34f4fc3e3d84b3b869abda4183aea710a436d410dcf11c16fbc30c` |
| ELLIPTIC.MOD | Elliptic Module | Elliptic Integrals ROM | 1B | | JM Baillard & Ángel Martin; 2015 Ángel Martin; (none) | 1 ROM | `e9f575ccb798a4125807e7b0c7995412102339e0807ec4919d67c29297df0bff` |
| TINKER_AFB.MOD | EMS MOD9 | E3A FMS MOD9 | 1A | | TINKER AFB; (none); (none) | 2 ROM | `399cd337b59b9ea18b34db7a5259833c5ef5fc8e49a33519749ea38a52ac9a4c` |
| DICTIONARY_V4.MOD | English<>Spanish Dictionary Module | Dictionary Spanish<>English | 2A | | Ángel Martin; 2015 Ángel Martin; (none) | 2 ROM: lower and upper page of a port | `aa497a19beed2571fd36f320e691e6a1a4ebba46dd5057a64486addc9ed12911` |
| EPH2026DEC.mod | Ephemerides Module (EPH2026DEC) | EPH2026DEC | 1A | | (none) | 1 ROM | `3892acc68ad323d30bf14c6c1c8eb7ac501ec84e03628eae8b4e6f776fff7359` |
| EPIDEMICS.MOD | Epidemics Module | Epidemics Modeling 1B | 1B | 30.08.2020 | A. Martin, JM Baillard & Others; 2020 Angel Martin; GNU General Public License | 1 ROM | `dd9f61fae4c57fde1b33bdba9687f2ce1234163e52c89df18826278ae2ca4db5` |
| EQN_LIB.MOD | Equation Library | Equation Library |  | | (none); (none); (none) | 1 ROM | `936ebf0a97105750f9f9eb53ffdb3475198d3caef88c31b40fde01c29a53c301` |
| EVAL_EQNS.MOD | Equation Solver ROM | Eval_Eqns 3AB | 3AB | 2022.09.20 | Á. Martin, G. McClure & M. Fleming; 2017-2019 Ángel Martin; (none) | 1 ROM | `e1cda21bd561a59d0e3ad0a2b33557398d684d777e514bfb91d6474baaf9a363` |
| ETSII_3AB.MOD | ETSII Engineering Programs Collection 3A/B | ETSII 3 - Thermal & Co. | 1F | | Angel Martin and others as noted; 2010 Angel Martin; GNU General Public License | 2 ROM: lower and upper page of a port | `dbb6ba4cc6c625bf4ecd3989c5cfb5a5b4346543a68e5c70f30cb6dca4b19b78` |
| ETSII_4AB.MOD | ETSII Engineering Programs Collection 4A/B | ETSII 4 - Fluids, Work & Heat | 1D | | Angel Martin and others as noted; 2010 Angel Martin; GNU General Public License | 2 ROM: lower and upper page of a port | `4fa42b2b7a02a430f62798ab548795d2e45078adbaa8cc4003b44d18b7e5bc31` |
| ETSII_5AB.MOD | ETSII Engineering Programs Collection 5A/B | ETSII 5 - Electro | 1D | | Ángel Martin and others as noted; 2010 Ángel Martin; GNU General Public License | 2 ROM: lower and upper page of a port | `74696ad27d6ffa3cb786a3f1e5ed4bc73fed23b593c08511c1249c3af3dd325a` |
| ETSII_6.MOD | ETSII Engineering Programs Collection 6 | ETSII 6 - Control Sys & Numrc Methods | 1F | | Angel Martin and others as noted; 2010 Angel Martin; GNU General Public License | 1 ROM | `7ded6dd8364633d5e808c125fa0bf9cffda46ad258aa9cb833e43bdc7b2f25be` |
| XPLORE.MOD | Explore Games | Explore Games |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `e6ebd870fb8d962a8af87cfbb66d5e5e4896790a8018f7fde14feeb31bbb1329` |
| EXT-IL.MOD | EXT IL (Skwid Ink) | Extended IL ROM | | | Skwid Ink; 1986 Skwid Ink; (none) | 1 ROM | `3e0de61ee952d7619b2aaab05ee65e393785a151d7d0535cdb152460dfd0680f` |
| JARRET.MOD | Extended Functions / Synthetic Programming Book Routines | XF / Synthetic Programming Book Routines |  | | Keith Jarett; (none); (none) | 2 ROM: lower and upper page of a port | `263c8ca3e846927fff71e566b4afeb7d631de5e7257195419d2a9ad708d68119` |
| EXILPS.MOD | Extended IL Plus | Extended IL Plus |  | | Christoph Klug, Raymond Del Tondo; (none); (none) | 1 ROM | `75fceae91c4b26832aa191c20c6a0aa0037f7576dc138ede3b8ac160eeee524e` |
| XMASSTG.MOD | Extended Mass Storage | Extended Mass Storage |  | | (none); (none); (none) | 1 ROM | `c4a43aae9fbba0587bd2be610c1752026ffcf556014f6c2b55b24562b1cd766a` |
| FAIRFIELD.MOD | Fairfield ROM | FAIRFIELD | 1A | 82500B-A21 | Undocumented; Unknown; GNU General Public License | 2 ROM: lower and upper page of a port | `ff3c9962488bed3ed2d4ffc07134d8dc2ddabd78e73a425d8f6b36b0edf145a6` |
| FISHSTOK.MOD | Fish Stock Calculations | Fish Stock Calculations |  | | (none); (none); (none) | 1 ROM | `dc1b07af7d463a8011e387964f5d47388ab31cd11f69a67e28c687d5569f3f8e` |
| NASA.MOD | Flight and Aeronautics Papers | Flight and Aeronautics Papers |  | | (none); (none); (none) | 1 ROM | `2e674ae6c8c9a1d7914da20c25470590b28ada4ca2a8daf78202c5d8264daf4d` |
| FOCAL_ASSY.mod | Focal Assembly/Disassembly Module | FOCAl_Assembler? | 1.0 | | C. E. Close / Unknown; 41 Swap Disk; GNU | 2 ROM: lower and upper page of a port | `553e3e426f0131f9647e4b6046a0a17d368503bc0b0973e9ce0abc47d080447e` |
| FORECAST.MOD | Forecast Module 1 | FORECASTER ROM | | | William Finnegan Associates; (none); (none) | 1 ROM | `ce8a8a77b272f83ee2290a53854956e8aed77cf8274278480d3b280cc58cbc9f` |
| FCAST2.MOD | Forecast Module 2 | Forecast Module 2 |  | | William Finnegan Associates; (none); (none) | 1 ROM | `f638dbbc116728c4f999d87d0a38343e98650f423e4c9b1b0b074c37aa0f4f9a` |
| FCAST3.MOD | Forecast Module 3 | Forecast Module 3 |  | | William Finnegan Associates; (none); (none) | 1 ROM | `959731dd78ee60eab797d7b75924ec842b1fe28b4ec94c5a084386ba43aa0d95` |
| EVAL_VF.MOD | Formula Evaluation VF ROM VF++ | Formula Evaluation VF++ | 3K+ | 2022.07.28 | Greg McClure & Ángel Martin; G. McClure & A. Martin; (none) | 1 ROM | `a1cfaf219374371c1fd88240dcdb69f920a9abc36f6d665a23d45e78d8cb5fec` |
| EVAL_APPS.MOD | Formula Evaluation VF ROM VF++ Applications | Formula EvaL Applications 3H | 3H | 2022.07.27 | G. McClure & A. Martin; G. McClure & A. Martin; (none) | 1 ROM | `48ed6730e73798032c766555e9624727e1e3cb6e5a4e574c38e13c4a0eb1a190` |
| FORTH+.MOD | FORTH+ ROM | FORTH 41+ | 4X | 08.12.2020 | Serge Vaudenay; Serge Vaudenay; Reproduced by permission | 2 ROM | `9ceee56b2d190dc21e37754bd1516c03b8021010906dcc1135cfd6e63f3cd4a4` |
| FORTH.MOD | Forth-41 | FORTH 41 | | | Serge Vaudenay; Serge Vaudenay; "Reproduced by permission" | 2 ROM at fixed pages 04 and 05 | `33f957a3b59a922628fe36e07653330e56d163a0efd0905ddaaeb2767b61b407` |
| FACC.MOD | Forward Air Controller & Wind Correction (300889 FACC) | Forward Air Controller & Wind Correction |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `6b1fc720aea0a253922d52dd50d7395aa2224032ede46676f0695de884c81bbc` |
| ITGDIFF.MOD | Fractional Integration & Differentiation | Fractional Integration & Differentiation |  | | (none); (none); (none) | 1 ROM | `d4a0d95f22e7ea0a2536a89f22351d210768ec2b8e41c855d45a40b0374cd29d` |
| FRNCHADV.MOD | French Adventure | French Adventure |  | | (none); (none); (none) | 1 ROM | `e1654482744892835e805d1ef7897809a7d1334c7f043f5cfaa66f654810f2df` |
| FUNSTUFF.MOD | Fun Stuff | Fun Stuff Module | C | | Ángel Martin and others as noted; 2010 Ángel Martin; GNU General Public License | 4 ROM: a lower and an upper page, then two more in file order (16K: two ports) | `f9cd4609078e91b91a617492451c1956e1184789a96d5c017548cc8abf54fe5a` |
| GAMEZONE.MOD | Game Zone | Game Zone |  | | (none); (none); (none) | 1 ROM | `a5be1cde4db0e365cc1aba56d07103ad4b5502c6299f13c91a3007de093661d8` |
| GASPROP_p.MOD | GASPROP Module | Gas Properties LGA | FULL | | LGA; (none); GNU General Public License | 8 ROM, pages in file order | `9cf33e0beec5d0d891aafa6e3381f9d635daa51478c7f2039639fefcab2cfd62` |
| GEIR.mod | GEIR ROM GE1R | GEIR.ROM | 1 | | Geir Isene; Geir Isene; Public Domain | 1 ROM | `fc2d8b5d9fb11e00a39190bc83904df5197c5d09680f739320555be0734caf37` |
| GELENKGT.MOD | Gelenkgetriebe Konstruktion | Gelenkgetriebe Konstruktion |  | | (none); (none); (none) | 1 ROM | `466bb441a0c50b3a4402f9ac5afbf5a7ae4aec5f3b4f34a4564895226d2ed49b` |
| RAWFL.MOD | Gene's RAW files | Gene's RAW files |  | | Gene Wright; (none); (none) | 2 ROM: lower and upper page of a port | `3397232715d10de2bec3b7f02663fe9f5a606b9ebae67e6412594383bbf1f34e` |
| GE126A.MOD | Geodata 126A | Geodata 126A |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `43a051a25208b241c6a8b60a7d02a9585dd3a13983ee3d10c42e364569545ceb` |
| LATLON.MOD | Geodetics | Geodetics | 1C | | (none); (none); (none) | 1 ROM | `629d7b3aa6015bc7314540e647d68cb7da6c908ae3ad14134ef231a2579a4a9f` |
| GEOMTR11.MOD | Geometry-11 Module | Geometry 2011 | | | Jean-Marc Baillard; 2011 Angel Martin; GNU General Public License | 1 ROM | `2d5c93cdbe01d1a6119f9fe50ebfa86afd727b28aa484632f4dfff93e36ea89b` |
| GJM_2E.MOD | GJM Module | GJM MODULE REV 2 | 2E | | Gregory J. McClure plus others as documented; Gregory J. McClure; (none) | 2 ROM: one page, banks 1-2 (bank-switched) | `8f2968eae80993e215e91aff04358950f98070c88ac0331addb4ff1f59577ef6` |
| GMAC1.MOD | GMAC 1 | GMAC 1 |  | | GMAC ?; (none); (none) | 1 ROM | `63cff91cdb2756612e6f234369d84b07c692fd727eac55cda4ff947895e50841` |
| GMAC2.MOD | GMAC II Module | GMAC II | | | (none) | 1 ROM | `eb57093f18f5117983461791ecb8e5cf9fa419fce353dab6d79446f861fe6af5` |
| GMAC3.MOD | GMAC III Module | GMAC III | | 82509A-SO5 | (none) | 2 ROM: lower and upper page of a port | `1b8e31655a279f9f05e9b35f079bf2a4e5fd94e7251baf42a695228fc835c568` |
| GONG.MOD | GONG Report | GONG Report |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `1bb93cf5505b596bc524648c1261cf65c3776c17a755be5c1b87496e2ad63836` |
| GRAFIKS12.MOD | Grafiks 1/2 | Grafiks 1/2 |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `9dc076754a3729cca79b8c9f35288916a3f3f70b3fecebfb8428edfa99e16efd` |
| GRAFIKS34.MOD | Grafiks 3/4 | Grafiks 3/4 |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `824a3964e9d176737d5a6399110088b9f24c9ecd1d00690c701294dc86796a54` |
| NBODYPB.mod | Gravitational n-body Module | NBODYPB | 1A | | Jean-Marc Baillard; 2019 Jean-Marc Baillard; GNU | 1 ROM | `1f5cbbd5533e31b0a88551b3916e1c3b01fb296843b96b286f3b957774c33398` |
| NBODY41.MOD | Gravitational N-body Problems | Gravitational N-body Problems |  | | (none); (none); (none) | 1 ROM | `8681598aec4b0745c5ee4881cf1930f0dfae638a1ca78d8e664919cdc9a9e798` |
| GRAVITIME.MOD | GRAVITIME Module | Gravity & Time ROM | 1B | | JM Baillard and others; 2015 Angel Martin; GNU General Public License | 2 ROM: lower and upper page of a port | `02a3c6bf766a200603c10cba582ec660a1c13d4254cbed719c8036b7efa0890d` |
| HAMDIST.MOD | HAM Distances | HAM Distances |  | | (none); (none); (none) | 1 ROM | `f220fc91b9c426b896ca7b1c8ba3042cafe6debd1acda48a9cb4eb49339564f0` |
| HANDY.mod | Handy Compact ROM | Handy Compact ROM | 1A | | Handy Corp.; (none); (none) | 1 ROM | `c63f40237fc68d22cd8c51c24b0adf03bc37cbbcea6f8a0c63208b49b195551e` |
| HANGMEN.MOD | Hangman Games | Hangman Games | 1A | | (none); (none); (none) | 1 ROM | `607471e1636fcbf17afcd01cb1dded9a096111823fd9ce3e0346e3ff536a3271` |
| HEATEX.MOD | Heat Exchange | Heat Exchange |  | | (none); (none); (none) | 1 ROM | `9be1d78e607db590b96329f2f2e70331d1f70b7f864128418c1aa998cbb7d3c7` |
| HELICOP.MOD | Helicopters | Helicopters |  | | (none); (none); (none) | 3 ROM | `f8906896f52d79b01de628e95b489ddec339c62d5e804a33555d930c6d2e44da` |
| HELPSYS.MOD | Help System Module | Help System 1B | 1B | 11.05.2020 | A. Martin; Angel Martin; (none) | 2 ROM: one page, banks 1-2 (bank-switched) | `b75e630feb36819b060079206754e102a6b56c7f794120913569327d3cd12217` |
| HEPAX.MOD | HEPAX | Standard HEPAX Module | D | | VM Electronics; Steen Petersen; GNU General Public License | 4 ROM (banks 1-4 of one page, bank-switched) and 2 RAM pages (8K HEPAX RAM) | `1d176ee9ba67bab301e06069838d8698241ec1327f92aee9272b0e4b4904cb8b` |
| HepaxAdv.mod | HEPAX Advanced | Advanced HEPAX Module | D | | VM Electronics; Steen Petersen; GNU General Public License | 4 ROM (banks 1-4 of one page, bank-switched) and 4 RAM pages (16K HEPAX RAM) | `7b80c523b9111c8caf0db0a88edfdc6a0b9e36778b7dc63fd0eba838a716a819` |
| HDISASM.MOD | HEPAX Disassembler | HEPAX Disassembler |  | | Steen Petersen, Sebastian Toelg; (none); (none) | 1 ROM | `7cb318c16c86f6c0c3bdede48f879d2d024acc01a5b05f16fbdbb2c765e57465` |
| HEP-2MEM.MOD | HEPAX Memory Module 16K | HEPAX Memory Module 16K | C | | VM Electronics; Steen Petersen; GNU General Public License | 4 RAM pages (16K HEPAX RAM) | `2154b885cc03aac5640600a6c9b0927384de6db349138111ef809450f277a223` |
| HEP-MEM.MOD | HEPAX Memory Module 8K | HEPAX Memory Module 8K | C | | VM Electronics; Steen Petersen; GNU General Public License | 2 RAM pages (8K HEPAX RAM) | `7b57a529437b64d210b94ab43c3e663b93ce572240ce7578bd6fe2a99fef0dcb` |
| PERIOD.MOD | HEPAX Periodic Table | HEPAX Periodic Table |  | | (none); (none); (none) | 3 ROM | `141b04b9547e0ca742db2cc95979087a8be6ba8ce9640b921cc8f782737eb218` |
| HPX_PLUS.MOD | HEPAX Plus | HEPAX Plus |  | | Ángel Martin; (none); (none) | 1 ROM | `6187544b11107407dc0c0ef64ffd80a723ba94b07c92a666654829382d04fdd5` |
| HEPAX_4H.MOD | HEPAX-4H | Modified HEPAX_4H+ Module | 4H+ | 19.02.2019 | Steen Petersen, portions A. Martin.; VM Electronics; GNU General Public License | 4 ROM: one page, banks 1-4 (bank-switched) and 2 RAM pages | `77eaab03f23487b2d5a0040f36af418ec822c857011f9cbf327f5a658791e799` |
| HOROSCOP.MOD | Horoscope | Horoscope |  | | (none); (none); (none) | 1 ROM | `bc9a75ecaa6c4942365ba3382521cebdc2658aae1bd41dc0ef5af13187738114` |
| HP-16C_BS.MOD | HP-16C Emulator Module | HP-16C Simulator - Rev. 1A | 1A | | Greg McClure & Angel Martin; 2015; GNU General Public License | 4 ROM: one page, banks 1-4 (bank-switched) | `6ec2b9c6aa20e952cecaac8cea0ebf6def0c84f1ef970bcef490304ca890f333` |
| MCCRNAK.MOD | HP-41 Advanced Programming Tips Book | HP-41 Advanced Programming Tips Book |  | | Alan McCornack; (none); (none) | 1 ROM | `c4377467f7d6b4f11fb35182f1706152ffb73626f3ce8b9584ddff2c71492e75` |
| KHPBIN.MOD | HP-41 Binary Calculator | HP-41 Binary Calculator |  | | (none); (none); (none) | 1 ROM | `3e3b4e5b2bf6c801552552a5c84bc2f729e66a8c17716625714929aeffa4bc49` |
| PRAXIS.MOD | HP-41 in der Praxis | HP-41 in der Praxis |  | | Stefan Fegert; (none); (none) | 1 ROM | `09440fa55a8fccd6ce6c8bf77d293a4906a7c029633252ed34aef6c876abea15` |
| ANTENNAS.MOD | HP-41 UL Solutions: Antennas | HP-41 UL Solutions: Antennas |  | | Hewlett Packard and others; (none); (none) | 1 ROM | `9d1099f449a1a4afa956f8b1ef549662f03b706cac36a329eefc19514165413f` |
| BSMS.MOD | HP-41 UL Solutions: Business Sales/Marketing/Stats | HP-41 UL Solutions: Business Sales/Mktg/Stats |  | | Hewlett Packard and others; (none); (none) | 1 ROM | `e2a86f261ed86896aff680e24c45fdb8114065c559b293bc51ca711bda1adfe9` |
| HPCALEND.MOD | HP-41 UL Solutions: Calendars | HP-41 UL Solutions: Calendars |  | | Hewlett Packard and others; (none); (none) | 1 ROM | `5e792b239e7e8449ea109b03fb1a0188b59e836efbcffd94687cb84af412dcb4` |
| CARDIO.MOD | HP-41 UL Solutions: Cardiac/Pulmonary | HP-41 UL Solutions: Cardiac/Pulmonary |  | | (none); (none); (none) | 1 ROM | `00a41f29c1c30a60998b0055f585bee66e608df5ac767457f9b354c4e92d061a` |
| CHEMENG.MOD | HP-41 UL Solutions: Chemical Engineering | HP-41 UL Solutions: Chemical Engineering |  | | Hewlett Packard and others; (none); (none) | 1 ROM | `691ef6ba557ac838cdc96fd84cc46c5807a286951c5e24880fbfe6f0fd6265b2` |
| CHEMUSER.MOD | HP-41 UL Solutions: Chemistry | HP-41 UL Solutions: Chemistry |  | | Hewlett Packard and others; (none); (none) | 1 ROM | `82be5d1e14062755b59ea38a79a1890be47dd406d611c9c54f7da385124c3412` |
| CNTLSYS.MOD | HP-41 UL Solutions: Control Systems | HP-41 UL Solutions: Control Systems |  | | Hewlett Packard and others; (none); (none) | 1 ROM | `21a360ab6ba8087eb31cf6f47b9a1ee3d2c817aaabf1124ef69126e6631377cb` |
| ELECENG.MOD | HP-41 UL Solutions: Electrical Engineering | HP-41 UL Solutions: Electrical Engineering |  | | Hewlett Packard and others; (none); (none) | 1 ROM | `911049f2e2cefe7311eb931ca85d4123d0d27850e9af414ad393452de67804be` |
| FLUIDDYN.MOD | HP-41 UL Solutions: Fluid Dynamics | HP-41 UL Solutions: Fluid Dynamics |  | | Hewlett Packard and others; (none); (none) | 1 ROM | `aa27631f0824605e3ce4d05ad7e2290d125040cc19517162bbe9b7274941e022` |
| GAMESB.MOD | HP-41 UL Solutions: Games I | HP-41 UL Solutions: Games I |  | | Hewlett Packard and others; (none); (none) | 2 ROM: lower and upper page of a port | `a9845c8fd84175361c8a77639459e3bcf1d36c089e52518429508ec217edc2e9` |
| GEOMETRY.MOD | HP-41 UL Solutions: Geometry | HP-41 UL Solutions: Geometry |  | | Hewlett Packard and others; (none); (none) | 1 ROM | `04ebc9ae1c95b03972c931527714251c2820607890b7c7f7f2031011e82fde5e` |
| HL_MATH.MOD | HP-41 UL Solutions: High-Level Math | HP-41 UL Solutions: High-Level Math |  | | Hewlett Packard and others; (none); (none) | 1 ROM | `e835005e98503b89eb7517a8c4fa188ca8ec6f3e7fb869b23ccb33e7606674a5` |
| HVAC.MOD | HP-41 UL Solutions: HVAC | HP-41 UL Solutions: HVAC | 1B | | Hewlett Packard and others; (none); (none) | 1 ROM | `2ea910299dbb91541529bf5838b72ce68c5bfc21b7a231189b1a5253e08afc0f` |
| LENDLS.MOD | HP-41 UL Solutions: Lend, Lease Savings | HP-41 UL Solutions: Lend, Lease Savings |  | | Hewlett Packard and others; (none); (none) | 1 ROM | `d241e01e9ecd8c93125881e1d7c30da5e722649a81b62c710f70f171c6a740f5` |
| MECHENG.MOD | HP-41 UL Solutions: Mechanical Engineering | HP-41 UL Solutions: Mechanical Engineering |  | | Hewlett Packard and others; (none); (none) | 1 ROM | `fec417e3db072379684c152c6ea109711abde920d37a18743bba8bf55459fcea` |
| OPTOMTR.MOD | HP-41 UL Solutions: Optometry | HP-41 UL Solutions: Optometry |  | | Hewlett Packard and others; (none); (none) | 1 ROM | `4fd11d92fd28c33a7d80d7d81c45dc54f9e3672040d208bfc52747b933296ffe` |
| PHYSICS.MOD | HP-41 UL Solutions: Physics | HP-41 UL Solutions: Physics |  | | Hewlett Packard and others; (none); (none) | 1 ROM | `2a070c0b08167bca97f06b97bb2163c2f49e58aca3c50a53f19e9373a747ec30` |
| SOLARENG.MOD | HP-41 UL Solutions: Solar Engineering | HP-41 UL Solutions: Solar Engineering |  | | Hewlett Packard and others; (none); (none) | 1 ROM | `d051310c094f885fe161b4bcd057a20aa2fb501041965f8496b8d38cd2c1f409` |
| SESASOL.MOD | HP-41 UL Solutions: Structural Analysis | HP-41 UL Solutions: Structural Analysis |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `5fb22028fa9305f6bdaad7ea33c52648deddf27210d66817bde5ea0c98a3f1aa` |
| STRUCT.MOD | HP-41 UL Solutions: Structural Design | HP-41 UL Solutions: Structural Design |  | | Hewlett Packard and others; (none); (none) | 2 ROM: lower and upper page of a port | `60a71300f7af06ffbe0d9bb00d5f62a5d88d7bbe0454b99feb383d242a55e244` |
| DATALOD.MOD | HP-41 UL Solutions: Structural Design (Tables) | HP-41 UL Solutions: Structural Design (Tables) |  | | Hewlett Packard and others; (none); (none) | 4 ROM | `0dac00653a9352709f16df7edd42df5a27e323c4b9f98897383c135619817045` |
| TESTSTAT.MOD | HP-41 UL Solutions: Test Statistics | HP-41 UL Solutions: Test Statistics |  | | Hewlett Packard and others; (none); (none) | 1 ROM | `518bedaf22cbd7dd33ad76063bedb0063a562cd7985f2cfe4acfc38c1fb15dba` |
| TIMERSLN.MOD | HP-41 UL Solutions: Time | HP-41 UL Solutions: Time |  | | Hewlett Packard and others; (none); (none) | 1 ROM | `7119456a810c83a388688f47453bfe82e17d224b998bb928a8d0f419bc9e996f` |
| HP67_FUN.mod | HP-67 Fun ROM | HP-67 FUN+ | 1F | | Hewlett Packard & Others; (none); (none) | 1 ROM | `f57900e523f14fb2e7060e84542a1774aa0a320455b08ec1af2ca261a2df7ba5` |
| HPILDIAG.MOD | HP-IL Diagnostic Module | HP-IL Diagnostic Module | 1A | | Hewlett Packard; (none); (none) | 1 ROM | `c5aacf6d3a070cdc6314eac1a8b5744b7f7d1a8bd071fab295f424142a9221d9` |
| 41Z.MOD | HP41Z Complex Number ROM | HP-41Z Complex Number Module | 4L | | Ángel Martin; 2004-09 Ángel Martin; GNU General Public License | 2 ROM: lower and upper page of a port | `3b49554af9ff7378e36642e9d3dba35b0600ae75e8ad13503035e4f112471c57` |
| 41Z_44.MOD | HP41Z Complex Number ROM #4 | HP-41Z Complex Number Module | 4L | | Ángel Martin; 2004-09 Ángel Martin; GNU General Public License | 2 ROM: lower and upper page of a port | `de8d0426800bd985b46fdbb3c36bc33f95b32c4e77ece88847650547d77fe1a2` |
| HYDRACOMP.MOD | HYDRACOMP Module | Hydracomp | | | Paul Munroe Hydraulics; (none); (none) | 1 ROM | `d8a9c71dbafadb05c62e8b9918b97b75419dda4b306b90df5fe7d348955669fa` |
| HPRCPLX.mod | HYPERCOMPLEX module | Hyper Complex Module | 1B | | Jean-Marc Baillard; 2015 JM Baillard; GNU General Public License | 3 ROM: a lower and an upper page, then 1 more in file order | `15da712b1a7292f1cc1302dcc9de558d3396afc31740ef5a71e4c9d5e67f5d70` |
| HPP.MOD | Hypothetical Probate Plus | Hypothetical Probate Plus |  | | Pictorial RomPower; (none); (none) | 2 ROM: lower and upper page of a port | `f60889fd69b35b717f987fcbba3c8e26df982aae598d0f32c09ac1ce4d2737f8` |
| ICEBOX.MOD | ICEBOX | ICEBOX ROM | 1H | | Geir Isene; 2010 Geir Isene, Ángel Martin; GNU General Public License | 1 ROM | `4693b46b4dc0db8c7057758f298f0c5e860bbe4a5a2ce7b38958e2a760a5244a` |
| ICODE.MOD | ICODE ROM | ICODE | | | (none) | 1 ROM | `7bf2e2190d23f43fc1bef0a7ba4172e3c82b3f9094f469c79d769361a17e6c95` |
| IEC287.MOD | IEC 287 Module | IEC 287 Module | | 82500A-E03 | Kabelwerke Brugg AG; (none); (none) | 1 ROM | `8d5c7db14ef3c777e95d41b81b3017c883513db5d96a09005a369ab96d992902` |
| IERF.MOD | IERF Module | Inverse Error Fnc ROM | 1A | | Angel Martin; 2013 Angel Martin; GNU General Public License | 2 ROM: lower and upper page of a port | `e6740377cf49f52774b9a0e4e7e2319112a852b9993942ccdbf31a6e243be32c` |
| IL_BUFFER.MOD | IL BUFFER ROM | IL_BUFFER | | | Ángel Martin and others as noted; 20Q0 Ángel Martin; GNU General Public License | 1 ROM | `a069f632e64bcdfa380f12dd9ffe8d2885d16978636caedbb9818e77548ee456` |
| IMS-SYS4.MOD | IMS System-4 | IMS System-4 | | 82501A-A04 | (none) | 2 ROM: lower and upper page of a port | `227ecbc1fbdffad0b030da10b591c651fab3bd1912d5022c2646d0879f1c0214` |
| INDOORS.MOD | Indoors Lighting Module | Philips indoors | 1A | | Undocumented; Philips Eindhoven; GNU General Public License | 1 ROM | `6649557454b302860b2c40ee6bf2558e2fc5f6179f53706e2ad7020f548e5510` |
| INTDIFFEQ.mod | INTDIFFEQ module | -INTDIFFEQ | 1A | | Jean-Marc Baillard; Jean-Marc Baillard 2017; GNU | 2 ROM | `694ee878c0f7dd458515551be06314f9b21d41e6aee926bbc15fd8769187cd61` |
| INTEGRATOR.MOD | Integrator ROM | Integration ROM -V2 | 2C | | J-M Baillard & A. Martin; 2012 JM Baillard; GNU General Public License | 2 ROM: lower and upper page of a port | `05596d4ab7c2bb6899fe882bc73247d90e38ec19cbb53505259ca7b13f1cc6e5` |
| INTSOLN.MOD | Interchangeable Solutions ULPE Program | Interchangeable Solutions ULPE Program |  | | Humbert H. Suarez / Ángel Martin; (none); (none) | 1 ROM | `ca8f1a19ef5148823dc9e1b5788539d0d436b88836db463a99545ba2a53d3670` |
| ISENE.mod | ISENE ROM IS | ISENE.ROM | B | | Geir Isene; Geir Isene; GNU Public License version 2 | 1 ROM | `1a2f9f5c7bd0e9d349f74ce4cabde07e88c8b8b1eb4ea1ed53cc3ca159ab92f8` |
| JIMROM.mod | JIMROM | JIMROM | 1H | | Jim De Arras; (none); (none) | 1 ROM | `c0d45716bcf85fa3e7ff821badf2edd389ccb71557756910db870e67c1ae6634` |
| JMB_CAL.MOD | JMB Calendars Module | JMB Calendars | 1A | | JM Baillard & Angel Martin; 2015 Angel Martin; GNU General Public License | 1 ROM | `1e4ce81e0370509b60d160740f60ab63d9fc37a660489bf864864d2cf2e25391` |
| JMB-MATH.MOD | JMB Math ROM | JMB MATH ROM | | | Jean-Marc Baillard; 2010 Jean-Marc Baillard; (none) | 2 ROM: lower and upper page of a port | `be4618ab5c9cf4bb472813e5a8e9ebdebf60380bc2d39d3e8805b744b32d7864` |
| JMB-MATRIX.MOD | JMB MATRIX ROM | JMB Matrix ROM | C | | Jean-Marc Baillard; 2010 JM Baillard; GNU General Public License | 2 ROM: lower and upper page of a port | `03108a6da8ad873be579151a366c097bd9058f79d8b6c96a1e66bb0efc12cae1` |
| KC135.MOD | KC-135 Weight & Balance | KC-135 Weight & Balance |  | | (none); (none); (none) | 3 ROM | `952615d07356f6a094a59c7f08cc0ca09b0101df031892dd83569c94ca17ff73` |
| KERMI2K.MOD | Kermi NT2000 Radiators ROM | Kermi NT2000 Radiators ROM |  | | MW Software; (none); (none) | 1 ROM | `8ae81e1f13b9ec7a254fee7ffad96a10da9c6ca22068e88c9d4181b78b30a069` |
| KNIGHTTOUR.MOD | Knight's Tour Module | KNIGHTTOUR | 1C | | Jean-Marc Baillard; (none); (none) | 1 ROM | `8359c31841f5885d3bc0e412170689e4d7207910808e9764a86b839945699724` |
| LBLAPP4E.MOD | Labels ROM for DISASM 4E | Labels ROM for DISASM 4E |  | | Doug Wilder; (none); (none) | 1 ROM | `b9ce05cc372d0eb104263b5989b2b2a1e63ee5ee1f0d3c96e43d4e55ea6f1317` |
| ladybug.mod | Ladybug | Ladybug | 1A | | Håkan Thörngren; Håkan Thörngren; MIT | 2 ROM: one page, banks 1-2 (bank-switched) | `a02e8e419df7eefe40b6560393d37f9f701dc7852af1c00aad5734a5c0bb0160` |
| Laitram-XQ2.mod | Laitram XQ2 Module | Laitram XQ2 | | | Firmware Specialists, Inc.; Laitram, L.L.C.; Permission granted to post on hp41.org | 1 ROM at fixed page 04 | `d0447d390b0fe44a926d19b2271d747b1263ccb9446546d01d815b66d6c52c23` |
| LANDNAV.MOD | LandNav | LandNav Orienteering Module | A | | Warren Furlow; 1987 Warren Furlow; GNU General Public License | 1 ROM | `51d3920fa0bfac95dbfd85767ea6fdef9ea0f5523ca0d3d6dc7afd0649fa300d` |
| LAPLACE.MOD | Laplace Transform | Laplace Transform |  | | Raymond D. Moore; (none); (none) | 2 ROM: lower and upper page of a port | `3276ccb4608d808376185263c3a56f8f11549b8ee0265d614109554ba96b1bd3` |
| LIBRARY4.MOD | Library 4 | Library#4 Rev.R59 | R59 | 2022.04.12 | Angel Martin and others; 2016-2022 Ángel Martin; (none) | 1 ROM at fixed page 04 | `711fb5e2adcafbe3dab179ae66dfca1db0ba37959a2d0923e1379dbaf36c2694` |
| 41ZDIAG.MOD | Library-4 41Z Diagnostic | Library-4 41Z Diagnostic |  | | (none); (none); (none) | 1 ROM | `3ef57e85f9ef2f0d148b1bb2e272e6d585a3d84343bfc43bc7e0d4abf33489e5` |
| SIMPLX2.MOD | Linear Programming | Linear Programming |  | | (none); (none); (none) | 1 ROM | `7c4e5acda10e92ae1f738733476f9c414a3bb848305849160eb55e821cbd0464` |
| LOGPAC.MOD | LOG PAC | LOG PAC |  | | Oregon State University; (none); (none) | 4 ROM | `23cd1430535746604f4bcb49c857cfda97659ca1d69a51c88c82b721ed86ac25` |
| LOGANA.MOD | Logana | Logana |  | | Petrophysical Data Consultants; (none); (none) | 2 ROM: lower and upper page of a port | `f322fe1f248a4b53b913a6e6da140ef2292c2d94b0f877da375ca7c485e60c59` |
| PAPERS.MOD | Logging and Agricultural Engineering | Logging and Agricultural Engineering |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `d619ee4930fe1e10b53796254bfc418622db3e5951876cd7470f68c681f192b3` |
| BAFFLED.MOD | Loudspeaker Baffle Design | Loudspeaker Baffle Design |  | | (none); (none); (none) | 1 ROM | `f00a34189bcea464201ec07b960fd2983819d408f3673e4499420e40e524a81b` |
| LOUDSPKR.MOD | Loudspeaker Design | Loudspeaker Design |  | | (none); (none); (none) | 1 ROM | `65e279021a10d41c0bd364f8459d72b1e08cb6288f85a205f88243e30c42dc5f` |
| VIEIRA.MOD | Luiz Vieira's Collection | Luiz Vieira's Collection |  | | (none); (none); (none) | 1 ROM | `b4330ddb94d463405042046aaa3658da4ea8852bb43745b20edc21733cf82bc4` |
| MAHJONG.MOD | Mahjong | Mah-Jong Scoring ROM | 1A | | Swap Disk; 2010 Angel Martin; GNU General Public License | 2 ROM, pages in file order | `08024f7c8f15bede8f72f803b3720fa095536aae5533d0dbdb4de5c9c9ca648a` |
| MARKS3A.MOD | Marks M-CODE Debugger | Mcode Debugger | 3A | | Mark Power; (none); (none) | 1 ROM | `7fc4e0eb0a494e6cae5c40ffb63f46b1a37a88046b179b51acf0dc3fd82af5fc` |
| MMINDS.MOD | Master Minds Games | Master Minds Games |  | | (none); (none); (none) | 1 ROM | `ff62e7d38a7f40b1dce2d8e82c00a256a0dba52b0e2ae18febb925ed3f68f468` |
| CRTVONK.MOD | Math Programs Collection | Math Programs Collection |  | | Coert Vonk; (none); GPL-2.0, as the author publishes the programs (github.com/cvonk/hp41-focal) | 1 ROM | `36345c37c97dd352798b1f0a8bea9e0830838c5d915a9d5dd795a1cf29b2ab70` |
| MAZES.MOD | Mazes and Puzzle Games | Mazes and Puzzle Games |  | | (none); (none); (none) | 1 ROM | `0bef16d36b64a89e563cd38debd594789671be6cfff41227cc1e95cc18d843b5` |
| MBK-EP.MOD | MBK EPROM | MBK EPROM |  | | Winfried Maschke; (none); (none) | 3 ROM | `540228be1e14e9c0e23e2a29331ca926c78133da0af39dce388695d5bd6aee36` |
| MDP1.MOD | MDP ROM 1 | MDP1 | | | (none) | 2 ROM: lower and upper page of a port | `d91ffd27368772c1f7bc99809aee6ba98ff5b52b1becce731e75a2f5bcb632fd` |
| MDP2.MOD | MDP ROM 2 | MDP2 | | | (none) | 2 ROM: lower and upper page of a port | `4048fe090fa03027f9dcdca55066423ef20483652fd35510159134612f0ab5a7` |
| MDC_ROM.MOD | Medication Dosing Calculator | Medication Dosing Calculator |  | | BCMC; (none); (none) | 3 ROM | `e63df773fe5c4c1e180d13842fd2904b3a2138be8faae504766f239545c35da8` |
| MELBOURNE.MOD | MELBROM | Melbourne ROM | 1A | | (none) | 1 ROM | `4fcad105fbf2f9c70b0c9d5817956dece3ed1016e047df7a3b8ff9148264925f` |
| CALCS.MOD | Merchantile Mutual Live Mortgages | Merchantile Mutual Live Mortgages |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `f6e91e14ee48a8aa959c6c4df6adb16fc65671b35f8cb44d56d9b2d79a1a5a4f` |
| IPALL.MOD | Merchantile Mutual Plus/Investment Pac | Merchantile Mutual Plus/Investment Pac |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `e59846c3b3b72ca91071fb8d5dc971050436becf27eb66b0eba7169b7785a8b2` |
| MIL-ENG.MOD | MIL-ENG Module | Military Engineering | | | (none) | 2 ROM: lower and upper page of a port | `3d0e28ab0e5a49a4dd5df1145a903de619090d58baa82cdc6a47568c6bcd0a4e` |
| MORTAR.MOD | MINDEF MORTAR Module | MINDEF MORTAR Module | | | (none) | 1 ROM | `ce8049da4add66bde1d4016933af1bddf5d1b2b5c3669f44b6f3f771b556c53a` |
| MLROM.MOD | ML ROM | ML ROM | | | Frits Ferwerda and others as noted; Frits Ferwerda; GNU General Public License | 1 ROM | `5250844ab3ad9050f28fb00bf860db945e609a21b79ddf052b15b9dc9495c3bd` |
| MONOPOLY.MOD | MoNoPoLY Module | Monopoly ROM | 1C | | Thomas Rodke; 2011 Angel Martin; GNU General Public License | 2 ROM: lower and upper page of a port | `2a08c080c04ffe6c5992fdfcf9ee8b234bef190986a36d70b5eacf627e9ca165` |
| MPL2V1F.MOD | Multi-Precision Library | | | | (none) | 1 ROM | `0191044580ef2da4c66f5b0075c0bff70292e2ada69022ab3968c968952cbe38` |
| MW6KOELN.MOD | MW6KOELN | MW6KOELN EPROM | | | (none) | 1 ROM | `603a4d81e32d58eda80398b226f401ababae70febbf7fb70026622b7332c0b64` |
| MWKLN3.MOD | MWK-3: Standardroutinen, k-Werk | MWK-3: Standardroutinen, k-Werk |  | | MW Software; (none); (none) | 1 ROM | `66413f57b8edc1932b651c035ca4c2e05a33297ef50fa9fae78e72044406f35d` |
| MWKLN4.MOD | MWK-4: Wärmebedarf, Heizlast, Rohrnetz | MWK-4: Waermebedarf, Heizlast, Rohrnetz |  | | MW Software; (none); (none) | 2 ROM: lower and upper page of a port | `86c032b59db5c1bbf40ace7de1e7440a45230fc1bfd8278636730493204a23a7` |
| MUECKE.MOD | Mücke Structural Module | Mücke Structural Module | | | Mücke Software; 1982 Mücke Software; (none) | 2 ROM: lower and upper page of a port | `30830e7404a26e3e9cda20e2ddb9bb7e2b5c3a5d5c14e648e6a4becf6568f3b3` |
| QUEENS.MOD | N-Queens | N-Queens |  | | (none); (none); (none) | 1 ROM | `1242d4aafe788c056bf1cd5493baf70c7bb110c4fc97abd380f3c2ee2409190e` |
| NAVCOM2.MOD | NAVCOM II | NAVCOM 2 | 1A | | Applied Programming Systems; (none); (none) | 2 ROM: lower and upper page of a port | `70fe3f10dffc16608df90989557d9c445b1944ef38122e52e58ae1ffacbf6a84` |
| NAVPAC2.MOD | NavPac II Module | NAVPAC2 | 2A | | Zengrange; Copyright Zengrange Defence Systems, Ltd, UK.; Not granted | 2 ROM: lower and upper page of a port | `a8d96c8963bbe27192e5af285c4a8a44de1368e87b2a9806d3c4feb64ee4028c` |
| NEXT.MOD | NEXT.ROM | NEXT ROM | 2C | | Sebastian Toelg; 2013 Sebastian Toelg; GNU General Public License | 1 ROM | `74b08cd37a4def26677d6a75854b2a4d59b3cfa036f5f2013d37fc6fe9293c9b` |
| NFCROM.MOD | NFCROM | NFCROM | 1B | | Nelson F. Crowle; Nelson F. Crowle; GNU General Public License | 1 ROM | `7585bd8c6664fdd018e612f5ebcd115340767dc881b50039ffa106b5a8f16dfd` |
| NONLINR.MOD | Non-Linear Systems Module | Non-Linear Systems 1D | 1D | | JM Baillard & A. Martin; 2014 Ángel Martin; (none) | 1 ROM | `1ee4d23637edd96436b6ebc6c329afa006625e9df362c99d5cc3e2cc784a47c5` |
| NUMTHRY.MOD | Number Theory ROM | Number Theory ROM | 1B | | Jean-Marc Baillard; 2012 JM Baillard; GNU General Public License | 1 ROM | `57ad3cd7cd027efdc967e4e3a9095bbc347c2f447dcea6a61541f04e1858a148` |
| OBCSYS.MOD | OBCSYS | OBCSYS |  | | General Electric Company; (none); (none) | 1 ROM | `2589fc2aa3b13c2eca59d516ec29eb436432bf29d6551a24779ba7d6faf7f220` |
| ODES.MOD | ODE Papers | ODE Papers |  | | (none); (none); (none) | 1 ROM | `04deaadabca159f53e8939b9eabfe27fb90714f37817f8580b6838506c1fda88` |
| OILWELL.MOD | Oilwell Drilling Calculations Module | OILWELL Module | | | Jim Daly; 1983 Daly Drilling Enterprises Limited; (none) | 2 ROM: lower and upper page of a port | `e36c942395aa3e917a5fff459bd1d475c22b740bfdc5385860b30dc6e9501707` |
| KRUSE.MOD | Optimal Programming with the HP-41 | Optimal Programming with the HP-41 |  | | Gerhard Kruse; (none); (none) | 1 ROM | `4054d4731182442e914bcc57ee07b16edff9e5ddd94116d809a650e0881e6be5` |
| OS41.MOD | OS-41 An Operating System for the HP-41 | OS-41 An Operating System for the HP-41 |  | | Ted W. Beers; (none); (none) | 2 ROM: lower and upper page of a port | `22ac50bb838706fbc241db2fc6a04e5146b7bd85b982b20e7c14bdef8550a46e` |
| OSX_BS4X.MOD | OS/X | AMC OS/X Module - 4x Banks & Lib#4 - R51 | R51 | 26.04.2021 | W&W and others as noted; 2010-2020 Angel Martin; GNU General Public License | 4 ROM (banks 1-4 of one page, bank-switched) | `c2bedc9d1eaae46b3ac9133ca7e014b75aba1a02fc37c3fb05a88e7f5a94919a` |
| OS4.MOD | OS4 | OS/ext | 1B | | Håkan Thörngren; Håkan Thörngren; MIT | 2 ROM: one page, banks 1-2 (bank-switched) | `a5187cefbcc477210b9c7d9227ec28461b3ab7f1b8049b77b283989cff4d4252` |
| OUTERPLNTS.MOD | OUTERPLANETS Module | OUTERPLNTS | 1A | | Jean-Marc Baillard; (none); (none) | 1 ROM | `81d823b4f446ae1d30bd710a4bbd1e47358ed625170129f5725b62219a44b424` |
| OVTROP2.MOD | Oventrop Ventil | Oventrop Ventil |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `01b4311da384eea6321ed34ba096cf63dd6bf3f6e83b3b0a785f6877e7f493f8` |
| PANAME.MOD | Paname | PANAME ROM | | | Stéphane Barizien and Jean-Jacques Dhénin; Stéphane Barizien and Jean-Jacques Dhénin; "Published by permission on HP41.org for the sole purpose of preserving the HP-41's history." | 2 ROM | `617d57827da78bc66fd72c4dd29dbe78ec14729832195a0d2d2cd89bd55e8714` |
| PARDIFFEQ.MOD | PARDIFFEQ Module | PARDIFEQ | 1A | | Jean-Marc Baillard; Jean-Marc Baillard 2017; GNU | 1 ROM | `b893b79afa2f237978587fd7a6d6b3fddc76560ede521776e05da52a9ef978f7` |
| PASCAL4.MOD | Pascal | Pascal |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `2b4c025e21aaa42fbaad34dfce28e8edb83fe85d4de4496d239f67c9f2113a0e` |
| U-BAHN.MOD | Path-finding in Subway Networks: Berlin | Berlin U-BAHN | 1B | | Ángel Martin; 2018 Ángel Martin; (none) | 1 ROM | `cdbe85dd61ce516bf35d342dfc291b35ea693ce8457f0b06a25a8bf7265a241f` |
| MPATHS.MOD | Path-finding in Subway Networks: Common Engine | Path-finding in Metro Lines | 1E | | Ángel Martin; 2017 Ángel Martin; (none) | 1 ROM | `ce8c7597ce3a7f969e5cd834f84397bc1ec9c0efa418677ff382b53282081f24` |
| MLONDON.MOD | Path-finding in Subway Networks: London | London Tube Map | 1B | | Ángel Martin; 2017 Ángel Martin; (none) | 1 ROM | `6cea0cc3b01a8982b796184b2986a1ccf118ef2d0827e9de70d06360f7b95658` |
| MMADRID.MOD | Path-finding in Subway Networks: Madrid | Metro Madrid | 1C | | Ángel Martin; 2017 Ángel Martin; (none) | 1 ROM | `aff9e868c77fb0b3602fe7da92397c81055ab06811f408a221f38bc5930bec4f` |
| NYCSUB.MOD | Path-finding in Subway Networks: New York City | NYC Subway 1B | 1B | | Ángel Martin; 2018 Ángel Martin; (none) | 2 ROM: lower and upper page of a port | `90389a0a56c2e29ea5fb8536809f63882e73560676aafd7c5a4f461fa1faabad` |
| MPARIS.MOD | Path-finding in Subway Networks: Paris | Paris Metro Map | 1C | | Ángel Martin; 2017 Ángel Martin; (none) | 1 ROM | `65013102a710b0259490c201e22952b8383e532a3ac6c698049fd2473885bcad` |
| PEET.MOD | PEET Games | PEET Games |  | | (none); (none); (none) | 1 ROM | `78c5312972d65119b67c658360607570d20155511dc56550cc357d4ba9590c63` |
| PIE_ROM.MOD | PIE ROM | PIE ROM | 1A | 2022.03.22 | Diverse Authors; (none); GNU General Public License | 1 ROM | `8e3ce5df6946d4434f4ee28f99136392d4f1226126e23530edbed1152042c2fa` |
| PK1A_ALPHA.MOD | PK1A Alpha | PK1a Alpha Fncs. | 2.2 | | Poul Kaarup; Poul Kaarup; (none) | 1 ROM | `65fa158b3ef61a31008c4f78cd5c440892791cfd00edbd48ed792af5fc62d938` |
| PK1A_KEYABLE.MOD | PK1A Alpha (Keyable) | PK1a Alpha & Reg's Fns. | 2.0 | | Poul Kaarup; Poul Kaarup; (none) | 1 ROM | `8b3f07a31a2daef08c9cf8d99ce1cd5f64b946a9bd9a0d8eac18e29686e61646` |
| PK1B_FLAG.MOD | PK1B Flag | PK1b Flags Fncs. | 2.2 | | Poul Kaarup; Poul Kaarup; (none) | 1 ROM | `72129494ca5e9f4c1f2d8550d44656ab5d636c1323be0cfd7ba1aefd1be4c80b` |
| PK2CD_MATH_PHYS.MOD | PK2C+D Math and Physics | PK2c+d Math & Physics | 2.2 | | Poul Kaarup; Poul Kaarup; (none) | 2 ROM, pages in file order | `04ab6455c31540189895f55da9c0973e1e9b2b9d001fe7381b4da064e6078127` |
| PK2CD_KEYABLE.MOD | PK2C+D Math and Physics (Keyable) | PK2 Math & Physics | 2.2 | | Poul Kaarup; Poul Kaarup; (none) | 2 ROM, pages in file order | `2fa2f1e8b85514fa4a32e4ea0d5fcc1f83d56906222e37a363a71faf1dd38640` |
| PK3E_TIME.MOD | PK3E Time | PK3e Time & Utils | 2.2 | | Poul Kaarup; Poul Kaarup; (none) | 1 ROM | `6f17d4cc56ed80505d5ae6086d25873b4659247bcbcbfbe2fcbf94b9dc58dc67` |
| PK3F_PROG.MOD | PK3F Programming | PK3f Program Fns. | 2.2 | | Poul Kaarup; Poul Kaarup; (none) | 1 ROM | `cc4764cac19277fd6a7cfdb21945d0fa4c9780933f2d611b8ea94e36e545c7e8` |
| PK3F_KEYABLE.MOD | PK3F Programming (Keyable) | PK3f Program Fns. | 2.2 | | Poul Kaarup; Poul Kaarup; (none) | 1 ROM | `7fc2d6b0fc1942aa2876d25a621ba1e56be6fed7d2ba1594a43a02fcb7bcd030` |
| LANDERS.MOD | Planet Lander Games | Planet Lander Games | 1A | | (none); (none); (none) | 1 ROM | `aad7cc7a76320bd6a2f0ae133353ac89077c03dfd271311a16b8608f14685b0d` |
| PLANETS.MOD | Planets ROM | PLANETS | 2A | | Jean-Marc Baillard; (none); (none) | 1 ROM | `e59e78ec5f4308e9395379b907d7c76829cb64c68642fde0cf685202e5b82c23` |
| PLAY1C.MOD | Play ROM | Play ROM | 1C | | Mark Power; (none); (none) | 1 ROM | `3ffc25d98f3021f661662f307f7c10c1ba3985c7fa10e22d989b8f535ec0dbe8` |
| PLUTOIDS.MOD | Plutoids ROM | PLUTOIDS | 2A | | Jean-Marc Baillard; (none); (none) | 1 ROM | `359cb34fafb86257caff556beaff5cdffde001386df514cdfb33c53db19bd5a5` |
| POKER.MOD | Poker ROM | POKER Module | | | JM Baillard & Angel Martin; 2011 Angel Martin; GNU General Public License | 1 ROM | `02687094cfeff834db3170638129d333bd9fbfd33905f5f20d443fb943eb3a94` |
| POLYN_8K.MOD | Polynomial | POLYNOMIAL ROM | D | | Angel Martin & JM Baillard; 2011 Angel Martin; GNU General Public License | 2 ROM: lower and upper page of a port | `ba2d4a0f9b97b7ff1cb8bc6e43b6c5a8a460e25f12d001b6a0ca1cabf6b9e3b6` |
| PORTS.MOD | Ports ROM | US Ports Database | 1C | | JM Baillard & Ángel Martin; 2015 Angel Martin; GNU General Public License | 2 ROM: lower and upper page of a port | `91dd409c2c8e285c5c63c4a58ad7c455936241520dee5a5c1e01f24db4795a62` |
| PWREXT.MOD | Power_CL Extreme Module | PowerCL Extreme | O3 | | Angel Martin; Angel Martin & Others.; GNU General Public License | 4 ROM: one page, banks 1-4 (bank-switched) | `e534111d75edd94bc94a81740158455f630f1386e19a4d7041327fe868f0a5b1` |
| POWER_CL.MOD | PowerCL | CL_UTILS Bank-Switched | BS | | Angel Martin; Angel Martin & Others; GNU General Public License | 3 ROM: two banks of one page and a third page (bank-switched) | `93cfe134fdfbb3ed6bcec6a77fbdc055eea6202773c798928deee798b88594c9` |
| PPC.MOD | PPC ROM | PPC ROM | | | PPC; PPC; (none) | 2 ROM | `cdec2c2d94b3acd9ff9976574cfef618eadafd460a41d1089e118ff524c21ec1` |
| PPC-MELB.MOD | PPC ROM 2 | PPC/MELBOURNE ROM | | | (none) | 1 ROM | `47f6e089515dd622e6eb7e4476dec65f56aec0573c2c6eb7a9f269417bff5d62` |
| PPCAPPS.MOD | PPC ROM Manual User Applications Programs | PPC ROM Manual User Applications Programs |  | | PPC; (none); (none) | 2 ROM: lower and upper page of a port | `3bdfd3c6b08526dedf11e78ec6e524b962dbc134c967dc798f5c3e91e0510975` |
| PPCSTAT.MOD | PPC Statistics | PPC Statistics |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `1c6280e38e2d2e17a7ef9ffebbec8bee55beadada595605f96bdea2ad516f39a` |
| PRECES_NUT.MOD | Precession and Nutation Module | PRECES+NUT | 1A | | Jean-Marc Baillard; 2018 Jean-Marc Baillard; GNU General Public License | 1 ROM | `67f3859cf5a2bde421b640884238fc7fc4bcd6eeba2979e2ddb015660fd82895` |
| PRIDE.MOD | PRIDE ROM | PRIDE | 1 | | (none) | 2 ROM: lower and upper page of a port | `29b1e8b855c2a9af735278c78693118a3ba31aac9efaaf9aee2de25e633d2b79` |
| PRISMTH.MOD | Prism Math | Prism Math |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `d3c25eb415effca630132f3c62417944c6b60e4ca5a47a8c7422d48f77f577b9` |
| PRISMFUN.MOD | PRISMA Fun | PRISMA Fun |  | | (none); (none); (none) | 1 ROM | `dc6214b4c01120e2902836ee791fa8f3e42af36920ad6d0c7121de0849256b31` |
| PROFISET.MOD | Profiset | MBK Profiset 2 | | | (none) | 2 ROM: lower and upper page of a port | `48df1364892517df8f75bdada7208cea86f036a2c76d8b908174315a21c821fc` |
| PS0F.MOD | PS0F ROM | PS0F NEU | | | (none) | 1 ROM | `de5ee84331402fd365fb57741be67fe13d4c938283c67d4f7606694905cb52e6` |
| QUATERNION.MOD | Quaternion | QUATERNIONS | A | | Jean-Marc Baillard; 2011 JM Baillard; GNU General Public License | 2 ROM: lower and upper page of a port | `8a34d845565a3d8a419e118ee930540d291a8d55b7b845f716b16be72c06d9e6` |
| RACETR-1.MOD | Racetrack | Racetrack |  | | Dr. Z Investments; (none); (none) | 1 ROM | `61c03a52c37e60ddc4dc7ea937c61b25faf846333a06dfef96d66c1005bc2330` |
| RADIAK-1.MOD | Radiak | Radiak | 1A | | FMV; (none); (none) | 1 ROM | `7c8c5642ade16655be55df0451df7fd811a35bdd6d8a9c4bcc2a9eeb5b116675` |
| RAMPAGX4.MOD | Rampage | Rampage4 w/Lib#4 | 2F | | Hakan Thörgren & Ángel Martin; 2012 Angel Martin; GNU General Public License | 1 ROM | `a2fe79141dd61c1b886ec915efb6ad6fced41ac9c06ebee89d93054d4d005657` |
| RAMPAGE_CX.MOD | RAMPAGE-CX | CX_RAM MANAGER | | | Angel Martin & Hakan Thörgren; 2011 Angel Martin; GNU General Public License | 1 ROM | `8dc2256a6625b1004ab1b610ae23d90e74b4abf6cb0d0b29b12a0b41a52fea09` |
| RANDOM.MOD | RANDOM ROM | RANDOM 1C | 1B | 2022.04.30 | Diverse, see Manual for details.; Public Domain.; GNU General Public License. Parts covered by the QPL | 1 ROM | `9f256b119b51a20499d82c3675724293ea840f28bebcc152c40e94e781433108` |
| RAW_GAMES.MOD | Raw Games ROM | RAW GAMES - I | 1A | | Diverse as listed; 2016 Ángel Martin; GNU General Public License | 2 ROM: lower and upper page of a port | `4dbae7c81c5b233d9163be9cd2a5494f9b03e57fd5ccfe20d7963f3c5cd70a72` |
| RECURSE.MOD | Recursion Module | Recursion Module 1D | 1D | 23.05.2021 | Diverse Authors; 2017-2020 Á. Martin; GNU General Public License | 1 ROM | `eb3a9ebf0a3acda30ad0e39971fb18bf6924a3be39cc3c0d0ef37737f1c7f2cb` |
| RESERV12.MOD | Reservoir Engineering 1/2 | Reservoir Engineering 1/2 |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `2058b6d33ec6e9abb54c3844ffa201f0b85d3346178d5968dc624ca6b9b48905` |
| RESERV34.MOD | Reservoir Engineering 3/4 | Reservoir Engineering 3/4 |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `4f3ea0bfa0a49f961fb1272cb4c888af366971902ecf2c15a7af5d67716f4f48` |
| RESERV56.MOD | Reservoir Engineering 5/6 | Reservoir Engineering 5/6 |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `5e6512909a41fea76dd41b23dfdde18ab1becc79e56a3fe64de8eb1b57c87177` |
| RHODESII.MOD | RhodeSystems II | RhodeSystems II |  | | Rhode Systems Inc.; (none); (none) | 1 ROM | `ffd2f1b0cf28da7bad9ff2669b7b3a1aaf0c2204bab701f208f1bf14ae7e9821` |
| RIPRAP.MOD | Riprap Engineering | Riprap Engineering |  | | (none); (none); (none) | 1 ROM | `f509acc166a5f446138a7939c3580151691115246c247f5c709463334703b59f` |
| ROMSV01.MOD | ROM SV 01 | ROMSV01 | | | Serge Vaudenay; (none); (none) | 1 ROM | `56cd30cf9510749370b42a97fb7571ad2aff977ddf055914fe287a12405e9c22` |
| RUBIKS.MOD | Rubik's Cube | Rubik's Cube Solver | 2B | | Julian Perry; 2010 Ángel Martin; GNU General Public License | 1 ROM | `34c0c4359e8edc1063ad2be9ad77d49764804a9083987941f0692717a2dcdd82` |
| SAMLUNG.MOD | SAMLUNG German Games ROM | Spiele Sammlung | 1A | | Stefan Feger; 2016 Ángel Martin; (none) | 2 ROM, pages in file order | `0837b8b84c5cee29bb52ee0cdca621123a842199f57988839c9b545ccecf127a` |
| SANDBOX.MOD | SandBox | SANDBOX ROM | | | Ángel Martin and others as noted; 2003 Ángel Martin; GNU General Public License | 2 ROM: lower and upper page of a port | `b17e73fbd4fcd9d3f2774f20cfdfc36642768f43f4e1ec50a665f287925adf5f` |
| SMATH44_4x4.MOD | SandMath | SandMath-V-#9 Bank-Switched 4x4++ | 8.8 | 2025.07.31 | Angel Martin and others as noted; 2013-2025 Angel Martin; GNU General Public License | 8 ROM: two pages, banks 1-4 (bank-switched) | `051f05d3ae7f00f9ce2784a7d8c3849402dc8c99a9d3e7a30b44ff4b04fec3dd` |
| SNDMATRX4_BS.MOD | SandMatrix | Advanced SandMatrix 4Y+ | 4Y+ | 30.10.2020 | HP, W&W, Angel Martin; HP, W&W, Angel Martin; "GNU" | 4 ROM: two pages, banks 1-2 (bank-switched) | `2145de6677b462716e0e408a0ba39c444db8b9f2c1aad21e1cfa63356612a8e3` |
| ST_DMNGO.MOD | Santo Domingo | Santo Domingo |  | | (none); (none); (none) | 1 ROM | `148e177c1acc2a1eb596be0e165ae5770e4acae82828e9f4092b1fd5f05cbdf2` |
| SEABAT.MOD | Sea Battles | Sea Battles |  | | Mark Cracknell; (none); (none) | 2 ROM: lower and upper page of a port | `c0439d024077f221bf351a47bf25be87bec3eda79cb1af29b12010ebd59652ed` |
| SEAKING.MOD | SeaKing | SeaKing |  | | Navy Air; (none); (none) | 1 ROM | `0f49e02e477079ab267c90ccc5ba197438f5d276d92c4929ded1868a7d6226c0` |
| SGS-GAS.MOD | SGS Gas Module | SGS Redwood Gas Calculator | | | SGS Redwood; SGS Redwood; (none) | 1 ROM | `0bbd5544008dfe4808ccfa878bbe4b3b75c6580fe4f6be42fcafdb4f85d57b1d` |
| SHOMWATLVL.MOD | SHOMWALVL | SHOMWATLVL | 1A | | Jean-Marc Baillard; 2019 Jean-Marc Baillard; GNU | 2 ROM | `2d1cd3362cdf57b56c28ac7c231adf9b9d3bb3d986ba851d41b7208d6e601b54` |
| SIMPLEX.MOD | SIMPLEX ROM 2 | SIMPLEX | 2 | | Phillippe J. Roussel; (none); (none) | 1 ROM | `3b47af2ae7d88be666903dfbc4cbc3bfb10aa07a019257c0b8c9ec93843dd7c7` |
| SKWIDBC.MOD | Skwid Barcode | Skwid Barcode | | | (none) | 1 ROM | `ea0ee517e8ff9c4d068ba4035a8df21c39d61f60a0a7f5d436dbdab9e9b7fd50` |
| SLANTR-SR1B.MOD | SLANTR Module SR1B | Avigation System | A | | Todd W. Deckard; Todd W. Deckard; GNU Public License version 3 | 1 ROM | `aab6543f56b021196cf92875191afb67ec12020ec6370c9ce4fbaa1833da5c34` |
| SNEAP1.MOD | SNEAP 1 - Rheofluidics | SNEAP 1 - Rheofluidics |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `9f1405a1ee2b3dde4e663133df161dc863860e99db4a09fc75181ebc3168edb4` |
| SNEAP2.MOD | SNEAP 2 - Rheofluidics | SNEAP 2 - Rheofluidics |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `9db4489311986e72bde080b029cb453f72c06d671463c21be3936918c3870d25` |
| SNEAP3.MOD | SNEAP 3 - Rheofluidics | SNEAP 3 - Rheofluidics |  | | SNEAP; (none); (none) | 2 ROM: lower and upper page of a port | `c3388c1ca942f8b6033a5753cd3698d617e5ba1cb4fa3ac41d60eefd7b532f00` |
| SW_DEVL.MOD | Software Development German book | Software Development German book |  | | (none); (none); (none) | 1 ROM | `ed9845422f7243158b6d6a47089af527d23a520349f2052d31578b2ae6db944b` |
| SOLARS.MOD | Solar System | Solar System |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `38f1f6aa8bb201fad5f9528631c0ab917c176a4056b230313a77feba952eef03` |
| SIROM.MOD | Solve/Integrate ROM | Solve & Integrate ROM | 2D | | HP Co. and Others as noted; 2012 Ángel Martin; GNU General Public License | 1 ROM | `c1a83dd2db727606b98eb9f2dc3edda82f65c922582abe26425ce9c0498c9c3e` |
| SOLVIT.MOD | SOLVIT and XM Utilities | SOLVIT and XM Utilities | 1X | | Ted W. Beers; (none); (none) | 1 ROM | `3b94b0880134dc13f64bac2b5a58a152a4097a1b4f468cbe8bf186de950c266c` |
| SPECTRAL.MOD | Spectral Module | Spectral Analysis Module | | | JM Baillard and others as noted; 2011 Angel Martin; GNU General Public License | 1 ROM | `032e3789018c30630d6737c54725fed3793882c331e84877010daca32038e3a4` |
| SPEED-MACHINE2.MOD | Speed Machine II | Speed Machine II | | 82500B-A47 | Alameda Management Corporation; 1983 Alameda Management Corporation; (none) | 2 ROM: lower and upper page of a port | `b37218949187766a6ed442d1fdeaa5d28693cdda84ba24d165bcdade4e8c83c8` |
| SSHEET.MOD | Spreadsheet | Spreadsheet |  | | L. F. Coffey; (none); (none) | 1 ROM | `a09b5f3add2f34b5ca0b3b1a34d85a75e78e94a370372b5a0aacfbaaadef9d68` |
| PSYCHRO.MOD | Steam Properties | Steam Properties | 1E | | (none); (none); (none) | 1 ROM | `55b0d96ee34d7d6efa1afe59b3de72c1a74e06a0ef8819a4f205e795abb03d24` |
| SUDOKU.MOD | Sudoku | SUDOKU Module | 1C | | Jean-Marc Baillard, Ángel Martin; 2011 Ángel Martin; GNU General Public License | 1 ROM | `2975f6821d45797f7f728b85595fb23acf137f79ee6df00cad18522d54ec6dee` |
| SUP-R-ROM.MOD | SUP-R-ROM | SUP-R-ROM | | | (none) | 2 ROM: lower and upper page of a port | `0924dd21e74e6383d294c580c7bb191ff61babbb9ccdf619760c1b41796d58f8` |
| SUNSHT.MOD | Surveyor's Co-Op Module (Sunshot) | Surveyor's Co-Op Module (Sunshot) |  | | SMI; (none); (none) | 2 ROM: lower and upper page of a port | `b67b11881797a0b5568ccf696fb5d4720619659fefd8cfd26ec421e7fe7de10c` |
| SWPENG.MOD | Swap Disk Engineering Programs | Swap Disk Engineering Programs |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `38cee587f2a0898bde3e6268c86fbb237e0629bb4c3163d4d8cfbd0ea0dd925c` |
| SWAPDISK2.MOD | SWAP Disk-Vol2 ROM | Swap Disk #2 | 1.0 | | C. E. Close / Unknown; 41 Swap Disk; GNU | 2 ROM: lower and upper page of a port | `b6fb9a3715217223c9411ba120b3a24f7b143e2a83a308cf2c07b7735d9dd8a3` |
| SWPGAMES.MOD | Swap Games ROM | Swap Games 1 | 1A | | Swap Disks; 2016 Ángel Martin; (none) | 2 ROM, pages in file order | `1d4b688b833d72325dea4155004d1d6c10c5297d3f4a876f01945351b446d306` |
| SWAPMTH.MOD | SwapMath Module | Swap Disks MATH | 1C | | Sherman Lowell, M. Faulhaber & Others; 2015 Ángel Martin; GNU General Public License | 2 ROM: lower and upper page of a port | `ec6a86319dde2a382ea67e9d6016d3984eb3d36a3d3c06a5abb049d2dfd2366f` |
| SWORDS.MOD | SWORDS ROM | SWORDS.ROM | 1A | | Geir Isene; Geir Isene; GNU Public License version 2 | 1 ROM | `aa2c84c997ba6721a10905301ee4132e6d0a0f262e70253b5eafffce1eb1e9d7` |
| TI202.MOD | TDS INST-202 Instrument | TDS INST-202 Instrument |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `9e7afcf2c09957835f2d3a3c17b6bc9e7cb3779553fb2757b63da9777553dc7a` |
| TP224.MOD | TDS PLOT-224 Plotter | TDS PLOT-224 Plotter |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `0c5b535773f744f5cf7b98bd6b9cc2a023ec604161a31eec5bbc7682f7397b8e` |
| TS403.MOD | TDS SURV-403 Surveying | TDS SURV-403 Surveying |  | | (none); (none); (none) | 4 ROM | `f92d780a44adb9fec5e91ce03e456dc50795bfe7948302471c2ad6fc23af0b73` |
| SIM.MOD | TDS SURV-505 SIM ROM | SURV | | | TDS; (none); (none) | 4 ROM: two lower and upper pairs | `0b41151a9a145bf710decda16ad3b3c1ee2f30af7153f07748b55f177695e585` |
| TEXTED.MOD | Text Editor | Text Editor |  | | (none); (none); (none) | 1 ROM | `6754972c4722a2a361aca1879d4e188daa71239739113da75c164a83569339c5` |
| TIDES.MOD | Tides ROM | TIDES Module | 1C | | JM Baillard & Angel Martin; 2015 Angel Martin; GNU General Public License | 1 ROM | `da9cada2b4c35f438cd102ad953c86adc257d7460bf67f1dac48d9825a34a2f9` |
| TVM_1E.MOD | Time Value of Money ROM | TIME VALUE of MONEY | 1G | | Ángel Martin; 2007 Ángel Martin; GNU General Public License | 1 ROM | `c3cae7a03725f154a108b35bd4c4096057ec8e26b9a0b4831dc4f2f5c3b709bb` |
| TOMSROM1.MOD | TOMSROM 1 | TOMSROM 1 | 1 | | Tom Bruns; Tom Bruns; Reproduced by Permission | 1 ROM | `d5f8d7397da09ccbcca5303015e4fec04717a7b29992c28a3f4a572d834a5579` |
| TOOLBOX-II.MOD | Toolbox-II ROM | TOOLBOX ROM | | | Ángel Martin; 2005 Ángel Martin; GNU General Public License | 1 ROM | `3d2ad3ebb50cabbc7977b526045297e2138f66028691493455cc674ac3b9287d` |
| TBOX4_L4.MOD | ToolBox4 | Toolbox-4 w/Lib#4 | 4K | | Diverse authors as noted; 2012 Angel Martin; GNU General Public License | 1 ROM | `752b7c3a0fc2b69c35f0f23e3379f733166ccfd6547bfc3d12bfebf3404f5c68` |
| TOOLING_PAC.MOD | Tooling Pac | Tooling Pac | | 82500A-A33 | (none) | 1 ROM | `60ecb10d95bdade0d7b7cd1394664e1c96003d2e7015f6c849629d056fe710e6` |
| TTLRKL.MOD | Total Rekall+ 2024 | Total REKALL | 3B | 2024.10.26 | Angel Martin; 2024 Angel Martin; GNU General Public License | 1 ROM | `793c8133c083c92f25f780f3e0ee20cc8965c91babc7b6ab16c86828ca4bc95b` |
| TOULMATH.MOD | Toulouse Math | Toulouse Math | 0C | | PPC-Toulouse (France); (none); (none) | 1 ROM | `5424ddb4673ffe28861243d063734c7e57cea890a32b24a19f6fa7ee67b8a7e2` |
| TR1D.mod | TOULROM | TOULROM | 1D | | PPC-Toulouse; (none); (none) | 1 ROM | `a94ad86543b1abe8f6838a52e875fd4bcf721c390655c5a272da061d6f56d2db` |
| TRANSNEP.MOD | TRANSNEP module | TRANSNEP | 1B | | Jean-Marc Baillard; 2015 Jean-Marc Baillard; GNU | 1 ROM | `1d4d0129486ce4d025d2984fa1397fda3bb4e30014d4f7174aa05838f9835eec` |
| TREKKIES.MOD | TREKKIES ROM | Star Trek Module | | | J. Rausch; R. Garner; C. Reinstein; T. Beers; 2010 Ángel Martin; GNU General Public License | 1 ROM | `1acad7704386d5bf5d1daf30bf00ca7fb5d185d18b699783c713ac4b8cd1a6dc` |
| TMAX3A.MOD | Turbo-MAX | Turbo-MAX | 3A | | (none); (none); (none) | 1 ROM | `63ec45118436f66ebc86bf3f34b4367cc664b8689c450a63895f5e817219c9e7` |
| UNITCONV.MOD | Unit Conversion | Unit Conversion V3 | | | Angel Martin and others as noted; 2010 Angel Martin; GNU General Public License | 1 ROM | `dce6eefe12f1d80b04ce4da01e4b64b03fccc565eaebdb74084a631099a719ab` |
| NEW_DEVIL.MOD | Updated HP-IL Development Module | New IL Development Module | BA | 00041-15043 | Hewlett-Packard, Ángel Martin; Hewlett-Packard, Ángel Martin; Hewlett-Packard Company makes no warranty as to the accuracy or completeness of the foregoing information and hereby disclaims any responsibility therefore. | 2 ROM: lower and upper page of a port | `1dc2a24c9d8dacc482845b9000d894befdf2a5cd5898e4b8cafb199c378cf3a4` |
| USER_CAL.MOD | User's Calendar Module | USER Calendars | 1A | | Poul Kaarup & Others; 2015 Angel Martin; GNU General Public License | 1 ROM | `6e26b8129c65729b64b41d9271aaee67d638bf76e27ff29a1fe9eaa5559e3377` |
| BBALL.MOD | User's Program Library - Baseball | User's Program Library - Baseball |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `55800710e84eb7a7b30e2e618dc83512ef8504b2e49fb7145c8c4205989d6249` |
| UPLMTH.MOD | User's Program Library - Math | User's Program Library - Math |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `2fd8ee27b27e252f2f097980596760aae1b4e848d193b06fa4196d4c29ce145b` |
| USPS.MOD | USPS Module | US Postal Service | | | (none) | 2 ROM: lower and upper page of a port | `27d8a57207933965a89788debf9419385d90497cfb9d38bdfc92db50702d57bd` |
| VA-BOARD.MOD | Valentin Albillo's Games | Valentin Albillo's Games |  | | (none); (none); (none) | 1 ROM | `b0977de619a730ead55b155102bc83ccc6087b6edf269c37ba0dcabe3210a1af` |
| VA-MATH.MOD | Valentin Albillo's Math | Valentin Albillo's Math | 1A | | (none); (none); (none) | 1 ROM | `6bae1e73646b782c41a122a68ca13028f147c0d4eb5da4ee2ac95f049e7527c2` |
| VALPAC.MOD | VALPAC | Valuation 1 | 1 | HP 82500A-E06 | E M Reeves; (none); (none) | 1 ROM | `67a839ef29e431a996174c41b2254cc79530023fd9eddb91a882ef4bce0d51fd` |
| VECTORS.MOD | Vector Analysis ROM | Vector Analysis | | | Angel Martin and others as noted; 2011; (none) | 1 ROM | `d66bf34753fa3c585ce9ad97f3a74339fd6420d5d1e9e9e659ade8e56111b285` |
| VEGAS1C.MOD | Vegas | Vegas | 1C | | (none); (none); (none) | 1 ROM | `01d2f9d0e4078b42f81bd6624faa5ac6204931e89af6ef11bec060c3f2593c01` |
| VERMPACK.MOD | Vermpack | Vermpack | 2A | | Johannes Grösbrink; (none); (none) | 1 ROM | `686b7c7d1ea101ffd0d65dd63b93ee988582a37ad8fe039c49ba7e004d69ff09` |
| WARP_BS3.MOD | WARP_Core+ K15 | Warp_Core BS++ | 6.8 | 2024.02.03 | Angel Martin; 2017-2021; GNU General Public License | 3 ROM: one page, banks 1-3 (bank-switched) | `5d103f431c44cd9310a4cd6648b3345f9eb278843ab6cd2c919d01f01971986b` |
| WWDAPPS.MOD | Wickes, Wlodek, Dearing Books | Wickes, Wlodek, Dearing Books |  | | (none); (none); (none) | 1 ROM | `f1edbb02ac02d92fb283c32a345aa1eaad6952943a982de2dd4a69d94071ee82` |
| WPNEFF.MOD | WPN Effects | WPN Effects |  | | (none); (none); (none) | 2 ROM: lower and upper page of a port | `971e6d1a56b8c1dfca08611feec1601c1e0c3ca474d2c17189c40256c771f94d` |
| XMEMXF.MOD | X-MEM X-FUNCTIONS Module | XMEM X-Functions | 1A | 2022.06.08 | Á. Martin, H. Thörngren, D. Wilder, and Others; 2016-2022 Ángel Martin; GNU General Public License | 1 ROM | `4a2777f0b6d3da522f918d7fe0f47dba66e3024fc988eff7cd8b9d809c530143` |
| XMMTRX.MOD | X-MTRX APPS | XM MTRX 2A | 2A | 2022.06.09 | JM Baillard, Ángel Martin & others; 2016-2022 Ángel Martin; GNU General Public License | 1 ROM | `e4d71dbff705421632badc642d2f4a6391bb839b8c417fadf4bf0b47ec6f80a1` |
| XMPPC.MOD | X-PPC APPS | XM PPC 2A | 2A | 2022.06.10 | PPC Members; 2016-2022 Ángel Martin; GNU General Public License | 1 ROM | `728433952ebd3a1217c2e578695f119e9870d69cb8b9f9f19b1d5deab34664b4` |
| XFMHEP.MOD | XFMHEP ROM | XFMHEP ROM | 1B | | Sebastian Toelg; 2013 Sebastian Toelg; GNU General Public License | 1 ROM | `34891415652c331c01b92c80b23e3294b9696016063833633dcd9dc727c19056` |
| XFRAME.MOD | XFRAME Module | Beams & Frames | 1B | | Alois Kemmerl; Ángel Martin; (none) | 2 ROM: lower and upper page of a port | `d3144fcfcd082826e028a96f8fe58b35e433b24f51b156980d8ffcf3f82c2692` |
| XMTWIN.MOD | XMEM-TWIN Module | XM TWIN 3A | 3A | 2023.01.09 | Ángel Martin; 2016-2023 Ángel Martin; GNU General Public License | 1 ROM | `b1ff3da6ac8f4d082b03d002390c1ebd03e7b4d51bfb36bed7b60fd54b1310db` |
| XMSTAT.MOD | XMSTAT Module | Extended Statistics ROM | 1F | 2022.04.30 | Diverse. See manual for details.; 2015-2018 Ángel Martin; GNU General Public License. parts covered by the QPL | 1 ROM | `f7971541b91d52b9a0c90eb7d7c427c63fb05f7e02f2f9cedd12fd8de72e711f` |
| XROM.MOD | XROM ROM | XROM ROM 1D | 1D | | N. Crowle, K. Huppertz, G. McClure and others; Ángel Martin 2016; (none) | 1 ROM | `f097fd8c689fc383a5b60222497e1a2fdf3e30a72870c435232164afc5d44a75` |
| XTRUSS.MOD | XTRUSS Module | Truss Structures | 1B | | Alois Kemmerl - 1983; 2015 Ángel Martin; (none) | 2 ROM: lower and upper page of a port | `cde3fd77bdef3a87e6882a314dc84dad51f92f2230cbc9be9a9932613990d364` |
| ZDERIVE41.MOD | ZDERIVE41 | ZDERIVE41 | 2A | | Jean-Marc Baillard; 2016 Jean-Marc Baillard; GNU | 2 ROM | `4d013b2533b1d9fbd2fc0d3b7b8e68e95833fee794245658ad17b3263ed89b55` |
| ZENROM.MOD | ZENROM | ZENROM | | 82500A-E36 | Zengrange; "Copyright 1984-2006 Zengrange Defence Systems, Ltd, UK. Reproduced by permission on hp41.org"; a warranty disclaimer | 1 ROM | `bd9ac7e8a0bd30165b2b62fffe3b32df55f4a52d7b296eba84ec3952efec8a35` |

### Comparison with V41 R9O

Of the 34 modules bundled first, thirteen are byte for byte the `MOD/` entries
of V41R9O-Source.zip (above): ADV-APP, ASSEMBLER3, CCD, EXT-IL, FORTH, HEPAX,
ICEBOX, NEXT, PANAME, PPC, SANDBOX, SKWIDBC and ZENROM. Two differ from their
V41 R9O namesakes only in the ID strings of their page records, not in any ROM
word: AECROM.MOD (page 0's ID `A,,,,C.` for `A;,;,C.`, 2 bytes) and DAVID.MOD
(the "Labels" page's ID is blank for `@@@@`, 4 bytes). ALPHA.MOD is a later
version of V41 R9O's ALPHA.MOD: its header (the author adds "and others as
noted", the copyright says 2007 for 2005), its page record and its ROM words
differ. Six (41Z_BS_2X2, LIBRARY4, OSX_BS4X, POWER_CL, SMATH44_4x4 and
SNDMATRX4_BS) are later than V41 R9O, which carries older variants (41Z.MOD,
SANDMATH.MOD) or none of them. V41 R9O has none of the other twelve (ALGEBRA,
ASTRO10000, CHESS, FUNSTUFF, MAHJONG, POLYN_8K, QUATERNION, RAMPAGX4, RUBIKS,
SUDOKU, TBOX4_L4 and UNITCONV); FUNSTUFF and RAMPAGX4 have since been replaced
by the library's later files. Of the 110 modules added next, 21 are byte
for byte V41 R9O entries: APAC, ASSEMBLER4, ASTROLOGY, AUTOFINANCE, BCMW,
BEECHCRAFT, BLDROM, BOEING-B52, CCD-OSX, CMT-200, CMT-300, CVPAK, DIAMOND,
DYERKA, GMAC2, GMAC3, ICODE, Laitram-XQ2, LANDNAV, MELBOURNE and PPC-MELB
(Laitram-XQ2.mod is its LAITRAM-XQ2.MOD). Two differ from their V41 R9O
namesakes: 41Z.MOD and HYDRACOMP.MOD. V41 R9O has none of the other 87. Of the
88 added last, 16 are byte for byte V41 R9O entries: MDP1, MDP2, MIL-ENG, MLROM,
MUECKE, NAVCOM2, NFCROM, PRIDE, PROFISET, PS0F, ROMSV01, SGS-GAS, SIM, SIMPLEX,
SPEED-MACHINE2 and XFMHEP. Three differ from their V41 R9O namesakes:
NAVPAC2.MOD, SUP-R-ROM.MOD and USPS.MOD. V41 R9O has none of the other 69.

### Notes on the headers

- Four headers carry text that was saved in the wrong character set: the
  author of RAMPAGX4.MOD is "Hakan ThÃ¶rgren & Ãngel Martin", the copyright of
  LIBRARY4.MOD is "2016-2022 Ãngel Martin" and that of RUBIKS.MOD is
  "2010 Ãngel Martin", and the comment of POLYN_8K.MOD is
  "Compiled by ?ngel M. Martin". The table gives the names as meant.
- The part numbers of 41Z_BS_2X2.MOD, CHESS.MOD, LIBRARY4.MOD, OSX_BS4X.MOD,
  SMATH44_4x4.MOD and SNDMATRX4_BS.MOD are dates, as is usual in Angel
  Martin's modules; the calculator identifies each of them by its date.
- The first page of ALGEBRA.MOD and of POLYN_8K.MOD has the same record name
  and ID ("-POLYROM", `PL-1A`) but is a different image in each (60 functions
  against 50, different version words). Both pages say XROM 06.
- The titles of TBOX4_L4.MOD and RAMPAGX4.MOD say "w/Lib#4": they are made to
  be used with Library 4, which is bundled separately ("Library 4").
- The headers of ACTION_GMS.MOD, ADVT_1.MOD, ADVT_2.MOD, BESSEL_8K.MOD,
  boost.mod, BUFFER.MOD, CCDADV.MOD, CIVUSER.MOD, COUNTRIES.MOD, CRYPTO41.MOD,
  CVLENG.MOD, DICTIONARY_V4.MOD, DIFFEQTN.MOD, DIGITPAC.MOD, ELIPAPPS.MOD,
  ELLIPTIC.MOD, ETSII_5AB.MOD, EVAL_EQNS.MOD, EVAL_VF.MOD, FILTERS.MOD,
  IL_BUFFER.MOD, INTEGRATOR.MOD, ladybug.mod, MLONDON.MOD, MMADRID.MOD,
  MPARIS.MOD, MPATHS.MOD, NEW_DEVIL.MOD, NONLINR.MOD, NYCSUB.MOD, OS4.MOD,
  RAMPAGE_CX.MOD, RAW_GAMES.MOD, RECURSE.MOD, SAMLUNG.MOD, SERIES.MOD,
  SIROM.MOD, SWAPMTH.MOD, SWPGAMES.MOD, TOOLBOX-II.MOD, TVM_1E.MOD, U-BAHN.MOD,
  XFRAME.MOD, XMEMXF.MOD, XMMTRX.MOD, XMPPC.MOD, XMSTAT.MOD, XMTWIN.MOD,
  XROM.MOD and XTRUSS.MOD were also saved as UTF-8 or with a letter lost
  ("?ngel"); the table gives their text as meant.
