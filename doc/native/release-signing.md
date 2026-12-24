# Signing Android releases

Up to 0.107 the published APKs were debug builds, signed with one key: the Android
debug key of the maintainer's computer. Since 1.0 the app is a release build
(not debuggable, native code optimized), and the APKs carry two signatures.

This document contains no key material, and none belongs in the repository.

## Two keys

Android installs an update only when the installed app's key vouches for it.

- **The old key** signs with scheme v2. Android 8 reads only this signature, so it
  is needed in every release as long as Android 8 is supported.
- **The new key** signs with scheme v3, which Android reads from version 9 (API 28)
  on. The *lineage* in the APK, signed with the old key, says that the new key
  continues it. Therefore a phone with 0.107 accepts the update and keeps
  everything saved.

| Installed | Android 8 | Android 9 and later |
|---|---|---|
| 0.107 or older, then a release with both signatures | installs, everything kept | installs, everything kept |
| the same, then an APK with the new key alone | refused | refused |
| a release with both, then an APK with the new key alone | refused | installs |
| a release with both, then 0.107 | possible only over `adb` | refused |

Checked on Android 8.0, 9 and 15.

The rotation must start at API 28 in every release. `apksigner` starts it at 33 by
default. Android 9 to 12 then see the old key again and refuse the update once
they have the new one. `tools/sign_release.py` always uses 28, and
`tools/check_apk_signer.py` refuses an APK signed otherwise.

The faceplate pacs are independent of the app's key: the app checks their names and
contents, not their signature. A pac published with the old key keeps working and
is not signed again; a new version is signed like the app.

## The files the maintainer keeps

Outside the repository, with two offline backups in separate places:

1. the keystore with the old key, and a file with its password;
2. the keystore with the new key, and a file with its password;
3. the lineage. It holds no secret (it is in every APK), but no release can be made
   without it.

A password file holds the password in its first line. Only `apksigner` reads it.
Never put a password on a command line, in a script or in a log.

Without the old key, phones with Android 8 and phones that still have 0.107 can no
longer be updated. Without the new key, nobody can.

They were made once, with (`keytool` asks for the new password):

```sh
keytool -genkeypair -keystore new.keystore -alias nonpareil -keyalg RSA -keysize 4096 \
  -validity 10000 -dname 'CN=Nonpareil Plus for Android'   # readable in every APK: no private name
apksigner rotate --out lineage \
  --old-signer --ks old.keystore --ks-pass file:old.password \
  --new-signer --ks new.keystore --ks-pass file:new.password
```

## Signing a release

`tools/release_build.sh` leaves unsigned APKs in `dist/`. Sign them with
`tools/sign_release.py` (RELEASING.md, step 7). To look at a result:

```sh
python3 tools/check_apk_signer.py dist --android-sdk SDK
apksigner verify --print-certs --min-sdk-version 26 --max-sdk-version 27 APK   # Android 8: the old key
apksigner verify --print-certs --min-sdk-version 28 --max-sdk-version 32 APK   # Android 9 to 12: the new key
```

To try the whole way with two keys of your own, make them as above and give both tools
`--certificates OLD NEW`, the SHA-256 of your certificates.
