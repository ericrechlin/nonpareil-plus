/* SPDX-License-Identifier: GPL-2.0-or-later
 * HP-41 port rules and bundled standard modules (see hp41_ports.h).
 */
#include "hp41_ports.h"
#include "calcdef.h"
#include "mod1_file.h"
#include "platform.h"
#include "lite_features.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#endif

/* Bundled in calculators/modules by tools/prepare_models.py, which reads this
   table. Provenance: roms/41-modules/README.md (the V41 R9O MOD directory,
   and the third-party modules from hp41.org's module library) and ncd/41c
   (82143A). Order and names: hp41_ports.h. */
const np_standard_module np_standard_modules[] = {
  {"82104A", "CARD-RDR.MOD", "HP 82104A Card Reader", ""},
  {"82106A", "MEM.MOD", "HP 82106A Memory Module", ""},
  {"82143A", "82143a.mod", "HP 82143A Printer", ""},
  {"82153A", "WAND.MOD", "HP 82153A Barcode Wand", ""},
  /* Bundled since 0.10 (roms/41-modules) and offered by the old Android
     dialog, but left out of 0.14 list of nine. It needs no
     loop or devices: alone it runs a closed HP-IL loop (doc/native/hpil.md). */
  {"82160A", "HPIL.MOD", "HP 82160A HP-IL Module", ""},
  {"82170A", "QUADMEM.MOD", "HP 82170A Quad Memory Module", ""},
  {"82180A", "EXT-FUNS.MOD", "HP 82180A Extended Functions/Memory Module", ""},
  {"82181A", "EXT-MEM.MOD", "HP 82181A Extended Memory Module", ""},
  {"82182A", "TIME.MOD", "HP 82182A Time Module", ""},
  {"82184A", "PLOTTER.MOD", "HP 82184A Plotter Module", ""},
  {"82242A", "IR-PRINT.MOD", "HP 82242A Infrared Printer Module", ""},
  /* The HP application pacs (roms/41-modules/README.md), by the part
     number in their MOD headers. */
  {"00041-15055", "ADVANTAGE.MOD", "HP 00041-15055 Advantage Pac", ""},
  {"00041-15018", "AVIATION.MOD", "HP 00041-15018 Aviation Pac", ""},
  {"00041-15006", "CIRCUIT.MOD", "HP 00041-15006 Circuit Analysis Pac", ""},
  {"00041-15024", "CLINICAL.MOD", "HP 00041-15024 Clinical Lab & Nuclear Medicine Pac", ""},
  {"00041-15004", "FINANCE.MOD", "HP 00041-15004 Financial Decisions Pac", ""},
  {"00041-15022", "GAMES.MOD", "HP 00041-15022 Games Pac", ""},
  {"00041-15023", "HOME-MGT.MOD", "HP 00041-15023 Home Management Pac", ""},
  {"00041-15020", "MACHINE.MOD", "HP 00041-15020 Machine Design Pac", ""},
  {"5061-5261", "MATH.MOD", "HP 5061-5261 Math Pac", ""},
  {"00041-15017", "NAVIGATION.MOD", "HP 00041-15017 Navigation Pac", ""},
  {"00041-15039", "PETROLEUM.MOD", "HP 00041-15039 Petroleum Fluids Pac", ""},
  {"00041-15016", "REAL-ESTATE.MOD", "HP 00041-15016 Real Estate Pac", ""},
  {"00041-15026", "SECURITIES.MOD", "HP 00041-15026 Securities Pac", ""},
  {"00041-15001", "STANDARD.MOD", "HP 00041-15001 Standard Applications Pac", ""},
  {"00041-15002", "STAT.MOD", "HP 00041-15002 Stat Pac", ""},
  {"00041-15027", "STRESS.MOD", "HP 00041-15027 Stress Analysis Pac", ""},
  {"00041-15021", "STRUCTURAL.MOD", "HP 00041-15021 Structural Analysis Pac", ""},
  {"00041-15005", "SURVEY.MOD", "HP 00041-15005 Surveying Pac", ""},
  {"00041-15019", "THERMAL.MOD", "HP 00041-15019 Thermal & Transport Science Pac", ""},
  /* HP modules from systemyde's 41CL ROM images, by name; their
     headers give no part number. */
  {"", "AUTOSTRT.MOD", "HP Automatic Start and Cassette Duplication Module", "HP Automatic Start & Cassette Duplication Module"},
  {"", "EXTIO-1A.MOD", "HP Extended I/O Module", "HP Extended I/O Module"},
  {"", "SERVICE.MOD", "HP Service Module (diagnostic ROM)", "HP Service Module (diagnostic ROM)"},
  /* Third-party modules, by display
     name. part is what the MOD header says (Angel Martin's modules put a date
     there); a module whose header gives none is known by its title, the last
     field. */
  {"", "MORTAR120.MOD", "120mm Mortar", "120mm Mortar"},
  {"", "SYSDEMO.MOD", "41 SYSTEM DEMO ROM", "HP41 System Demo"},
  {"", "41ENS.MOD", "41-ENS", "41-ENS"},
  {"2024.09.08", "41Z_BS_2X2.MOD", "41Z Complex", ""},
  {"", "ABRAFRACT.MOD", "Abrasive Formulations Module", "Abrasive Formulations V1.1"},
  {"", "ACTION_GMS.MOD", "Action Games ROM", "ACTION GAMES - II"},
  {"", "AD_ASTRA.MOD", "Ad Astra", "Ad Astra"},
  {"", "ADV-APP.MOD", "Advantage Application", "Advantage Application ROM"},
  {"21.01.2020", "ADVTGMTH.MOD", "Advantage Math ROM - Extensions to the SandMatrix, part I", ""},
  {"", "ADVT_1.MOD", "Adventure Games ROM Part 1: DUNGEON", "ADVENTURE_Part #1"},
  {"", "ADVT_2.MOD", "Adventure Games ROM Part 2: ADVENTURE", "ADVENTURE_Part #2"},
  {"", "ADVENTURE.MOD", "Adventure ROM", "ADVENTURES"},
  {"", "AECROM.MOD", "AECROM", "AECROM Module"},
  {"", "AECROM-II.mod", "AECROM-II", "AECROM-II Module"},
  {"", "AFDC1.MOD", "AFDC1 (Morzen System ROM)", "AFDC1 (Morzen System ROM)"},
  {"", "AFDC2.MOD", "AFDC2", "AFDC2"},
  {"", "FOR_FEE.MOD", "AirCon Loads & Water Well Strata", "AirCon Loads & Water Well Strata"},
  {"", "ALGEBRA.MOD", "Algebra", "Algebra Module"},
  {"", "ALPHA44.MOD", "Alpha #4", "ALPHA 44 - 2x FATs"},
  {"", "ALPHA.MOD", "Alpha ROM", "ALPHA ROM"},
  {"", "AMASTRO.mod", "AMASTRO ROM", "AMASTRO.ROM"},
  {"26.04.2021", "OSX_BS4X-P6.MOD", "AMC_OS/X BS4 Module (Port 6)", ""},
  {"26.04.2021", "OSX_BS4X-P7.MOD", "AMC_OS/X BS4 Module (Port 7)", ""},
  {"", "ANCHORAGE.mod", "Anchorage Module", "ANCHORAGE"},
  {"", "ANGELZ.MOD", "Angel's ZEPROM", "Angel's ZEPROM"},
  {"", "GOSMANN.MOD", "Anwenderhandbuch HP-41C/CV", "Anwenderhandbuch HP-41C/CV"},
  {"2022.12.19", "HP41AOS.MOD", "AOS ROM", ""},
  {"", "AP550-2.MOD", "AP550-A2 Targeting", "AP550-A2 Targeting"},
  {"", "AP550-3.MOD", "AP550-A3 Targeting", "AP550-A3 Targeting"},
  {"", "SERIES.MOD", "Areas, Sums & Series ROM", "Sums, Series and Areas - SSA ROM"},
  {"", "L119.MOD", "Artillery Fire Data Computer Howitzer L119 (AFDC-L119)", "AFDC-L119 Artillery Fire Data Computer"},
  {"", "ASSEMBLER3.MOD", "Assembler 3 (ZEPROM)", "Assembler 3"},
  {"", "ASSEMBLER4.MOD", "Assembler 4", "Assembler 4"},
  {"", "ASTRO1.MOD", "ASTRO*ROM", "ASTRO*ROM"},
  {"", "ASTRO10000.mod", "ASTRO-10000", "ASTRO10000"},
  {"", "ASTRO2010.MOD", "ASTRO2010 ROM", "ASTRO 2010"},
  {"", "ASTROLOGY.MOD", "Astrology", "Astrology ROM"},
  {"", "ASTROREFR.mod", "ASTROREFR Module", "ASTROREFR"},
  {"", "ASTROUI.MOD", "ASTROUI ROM", "ASTRO U/I"},
  {"", "AUTOFINANCE.MOD", "AutoFinance Module", "Auto Finance"},
  {"", "APAC.MOD", "Aviation PAC 1982 for P-3B/C Orion", "Aviation PAC 1982 for P-3B/C Orion"},
  {"", "BALLIST.MOD", "Ballistics programs", "Ballistics programs"},
  {"", "BBS.MOD", "Banken Beratung Service", "Banken Beratung Service"},
  {"", "BASIC.MOD", "Basic & Word Processor Module", "Basic and Word ROM"},
  {"", "BSH.MOD", "Bausparkasse Schwabisch Hall", "Bausparkasse Schwabisch Hall"},
  {"", "BGUG_IDC.MOD", "BCMC Blood/Urine Glucose ROM", "BCMC Blood/Urine Glucose ROM"},
  {"", "ML-IDC.MOD", "BCMC Insulin Diagnostic Computer ROM", "BCMC Insulin Diagnostic Computer ROM"},
  {"", "BCMW.MOD", "BCMW Module", "BCMW"},
  {"", "BEECHCRAFT.MOD", "Beechcraft Module", "Aviation ROM"},
  {"", "BESSEL_8K.MOD", "Bessel Functions Module", "BESSEL ROM"},
  {"", "BJ1B.MOD", "Blackjack", "Blackjack"},
  {"", "MAX2E.MOD", "Blackjack MAX", "Blackjack MAX"},
  {"", "BLDROM.MOD", "BLDROM", "BLDROM"},
  {"", "YACHT.MOD", "Bobby Schenk's Yacht Module", "Bobby Schenk's Yacht Module"},
  {"", "BOEING-B52.MOD", "Boeing-B52 Module", "Boeing B52 ROM"},
  {"", "boost.mod", "Boost41", "Boost"},
  {"", "BUDER1.MOD", "Buderus Heating Design I", "Buderus Heating Design I"},
  {"", "BUDER2.MOD", "Buderus Heating Design II", "Buderus Heating Design II"},
  {"", "BUDER3.MOD", "Buderus Heating Design III", "Buderus Heating Design III"},
  {"", "KACHELN.MOD", "Buderus Kachelufen", "Buderus Kachelufen"},
  {"", "BUFFER.MOD", "Bufferland ROM", "BUFFER ROM"},
  {"", "BVS-1.MOD", "Business Valuation", "Business Valuation"},
  {"", "C141B.MOD", "C141B-FSC", "C141B-FSC"},
  {"", "CAB41.MOD", "CAB41 Module", "CAB41"},
  {"", "DST12.MOD", "CalTrans Survey", "CalTrans Survey"},
  {"", "CMA-1.MOD", "Capital Management", "Capital Management"},
  {"", "CIPW.MOD", "Cation Norm", "Cation Norm"},
  {"", "CCD.MOD", "CCD", "CCD Module"},
  {"", "CCDADV.MOD", "CCD Advanced Pac", "Advanced CCD Pack"},
  {"", "CCDAPPS.MOD", "CCD Manual examples", "CCD Manual examples"},
  {"", "CCD-OSX.MOD", "CCD OS/X", "CCD OS/X Module"},
  {"2022.09.15", "CHAOS.MOD", "Chaos ROM", ""},
  {"", "CHEMIST2.MOD", "Chemistry-2", "Chemistry-2"},
  {"27.01.2020", "CHESS.MOD", "Chess", ""},
  {"", "CIVUSER.MOD", "CIVUSER Module", "Civil Engineering Solutions Book"},
  {"", "CMT-200.MOD", "CMT-200 ROM", "CMT-200 Data Acquisition and Control System"},
  {"", "CMT-300.MOD", "CMT-300 ROM", "CMT-300"},
  {"", "COCKTAIL41.mod", "COCKTAIL41", "COCKTAIL41"},
  {"01.11.2020", "CPXMTRX.MOD", "Complex Matrix ROM", ""},
  {"", "4WINS.MOD", "Connect Four Game", "Connect Four Game"},
  {"", "CONTOUR.MOD", "Contour", "Contour"},
  {"", "REGULA.MOD", "Control Systems (from German book)", "Control Systems (from German book)"},
  {"", "COUNTRIES.MOD", "Countries ROM", "Country Capitals ROM"},
  {"", "CRYPTO41.MOD", "CRYPTO41 Module", "Cryptography ROM"},
  {"", "CURVEFIT.MOD", "Curve Fitting Module", "Curve Fitting Module"},
  {"", "CVPAK.MOD", "Cv-PAK Module", "CV-PAK"},
  {"", "CVLENG.MOD", "CVLENG Module", "Civil Engineering Solutions Book"},
  {"84081B", "DAVID.MOD", "David Assembler", ""},
  {"", "DURPRG14.MOD", "Dekra Umfall Rechner - Accident Forensics 1-4", "Dekra Umfall Rechner - Accident Forensics 1-4"},
  {"", "DURPRG57.MOD", "Dekra Umfall Rechner - Accident Forensics 5-7", "Dekra Umfall Rechner - Accident Forensics 5-7"},
  {"", "KRAUS.MOD", "Der HP-41 C/CV in Handwerk und Industrie", "Der HP-41 C/CV in Handwerk und Industrie"},
  {"", "DERIVE41.mod", "DERIVE41", "DERIVE41"},
  {"", "DERIVE41+.mod", "DERIVE41+", "DERIVE41+"},
  {"", "DERIVITGR.mod", "DERIVITGR module", "DERIVITGR"},
  {"", "DIAMOND.MOD", "Diamond Module", "Diamond ROM"},
  {"", "DIFFEQTN.MOD", "Differential Equations ROM", "Differential Equations"},
  {"", "DIFFGEO1.mod", "DIFFGEO1 Module", "DIFFGEO1"},
  {"", "DIFFGEO2.mod", "DIFFGEO2 Module", "DIFFGEO2"},
  {"", "DIFFGEOM.mod", "DIFFGEOM Module", "DIFFGEOM"},
  {"", "DIGITPAC.MOD", "DIGITPAC ROM", "Digital PAC"},
  {"", "DISASM4E.MOD", "DISASM", "DISASM 4E"},
  {"", "DIST7.MOD", "District 7 Survey", "District 7 Survey"},
  {"", "PAPERS2.MOD", "Diverse Engineering Papers", "Diverse Engineering Papers"},
  {"", "DIVINATION.mod", "DIVINATION Module", "DIVINATION"},
  {"", "DIVER.MOD", "Diving", "Diving"},
  {"", "DRP16K.MOD", "Drilling Rig Platform", "Drilling Rig Platform"},
  {"", "DSTAT.mod", "DSTAT ROM", "DSTAT.ROM"},
  {"", "DBLDOWN.MOD", "Dual Numbers Applications", "Dual Numbers Applications"},
  {"", "DUAL_APP.MOD", "Dual Stack Applications", "Dual Stack Applications"},
  {"", "DYERKA.MOD", "Dyerka Module", "Test ROM 1"},
  {"", "E-6A.MOD", "E-6A W&B", "E-6A W&B"},
  {"14.02.2020", "FILTERS.MOD", "EE Filters Module", ""},
  {"", "ELLIPSOID.mod", "Ellipsoid Module", "ELLIPSOID"},
  {"", "ELLIPSREF.mod", "Ellipsoidal Refraction Module", "ELLIPSREF"},
  {"", "ELIPAPPS.MOD", "Elliptic Applications", "Elliptic Integrals ROM"},
  {"", "ELLIPTIC.MOD", "Elliptic Module", "Elliptic Integrals ROM"},
  {"", "TINKER_AFB.MOD", "EMS MOD9", "E3A FMS MOD9"},
  {"", "DICTIONARY_V4.MOD", "English<>Spanish Dictionary Module", "Dictionary Spanish<>English"},
  {"", "EPH2026DEC.mod", "Ephemerides Module (EPH2026DEC)", "EPH2026DEC"},
  {"30.08.2020", "EPIDEMICS.MOD", "Epidemics Module", ""},
  {"", "EQN_LIB.MOD", "Equation Library", "Equation Library"},
  {"2022.09.20", "EVAL_EQNS.MOD", "Equation Solver ROM", ""},
  {"", "ETSII_3AB.MOD", "ETSII Engineering Programs Collection 3A/B", "ETSII 3 - Thermal & Co."},
  {"", "ETSII_4AB.MOD", "ETSII Engineering Programs Collection 4A/B", "ETSII 4 - Fluids, Work & Heat"},
  {"", "ETSII_5AB.MOD", "ETSII Engineering Programs Collection 5A/B", "ETSII 5 - Electro"},
  {"", "ETSII_6.MOD", "ETSII Engineering Programs Collection 6", "ETSII 6 - Control Sys & Numrc Methods"},
  {"", "XPLORE.MOD", "Explore Games", "Explore Games"},
  {"", "EXT-IL.MOD", "EXT IL (Skwid Ink)", "Extended IL ROM"},
  {"", "JARRET.MOD", "Extended Functions / Synthetic Programming Book Routines", "XF / Synthetic Programming Book Routines"},
  {"", "EXILPS.MOD", "Extended IL Plus", "Extended IL Plus"},
  {"", "XMASSTG.MOD", "Extended Mass Storage", "Extended Mass Storage"},
  {"82500B-A21", "FAIRFIELD.MOD", "Fairfield ROM", ""},
  {"", "FISHSTOK.MOD", "Fish Stock Calculations", "Fish Stock Calculations"},
  {"", "NASA.MOD", "Flight and Aeronautics Papers", "Flight and Aeronautics Papers"},
  {"", "FOCAL_ASSY.mod", "Focal Assembly/Disassembly Module", "FOCAl_Assembler?"},
  {"", "FORECAST.MOD", "Forecast Module 1", "FORECASTER ROM"},
  {"", "FCAST2.MOD", "Forecast Module 2", "Forecast Module 2"},
  {"", "FCAST3.MOD", "Forecast Module 3", "Forecast Module 3"},
  {"2022.07.28", "EVAL_VF.MOD", "Formula Evaluation VF ROM VF++", ""},
  {"2022.07.27", "EVAL_APPS.MOD", "Formula Evaluation VF ROM VF++ Applications", ""},
  {"08.12.2020", "FORTH+.MOD", "FORTH+ ROM", ""},
  {"", "FORTH.MOD", "Forth-41", "FORTH 41"},
  {"", "FACC.MOD", "Forward Air Controller & Wind Correction (300889 FACC)", "Forward Air Controller & Wind Correction"},
  {"", "ITGDIFF.MOD", "Fractional Integration & Differentiation", "Fractional Integration & Differentiation"},
  {"", "FRNCHADV.MOD", "French Adventure", "French Adventure"},
  {"", "FUNSTUFF.MOD", "Fun Stuff", "Fun Stuff Module"},
  {"", "GAMEZONE.MOD", "Game Zone", "Game Zone"},
  {"", "GASPROP_p.MOD", "GASPROP Module", "Gas Properties LGA"},
  {"", "GEIR.mod", "GEIR ROM GE1R", "GEIR.ROM"},
  {"", "GELENKGT.MOD", "Gelenkgetriebe Konstruktion", "Gelenkgetriebe Konstruktion"},
  {"", "RAWFL.MOD", "Gene's RAW files", "Gene's RAW files"},
  {"", "GE126A.MOD", "Geodata 126A", "Geodata 126A"},
  {"", "LATLON.MOD", "Geodetics", "Geodetics"},
  {"", "GEOMTR11.MOD", "Geometry-11 Module", "Geometry 2011"},
  {"", "GJM_2E.MOD", "GJM Module", "GJM MODULE REV 2"},
  {"", "GMAC1.MOD", "GMAC 1", "GMAC 1"},
  {"", "GMAC2.MOD", "GMAC II Module", "GMAC II"},
  {"82509A-SO5", "GMAC3.MOD", "GMAC III Module", ""},
  {"", "GONG.MOD", "GONG Report", "GONG Report"},
  {"", "GRAFIKS12.MOD", "Grafiks 1/2", "Grafiks 1/2"},
  {"", "GRAFIKS34.MOD", "Grafiks 3/4", "Grafiks 3/4"},
  {"", "NBODYPB.mod", "Gravitational n-body Module", "NBODYPB"},
  {"", "NBODY41.MOD", "Gravitational N-body Problems", "Gravitational N-body Problems"},
  {"", "GRAVITIME.MOD", "GRAVITIME Module", "Gravity & Time ROM"},
  {"", "HAMDIST.MOD", "HAM Distances", "HAM Distances"},
  {"", "HANDY.mod", "Handy Compact ROM", "Handy Compact ROM"},
  {"", "HANGMEN.MOD", "Hangman Games", "Hangman Games"},
  {"", "HEATEX.MOD", "Heat Exchange", "Heat Exchange"},
  {"", "HELICOP.MOD", "Helicopters", "Helicopters"},
  {"11.05.2020", "HELPSYS.MOD", "Help System Module", ""},
  {"", "HEPAX.MOD", "HEPAX", "Standard HEPAX Module"},
  {"", "HepaxAdv.mod", "HEPAX Advanced", "Advanced HEPAX Module"},
  {"", "HDISASM.MOD", "HEPAX Disassembler", "HEPAX Disassembler"},
  {"", "HEP-2MEM.MOD", "HEPAX Memory Module 16K", "HEPAX Memory Module 16K"},
  {"", "HEP-MEM.MOD", "HEPAX Memory Module 8K", "HEPAX Memory Module 8K"},
  {"", "PERIOD.MOD", "HEPAX Periodic Table", "HEPAX Periodic Table"},
  {"", "HPX_PLUS.MOD", "HEPAX Plus", "HEPAX Plus"},
  {"19.02.2019", "HEPAX_4H.MOD", "HEPAX-4H", ""},
  {"", "HOROSCOP.MOD", "Horoscope", "Horoscope"},
  {"", "HP-16C_BS.MOD", "HP-16C Emulator Module", "HP-16C Simulator - Rev. 1A"},
  {"", "MCCRNAK.MOD", "HP-41 Advanced Programming Tips Book", "HP-41 Advanced Programming Tips Book"},
  {"", "KHPBIN.MOD", "HP-41 Binary Calculator", "HP-41 Binary Calculator"},
  {"", "PRAXIS.MOD", "HP-41 in der Praxis", "HP-41 in der Praxis"},
  {"", "ANTENNAS.MOD", "HP-41 UL Solutions: Antennas", "HP-41 UL Solutions: Antennas"},
  {"", "BSMS.MOD", "HP-41 UL Solutions: Business Sales/Marketing/Stats", "HP-41 UL Solutions: Business Sales/Mktg/Stats"},
  {"", "HPCALEND.MOD", "HP-41 UL Solutions: Calendars", "HP-41 UL Solutions: Calendars"},
  {"", "CARDIO.MOD", "HP-41 UL Solutions: Cardiac/Pulmonary", "HP-41 UL Solutions: Cardiac/Pulmonary"},
  {"", "CHEMENG.MOD", "HP-41 UL Solutions: Chemical Engineering", "HP-41 UL Solutions: Chemical Engineering"},
  {"", "CHEMUSER.MOD", "HP-41 UL Solutions: Chemistry", "HP-41 UL Solutions: Chemistry"},
  {"", "CNTLSYS.MOD", "HP-41 UL Solutions: Control Systems", "HP-41 UL Solutions: Control Systems"},
  {"", "ELECENG.MOD", "HP-41 UL Solutions: Electrical Engineering", "HP-41 UL Solutions: Electrical Engineering"},
  {"", "FLUIDDYN.MOD", "HP-41 UL Solutions: Fluid Dynamics", "HP-41 UL Solutions: Fluid Dynamics"},
  {"", "GAMESB.MOD", "HP-41 UL Solutions: Games I", "HP-41 UL Solutions: Games I"},
  {"", "GEOMETRY.MOD", "HP-41 UL Solutions: Geometry", "HP-41 UL Solutions: Geometry"},
  {"", "HL_MATH.MOD", "HP-41 UL Solutions: High-Level Math", "HP-41 UL Solutions: High-Level Math"},
  {"", "HVAC.MOD", "HP-41 UL Solutions: HVAC", "HP-41 UL Solutions: HVAC"},
  {"", "LENDLS.MOD", "HP-41 UL Solutions: Lend, Lease Savings", "HP-41 UL Solutions: Lend, Lease Savings"},
  {"", "MECHENG.MOD", "HP-41 UL Solutions: Mechanical Engineering", "HP-41 UL Solutions: Mechanical Engineering"},
  {"", "OPTOMTR.MOD", "HP-41 UL Solutions: Optometry", "HP-41 UL Solutions: Optometry"},
  {"", "PHYSICS.MOD", "HP-41 UL Solutions: Physics", "HP-41 UL Solutions: Physics"},
  {"", "SOLARENG.MOD", "HP-41 UL Solutions: Solar Engineering", "HP-41 UL Solutions: Solar Engineering"},
  {"", "SESASOL.MOD", "HP-41 UL Solutions: Structural Analysis", "HP-41 UL Solutions: Structural Analysis"},
  {"", "STRUCT.MOD", "HP-41 UL Solutions: Structural Design", "HP-41 UL Solutions: Structural Design"},
  {"", "DATALOD.MOD", "HP-41 UL Solutions: Structural Design (Tables)", "HP-41 UL Solutions: Structural Design (Tables)"},
  {"", "TESTSTAT.MOD", "HP-41 UL Solutions: Test Statistics", "HP-41 UL Solutions: Test Statistics"},
  {"", "TIMERSLN.MOD", "HP-41 UL Solutions: Time", "HP-41 UL Solutions: Time"},
  {"", "HP67_FUN.mod", "HP-67 Fun ROM", "HP-67 FUN+"},
  {"", "HPILDIAG.MOD", "HP-IL Diagnostic Module", "HP-IL Diagnostic Module"},
  {"", "41Z.MOD", "HP41Z Complex Number ROM", "HP-41Z Complex Number Module"},
  {"", "41Z_44.MOD", "HP41Z Complex Number ROM #4", "HP-41Z Complex Number Module"},
  {"", "HYDRACOMP.MOD", "HYDRACOMP Module", "Hydracomp"},
  {"", "HPRCPLX.mod", "HYPERCOMPLEX module", "Hyper Complex Module"},
  {"", "HPP.MOD", "Hypothetical Probate Plus", "Hypothetical Probate Plus"},
  {"", "ICEBOX.MOD", "ICEBOX", "ICEBOX ROM"},
  {"", "ICODE.MOD", "ICODE ROM", "ICODE"},
  {"82500A-E03", "IEC287.MOD", "IEC 287 Module", ""},
  {"", "IERF.MOD", "IERF Module", "Inverse Error Fnc ROM"},
  {"", "IL_BUFFER.MOD", "IL BUFFER ROM", "IL_BUFFER"},
  {"82501A-A04", "IMS-SYS4.MOD", "IMS System-4", ""},
  {"", "INDOORS.MOD", "Indoors Lighting Module", "Philips indoors"},
  {"", "INTDIFFEQ.mod", "INTDIFFEQ module", "-INTDIFFEQ"},
  {"", "INTEGRATOR.MOD", "Integrator ROM", "Integration ROM -V2"},
  {"", "INTSOLN.MOD", "Interchangeable Solutions ULPE Program", "Interchangeable Solutions ULPE Program"},
  {"", "ISENE.mod", "ISENE ROM IS", "ISENE.ROM"},
  {"", "JIMROM.mod", "JIMROM", "JIMROM"},
  {"", "JMB_CAL.MOD", "JMB Calendars Module", "JMB Calendars"},
  {"", "JMB-MATH.MOD", "JMB Math ROM", "JMB MATH ROM"},
  {"", "JMB-MATRIX.MOD", "JMB MATRIX ROM", "JMB Matrix ROM"},
  {"", "KC135.MOD", "KC-135 Weight & Balance", "KC-135 Weight & Balance"},
  {"", "KERMI2K.MOD", "Kermi NT2000 Radiators ROM", "Kermi NT2000 Radiators ROM"},
  {"", "KNIGHTTOUR.MOD", "Knight's Tour Module", "KNIGHTTOUR"},
  {"", "LBLAPP4E.MOD", "Labels ROM for DISASM 4E", "Labels ROM for DISASM 4E"},
  {"", "ladybug.mod", "Ladybug", "Ladybug"},
  {"", "Laitram-XQ2.mod", "Laitram XQ2 Module", "Laitram XQ2"},
  {"", "LANDNAV.MOD", "LandNav", "LandNav Orienteering Module"},
  {"", "LAPLACE.MOD", "Laplace Transform", "Laplace Transform"},
  {"2022.04.12", "LIBRARY4.MOD", "Library 4", ""},
  {"", "41ZDIAG.MOD", "Library-4 41Z Diagnostic", "Library-4 41Z Diagnostic"},
  {"", "SIMPLX2.MOD", "Linear Programming", "Linear Programming"},
  {"", "LOGPAC.MOD", "LOG PAC", "LOG PAC"},
  {"", "LOGANA.MOD", "Logana", "Logana"},
  {"", "PAPERS.MOD", "Logging and Agricultural Engineering", "Logging and Agricultural Engineering"},
  {"", "BAFFLED.MOD", "Loudspeaker Baffle Design", "Loudspeaker Baffle Design"},
  {"", "LOUDSPKR.MOD", "Loudspeaker Design", "Loudspeaker Design"},
  {"", "VIEIRA.MOD", "Luiz Vieira's Collection", "Luiz Vieira's Collection"},
  {"", "MAHJONG.MOD", "Mahjong", "Mah-Jong Scoring ROM"},
  {"", "MARKS3A.MOD", "Marks M-CODE Debugger", "Mcode Debugger"},
  {"", "MMINDS.MOD", "Master Minds Games", "Master Minds Games"},
  {"", "CRTVONK.MOD", "Math Programs Collection", "Math Programs Collection"},
  {"", "MAZES.MOD", "Mazes and Puzzle Games", "Mazes and Puzzle Games"},
  {"", "MBK-EP.MOD", "MBK EPROM", "MBK EPROM"},
  {"", "MDP1.MOD", "MDP ROM 1", "MDP1"},
  {"", "MDP2.MOD", "MDP ROM 2", "MDP2"},
  {"", "MDC_ROM.MOD", "Medication Dosing Calculator", "Medication Dosing Calculator"},
  {"", "MELBOURNE.MOD", "MELBROM", "Melbourne ROM"},
  {"", "CALCS.MOD", "Merchantile Mutual Live Mortgages", "Merchantile Mutual Live Mortgages"},
  {"", "IPALL.MOD", "Merchantile Mutual Plus/Investment Pac", "Merchantile Mutual Plus/Investment Pac"},
  {"", "MIL-ENG.MOD", "MIL-ENG Module", "Military Engineering"},
  {"", "MORTAR.MOD", "MINDEF MORTAR Module", "MINDEF MORTAR Module"},
  {"", "MLROM.MOD", "ML ROM", "ML ROM"},
  {"", "MONOPOLY.MOD", "MoNoPoLY Module", "Monopoly ROM"},
  {"", "MPL2V1F.MOD", "Multi-Precision Library", ""},
  {"", "MW6KOELN.MOD", "MW6KOELN", "MW6KOELN EPROM"},
  {"", "MWKLN3.MOD", "MWK-3: Standardroutinen, k-Werk", "MWK-3: Standardroutinen, k-Werk"},
  {"", "MWKLN4.MOD", "MWK-4: Wärmebedarf, Heizlast, Rohrnetz", "MWK-4: Waermebedarf, Heizlast, Rohrnetz"},
  {"", "MUECKE.MOD", "Mücke Structural Module", "M?cke Structural Module"},
  {"", "QUEENS.MOD", "N-Queens", "N-Queens"},
  {"", "NAVCOM2.MOD", "NAVCOM II", "NAVCOM 2"},
  {"", "NAVPAC2.MOD", "NavPac II Module", "NAVPAC2"},
  {"", "NEXT.MOD", "NEXT.ROM", "NEXT ROM"},
  {"", "NFCROM.MOD", "NFCROM", "NFCROM"},
  {"", "NONLINR.MOD", "Non-Linear Systems Module", "Non-Linear Systems 1D"},
  {"", "NUMTHRY.MOD", "Number Theory ROM", "Number Theory ROM"},
  {"", "OBCSYS.MOD", "OBCSYS", "OBCSYS"},
  {"", "ODES.MOD", "ODE Papers", "ODE Papers"},
  {"", "OILWELL.MOD", "Oilwell Drilling Calculations Module", "OILWELL Module"},
  {"", "KRUSE.MOD", "Optimal Programming with the HP-41", "Optimal Programming with the HP-41"},
  {"", "OS41.MOD", "OS-41 An Operating System for the HP-41", "OS-41 An Operating System for the HP-41"},
  {"26.04.2021", "OSX_BS4X.MOD", "OS/X", ""},
  {"", "OS4.MOD", "OS4", "OS/ext"},
  {"", "OUTERPLNTS.MOD", "OUTERPLANETS Module", "OUTERPLNTS"},
  {"", "OVTROP2.MOD", "Oventrop Ventil", "Oventrop Ventil"},
  {"", "PANAME.MOD", "Paname", "PANAME ROM"},
  {"", "PARDIFFEQ.MOD", "PARDIFFEQ Module", "PARDIFEQ"},
  {"", "PASCAL4.MOD", "Pascal", "Pascal"},
  {"", "U-BAHN.MOD", "Path-finding in Subway Networks: Berlin", "Berlin U-BAHN"},
  {"", "MPATHS.MOD", "Path-finding in Subway Networks: Common Engine", "Path-finding in Metro Lines"},
  {"", "MLONDON.MOD", "Path-finding in Subway Networks: London", "London Tube Map"},
  {"", "MMADRID.MOD", "Path-finding in Subway Networks: Madrid", "Metro Madrid"},
  {"", "NYCSUB.MOD", "Path-finding in Subway Networks: New York City", "NYC Subway 1B"},
  {"", "MPARIS.MOD", "Path-finding in Subway Networks: Paris", "Paris Metro Map"},
  {"", "PEET.MOD", "PEET Games", "PEET Games"},
  {"2022.03.22", "PIE_ROM.MOD", "PIE ROM", ""},
  {"", "PK1A_ALPHA.MOD", "PK1A Alpha", "PK1a Alpha Fncs."},
  {"", "PK1A_KEYABLE.MOD", "PK1A Alpha (Keyable)", "PK1a Alpha & Reg's Fns."},
  {"", "PK1B_FLAG.MOD", "PK1B Flag", "PK1b Flags Fncs."},
  {"", "PK2CD_MATH_PHYS.MOD", "PK2C+D Math and Physics", "PK2c+d Math & Physics"},
  {"", "PK2CD_KEYABLE.MOD", "PK2C+D Math and Physics (Keyable)", "PK2 Math & Physics"},
  {"", "PK3E_TIME.MOD", "PK3E Time", "PK3e Time & Utils"},
  {"", "PK3F_PROG.MOD", "PK3F Programming", "PK3f Program Fns."},
  {"", "PK3F_KEYABLE.MOD", "PK3F Programming (Keyable)", "PK3f Program Fns."},
  {"", "LANDERS.MOD", "Planet Lander Games", "Planet Lander Games"},
  {"", "PLANETS.MOD", "Planets ROM", "PLANETS"},
  {"", "PLAY1C.MOD", "Play ROM", "Play ROM"},
  {"", "PLUTOIDS.MOD", "Plutoids ROM", "PLUTOIDS"},
  {"", "POKER.MOD", "Poker ROM", "POKER Module"},
  {"", "POLYN_8K.MOD", "Polynomial", "POLYNOMIAL ROM"},
  {"", "PORTS.MOD", "Ports ROM", "US Ports Database"},
  {"", "PWREXT.MOD", "Power_CL Extreme Module", "PowerCL Extreme"},
  {"", "POWER_CL.MOD", "PowerCL", "CL_UTILS Bank-Switched"},
  {"", "PPC.MOD", "PPC ROM", "PPC ROM"},
  {"", "PPC-MELB.MOD", "PPC ROM 2", "PPC/MELBOURNE ROM"},
  {"", "PPCAPPS.MOD", "PPC ROM Manual User Applications Programs", "PPC ROM Manual User Applications Programs"},
  {"", "PPCSTAT.MOD", "PPC Statistics", "PPC Statistics"},
  {"", "PRECES_NUT.MOD", "Precession and Nutation Module", "PRECES+NUT"},
  {"", "PRIDE.MOD", "PRIDE ROM", "PRIDE"},
  {"", "PRISMTH.MOD", "Prism Math", "Prism Math"},
  {"", "PRISMFUN.MOD", "PRISMA Fun", "PRISMA Fun"},
  {"", "PROFISET.MOD", "Profiset", "MBK Profiset 2"},
  {"", "PS0F.MOD", "PS0F ROM", "PS0F NEU"},
  {"", "QUATERNION.MOD", "Quaternion", "QUATERNIONS"},
  {"", "RACETR-1.MOD", "Racetrack", "Racetrack"},
  {"", "RADIAK-1.MOD", "Radiak", "Radiak"},
  {"", "RAMPAGX4.MOD", "Rampage", "Rampage4 w/Lib#4"},
  {"", "RAMPAGE_CX.MOD", "RAMPAGE-CX", "CX_RAM MANAGER"},
  {"2022.04.30", "RANDOM.MOD", "RANDOM ROM", ""},
  {"", "RAW_GAMES.MOD", "Raw Games ROM", "RAW GAMES - I"},
  {"23.05.2021", "RECURSE.MOD", "Recursion Module", ""},
  {"", "RESERV12.MOD", "Reservoir Engineering 1/2", "Reservoir Engineering 1/2"},
  {"", "RESERV34.MOD", "Reservoir Engineering 3/4", "Reservoir Engineering 3/4"},
  {"", "RESERV56.MOD", "Reservoir Engineering 5/6", "Reservoir Engineering 5/6"},
  {"", "RHODESII.MOD", "RhodeSystems II", "RhodeSystems II"},
  {"", "RIPRAP.MOD", "Riprap Engineering", "Riprap Engineering"},
  {"", "ROMSV01.MOD", "ROM SV 01", "ROMSV01"},
  {"", "RUBIKS.MOD", "Rubik's Cube", "Rubik's Cube Solver"},
  {"", "SAMLUNG.MOD", "SAMLUNG German Games ROM", "Spiele Sammlung"},
  {"", "SANDBOX.MOD", "SandBox", "SANDBOX ROM"},
  {"2025.07.31", "SMATH44_4x4.MOD", "SandMath", ""},
  {"30.10.2020", "SNDMATRX4_BS.MOD", "SandMatrix", ""},
  {"", "ST_DMNGO.MOD", "Santo Domingo", "Santo Domingo"},
  {"", "SEABAT.MOD", "Sea Battles", "Sea Battles"},
  {"", "SEAKING.MOD", "SeaKing", "SeaKing"},
  {"", "SGS-GAS.MOD", "SGS Gas Module", "SGS Redwood Gas Calculator"},
  {"", "SHOMWATLVL.MOD", "SHOMWALVL", "SHOMWATLVL"},
  {"", "SIMPLEX.MOD", "SIMPLEX ROM 2", "SIMPLEX"},
  {"", "SKWIDBC.MOD", "Skwid Barcode", "Skwid Barcode"},
  {"", "SLANTR-SR1B.MOD", "SLANTR Module SR1B", "Avigation System"},
  {"", "SNEAP1.MOD", "SNEAP 1 - Rheofluidics", "SNEAP 1 - Rheofluidics"},
  {"", "SNEAP2.MOD", "SNEAP 2 - Rheofluidics", "SNEAP 2 - Rheofluidics"},
  {"", "SNEAP3.MOD", "SNEAP 3 - Rheofluidics", "SNEAP 3 - Rheofluidics"},
  {"", "SW_DEVL.MOD", "Software Development German book", "Software Development German book"},
  {"", "SOLARS.MOD", "Solar System", "Solar System"},
  {"", "SIROM.MOD", "Solve/Integrate ROM", "Solve & Integrate ROM"},
  {"", "SOLVIT.MOD", "SOLVIT and XM Utilities", "SOLVIT and XM Utilities"},
  {"", "SPECTRAL.MOD", "Spectral Module", "Spectral Analysis Module"},
  {"82500B-A47", "SPEED-MACHINE2.MOD", "Speed Machine II", ""},
  {"", "SSHEET.MOD", "Spreadsheet", "Spreadsheet"},
  {"", "PSYCHRO.MOD", "Steam Properties", "Steam Properties"},
  {"", "SUDOKU.MOD", "Sudoku", "SUDOKU Module"},
  {"", "SUP-R-ROM.MOD", "SUP-R-ROM", "SUP-R-ROM"},
  {"", "SUNSHT.MOD", "Surveyor's Co-Op Module (Sunshot)", "Surveyor's Co-Op Module (Sunshot)"},
  {"", "SWPENG.MOD", "Swap Disk Engineering Programs", "Swap Disk Engineering Programs"},
  {"", "SWAPDISK2.MOD", "SWAP Disk-Vol2 ROM", "Swap Disk #2"},
  {"", "SWPGAMES.MOD", "Swap Games ROM", "Swap Games 1"},
  {"", "SWAPMTH.MOD", "SwapMath Module", "Swap Disks MATH"},
  {"", "SWORDS.MOD", "SWORDS ROM", "SWORDS.ROM"},
  {"", "TI202.MOD", "TDS INST-202 Instrument", "TDS INST-202 Instrument"},
  {"", "TP224.MOD", "TDS PLOT-224 Plotter", "TDS PLOT-224 Plotter"},
  {"", "TS403.MOD", "TDS SURV-403 Surveying", "TDS SURV-403 Surveying"},
  {"", "SIM.MOD", "TDS SURV-505 SIM ROM", "SURV"},
  {"", "TEXTED.MOD", "Text Editor", "Text Editor"},
  {"", "TIDES.MOD", "Tides ROM", "TIDES Module"},
  {"", "TVM_1E.MOD", "Time Value of Money ROM", "TIME VALUE of MONEY"},
  {"", "TOMSROM1.MOD", "TOMSROM 1", "TOMSROM 1"},
  {"", "TOOLBOX-II.MOD", "Toolbox-II ROM", "TOOLBOX ROM"},
  {"", "TBOX4_L4.MOD", "ToolBox4", "Toolbox-4 w/Lib#4"},
  {"82500A-A33", "TOOLING_PAC.MOD", "Tooling Pac", ""},
  {"2024.10.26", "TTLRKL.MOD", "Total Rekall+ 2024", ""},
  {"", "TOULMATH.MOD", "Toulouse Math", "Toulouse Math"},
  {"", "TR1D.mod", "TOULROM", "TOULROM"},
  {"", "TRANSNEP.MOD", "TRANSNEP module", "TRANSNEP"},
  {"", "TREKKIES.MOD", "TREKKIES ROM", "Star Trek Module"},
  {"", "TMAX3A.MOD", "Turbo-MAX", "Turbo-MAX"},
  {"", "UNITCONV.MOD", "Unit Conversion", "Unit Conversion V3"},
  {"00041-15043", "NEW_DEVIL.MOD", "Updated HP-IL Development Module", ""},
  {"", "USER_CAL.MOD", "User's Calendar Module", "USER Calendars"},
  {"", "BBALL.MOD", "User's Program Library - Baseball", "User's Program Library - Baseball"},
  {"", "UPLMTH.MOD", "User's Program Library - Math", "User's Program Library - Math"},
  {"", "USPS.MOD", "USPS Module", "US Postal Service"},
  {"", "VA-BOARD.MOD", "Valentin Albillo's Games", "Valentin Albillo's Games"},
  {"", "VA-MATH.MOD", "Valentin Albillo's Math", "Valentin Albillo's Math"},
  {"HP 82500A-E06", "VALPAC.MOD", "VALPAC", ""},
  {"", "VECTORS.MOD", "Vector Analysis ROM", "Vector Analysis"},
  {"", "VEGAS1C.MOD", "Vegas", "Vegas"},
  {"", "VERMPACK.MOD", "Vermpack", "Vermpack"},
  {"2024.02.03", "WARP_BS3.MOD", "WARP_Core+ K15", ""},
  {"", "WWDAPPS.MOD", "Wickes, Wlodek, Dearing Books", "Wickes, Wlodek, Dearing Books"},
  {"", "WPNEFF.MOD", "WPN Effects", "WPN Effects"},
  {"2022.06.08", "XMEMXF.MOD", "X-MEM X-FUNCTIONS Module", ""},
  {"2022.06.09", "XMMTRX.MOD", "X-MTRX APPS", ""},
  {"2022.06.10", "XMPPC.MOD", "X-PPC APPS", ""},
  {"", "XFMHEP.MOD", "XFMHEP ROM", "XFMHEP ROM"},
  {"", "XFRAME.MOD", "XFRAME Module", "Beams & Frames"},
  {"2023.01.09", "XMTWIN.MOD", "XMEM-TWIN Module", ""},
  {"2022.04.30", "XMSTAT.MOD", "XMSTAT Module", ""},
  {"", "XROM.MOD", "XROM ROM", "XROM ROM 1D"},
  {"", "XTRUSS.MOD", "XTRUSS Module", "Truss Structures"},
  {"", "ZDERIVE41.MOD", "ZDERIVE41", "ZDERIVE41"},
  {"82500A-E36", "ZENROM.MOD", "ZENROM", ""},
};
const unsigned np_standard_module_count = sizeof np_standard_modules / sizeof np_standard_modules[0];

np_hp41_model np_hp41_model_of(const char *model) {
  if (!model) return NP_HP41_UNKNOWN;
  if (!strcmp(model, "41c")) return NP_HP41_C;
  if (!strcmp(model, "41cv")) return NP_HP41_CV;
  if (!strcmp(model, "41cx")) return NP_HP41_CX;
  return NP_HP41_UNKNOWN;
}

static void field(char *out, size_t size, const unsigned char *in, size_t n) {
  size_t i = 0;
  for (; i < n && i + 1 < size && in[i]; i++) out[i] = in[i] >= 32 && in[i] < 127 ? (char)in[i] : '?';
  out[i] = 0;
  while (i && out[i - 1] == ' ') out[--i] = 0;
}
bool np_port_module_read(const char *path, np_port_module *out) {
  memset(out, 0, sizeof *out);
  FILE *f = path ? fopen(path, "rb") : NULL;
  if (!f) return false;
  unsigned char h[729];
  size_t n = fread(h, 1, sizeof h, f);
  if (n != sizeof h || (memcmp(h, "MOD1", 4) && memcmp(h, "MOD2", 4))) { fclose(f); return false; }
  /* Each page record starts Name[20] ID[9] Page: 0-0xF a fixed page, 0x1F..
     a relocatable position. Pages 8-F are the ports' (two per port). MOD1
     records are 5188 bytes, MOD2 records 8260 (src/mod1_file.c). */
  long record = !memcmp(h, "MOD2", 4) ? 8260L : 5188L;
  for (unsigned i = 0, count = h[696]; i < count; i++) {
    unsigned char page[30];
    if (fseek(f, 729L + (long)i * record, SEEK_SET) || fread(page, 1, sizeof page, f) != sizeof page) break;
    if (page[29] >= 8 && page[29] <= 15) out->fixed_port = (page[29] - 8) / 2 + 1;
  }
  fclose(f);
  /* FileFormat[5] Title[50] Version[10] PartNumber[20] Author[50]
     Copyright[100] License[200] Comments[255] Category Hardware MemModules
     XMemModules Original AppAutoUpdate NumPages (src/mod1_file.h) */
  field(out->title, sizeof out->title, h + 5, 50);
  field(out->part, sizeof out->part, h + 65, 20);
  const char *base = path;
  for (const char *p = path; *p; p++)
    if (*p == '/' || *p == '\\') base = p + 1;
  snprintf(out->file, sizeof out->file, "%s", base);
  const unsigned char *b = h + 690;
  out->hardware = b[1];
  out->mem = b[2];
  out->xmem = b[3];
  out->pages = b[6];
  out->present = true;
  return true;
}

/* ---- Cached module headers --------------------------------------------
   The Modules views list the bundled modules by reading every file's header
   for every port and at every refresh: Windows read all 63 four times over,
   twice each time its window opened. A header read
   through np_port_module_cached is kept until the file's size or
   modification time changes, so after the first time a list is a stat per
   file. Like np_open, calls must be serialized. */
typedef struct { char *path; uint64_t size, time; np_port_module header; } cached_header;
static cached_header *cached_headers;
static unsigned cached_count, cached_room;
/* A file's size and modification time: 100 ns on Windows, ns elsewhere. */
static bool file_stamp(const char *path, uint64_t *size, uint64_t *time) {
#ifdef _WIN32
  WIN32_FILE_ATTRIBUTE_DATA f;
  if (!GetFileAttributesExA(path, GetFileExInfoStandard, &f)) return false;
  *size = (uint64_t)f.nFileSizeLow | (uint64_t)f.nFileSizeHigh << 32;
  *time = (uint64_t)f.ftLastWriteTime.dwLowDateTime | (uint64_t)f.ftLastWriteTime.dwHighDateTime << 32;
#else
  struct stat st;
  if (stat(path, &st)) return false;
  *size = (uint64_t)st.st_size;
#if defined(__APPLE__)
  *time = (uint64_t)st.st_mtimespec.tv_sec * 1000000000ull + (uint64_t)st.st_mtimespec.tv_nsec;
#else
  *time = (uint64_t)st.st_mtim.tv_sec * 1000000000ull + (uint64_t)st.st_mtim.tv_nsec;
#endif
#endif
  return true;
}
bool np_port_module_cached(const char *path, np_port_module *out) {
  uint64_t size, time;
  if (!path || !out) { if (out) memset(out, 0, sizeof *out); return false; }
  for (unsigned i = 0; i < cached_count; i++)
    if (!strcmp(cached_headers[i].path, path)) {
      if (file_stamp(path, &size, &time) && size == cached_headers[i].size && time == cached_headers[i].time) {
        *out = cached_headers[i].header;
        return cached_headers[i].header.present;
      }
      free(cached_headers[i].path);  /* changed or gone: read the file again */
      cached_headers[i] = cached_headers[--cached_count];
      break;
    }
  memset(out, 0, sizeof *out);
  if (!file_stamp(path, &size, &time) || !np_port_module_read(path, out)) return false;
  /* Stamped before it is read, so a change from here on is seen. */
  if (cached_count == cached_room) {
    unsigned room = cached_room ? cached_room * 2 : 64;
    cached_header *next = realloc(cached_headers, room * sizeof *next);
    if (!next) return true;  /* not cached this time: still the file's header */
    cached_headers = next;
    cached_room = room;
  }
  char *copy = malloc(strlen(path) + 1);
  if (!copy) return true;
  strcpy(copy, path);
  cached_headers[cached_count++] = (cached_header){copy, size, time, *out};
  return true;
}
const np_standard_module *np_standard_module_by_file(const char *file) {
  if (file && *file)
    for (unsigned i = 0; NP_HAS_HP41 && i < np_standard_module_count; i++)
      if (!strcasecmp(np_standard_modules[i].file, file)) return &np_standard_modules[i];
  return NULL;
}
/* Whether bundled module s is the one a header with this part number and
   title identifies: by part number, else by MOD title. */
static bool identifies(const np_standard_module *s, const np_port_module *m) {
  return m->part[0] ? s->part[0] && !strcmp(s->part, m->part) : !s->part[0] && s->title[0] && !strcmp(s->title, m->title);
}
/* A bundled file whose header gives neither part number nor title
   (MPL2V1F.MOD) is known by its file name only. */
static bool blank(const np_standard_module *s, const np_port_module *m) {
  return !s->part[0] && !s->title[0] && !m->part[0] && !m->title[0];
}
const np_standard_module *np_standard_module_of(const np_port_module *m) {
  if (!NP_HAS_HP41 || !m || !m->present) return NULL;
  const np_standard_module *named = np_standard_module_by_file(m->file);
  if (named && (identifies(named, m) || blank(named, m))) return named;
  for (unsigned i = 0; i < np_standard_module_count; i++)
    if (identifies(&np_standard_modules[i], m)) return &np_standard_modules[i];
  return NULL;
}
static const np_standard_module *bundled(const np_port_module *m) { return np_standard_module_of(m); }
void np_port_module_label(const np_port_module *m, char *out, size_t size) {
  if (!m || !m->present) { snprintf(out, size, "Empty"); return; }
  const np_standard_module *known = bundled(m);
  if (known) { snprintf(out, size, "%s", known->name); return; }
  if (m->part[0] && strstr(m->title, m->part)) snprintf(out, size, "%s", m->title);
  else if (m->part[0]) snprintf(out, size, "%s %s", m->part, m->title);
  else snprintf(out, size, "%s", m->title[0] ? m->title : "Unnamed module");
}

static bool is(const np_port_module *m, const char *part) { return m->present && !strcmp(m->part, part); }
static bool memory_module(const np_port_module *m) { return is(m, "82106A") || is(m, "82181A"); }
bool np_same_module(const np_port_module *a, const np_port_module *b) {
  if (!a->present || !b->present) return false;
  if (a->part[0] || b->part[0]) return !strcmp(a->part, b->part);
  return !strcmp(a->title, b->title);
}
static bool fail(char *why, size_t size, const char *text) {
  if (why && size) snprintf(why, size, "%s", text);
  return false;
}
static const char *exclusive_peripheral(const np_port_module *m) {
  if (is(m, "82143A") || (m->present && m->hardware == HARDWARE_PRINTER)) return "HP 82143A Printer";
  if (is(m, "82160A") || (m->present && m->hardware == HARDWARE_HPIL)) return "HP 82160A HP-IL Module";
  if (is(m, "82242A") || (m->present && m->hardware == HARDWARE_INFRARED)) return "HP 82242A Infrared Printer Module";
  return NULL;
}

int np_ports_peripheral_conflict(const np_port_module ports[4], const np_port_module *candidate,
                                  int replacing, char *why, size_t size) {
  const char *adding = exclusive_peripheral(candidate);
  if (!adding) return 0;
  for (int p = 1; p <= 4; p++) {
    const char *installed = exclusive_peripheral(&ports[p - 1]);
    if (p == replacing || !installed || !strcmp(installed, adding)) continue;
    if (why && size)
      snprintf(why, size, "The %s and %s cannot be installed together.", adding, installed);
    return p;
  }
  return 0;
}

bool np_ports_valid(np_hp41_model model, const np_port_module ports[4], char *why, size_t size) {
  char text[200];
  unsigned quad = 0, single = 0, xmem = 0, xmem_column = 0, single_ports = 0;
  for (int i = 0; i < 4; i++) {
    const np_port_module *m = &ports[i];
    if (!m->present) continue;
    int port = i + 1;
    if (np_ports_peripheral_conflict(ports, m, port, why, size)) return false;
    if (is(m, "82104A") && port != 4) return fail(why, size, "The 82104A Card Reader fits only in port 4.");
    if (m->fixed_port && m->fixed_port != (unsigned)port) {
      char label[80]; np_port_module_label(m, label, sizeof label);
      snprintf(text, sizeof text, "%s has fixed addresses: it fits only in port %u.", label, m->fixed_port);
      return fail(why, size, text);
    }
    if ((model == NP_HP41_CV || model == NP_HP41_CX) && (is(m, "82106A") || is(m, "82170A")))
      return fail(why, size, model == NP_HP41_CV
        ? "The HP-41CV has full memory built in: it takes no 82106A or 82170A memory module."
        : "The HP-41CX has full memory built in: it takes no 82106A or 82170A memory module.");
    if (model == NP_HP41_CX && is(m, "82180A"))
      return fail(why, size, "The HP-41CX has the Extended Functions built in: it takes no 82180A.");
    if (model == NP_HP41_CX && is(m, "82182A"))
      return fail(why, size, "The HP-41CX has the Time module built in: it takes no 82182A.");
    quad += is(m, "82170A");
    if (is(m, "82106A")) { single++; single_ports |= 1u << i; }
    if (is(m, "82181A")) { xmem++; xmem_column |= 1u << (port & 1); }
    if (!memory_module(m) && !is(m, "82170A")) /* the 82170A has its own rule below */
      for (int j = 0; j < i; j++)
        if (np_same_module(&ports[j], m)) {
          char label[80]; np_port_module_label(m, label, sizeof label);
          snprintf(text, sizeof text, "%s is already in port %d; a module can be plugged in only once.", label, j + 1);
          return fail(why, size, text);
        }
  }
  if (quad > 1) return fail(why, size, "Only one 82170A Quad Memory Module can be plugged in.");
  if (quad && single) return fail(why, size, "82106A Memory Modules cannot be used with the 82170A Quad Memory Module.");
  if (xmem > 2) return fail(why, size, "At most two 82181A Extended Memory Modules can be plugged in.");
  /* 82181A instructions 82181-90001 p. 1 and figure p. 15, 82180A manual
     pp. 8 and 20: two modules "must not be installed one above the other"
     (ports 1 and 3, 2 and 4 are stacked: HP-41C Owner's Handbook p. 5a). This
     replaces the 0.14 rule, which had it reversed. */
  if (xmem == 2 && xmem_column != 3)
    return fail(why, size, "Two 82181A Extended Memory Modules must not be one above the other: "
                           "use ports 1 and 2, 3 and 4, 1 and 4, or 2 and 3 "
                           "(82181A instructions 82181-90001 pp. 1, 15; 82180A manual pp. 8, 20).");
  /* 82106A guide 82106-90006: "Memory modules must be inserted into the
     ports in the port's numeric order, from port 1 to port 4"; out of order
     leaves "a gap of 64 registers in memory" (also 00041-90328 p. 20). */
  if (single && single_ports != (1u << single) - 1)
    return fail(why, size, "82106A Memory Modules go in port 1, then 2, 3 and 4, with no gap; remove them "
                           "from the highest port first (82106A guide 82106-90006; HP-41C/41CV Operating Manual p. 20).");
  if (why && size) why[0] = 0;
  return true;
}
bool np_port_accepts(np_hp41_model model, const np_port_module ports[4], int port,
                     const np_port_module *candidate, char *why, size_t size) {
  if (port < 1 || port > 4 || !candidate || !candidate->present) return fail(why, size, "Choose a module and a port from 1 to 4.");
  if (np_ports_peripheral_conflict(ports, candidate, port, why, size)) return false;
  /* A duplicate is named by the port that already holds it (np_ports_valid
     would name the lower of the two ports, which may be the one asked for). */
  if (!memory_module(candidate) && !is(candidate, "82170A"))
    for (int q = 1; q <= 4; q++)
      if (q != port && np_same_module(&ports[q - 1], candidate)) {
        char label[80], text[200];
        np_port_module_label(candidate, label, sizeof label);
        snprintf(text, sizeof text, "%s is already in port %d; a module can be plugged in only once.", label, q);
        return fail(why, size, text);
      }
  np_port_module next[4];
  memcpy(next, ports, sizeof next);
  next[port - 1] = *candidate;
  return np_ports_valid(model, next, why, size);
}
/* Whether a fixed ROM page (04-07) of the module file path is one this
   calculator already uses. Those pages are inside the calculator, not in a
   port (the HP-IL module's are 06 and 07), so the port rules cannot see a
   clash. A page the module is documented with for a calculator that uses its
   own is the one checked (Forth-41's second page, 07 on the HP-41CX:
   sim_fixed_page_target). true with the first such page in why, worded for
   the Modules windows; false when they are all free. */
bool np_port_module_fixed_page_in_use(np_app *a, const char *path, char *why, size_t size) {
  np_port_module m;
  FILE *f = path ? fopen(path, "rb") : NULL;
  if (!f || !np_port_module_read(path, &m)) { if (f) fclose(f); return false; }
  mod1_file_header_t header;
  mod1_file_page_t page;
  bool found = false;
  if (mod1_read_file_header(f, &header))
    for (unsigned i = 0; i < header.NumPages; i++) {
      if (!(header.FileFormat[3] == '2' ? mod2_read_page(f, &page) : mod1_read_page(f, &page))) break;
      unsigned at;
      plugin_module_t *owner = NULL;
      bool ram;
      if (page.Page >= 8 || page.RAM || page.Bank < 1 || page.Bank > 4) continue;
      at = sim_fixed_page_target(a->sim, header.Title, page.Page);
      if (!sim_get_page_info(a->sim, page.Bank - 1, at, &owner, &ram, NULL)) continue;
      char label[96];
      np_port_module_label(&m, label, sizeof label);
      int holder = owner ? plugin_module_get_port(owner) : 0;
      if (holder >= 1 && holder <= 4)
        snprintf(why, size, "%s needs page %02X inside the calculator, which the module in port %d uses. Nothing changed.",
                 label, at, holder);
      else
        snprintf(why, size, "%s needs page %02X inside the calculator, and this calculator's own ROM uses it. "
                           "Nothing changed.", label, at);
      found = true;
      break;
    }
  fclose(f);
  return found;
}

bool np_ports_current(np_app *a, np_port_module ports[4]) {
  memset(ports, 0, 4 * sizeof *ports);
  if (!a || !a->sim || calcdef_get_platform(sim_get_calcdef(a->sim)) != PLATFORM_COCONUT) return false;
  for (int port = 1; port <= 4; port++) {
    plugin_module_t *m = plugin_module_get_by_port(a->sim, port);
    if (!m) continue;
    np_port_module *p = &ports[port - 1];
    if (!np_port_module_cached(plugin_module_get_path(m), p)) {
      memset(p, 0, sizeof *p);
      p->present = true;
      snprintf(p->title, sizeof p->title, "%s", plugin_module_get_name(m) ? plugin_module_get_name(m) : "");
      p->hardware = plugin_module_get_hardware(m);
    }
  }
  return true;
}

/* V41 count-based layouts (see hp41_ports.h). */
static int best_cost, best_ports[4], try_ports[4];
static void place(const np_port_module *m, const int *saved, const unsigned *want, unsigned n, unsigned i,
                  unsigned used, unsigned present, int cost) {
  if (cost >= best_cost) return;
  if (i == n) { best_cost = cost; memcpy(best_ports, try_ports, sizeof best_ports); return; }
  for (int k = 0; k < 4; k++) {
    int p = (saved[i] - 1 + k) % 4 + 1;   /* the saved port first */
    if (used >> p & 1 || (m[i].fixed_port && m[i].fixed_port != (unsigned)p)) continue;
    unsigned blocks = sim_hp41_ram_blocks(m[i].mem, m[i].xmem, m[i].part, p, present);
    if (blocks != want[i]) continue;
    try_ports[i] = p;
    place(m, saved, want, n, i + 1, used | 1u << p, present | blocks, cost + (p != saved[i]));
  }
}
int np_ports_for_count_layout(const np_port_module *modules, const int *saved, unsigned count,
                              unsigned mainframe, int *ports) {
  unsigned want[4], present = mainframe;
  if (count > 4) return -1;
  for (unsigned i = 0; i < count; i++) {
    want[i] = sim_hp41_ram_blocks_by_count(modules[i].mem, modules[i].xmem, present);
    present |= want[i];
  }
  best_cost = 5;
  place(modules, saved, want, count, 0, 0, mainframe, 0);
  if (best_cost == 5) return -1;
  memcpy(ports, best_ports, count * sizeof *ports);
  return best_cost;
}
