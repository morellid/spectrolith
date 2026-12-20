---
layout: doc
lang: it
ref: install
title: Installazione
lead: Spectrolith è gratuito e i suoi pacchetti non sono firmati da Apple né da Microsoft. L'installazione richiede pochi minuti, più un passaggio in più perché il sistema lo lasci partire.
---

## Scaricare

Apri l'[ultima release]({{ site.releases }}) e scarica lo zip per il tuo sistema:

| Sistema | File | Contenuto |
| --- | --- | --- |
| macOS 11 o successivo, Apple Silicon e Intel | `spectrolith-macos-<versione>.zip` | `Spectrolith.vst3`, `Spectrolith.component` (AU), `Spectrolith.app`, `spectrolith-render` |
| Windows 10 e 11, 64 bit | `spectrolith-windows-<versione>.zip` | `Spectrolith.vst3`, `Spectrolith.exe`, `spectrolith-render.exe` |
| Linux x86-64 | `spectrolith-linux-<versione>.zip` | `Spectrolith.vst3`, `spectrolith-render` |

Ogni zip contiene anche un `INSTALL.txt` con gli stessi passi di questa pagina.

## Installare su macOS

1. Fai doppio clic sullo zip per estrarlo.
2. Copia ogni file nella sua cartella. Nel Finder usa **Vai › Vai alla cartella…** (<kbd>⇧</kbd><kbd>⌘</kbd><kbd>G</kbd>) e incolla il percorso. Se la cartella non esiste, creala.

   | File | Cartella | Per |
   | --- | --- | --- |
   | `Spectrolith.vst3` | `~/Library/Audio/Plug-Ins/VST3/` | Live, Bitwig, Reaper, Cubase e altri host VST3 |
   | `Spectrolith.component` | `~/Library/Audio/Plug-Ins/Components/` | Logic, GarageBand, Live (AU) |
   | `Spectrolith.app` | `/Applicazioni` | App autonoma |
   | `spectrolith-render` | dove vuoi | Renderer da riga di comando, facoltativo |

3. Togli la quarantena, come spiegato nella sezione seguente. **Non saltare questo passo:** senza, il DAW può ignorare il plugin senza dire niente.
4. Riavvia il DAW e rifai la scansione dei plugin (vedi [Trovarlo nel DAW](#trovarlo-nel-daw)).

## Aprirlo su macOS

macOS mette in *quarantena* ogni file scaricato da internet. Per un'app non notarizzata da Apple, Gatekeeper si rifiuta di aprirla ("Apple non può verificare…"), e i DAW saltano i plugin in quarantena, spesso senza spiegare perché. Spectrolith non è notarizzato perché servirebbe un account sviluppatore Apple a pagamento; i pacchetti sono compilati dalla CI pubblica del progetto a partire dal codice pubblico.

### Il modo rapido: un comando nel Terminale

Apri il **Terminale** (in *Applicazioni › Utility*) e incolla questo, dopo aver copiato i file nelle cartelle indicate sopra:

```bash
xattr -dr com.apple.quarantine /Applications/Spectrolith.app \
  ~/Library/Audio/Plug-Ins/VST3/Spectrolith.vst3 \
  ~/Library/Audio/Plug-Ins/Components/Spectrolith.component
```

Se funziona non stampa niente. Toglie il segno di quarantena dai tre file e non cambia nient'altro sul Mac. Se tieni `spectrolith-render`, esegui lo stesso comando anche su quello: `xattr -d com.apple.quarantine /percorso/di/spectrolith-render`.

### Senza Terminale: solo l'app autonoma

1. Fai doppio clic su `Spectrolith.app`. macOS dice che non può verificare l'app: premi **Fine** (non *Sposta nel Cestino*).
2. Apri **Impostazioni di Sistema › Privacy e sicurezza**, scorri fino a *Sicurezza* e premi **Apri comunque** accanto al messaggio su Spectrolith. Conferma con la password.
3. Da quel momento l'app si apre normalmente.

Su macOS 14 e precedenti puoi anche fare Ctrl-clic sull'app, scegliere **Apri** e poi di nuovo **Apri**. Nessuna delle due strade arriva in modo affidabile ai plugin, che sono caricati dal DAW e non aperti da te: per quelli usa il comando nel Terminale.

> **Non compare ancora in Logic?** Apri *Logic Pro › Impostazioni › Gestore plug-in*, seleziona Spectrolith e premi *Reimposta e riesamina selezione*. Se continua a mancare, riavvia il Mac una volta: il sistema tiene in cache l'elenco degli Audio Unit.

## Installare su Windows

1. **Sblocca lo zip prima di estrarlo.** Clic destro sullo zip scaricato › **Proprietà**, spunta **Annulla blocco** in fondo alla scheda *Generale*, premi **OK**. Poi estrailo: tutto quello che contiene esce già sbloccato. Se preferisci PowerShell, sblocca lo zip indicando il percorso completo:

   ```powershell
   Unblock-File "$env:USERPROFILE\Downloads\spectrolith-windows-v0.1.0.zip"
   ```

   L'hai già estratto? Punta il comando alla cartella estratta, mai alla tua cartella utente (da `C:\Users\<nome>` entra in cartelle di sistema protette e si ferma con "accesso negato"):

   ```powershell
   Get-ChildItem -Recurse "$env:USERPROFILE\Downloads\spectrolith-windows-v0.1.0" | Unblock-File
   ```

   Questo passo toglie solo il segno "scaricato da Internet". Se l'app si apre già, puoi saltarlo.

2. Copia `Spectrolith.vst3` in `C:\Program Files\Common Files\VST3\`. È una **cartella**: copia la cartella intera, non i file che contiene. Per aprire la destinazione incolla il percorso nella barra degli indirizzi di Esplora file; Windows chiede il permesso di amministratore, premi **Continua**. Se la cartella `VST3` non c'è, creala.
3. Metti `Spectrolith.exe` (l'app autonoma) e, se ti serve, `spectrolith-render.exe` dove preferisci.
4. Riavvia il DAW e rifai la scansione dei plugin.

## Aprirlo su Windows

La prima volta che avvii `Spectrolith.exe`, SmartScreen può mostrare **"PC protetto da Windows"**. Succede con qualsiasi programma non firmato con un certificato a pagamento e non ancora scaricato da molte persone.

1. Premi **Ulteriori informazioni**.
2. Premi **Esegui comunque**.

Windows ricorda la scelta. Il plugin VST3 non passa da SmartScreen: il DAW lo carica direttamente, una volta sbloccato lo zip.

## Installare su Linux

Copia `Spectrolith.vst3` in `~/.vst3/` e rifai la scansione dei plugin nell'host (Reaper, Bitwig, Ardour e altri). `spectrolith-render` può stare ovunque nel `PATH`. Per Linux non c'è ancora l'app autonoma.

## Trovarlo nel DAW

Spectrolith è uno **strumento** del produttore **Controtempo**. Dopo la scansione, cercalo tra gli strumenti:

| DAW | Dove |
| --- | --- |
| Ableton Live | *Plug-In › VST3* (o *Audio Units*) › Controtempo. Se manca: *Impostazioni › Plug-In*, attiva *Usa cartelle di sistema per plug-in VST3*, poi *Ripeti scansione*. |
| Logic Pro | Su una traccia *Strumento software*: *slot Strumento › Strumenti AU › Controtempo › Spectrolith*. |
| Reaper | *Options › Preferences › Plug-ins › VST › Re-scan*. Poi *Insert virtual instrument on new track*. |
| Bitwig Studio | Compare nel browser tra gli *Instruments* dopo un riavvio. |
| Cubase | *Studio › Gestione plug-in VST › Ripeti scansione*. |

## Riga di comando

`spectrolith-render` analizza file WAV e rende sessioni in WAV a 48 kHz / 24 bit, anche a stem, senza DAW. Non richiede installazione. Vedi la [guida](guide.html#riga-di-comando).

## Disinstallare

Cancella i file che hai copiato. Spectrolith tiene un piccolo file di impostazioni (la cartella progetto) in una cartella `Controtempo`: `~/Library/Application Support/Controtempo/` su macOS, `%APPDATA%\Controtempo\` su Windows. Puoi cancellare anche quella.

## Compilare dal codice

Servono CMake 3.22+, un compilatore C++17 e git. I passi per ogni sistema sono nel [README]({{ site.repo }}/blob/main/README.it.md).
