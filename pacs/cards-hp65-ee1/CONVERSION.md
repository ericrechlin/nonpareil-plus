# Conversion of Greendyk's archived listings (not shipped)

The 29 `.txt` files listed in `SHA256SUMS` are Greendyk's archived listings, unchanged.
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
`manifest.xml` after the conversion: `0aca64ccbd9c5158ada01f5fc559befa2ba2b33d0d01752f3a40b41b81a9bb58`.

| Archived listing | SHA-256 | Card file | SHA-256 |
|---|---|---|---|
| EE1-01A.txt | `58206491a8b59cf76ea493904ec3ed1e460df527cbbd64d98c08581f77ce1819` | EE1-01A.prog | `e9d3f5ecba4b5b48e294845395bcc37df936c3fed473164a0c99f68d9d4c960b` |
| EE1-02A.txt | `60c6e9fcabb2c39699a42a565f2f9b24eaa415e7bb46a514bb825b0b49370116` | EE1-02A.prog | `6d48d069fc289420afa1b792a4634d1bb979b9823f54e6c9b1c71a835307aa17` |
| EE1-03B.txt | `ffad7d44e63608e3b8e5a16fd9c3b0331411426f2e155a5066b5266c471f4345` | EE1-03B.prog | `95e10edce31d3a530f3afd7d1948067e1cf8c7ef582fbf091c71e805677781df` |
| EE1-04A.txt | `23ab88ab24e8333a8809dc390a5c6e585a0b5726c15d26f0b708ed87f632f186` | EE1-04A.prog | `d92f68c3fb378d2ea89e66ae6431dc1e302ea86bd661bd054bff66bec94eec24` |
| EE1-05A.txt | `6ffd7de4bb2f88c99dff856a6053813d86e535fd22abae38ffb485839f4d4574` | EE1-05A.prog | `32e9eeb13c57d19d3713cf02c3916d5d2f438d37fab2f7646ac0ab384a2bf66f` |
| EE1-06A.txt | `25ec2525277fa10759214d32212e8e1dc7ea9642a5c11ad79101c20eff315026` | EE1-06A.prog | `eba918fa8d352dd819d9c39a487be1048092f850b25bb02d5e542993a05e8d71` |
| EE1-07A1.txt | `36f9ce3d46985a5951727cb92cbfadeedb8d8f493a142b001c8a1905c85aea9f` | EE1-07A1.prog | `461c863b4c68a52663237cd13eaa7c7d2352b4748753319903ec2d5134b073b4` |
| EE1-07A2.txt | `16359d5d023c1f679bc62e6c3a5dfdd2aedabfd87363d760121351526141818e` | EE1-07A2.prog | `4881335501a23ba298170685473158fe6c529fd5bf64e4708343f3591847ccb0` |
| EE1-08B.txt | `63d250a49f3641c370005e5f625acd5215e686eba6c8ad27ad6c7cadca3151f6` | EE1-08B.prog | `a2f69a805d272ad920567fa2f8f54252daf48e2c70cb67cd6a5e75d1c6e17f62` |
| EE1-09A.txt | `3dc87a121053fff5eccf7887e92f3ebc36ee5854381e0eadafa2f0600bc8ef80` | EE1-09A.prog | `85ebbf8b0fbb8321514baa964aeed61ccedf5fdecebfbe3ecda3d761770012d7` |
| EE1-10A1.txt | `f4fa02ab3d117f1cbe14a58863e5df503fbbdfd9ff64ad96aa58c33b0c5920c1` | EE1-10A1.prog | `6fa383394f61ca7018d7bbedf27f7f9283d376b82db9b87af86f4c6c40550a4a` |
| EE1-10A2.txt | `0463c56655e23c46b678c6752ccd54c3bb14246522546ac0210de6378948c02a` | EE1-10A2.prog | `374b959898803c1c3f46d85dd779abba3f87782d7931593ced5389b52e263a6b` |
| EE1-11A.txt | `e88e3fa40b921646d26901ca4e620579535f27da5254f3cf271a873b0b991672` | EE1-11A.prog | `2e9a4b093877b92ff5f3df8c43d7334a3db0dbe41da8b40cce9a01f3452cb64a` |
| EE1-12A.txt | `90c5de0dc2aa7aab9b052d432fd7b704ecc51312977a29cfe030d1eec3b38ac9` | EE1-12A.prog | `98d314fee41e2850a909919172146dc9d7c2c606907df23cd172700f7f52dd38` |
| EE1-13A.txt | `c5f8b63a9fd0cba575da244c03a2e226be0113e6c354589639974bc4fe27aed0` | EE1-13A.prog | `10019cc989f94745d8e4eab499bcf62ef56739f1c0db2dff6d0333dc7752a9ad` |
| EE1-14A1.txt | `a86e9f489fb809145371c603ca8ee3e783a98607bbc50a9807e13071b4706f29` | EE1-14A1.prog | `0a0e923cd5b7daaeaaa4e8b859bc3859f2ee3c5832dc23913dec366e4857078b` |
| EE1-14A2.txt | `b7179d1f34ee1c66b95c171a6b60ab2cb2f908551b4ad3382ca7f287867043e6` | EE1-14A2.prog | `e917db89ddedc130eaec847caf65503b9fca6a212930e521fc3c6b4cbee8da7f` |
| EE1-15A.txt | `8e48671d0828b8d197c664a8b286468f5c79a58cfe9750dae92b728f35579b85` | EE1-15A.prog | `fcbbcfda23b3786efde7f501c923867b7a05e37da5ccf3cab552d73b47855d09` |
| EE1-16A.txt | `d2a1b0b02b0b0b18f610389895294f2efa448209279de20c52e2a46e9fc21e1a` | EE1-16A.prog | `01869d1aece1e58128af847c0b28f80a0051d258ae850eb65014576293246367` |
| EE1-17A.txt | `dfeadd5ac587db6dc27d0ddac6864fba866f3e6e9fa34efb0c53c3370a64fcb3` | EE1-17A.prog | `3cf688cb89d82e6e2d2b2a6ab7dd67e62a471a6bdd466dc6ace7d65199bf0547` |
| EE1-18A.txt | `5a1ef77abe6bb573164a4c2446e2845fc83522b8322d59bab4635957e620b7dd` | EE1-18A.prog | `4866ff71ddea92d2b2ebfbe942e96ce5c1df634801688b716ab0e2fdd36d1b05` |
| EE1-19A.txt | `a4f90fa6f092850075900653eddca792faed20eeff664662d51b6c3bf8d2e8b6` | EE1-19A.prog | `3ae8336e9d17e09dfdb26dccd814d7839a7de6cc4fc2b0fd576e40cc8d66dd4f` |
| EE1-21A.txt | `d058714a450d9bb2ef06a5faf3818825718bf056fc6e106b862fcd1716aeae95` | EE1-21A.prog | `08aa8bb403d745ff8200609256496e0d1d1095983c847ad07445ea904954c703` |
| EE1-22A.txt | `34ea7fc2d6ec3946fced3f59b30b4223e7958fc82ad40257063d17569c60ae6a` | EE1-22A.prog | `6b2b257c8eb695a04846f8e79411b51e14b4b34c9a228b4db88db9db6a641341` |
| EE1-23A.txt | `afa29939bc84dd944b3464aad2c889120a560912b13735905d8f8733ed49e9ef` | EE1-23A.prog | `9ddf0f27ae245b3f6dde7524bd4a870269d892d813ae26507d41659eb356cfb1` |
| EE1-24A1.txt | `0f777adf3bddd448483fdc292e198cf1a924e042b4a4e670a88784f13730af39` | EE1-24A1.prog | `c4cd1855ed84a625154dd546646cd091d23f5a2645fff51b598d8af0f92c11f2` |
| EE1-24A2.txt | `c5a27b39b8cd0b7000363da63c1b3f51793fba9e947dc30ff8f8826ba15d6691` | EE1-24A2.prog | `cb83fae8d1b89f03bb2535a1f2f9fb418e4c02e9c672e1ec6acd2ab2e81b1b99` |
| EE1-25A.txt | `5f856dfa2612c70b1433942fe6d9c0ec1fd1fe8e317d9fe6c070ecf05b9a714c` | EE1-25A.prog | `b35e3ef0934deb2af0911e5d5e304bec5515a25ec7343a47e40ea9d85404fbca` |
| EE1-26A.txt | `bc1a054ede14230aade7556376f32ca2c5435f441d9a001206591ee959852f75` | EE1-26A.prog | `5c986c2005fe1af0dc684b9a1043ac47a90c43a60907f92405c855384b9f19bb` |
