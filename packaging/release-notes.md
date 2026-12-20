**Spectrolith**: spectral analysis and resynthesis as a standalone app and as a VST3/AU instrument plug-in. The interface follows your system language (English or Italian). A short guide opens on first launch, and the **?** button reopens it.

## Download

| System | File | Contents |
|---|---|---|
| macOS 11+ (Apple Silicon and Intel) | `spectrolith-macos-VERSION.zip` | Spectrolith.app, Spectrolith.vst3, Spectrolith.component (AU), spectrolith-render |
| Windows 10/11 (64-bit) | `spectrolith-windows-VERSION.zip` | Spectrolith.exe, Spectrolith.vst3, spectrolith-render.exe |
| Linux x86_64 | `spectrolith-linux-VERSION.zip` | Standalone, VST3, spectrolith-render |

> **The builds are not signed.** On macOS do step 2, or your DAW may silently skip the plug-in.

## Install on macOS

1. Copy `Spectrolith.app` to **Applications**, `Spectrolith.vst3` to `~/Library/Audio/Plug-Ins/VST3/` and `Spectrolith.component` to `~/Library/Audio/Plug-Ins/Components/`. In Finder use *Go → Go to Folder…*.
2. In Terminal, remove the quarantine flag:
   ```bash
   xattr -dr com.apple.quarantine /Applications/Spectrolith.app \
     ~/Library/Audio/Plug-Ins/VST3/Spectrolith.vst3 \
     ~/Library/Audio/Plug-Ins/Components/Spectrolith.component
   ```
3. Restart your DAW and rescan plug-ins. Spectrolith is an instrument by **Controtempo**.

## Install on Windows

1. **Before extracting**, right-click the zip, choose *Properties*, tick **Unblock**, click OK. Then extract it. (PowerShell alternative: `Unblock-File "$env:USERPROFILE\Downloads\spectrolith-windows-VERSION.zip"`. Don't run `Get-ChildItem -Recurse | Unblock-File` from your home folder: it fails with "access denied" on system folders.)
2. Copy the `Spectrolith.vst3` **folder** (the whole folder) to `C:\Program Files\Common Files\VST3\`: paste that path in the File Explorer address bar and accept the administrator prompt. `Spectrolith.exe` is the standalone app and can go anywhere.
3. Restart your DAW and rescan plug-ins. If SmartScreen warns when you start the app, click *More info → Run anyway*.

## Install on Linux

Copy `Spectrolith.vst3` to `~/.vst3/`.

---

**Italiano:** stessi passi. Su Mac copia i file nelle cartelle indicate ed esegui il comando `xattr` nel Terminale. Su Windows sblocca lo zip *prima* di estrarlo (Proprietà › Annulla blocco) e copia la cartella `Spectrolith.vst3` in `C:\Program Files\Common Files\VST3\`. Poi riavvia il DAW e rifai la scansione dei plugin. Documentazione completa: [README.it.md](https://github.com/morellid/spectrolith/blob/main/README.it.md).

License: AGPL-3.0. Source and build instructions: [README](https://github.com/morellid/spectrolith#readme).
