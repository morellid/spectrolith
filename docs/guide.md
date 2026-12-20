---
layout: doc
lang: en
ref: guide
title: Guide
lead: From a WAV file to a playable instrument. The same steps are in the step-by-step guide inside Spectrolith, which opens the first time you launch it and comes back with the ? button.
---

## How it works

Spectrolith **analyses** a recorded sound and finds its **partials**: single frequencies that change over time, each with its own amplitude. What does not fit into partials (breath, scrape, hiss) is kept as a **noise residual**. Then it **resynthesises** the sound from that description, in real time, as a polyphonic instrument.

Because the sound is rebuilt and not played back, time and pitch are independent: each note transposes the material, while a separate playhead decides which moment of the sound you hear and how fast it moves.

## Set a project folder

Click **Project folder…** and choose the folder where you keep the sounds and tunings of your projects. You do this once per computer. Spectrolith stores paths relative to this folder, so a project still finds its files when you open it on another computer or move the folder.

It is optional, but without it, projects lose track of files that have moved.

## Load a sound

Drop a **WAV** file on the Spectrolith window, or click **Analyse…**. The analysis runs in the background: the previous sound keeps playing until the new one is ready, then swaps in without clicks. You can cancel it at any time.

If you already have an analysis as an `.sdif` file, drop it or use **Open analysis…**: together with its WAV, the source is not analysed again.

## Read the graph

<figure><img src="{{ '/assets/img/en-guida.webp' | relative_url }}" width="1400" height="1044" alt="The built-in guide highlighting the time-frequency graph, with its explanation in a box below." loading="lazy"></figure>

Each line on the time-frequency graph is a partial: time of the source runs left to right, frequency goes up on a logarithmic scale. While you play, the playheads of the voices appear in yellow; the loop region, when it is on, is highlighted.

**Drag a rectangle** on the graph to choose the time range and frequency band for the next analysis.

## Tune the analysis

<figure><img src="{{ '/assets/img/en-analisi.webp' | relative_url }}" width="1400" height="1044" alt="The Analysis tab: buttons to re-analyse and reset, and the analysis options in three columns." loading="lazy"></figure>

The **Analysis** tab holds the analysis options, with the same names and defaults as the command line. Hover over a field to see what it does. After changing an option, or dragging a rectangle on the graph, click **Re-analyse**.

- **Whole file** clears the time range and frequency band.
- **Defaults** puts every option back to its initial value.

The analysis is saved inside your project. The `.sdif` next to the source is only needed if you want to use the analysis elsewhere, for example in SPEAR or AudioSculpt.

## Choose a tuning

Click **Tuning…** or drop a tuning file: an Ableton `.ascl`, or a Scala `.kbm` with its `.scl` in the same folder. **12-TET** goes back to equal temperament.

- With 12-TET, **note 60 plays the material at its original pitch** (its *reference*).
- With an `.ascl` or `.kbm`, the frequencies come from the file.
- If your host already tunes the notes, for example Live 12's tuning over MPE, keep 12-TET in Spectrolith. Otherwise the tuning is applied twice.

## Play

**In a DAW**, put Spectrolith on a MIDI track and play a keyboard or a clip. **In the Standalone app**, open *Options › Audio/MIDI Settings…*, choose your audio interface, sample rate and MIDI input, then play a note.

Under the graph you see the active voices and oscillators, and how many were left out because of the oscillator limit: the counter turns yellow when the limit cuts something. Raise **Oscillators per read** or lower **Density** if that happens often.

## The parameters

<figure><img src="{{ '/assets/img/en-parametri.webp' | relative_url }}" width="1400" height="1044" alt="The Parameters tab, with the playback controls open: playhead, playback speed, position, freeze, glide and loop region." loading="lazy"></figure>

The **Parameters** tab holds every control; your host can automate all of them. The full list, with ranges and defaults, is in [PARAMETRI.md]({{ site.repo }}/blob/main/PARAMETRI.md) (in Italian). Good ones to start with:

### Playhead and time

- **Playback speed**: `1` is the original speed, `0.5` doubles the durations without transposing, negative values play backwards.
- **Freeze** stops the playhead and holds the spectrum of that moment.
- **Playhead**: *free* (every note starts from *Position*), *position* (you move it, by hand or by automation) or *transport* (follows the host's timeline).
- **Loop region** with its start and end; **Glide** smooths jumps of the playhead.
- **Time spread** gives each partial a slightly different moment of the source.

### Three groups of partials

Partials are split into **low**, **mid** and **high** at two crossover frequencies. Each group has its own level, mute, solo, pan, speed, time offset, transposition, frequency shift, entry delay and tail. **Realign groups** brings them back together.

### Spectrum

- **Density** thins out the partials, keeping the strongest.
- **Spectral balance** tilts the spectrum, in dB per octave.
- **Even/odd** favours even or odd harmonics.
- **Tones/breath** balances partials against the noise residual; **Noise** sets its level.
- **Measured dynamic profile** follows the loudness of the original, or flattens it.

### Drone

**Drone** adds a pure tone at the material's reference pitch, either with the voices or always on, with its own level and transposition, on its own output.

### Envelope, pulses and modulation

- Attack, decay, sustain, release and velocity sensitivity, as on any synth.
- **Pulse** retriggers the sound from the events of the source, or with impulses at a set interval or synced to the host's tempo, with quantisation and accents.
- Two **LFOs** and a **modulation matrix** with four slots: sources are LFOs, velocity, pressure, slide (CC74), mod wheel and envelope; destinations are position, speed, pitch, density, spectral balance, noise, spread, width and level.

## Variants A-D

**save A** stores every parameter in variant A; the **A** button recalls it. There are four variants, saved in the project together with the analysis, the source and the tuning.

## Saving and missing files

In a DAW, Spectrolith saves the whole session with your project: analysis, options, source and tuning references, variants. In the Standalone app, use **Export session…** and **Open session…** to keep several states; the app remembers the last one when you quit.

The status box shows which analysis, source, tuning and project folder are in use. If a file is missing when you reopen a project, it is shown in red and the rest still plays. Set the project folder, or drop the missing file again.

## Separate outputs

Besides the main mix, Spectrolith has separate outputs for **Tonal** (partials), **Noise**, **Drone** and **Original** (the source as recorded, useful for comparisons). Route them as extra outputs of the instrument in your host's mixer. **Original in the mix** lets you hear the source in the main output too.

## Command line

`spectrolith-render` does the same analysis without a DAW and renders sessions with a score to 48 kHz / 24-bit WAV, with optional stems. Its options use Italian names.

```bash
spectrolith-render analizza sound.wav --riferimento-hz 228        # writes sound.sdif
spectrolith-render sessione --analisi sound.sdif --accordatura scale.ascl --uscita session.json
spectrolith-render render --sessione session.json --partitura score.json --uscita out.wav --stem
spectrolith-render verifica --sessione session.json
spectrolith-render parametri                                      # parameter table
```

The analysis, session and score formats are described in [FORMATO.md]({{ site.repo }}/blob/main/FORMATO.md) (in Italian). The analysis file is standard SDIF (`1TRC` partial tracks).

## Language

The interface, the built-in guide and the messages are in English, or in Italian when the system language is Italian. To choose by hand, set the environment variable `SPECTROLITH_LINGUA` to `en` or `it`.
