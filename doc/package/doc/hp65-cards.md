# HP-65 program cards

An HP-65 card is a plain text file of keycodes, the "PROG" format of Greg
Sydney-Smith's HP-65 emulator. **Save Returned Card** writes it as a `.prog`
file, the same format the bundled card libraries use:

```
PROG 3
001: 23
002: 34 01
003: 24
```

- The first line gives the number of steps (0 to 100).
- Then each step is on its own line as the HP-65 keycode: one code for one key, or two for a prefixed key
  (`34 01` is RCL 1). The step numbers (`001:`) are optional.
- Text after the last step is ignored by the card reader: the `CARD` and `HELP` sections of archived cards,
  the lettering (title and key labels) Nonpareil+ adds to the cards it saves, and notes of your own. A card with
  more steps than its first line says is not read.

Insert Card also reads cards saved as `.txt` or `.dat`, for example
by other HP-65 emulators. They're the same format. The HP-67 and HP-97 cards are
different: they hold the recorded magnetic strip as XML, so one card serves both
models.

To make your own card library, put your saved cards in one folder with a
`manifest.xml` that lists them. A card needs a pac declared in the manifest, an
ID, a title, its file and a provenance; the steps and the five key labels are
optional:

```xml
<?xml version="1.0" encoding="UTF-8"?>
<library version="1">
  <pac id="mine" name="My HP-65 programs"/>
  <card>
    <pac>mine</pac>
    <id>MY01</id>
    <title>Day of the week</title>
    <file>day-of-week.prog</file>
    <provenance>My own program</provenance>
    <label key="A">M</label>
    <label key="B">D</label>
    <label key="C">Y</label>
    <label key="D">DAY</label>
    <label key="E"></label>
  </card>
</library>
```

- **Windows:** put the folder in the `cards` folder beside `nonpareil.exe` and
  restart Nonpareil+. Its cards appear in Card Library with the bundled ones.
  Up to 128 collections and 8,192 cards load; the bundled pacs come first, and
  Card Library names any folder it leaves out or whose manifest it can't read.
- **Web:** **Import library ZIP…** takes a ZIP of the folder. You can also
  record a card, label it with **Label Card…**, then **Add card snapshot to
  library**, and **Export my library ZIP** for a portable copy.
- **Android:** record a card, then Card library → **Capture returned card**.
