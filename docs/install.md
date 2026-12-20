# Install guide

Four ways in: download the macOS build, download the Windows build, build from source on macOS, or build the renderer
and its tests on Linux or Windows. The [README](../README.md) has the short version.

## 1. Download (macOS)

1. Get `Sixteen-<version>-macOS.dmg` from the
   [latest release](https://github.com/tmoody1973/openui-juce/releases/latest).
2. Open it. Drag `Sixteen.app`, `Sixteen FX.app` and `OpenUI Gallery.app` onto the `Applications` shortcut beside them.
3. Copy the plugins from the `Plugins` folder:
   - `Sixteen.vst3` and `Sixteen FX.vst3` to `~/Library/Audio/Plug-Ins/VST3`
   - `Sixteen.component` and `Sixteen FX.component` to `~/Library/Audio/Plug-Ins/Components`
4. Rescan plugins in your host, or restart it.

**Requirements.** The binaries are universal (Apple Silicon and Intel, `arm64` and `x86_64`) and run on macOS 12 or
later.

**Gatekeeper.** The disk image, the apps and the plugins are signed with a Developer ID and notarised by Apple (Apple
has checked them for malware and recorded the result; the ticket is stapled to each file, so the check also works
offline). They open without a warning. To check a copy yourself:

```bash
spctl --assess --type execute -v /Applications/Sixteen.app      # expect: accepted, source=Notarized Developer ID
```

**Microphone permission.** `Sixteen FX.app` processes the sound from your audio input, so macOS asks once for
microphone access. `Sixteen.app` (the instrument) does not need it.

**Which host for which plugin.** `Sixteen` is an instrument and takes MIDI; `Sixteen FX` is an effect. Audacity (3.2 or
later) loads VST3 effects only, so use `Sixteen FX` there.

**Replay and Live.** With no key, Sixteen opens in Replay mode, which plays recorded requests with no network. For Live
mode, click **Key** in the status strip, paste your Anthropic API key and click Save: Live mode is available at once, in
the app and the plugins. The key is kept in `~/Library/Sixteen/api-key`, a file only your account can read; Remove
deletes it. Advanced: Sixteen also reads `SIXTEEN_API_KEY`, `SIXTEEN_ENDPOINT` and `SIXTEEN_MODEL` from its environment
when it starts (a key there wins over the saved one); see "Live mode" in the README.

## 1b. Download (Windows)

1. Get `Sixteen-<version>-Windows-x64.zip` from the
   [latest release](https://github.com/tmoody1973/openui-juce/releases/latest) and unzip it anywhere.
2. Double-click `Sixteen.exe`, `Sixteen FX.exe` or `OpenUI Gallery.exe`. Nothing needs installing.
3. For a host, copy `Sixteen.vst3` and `Sixteen FX.vst3` from the `Plugins` folder to
   `C:\Program Files\Common Files\VST3` (Windows asks for administrator permission), then rescan plugins in your host.

**Requirements.** 64-bit Windows (x64) on an x64 PC. There is no Audio Unit on Windows.

**SmartScreen.** The apps and plugins are not signed, so the first time you open each app Windows SmartScreen shows
"Windows protected your PC". Click **More info**, then **Run anyway**. It asks once per app.

**Replay and Live.** As on macOS: Replay needs no key and no network. For Live mode, click **Key** in the status strip,
paste your Anthropic API key and click Save. The key is kept in `%APPDATA%\Sixteen\api-key` (usually
`C:\Users\<you>\AppData\Roaming\Sixteen\api-key`), under your own user profile; Remove deletes it.

The zip is built by `.github/workflows/windows-app.yml` on GitHub's `windows-latest` runner (MSVC, Release).

## 2. Build from source on macOS

Prerequisites:

- Xcode command line tools: `xcode-select --install`
- CMake 3.22 or later
- Ninja (`brew install ninja` with Homebrew)
- Git

JUCE 9.0.7 is fetched by CMake on the first configure, into `.cache/deps/`, and built from a patched copy (one patch,
in `patches/juce/`; see `docs/decisions/017-patch-juce-graph-allocation.md`). No other dependency is downloaded.

```bash
git clone https://github.com/tmoody1973/openui-juce.git
cd openui-juce
cmake --preset dev        # Ninja, Debug, into build/dev
cmake --build --preset dev
```

What it builds, under `build/dev/`:

| Target | Output |
| --- | --- |
| OpenUI Gallery | `apps/gallery/OpenUIGallery_artefacts/Debug/OpenUI Gallery.app` |
| Sixteen (instrument) | `apps/sixteen/Sixteen_artefacts/Debug/` `Standalone/Sixteen.app`, `VST3/Sixteen.vst3`, `AU/Sixteen.component` |
| Sixteen FX (effect) | `apps/sixteen/SixteenFX_artefacts/Debug/` `Standalone/Sixteen FX.app`, `VST3/Sixteen FX.vst3`, `AU/Sixteen FX.component` |
| Hello OpenUI | `examples/hello-openui/HelloOpenUI_artefacts/Debug/Hello OpenUI.app` |

Plugins are not copied into `~/Library/Audio/Plug-Ins/` by the build; copy them yourself to try them in a host.
`-DOPENUI_BUILD_EXAMPLES=OFF` at configure time leaves the examples out.

For an optimised build use the `release` preset (`cmake --preset release && cmake --build --preset release`), which
writes to `build/release/`.

## 3. Build from source on Linux

CI builds seven test programs on Ubuntu (the `ubuntu-latest` runner): language, fixtures, renderer, audio binding, DSP,
transport and spec export, the list in the commands below. It runs all of them but `render_tests`. Sixteen, the gallery,
the example apps and their test programs, `dsp_alloc` and `dsp_render` are not built on Linux in CI, so they are untested
there; AU is macOS only.

Install the packages the CI job installs:

```bash
sudo apt-get update
sudo apt-get install -y ninja-build pkg-config xvfb \
  libasound2-dev libjack-jackd2-dev \
  libfreetype-dev libfontconfig1-dev \
  libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev libxrender-dev libxi-dev \
  libegl-dev libglu1-mesa-dev mesa-common-dev locales
sudo locale-gen de_DE.UTF-8   # lang_tests checks number parsing under a comma-decimal locale
```

You also need CMake 3.22 or later, a C++20 compiler and Git. Then:

```bash
cmake --preset dev
cmake --build build/dev --parallel --target \
  lang_tests fixture_runner render_tests openui_audio_tests dsp_tests transport_tests spec_export_tests
xvfb-run -a ctest --test-dir build/dev --output-on-failure \
  -R '^(lang_tests|fixtures|prefix_stream|openui_audio_tests|dsp_tests|transport_tests|spec_export_tests)$'
```

`render_tests` is built but not run on Linux or Windows: its layout checks are calibrated on macOS system fonts, so CI
runs it on macOS only. `xvfb-run` gives the tests a virtual display.

## 4. Build from source on Windows

CI builds and runs the same test programs on Windows (the `windows-latest` runner) with Visual Studio's MSVC compiler.
CI does not build Sixteen, the gallery or the examples on Windows. The Windows download (section 1b) is built by a
separate, hand-run workflow, `.github/workflows/windows-app.yml`, which builds `Sixteen_All`, `SixteenFX_All` and
`OpenUIGallery` in Release; Sixteen's and the gallery's test programs are not run on Windows.

Prerequisites: Visual Studio 2022 or later with the "Desktop development with C++" workload, CMake 3.22 or later, and
Git. Run the commands below in Git Bash (as CI does) or adapt the line breaks for PowerShell.

The fixtures, golden files and patches are compared byte for byte, so keep LF line endings before you clone:

```bash
git config --global core.autocrlf false
git clone https://github.com/tmoody1973/openui-juce.git
cd openui-juce
cmake -S . -B build/dev     # the Visual Studio generator; the dev preset's Ninja would need the MSVC environment first
cmake --build build/dev --config Debug --parallel --target \
  lang_tests fixture_runner render_tests openui_audio_tests dsp_tests transport_tests spec_export_tests
ctest --test-dir build/dev -C Debug --output-on-failure \
  -R '^(lang_tests|fixtures|prefix_stream|openui_audio_tests|dsp_tests|transport_tests|spec_export_tests)$'
```

## 5. Running the tests

On macOS, after building with the `dev` preset:

| Command | What it runs |
| --- | --- |
| `ctest --preset dev` | every test program except the snapshots; `render_tests` opens test windows briefly |
| `ctest --preset dev -E render_tests` | the same without any window |
| `ctest --preset snapshots` | compares each of the 82 components, in three themes, with `tests/snapshots/` (opens windows) |
| `build/dev/tests/fixture_runner_artefacts/Debug/fixture_runner --require 59` | the OpenUI Lang 1.0 conformance fixtures, with a count per group |

**DSP measurements.** The `dsp_measure_*` tests render audio and measure it in Python with NumPy. Without the
measurement environment they report Skipped, not Failed. Create it once:

```bash
python3 -m venv build/dev/dsp-venv
build/dev/dsp-venv/bin/pip install -r tests/dsp/requirements.txt
```

Two of them (`dsp_measure_A5` and `dsp_measure_RUN_BLOCKED`) also need the EBU loudness reference files, which are not
in the repository; they are skipped unless `SIXTEEN_EBU_DIR` names a folder holding them. See `tests/dsp/README.md`.

No test needs an API key or the network: the live-mode tests talk to a loopback server on `127.0.0.1`.

## 6. For maintainers: the macOS release

`tools/release-macos.sh` builds the `release` preset, signs the three apps and four plugins with the hardened runtime,
notarises them, staples the tickets, and packs everything into one signed, notarised, stapled disk image at
`build/release/dist/Sixteen-<version>-macOS.dmg`. It ends by running `spctl` on the image and each app and printing the
image's SHA-256.

It needs, once per Mac:

1. A **Developer ID Application** certificate in the login keychain. The script uses the first one it finds, or the
   identity named in `SIGN_IDENTITY`.
2. A **notarytool keychain profile**, which stores your Apple notarisation credentials in the keychain:

   ```bash
   xcrun notarytool store-credentials sixteen-notary \
     --apple-id <your Apple ID> --team-id <your team ID> --password <app-specific password>
   ```

   The script uses the profile `sixteen-notary`, or the one named in `NOTARY_PROFILE`.

Then:

```bash
tools/release-macos.sh             # build, sign, notarise, package
SKIP_NOTARY=1 tools/release-macos.sh   # sign and package only, for a local check (will not pass Gatekeeper)
```

Never commit a certificate, a password or a keychain profile. The credentials live only in your keychain; the script
reads them from there by name.
