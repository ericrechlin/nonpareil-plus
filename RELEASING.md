# Releasing Nonpareil+

There is no hosted CI. The checks below run on the maintainer's machine, and a
release is published only after they pass.

## Branches

- `main` is the release line (the default branch; it was called
  `model-expansion` until 0.95). Every release and
  every preview is built from a commit on it, or on a short-lived `release/<version>`
  branch cut from it, never from a long-lived topic branch.
- Topic work happens on `work/<topic>` branches and comes back through a pull
  request. Delete a topic branch after it merges.

## Versions

`VERSION` holds the version name and Android's versionCode. Each published
build, previews included, needs a name and a code no earlier published tag has
used, and a code higher than all of them. `tools/check_version.py` checks this,
and `tools/package_native.py` refuses to package otherwise. Previews use names
like `0.94 preview 1` *before* `0.94`, never after it.

## Before releasing

1. Merge everything the release needs into `main`.
2. Update `VERSION` (new name, code above every published tag) and add the
   release's section to `CHANGELOG.md`.
3. Run the local check: `make check` (or `tools/check.sh`) for the build and
   the default tests (sampled sweeps), then `make check-full` once for the
   release commit: it reconfigures with `-DNP_RELEASE_TESTS=ON` and adds the
   release-only tests (label `release`: a larger sample of faces, cards and books,
   every HP-41 module, and the generated-files checks; tools/ctest_areas.md). `make check-full` needs `ANDROID_HOME` (the Android SDK with
   NDK 27.2.12479018 and platform 35) for the Linux-hosted Android tests, and stops
   if they cannot be registered. It also needs Emscripten, for the Nonpareil-Lite pages
   and their size limits (`tools/check_lite.sh`). On a shared machine set `NP_SLOT` to a job-slot command
   (`tools/check.sh` describes it) so builds share the cores, or `NP_JOBS` to
   the parallelism you can spare.
   The last line must begin `COMPLETE`. `NOT COMPLETE` (exit 77) means nothing failed but
   something did not run; the line names it. A release sweep whose files have not changed since
   a recorded pass counts, and is named with the commit and date of that pass. On a machine that
   may not have the private terms, `NP_ALLOW_SKIP=source-policy:private-terms` allows that one
   omission, still named in the last line; then run `tests/test_source_policy.py` with the terms
   elsewhere. No script sets it.
   `tests/by-hand.tsv` lists the tests no check starts and what each needs. A new test must be
   started by a check or stand there with its reason (`tests/test_check_result.py`).
   Also run every browser script, `python3 tools/run_web_tests.py` (README-web.md says what it
   needs): `make check` starts none of them. Its last line must not begin `NOT COMPLETE`.
   By hand, when what they cover has changed: `tools/test_web_cache_busting.py` and
   `tools/test_web_rc_upgrade.py` (the web page's files and cache; they compare with the last
   release; start each a second time with `--control`, which plants the fault it is for),
   `tools/test_web_load_skin.py` and `tools/test_web_adaptive_resize_proportions.py`
   (loaded skins; they need the `upstream` git remote), `tools/card_vector.py check`
   (card drawings) and `tools/ul_pacs.py check --manuals` (the pacs' sources; both need the manuals).
4. For a fresh-checkout run, use `tools/clean_checkout_gate.sh`
   (doc/native/clean-checkout-gate.md).
5. Keep the private terms (account, host user, local folders: one per line) in a file outside the
   repository and name it in `NP_PRIVACY_TERMS`; `tools/release_build.sh` stops without it, and the
   package privacy check and the Lite packer read it. Without it they run only the general checks and
   say so.
6. Build the Windows x64 and x86, web and Android packages as README.md
   describes, then package with `tools/package_native.py` and run
   `python3 tools/check_package_times.py dist` (before the signing, step 7, which
   puts published pacs with times of their own into `dist/`). It stops at a file it has no rule for and names the
   Linux packages as not checked: `tests/test_package_linux.py` checks their times. `tools/release_build.sh
   DOWNLOADS` does all of this from a clean checkout, including the
   Classic or Photo pac when its version is new, the Linux packages (below), `SHA256SUMS` and
   `SOURCE-COMMIT`; with `NP_JOBS` of 2 or more it builds the trees and
   packages side by side. It never signs the APKs (step 7). The full command, on a computer with the private terms:

       NP_JOBS=8 NP_PRIVACY_TERMS=FILE NP_CSSO=.../node_modules/.bin/csso \
         ANDROID_HOME=SDK EMSDK_ENV=.../emsdk_env.sh tools/release_build.sh DOWNLOADS

   and on a build machine without them:

       NP_JOBS=8 NP_SIGN_LATER=1 NP_CSSO=.../node_modules/.bin/csso \
         ANDROID_HOME=SDK EMSDK_ENV=.../emsdk_env.sh tools/release_build.sh DOWNLOADS

   The checkout needs all release
   tags (`git fetch --tags`): the version check compares with them. Without
   tags, and without Qt, the script says at its start and end what was not
   checked and what is missing.
   At its end it tests the finished web ZIP with the Classic and Photo pacs in a
   browser. For a pac whose version was published before, name the folder with its published ZIP in
   `NP_PUBLISHED_PACS`: the release does not hold it. Where Playwright's Chromium does not start it says so; then run
   `python3 tools/run_web_tests.py --packages dist` elsewhere before publishing. A missing ZIP
   fails there.
   It also makes `nonpareil-lite-VERSION-all.zip`, every Nonpareil-Lite page
   in one ZIP (`tools/package_lite.py`), which every release includes. It
   needs csso (`npm install csso-cli`, then `NP_CSSO`). Before publishing,
   run the Lite tests with every model:
   configure `build/lite` again with `-DNP_LITE_RELEASE_TEST=ON`, build its
   `web_frontend` and `np_lite_wasm` targets and run
   `ctest --test-dir build/lite -R '^lite-'` (doc/nonpareil-lite.md). To replay
   the minified pages that ship, unpack the ZIP and give `lite/replay.py` that
   folder as `--files`, with the test run's `lite-reference` as `--reference`.
7. Bring `dist/` to the computer that holds the signing keys and sign the APKs there, with the
   old key and the new one (doc/native/release-signing.md says why both):

       NP_PRIVACY_TERMS=FILE python3 tools/sign_release.py dist --android-sdk SDK \
         --old-keystore FILE --old-password-file FILE --new-keystore FILE --new-password-file FILE \
         --lineage FILE --published FOLDER

   It signs the app and each new version of the Classic and Photo pacs. A pac whose version was
   published before is neither built nor published again. If its files are in `dist/` all the same, its
   three published files (APK, ZIP and source ZIP), from `FOLDER`, take their place. If the contents of the
   APK or ZIP have changed under a published version, it stops: raise the version in
   `tools/data/faceplate-pac-versions.txt`. It then updates `SHA256SUMS`, checks what each
   Android version sees of the signatures and that no APK is a debug build
   (`tools/check_apk_signer.py`), and runs the privacy check with the private terms. `dist/` then
   holds everything to publish. After publishing a new pac version, add the SHA-256 of its three
   files to `PUBLISHED_PACS` in `tools/check_apk_signer.py`.
   With a file of any other pac in `dist/` it stops.
8. Start the finished, signed APKs of `dist/` once on Android 8.0, the oldest supported, on a
   disposable emulator (system image `system-images;android-26;default;x86_64`):

       python3 tools/test_android_saved_state.py --serial emulator-5554 --release dist \
         --output DIR first_start

   It refuses APKs with entries for folders, installs
   the app anew, uses a calculator and looks for the faceplate packages. Run it on Android 9 or later
   too with `--earlier-pac FILE`, a companion APK of an earlier release, which must keep working. An APK
   straight from Gradle does not replace this: `package_native.py` and the pacs' scripts pack
   the APKs anew, and a fault made there shows only in the finished files.
9. Check the source ZIP: `python3 tools/source_policy.py` lists what it leaves
   out, and the `source-policy` test fails on unlicensed fonts, local paths or
   internal notes.
10. Publish the assets with `SHA256SUMS` and `SOURCE-COMMIT`, tag the release
   commit.

## The macOS DMG

Follow the [Mac build instructions](README.md#build-the-macos-version) first.
The Mac Qt build and the DMG packager use Pillow and `iconutil` to generate the
icon. Run `tools/macos_packages.sh --check` to check the packaging tools.

On a Mac, `make dmg` (`tools/macos_packages.sh`) writes `dist/nonpareil-plus.dmg`:
one published name, the version on the app. The app is universal (`arm64` and
`x86_64`) for as long as the official Qt 6.12 kit and the toolchain still
provide `x86_64`, and it is built for macOS 14.4. `make deploy` runs `make check`
and the Qt tests, builds the DMG, then `gh release upload` of
`dist/nonpareil-plus.dmg` onto the GitHub release tagged with `v` followed by the name in VERSION.
A skipped or failed test stops that publish. The bundle is ad-hoc signed.
`make dmg` mounts the finished image and runs `codesign --verify --deep --strict` on the
app in it; if that fails, it deletes the image and stops. It uses `diskutil image`, so the
Mac that makes the DMG needs a macOS whose `diskutil` has `image create from`.
Everyday `make` stays the Homebrew development build.

## The Linux packages

`tools/release_build.sh` ends with `tools/linux_packages.sh DOWNLOADS` where Qt 6 is installed (`NP_SKIP_LINUX=1`
omits it). It needs Ubuntu 24.04, whose Qt and libraries the AppImage carries, with these packages:

    sudo apt install qt6-base-dev qt6-wayland qt6-multimedia-dev pulseaudio pulseaudio-utils libxml2-dev dpkg-dev fakeroot squashfs-tools

It builds the program with the system's libxml2, `-DCMAKE_BUILD_TYPE=Release -DNP_QT=ON` and never
`-DNP_FETCH_XML=ON`, which would link a copy of libxml2 into it. Then `tools/package_linux.py`
writes `nonpareil-plus-<version>-amd64.deb`, the AppImage's AppDir and the AppImage, every file in them with the time of its
own last change, those of the distribution with the time in their own package: two builds of one commit on the same system give the same files, so compare their `SHA256SUMS`. The `.deb` links the distribution's Qt; the AppDir carries its own Qt, its plugins and each bundled
package's copyright file, and Qt's LGPL-3 text and notice go in both. The `.deb`'s Depends comes from the
program's own link list (`SO_PACKAGES` in `tools/package_linux.py`; a library with no entry stops the build).
Test the `.deb` in clean Ubuntu 24.04 and Debian 13 containers with
`python3 tools/test_deb_install.py FILE.deb` (it installs, runs headless and removes it; needs Docker and the
distribution mirrors).

The AppImage needs the AppImage runtime, a third-party binary every AppImage embeds. It is the official
type2-runtime (https://github.com/AppImage/type2-runtime, MIT), release `20251108` (a tagged release, never
`continuous`), file `runtime-x86_64`, SHA-256 `2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d`,
also pinned in `tools/package_linux.py`. Download it as an untrusted file into a new empty folder from
`https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64`, then pass it with
`--appimage-runtime FILE`. The packager checks the hash, never runs the file, and appends the squashfs image to
it. Change the pin only for a new tagged release, checking the new hash against the one GitHub lists for the
asset. `tools/linux_packages.sh` takes `DOWNLOADS/runtime-x86_64`, or downloads it there. Its license and component list ship in the AppImage (`LICENSES/AppImage-type2-runtime-MIT.txt`,
`AppImage-notice.txt`; LICENSING.md).

`tools/check_package_privacy.py` reads both packages too (`unsquashfs`, from squashfs-tools, for the AppImage). Five of
Ubuntu's libraries in the AppImage hold texts that look like keys; the script lists them by file and exact text, and
reports anything else. If an Ubuntu update changes one of these texts, look at it before changing the list.

## After releasing

- Delete preview releases (and their tags) that the new release supersedes,
  unless a recent discussion still links them.
- Delete merged topic branches.
