# Spectrolith

*English · [Italiano](README.it.md)*

Spectrolith is a spectral resynthesis instrument. It analyses a recorded sound into **partials** (single frequencies that change over time) plus a **noise residual**, then plays it back as a polyphonic instrument:

- playback speed is independent of pitch: read a sound at half speed, freeze it, run it backwards, without transposing;
- each note transposes the material, with microtonal tunings (Scala `.scl` + `.kbm`, Ableton `.ascl`, or the host's MPE tuning);
- three partial groups (low, mid, high) with their own speed, delay, level and transposition;
- density, spectral tilt, even/odd balance, tones vs. noise, pulses, LFOs and a modulation matrix;
- a pure drone at the material's reference pitch, on its own output;
- separate outputs for tonal part, noise, drone and original.

It runs as a **VST3** (macOS, Windows, Linux), **AU** (macOS) and **Standalone app**. The first time you open it, a step-by-step guide walks you through the interface; the **?** button reopens it.

Spectrolith was born for the album *Controtempo - Pianeti*, built from recordings and sonifications of space missions, but it is a general tool for any recorded sound.

## Languages

The interface, the guide and the messages are in **English**, or in **Italian** when the system language is Italian. To choose by hand, set the environment variable `SPECTROLITH_LINGUA` to `en` or `it`. The command line follows `SPECTROLITH_LINGUA`, then `LC_ALL`, `LC_MESSAGES` and `LANG`.

The detailed documentation ([README.it.md](README.it.md), [FORMATO.md](FORMATO.md), [PARAMETRI.md](PARAMETRI.md)) and the source code comments are in Italian. Command-line options and file formats use Italian names (for example `--finestra-ms`, `"formato": "spectrolith-sessione"`).

## Parts

| Part | Where | What it does |
| --- | --- | --- |
| Analyser | C++, [motore/src/analizzatore.cpp](motore/src/analizzatore.cpp) | Reads a WAV, finds and tracks partials, measures the noise residual, attacks and pauses, writes an `.sdif` file. Runs in the background in the plugin, and from the CLI. |
| Reference analyser | Python, [analisi/](analisi/) | The same algorithm, with the same results (parity tests). Draws PNG plots; `info`, `grafico` and `confronta` tools. |
| Engine | C++17, [motore/](motore/) | Real-time additive resynthesis, no audio dependencies. |
| Plugin | JUCE, [plugin/](plugin/) | VST3, AU and Standalone app. |
| Render CLI | [render/](render/) | Analyses a WAV, renders a session with a score to 48 kHz / 24-bit WAV, with optional stems. |

## Install

Prebuilt, **unsigned** packages for Linux, macOS and Windows are attached to each [release](https://github.com/morellid/spectrolith/releases) and to every CI run (*Actions* tab, *Artifacts*).

- **macOS:** copy `Spectrolith.vst3` to `~/Library/Audio/Plug-Ins/VST3/`, `Spectrolith.component` to `~/Library/Audio/Plug-Ins/Components/`, `Spectrolith.app` to *Applications*. Then remove the quarantine flag:

  ```bash
  xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Spectrolith.vst3 \
    ~/Library/Audio/Plug-Ins/Components/Spectrolith.component /Applications/Spectrolith.app
  ```

- **Windows:** before extracting, right-click the zip › *Properties* › tick *Unblock* (or `Unblock-File "$env:USERPROFILE\Downloads\spectrolith-windows-v0.1.0.zip"`; never run `Get-ChildItem -Recurse` from your home folder). Extract, then copy the `Spectrolith.vst3` **folder** to `C:\Program Files\Common Files\VST3\` (admin permission). SmartScreen may warn on first launch: *More info → Run anyway*.
- **Linux:** copy `Spectrolith.vst3` to `~/.vst3/`.

Then rescan plug-ins in your host. Spectrolith appears as an instrument under *Controtempo*.

## Build from source

You need CMake 3.22+, a C++17 compiler and git; [uv](https://docs.astral.sh/uv/) for the Python analyser. The first configure downloads JUCE 8.0.9 (about 100 MB).

```bash
git clone https://github.com/morellid/spectrolith.git
cd spectrolith
cmake -S . -B build -DSPECTROLITH_PLUGIN=ON -DSPECTROLITH_COPIA_PLUGIN=ON
cmake --build build -j8
```

- macOS: Xcode or the command line tools (`xcode-select --install`). The plugin is a universal binary (arm64 + x86_64), macOS 11+. `SPECTROLITH_COPIA_PLUGIN=ON` installs the VST3 and AU in your user plug-in folders.
- Windows: Visual Studio 2022 Build Tools with *Desktop development with C++*; configure with `-G "Visual Studio 17 2022" -A x64` and build with `--config Release`.
- Linux: the ALSA, FreeType, Fontconfig and X11 development packages listed in [ci.yml](.github/workflows/ci.yml).
- Without `SPECTROLITH_PLUGIN=ON` only the engine, the CLI and their tests are built, without JUCE.

## Use

1. Put Spectrolith on a MIDI track (or open the Standalone app and pick your audio and MIDI devices in *Options → Audio/MIDI Settings…*).
2. Optionally set a **project folder** once per computer: paths are stored relative to it, so projects find their files on other machines.
3. **Drop a WAV** on the window, or press *Analyse…*. The analysis runs in the background; the previous analysis keeps playing until the new one is ready, then swaps in without clicks.
4. In the **Analysis** tab, tune the options (same names and defaults as the CLI; hover for help). Drag a rectangle on the time-frequency graph to choose a time range and frequency band, then *Re-analyse*.
5. Drop a **tuning** (`.ascl`, or `.kbm` with its `.scl` next to it), or leave 12-TET. With 12-TET, note 60 plays the material at its original pitch. If your host already tunes notes via MPE, keep 12-TET in the plugin, or the tuning is applied twice.
6. **Play.** Explore the **Parameters** tab, and store up to four **variants** (A-D).

Everything (analysis, options, source and tuning references, variants) is saved in the host project. Missing files show in red when a project is reopened; the rest still plays.

## Command line

```bash
build/render/spectrolith-render analizza sound.wav --riferimento-hz 228        # writes sound.sdif
build/render/spectrolith-render sessione --analisi sound.sdif --accordatura scale.ascl --uscita session.json
build/render/spectrolith-render render --sessione session.json --partitura score.json --uscita out.wav --stem
build/render/spectrolith-render verifica --sessione session.json
build/render/spectrolith-render parametri                                      # parameter table
```

The Python analyser (`cd analisi && uv sync`) offers the same analysis plus plots: `uv run spectrolith analizza sound.wav --png`, `uv run spectrolith info sound.sdif`, `uv run spectrolith grafico sound.sdif`.

Analysis, session and score formats are documented in [FORMATO.md](FORMATO.md) (Italian). The analysis file is standard [SDIF](https://sdif.sourceforge.net/) (`1TRC` partial tracks), readable by SPEAR, AudioSculpt and libsdif.

## Tests

```bash
cmake -S . -B build -G Ninja -DSPECTROLITH_PLUGIN=ON -DSPECTROLITH_TEST=ON
cmake --build build
ctest --test-dir build --output-on-failure
cd analisi && uv run mypy src tests && uv run pytest -v tests/
```

Tests are headless and use synthetic signals generated by the tests themselves, with expected values taken from the requirements, not from the code. CI runs them on Linux, macOS and Windows, plus pluginval at strictness 10 (VST3 everywhere, AU on macOS) and auval. What only a DAW or a controller can check is in the manual checklist in [README.it.md](README.it.md).

## Releases

Push a tag such as `v0.2.0`: CI builds and tests the three systems and publishes a GitHub release with the unsigned packages.

## License

Spectrolith is released under the [GNU AGPL v3](LICENSE). The plugin uses [JUCE](https://juce.com) 8.0.15 under its AGPLv3 option. On Windows the Standalone app supports ASIO through the Steinberg ASIO SDK bundled with JUCE (GPLv3, compatible with the AGPLv3). On first launch it picks ASIO if a driver is installed; change it in *Options › Audio/MIDI Settings*. The engine, analyser and CLI do not depend on JUCE.
