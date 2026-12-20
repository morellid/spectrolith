---
layout: doc
lang: en
ref: install
title: Install
lead: Spectrolith is free and its packages are not signed by Apple or Microsoft. Installing takes a few minutes, plus one extra step so that your system lets it run.
---

## Download

Open the [latest release]({{ site.releases }}) and download the zip for your system:

| System | File | Contents |
| --- | --- | --- |
| macOS 11 or later, Apple Silicon and Intel | `spectrolith-macos-<version>.zip` | `Spectrolith.vst3`, `Spectrolith.component` (AU), `Spectrolith.app`, `spectrolith-render` |
| Windows 10 and 11, 64-bit | `spectrolith-windows-<version>.zip` | `Spectrolith.vst3`, `Spectrolith.exe`, `spectrolith-render.exe` |
| Linux x86-64 | `spectrolith-linux-<version>.zip` | `Spectrolith.vst3`, `spectrolith-render` |

Each zip also holds an `INSTALL.txt` with the same steps as this page.

## Install on macOS

1. Double-click the zip to extract it.
2. Copy each file to its folder. In Finder, use **Go › Go to Folder…** (<kbd>⇧</kbd><kbd>⌘</kbd><kbd>G</kbd>) and paste the path. If the folder does not exist, create it.

   | File | Folder | For |
   | --- | --- | --- |
   | `Spectrolith.vst3` | `~/Library/Audio/Plug-Ins/VST3/` | Live, Bitwig, Reaper, Cubase and other VST3 hosts |
   | `Spectrolith.component` | `~/Library/Audio/Plug-Ins/Components/` | Logic, GarageBand, Live (AU) |
   | `Spectrolith.app` | `/Applications` | Standalone app |
   | `spectrolith-render` | anywhere | Optional command-line renderer |

3. Remove the quarantine flag, as explained in the next section. **Do not skip this:** without it, your DAW may silently ignore the plug-in.
4. Restart your DAW and rescan plug-ins (see [Find it in your DAW](#find-it-in-your-daw)).

## Open it on macOS

macOS marks every file downloaded from the internet as *quarantined*. For an app that is not notarized by Apple, Gatekeeper then refuses to open it ("Apple could not verify…"), and DAWs skip quarantined plug-ins, often without saying why. Spectrolith is not notarized because that needs a paid Apple developer account; the packages are built by the project's public CI from the public source.

### The quick way: one Terminal command

Open **Terminal** (in *Applications › Utilities*) and paste this, after copying the files to the folders above:

```bash
xattr -dr com.apple.quarantine /Applications/Spectrolith.app \
  ~/Library/Audio/Plug-Ins/VST3/Spectrolith.vst3 \
  ~/Library/Audio/Plug-Ins/Components/Spectrolith.component
```

It prints nothing when it works. It removes the quarantine flag from the three files and changes nothing else on your Mac. If you keep `spectrolith-render`, run the same command on it too: `xattr -d com.apple.quarantine /path/to/spectrolith-render`.

### Without Terminal: the Standalone app only

1. Double-click `Spectrolith.app`. macOS says it cannot verify the app: click **Done** (not *Move to Trash*).
2. Open **System Settings › Privacy & Security**, scroll down to *Security* and click **Open Anyway** next to the message about Spectrolith. Confirm with your password.
3. From now on the app opens normally.

On macOS 14 and earlier you can also Control-click the app, choose **Open**, then **Open** again. Neither route reliably reaches the plug-ins, which are loaded by your DAW and not opened by you: for those, use the Terminal command.

> **Still not showing up in Logic?** Open *Logic Pro › Settings › Plug-in Manager*, select Spectrolith and click *Reset & Rescan Selection*. If it stays missing, restart the Mac once: the system caches the list of Audio Units.

## Install on Windows

1. **Unblock the zip before extracting it.** Right-click the downloaded zip › **Properties**, tick **Unblock** at the bottom of the *General* tab, click **OK**. Then extract it: everything inside comes out unblocked. If you prefer PowerShell, unblock the zip by its full path:

   ```powershell
   Unblock-File "$env:USERPROFILE\Downloads\spectrolith-windows-v0.1.0.zip"
   ```

   Already extracted? Point the command at the extracted folder, never at your home folder (from `C:\Users\<you>` it walks into protected system folders and fails with "access denied"):

   ```powershell
   Get-ChildItem -Recurse "$env:USERPROFILE\Downloads\spectrolith-windows-v0.1.0" | Unblock-File
   ```

   This step only removes the "downloaded from the internet" mark. If the app already opens, you can skip it.

2. Copy `Spectrolith.vst3` to `C:\Program Files\Common Files\VST3\`. It is a **folder**: copy the whole folder, not the files inside it. Open that location by pasting the path into the File Explorer address bar; Windows asks for administrator permission, click **Continue**. Create the `VST3` folder if it is missing.
3. Put `Spectrolith.exe` (the Standalone app) and, if you want it, `spectrolith-render.exe` wherever you like.
4. Restart your DAW and rescan plug-ins.

## Open it on Windows

The first time you start `Spectrolith.exe`, SmartScreen may show **"Windows protected your PC"**. This happens with any program that is not signed with a paid certificate and has not been downloaded by many people yet.

1. Click **More info**.
2. Click **Run anyway**.

Windows remembers the choice. The VST3 plug-in does not go through SmartScreen: your DAW loads it directly once the zip has been unblocked.

## Install on Linux

Copy `Spectrolith.vst3` to `~/.vst3/` and rescan plug-ins in your host (Reaper, Bitwig, Ardour and others). `spectrolith-render` can go anywhere on your `PATH`. There is no Standalone build for Linux yet.

## Find it in your DAW

Spectrolith is an **instrument** from the maker **Controtempo**. After a rescan, look for it among instruments:

| DAW | Where |
| --- | --- |
| Ableton Live | *Plug-Ins › VST3* (or *Audio Units*) › Controtempo. If it is missing: *Settings › Plug-Ins*, turn on *Use VST3 Plug-In System Folders*, then *Rescan*. |
| Logic Pro | On a *Software Instrument* track: *Instrument slot › AU Instruments › Controtempo › Spectrolith*. |
| Reaper | *Options › Preferences › Plug-ins › VST › Re-scan*. Then *Insert virtual instrument on new track*. |
| Bitwig Studio | Appears in the browser under *Instruments* after a restart. |
| Cubase | *Studio › VST Plug-in Manager › Rescan*. |

## Command line

`spectrolith-render` analyses WAV files and renders sessions to 48 kHz / 24-bit WAV, with optional stems, without a DAW. It needs no installation. See the [guide](guide.html#command-line).

## Uninstall

Delete the files you copied. Spectrolith keeps one small settings file (the project folder) in a `Controtempo` folder: `~/Library/Application Support/Controtempo/` on macOS, `%APPDATA%\Controtempo\` on Windows. You can delete that too.

## Build from source

You need CMake 3.22+, a C++17 compiler and git. The steps for each system are in the [README]({{ site.repo }}#build-from-source).
