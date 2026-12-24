# Conversion of Greendyk's archived listings (not shipped)

The 20 `.txt` files listed in `SHA256SUMS` are Greendyk's archived listings, unchanged.
The `.prog` files the library uses were converted from them once, by
`tools/prepare_card_pacs.py` (removed afterwards).
The conversion was rerun on 2026-12-12 and
reproduced the committed `.prog` files and `manifest.xml` byte for byte.

What it did:
- In each `.prog`, the archived header `PROG` followed by the step count on its own line became
  one line, `PROG <count>`. Every later byte is unchanged.
- In `manifest.xml`, each card's key labels A to E come from the listing's `CARD`
  section. `<br>` became a line break, `<sub>` became `_` and `<sup>` became `^`,
  entities were decoded, and malformed markup was left out.

The build reads the committed `.prog` and `manifest.xml` as they are; nothing is converted when it runs.
`manifest.xml` after the conversion: `f097b20ac99d70a36c5a70d3606f6b662fc162520f23298dc3ad5dade3515d9d`.

| Archived listing | SHA-256 | Card file | SHA-256 |
|---|---|---|---|
| STD-01A.txt | `ccdc3235d97414c9329e50017bb501dc293c9fbd1c27143842fa3a64a210ae68` | STD-01A.prog | `7991b1ce1a2d61f6e15906eee9cf87e52c386c6cf5022c9853c595498f2db6c0` |
| STD-01B.txt | `b9a03f4b84839c9d18b376b3f8d6acc15bbdb1f3bd277ac0b6c3d7badcc6c291` | STD-01B.prog | `082c10c66755a29f05bb1c345717c102267690869a166b9e64a868637e2486cd` |
| STD-02A.txt | `4da08cd7a13f582ba1b40831da3ac1763916b4c5d595b7bd8d5c2c48e1e4b6ce` | STD-02A.prog | `9c2dbd4a55add30bb010a4b75ae4563f196c67f434fcf50204131667b771a2d8` |
| STD-03A.txt | `5fb636f0215dd38c408b95caa5a54a3a5a83e9de5063300334e02e5f0509aac5` | STD-03A.prog | `aea609cbde65646af0a8fc5ec2d77fc945e960028ce25aa8d044a80dd36b0618` |
| STD-04B.txt | `e780a648be9100150cd018d53103b39d20c27835c8442d50d14d7b176ead138b` | STD-04B.prog | `fd4b4a338ad009d7c60525246fde7901b8deaf2438448becfe179b23cadbc8d0` |
| STD-05A.txt | `b88b766ae6e2f444345390365bd8b808426644acc09925937e5f026a57dda12c` | STD-05A.prog | `1bd34d09a93ede273259fa1dd722df92fb300d902485647eeb8646725f60ee46` |
| STD-06A.txt | `e734d0d5fdea806300ae2d53d900cc2ddced62456542bb09182cbd22dc3edcfd` | STD-06A.prog | `745d4f00546fb24b96a40a6320858bfcbfea6fdabbd73817eff709f511fa405c` |
| STD-07B.txt | `f95e4784e3300e02ec3f24f159fce5bad3b370f6f44cf1c408ce33a6f5198a2f` | STD-07B.prog | `b568366fc2e7a26aba0e7bd1888fed2b17d01ca27e4f23f664fd1dff4bc41842` |
| STD-08A.txt | `ab077a4cdc5116e8d5f81137600fbbd8515d9d605fd7ec329bf2055f1b26c174` | STD-08A.prog | `214e32ac70c5af1ec25321500ff6a9e41f7382ff4878bb2ca92a0a08e3b34843` |
| STD-09A.txt | `58559e317bf135e3425a499ebbf36b12eb2c5ed31639a991ba0d48c5220e2406` | STD-09A.prog | `25ff50a4e03ce009971b1558f2a046d425e240bb288853a4955407b3ebf67a1e` |
| STD-10A.txt | `8b28d44d639f8c22fa7a12325e16d94ad02fc05bc2d40bbe5f21ba105be46b6d` | STD-10A.prog | `0a9aa001ff619e2fd7c92dccd43499f37a0a8a56b7f1b4a45f1e471e1cbb7817` |
| STD-11A.txt | `c2b261f32fb6c8fba1a732dcca4f9c3511f4e8292ead5a0abe96abac224b8bce` | STD-11A.prog | `609ef06c8772dff789673340d8e2f5a3e390c0b59680f68d4a65f717664c1ee9` |
| STD-12A.txt | `35a204498ca4c6e483f459e40e09154876646b3aa7a2739b084f09ff7db32e6d` | STD-12A.prog | `70166b435d2b9c412fb92798daad8fd21cb0c6a25cfc49575a8835703daa2cc0` |
| STD-13A.txt | `bb25664dc7e97739f9401ad7f0870ba4c7217a401624773a4d1646244cfb09e6` | STD-13A.prog | `08d147881f7a072b30f7b1d03add626873f1d505aa96a1661a2a4e94e938ed90` |
| STD-14A.txt | `5592a9acd163ab4b31d71db2154f740dec8187e996945059ce7938a58212262d` | STD-14A.prog | `19e221c51427db229f1ac2003242b2e4e46eed7845aecc321d3e0120f829d708` |
| STD-15A.txt | `488dd9a33cd823bde12fc9a91f01770a99b52c35ebe265b3ebeb85deb247e033` | STD-15A.prog | `26a3c3e9e6d46cec9bba0b77afc87e584a39043d8eb538692d39ee66d3c90f4e` |
| STD-16A.txt | `4578306219797b1cb8eea96b4cb93cc78a6b4f482e798f8cbdf186f8ef65cd3e` | STD-16A.prog | `476add96600285441261549d42374ffa169ad9387cf08129de4c794884c2a4f4` |
| STD-17A.txt | `3e4c133d726151cc501f2bde55b68d67016d842a87a56b80ef7f3370e0bab7fe` | STD-17A.prog | `4d4de23e75e03794b82d786e02b5e703e6764215438f1d9d906c0b8c315cf909` |
| STD-18A.txt | `d32f23aa09928ead277e07c62475ed5416a5f43cd7c9b1c8fa7a13e9fd425a75` | STD-18A.prog | `56f0c737eeabbcc4a05e95a1fa3bbd510cec76966245dc7b8a0179d04055e468` |
| STD-19A.txt | `1861365c003620bd8649bef8c067867635097010347f37821b9b2f4f612a5d69` | STD-19A.prog | `2004cb3430b307e80fe96e18a531715dd612558502fad4cc2fddcfa24a69c459` |
