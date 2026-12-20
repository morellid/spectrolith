# Spectrolith

*[English](README.md) · Italiano*

Strumento di risintesi spettrale: analizza un suono registrato in parziali più un residuo di rumore e lo risuona come strumento, con il tempo indipendente dall'altezza e accordature microtonali. È nato per l'album *Controtempo - Pianeti*, ma è uno strumento generale. Le funzioni avanzate restano fuori, ma l'architettura ha già i punti dove aggiungerle (vedi [Estensioni](#estensioni)).

L'interfaccia è in inglese, oppure in italiano quando la lingua del sistema è l'italiano. Per sceglierla a mano imposta la variabile d'ambiente `SPECTROLITH_LINGUA` a `it` o `en`. La CLI segue `SPECTROLITH_LINGUA`, poi `LC_ALL`, `LC_MESSAGES` e `LANG`.

Le parti sono quattro:

| Parte | Dove | Che cosa fa |
| --- | --- | --- |
| Analizzatore | nel motore, C++ (`motore/src/analizzatore.cpp`) | Legge un WAV, trova e segue i parziali, misura il residuo rumoroso, gli eventi e le pause. Scrive un file `.sdif`. Fuori tempo reale, su un thread in background. Lo usano il plugin, l'app Standalone e `spectrolith-render analizza`. |
| Analizzatore di riferimento | [analisi/](analisi/), Python | Lo stesso algoritmo in Python, con gli stessi risultati (test di parità). Serve come riferimento, per i grafici PNG e per gli strumenti `info`, `grafico` e `confronta`. |
| Motore | [motore/](motore/), C++17 senza dipendenze audio | Risintesi additiva in tempo reale: lettura, gruppi di parziali, spettro, intonazione, inviluppi, pulsazione, modulazioni. Lo usano il plugin e la CLI. |
| Plugin | [plugin/](plugin/), JUCE | Strumento VST3 (macOS e Windows) e AU (macOS) per Live 12, più un'app Standalone che si usa senza Live. |
| CLI di render | [render/](render/) | Analizza un WAV, suona una sessione con una partitura e scrive WAV a 48 kHz/24 bit, anche separati per componente. Serve ai test e a lavorare senza Live e senza Python. |

```
sorgente.wav ──▶ plugin in Live: analisi in background ──▶ audio
       │                 │ stato del Set = sessione JSON con l'analisi incorporata
       │                 └──▶ (a richiesta) analisi.sdif accanto alla sorgente
       └──▶ spectrolith-render analizza / uv run spectrolith analizza ──▶ analisi.sdif ──▶ plugin o CLI di render
```

I formati di analisi, sessione e partitura sono in [FORMATO.md](FORMATO.md), i parametri in [PARAMETRI.md](PARAMETRI.md).

## Installazione su macOS

Serve macOS 11 o successivo, con Apple Silicon o Intel: il plugin è un binario universale.

1. Installa Xcode dall'App Store e aprilo una volta, oppure gli strumenti da riga di comando con `xcode-select --install`.
2. Installa CMake e uv, per esempio con Homebrew:

   ```bash
   brew install cmake uv
   ```

3. Clona e compila:

   ```bash
   git clone https://github.com/morellid/spectrolith.git
   cd spectrolith
   cmake -S . -B build -DSPECTROLITH_PLUGIN=ON -DSPECTROLITH_COPIA_PLUGIN=ON
   ```

   ```bash
   cmake --build build -j8
   ```

   La prima configurazione scarica JUCE 8.0.9, circa 100 MB, con git. Con `SPECTROLITH_COPIA_PLUGIN=ON` il VST3 va in `~/Library/Audio/Plug-Ins/VST3/` e l'AU in `~/Library/Audio/Plug-Ins/Components/`. L'app Standalone è in `build/plugin/Spectrolith_artefacts/Release/Standalone/Spectrolith.app`: trascinala in *Applicazioni*.

4. Prepara l'analizzatore:

   ```bash
   cd analisi && uv sync
   ```

5. In Live 12 apri *Settings → Plug-Ins*. Attiva *Use Audio Units v2* oppure *Use VST3 Plug-In System Folders*, poi *Rescan*. Spectrolith compare fra gli strumenti sotto *Controtempo*.

### Plugin non firmato

Il plugin non è firmato né notarizzato: firma e notarizzazione sono fuori dal lavoro attuale. Se lo compili sul tuo Mac non serve altro. Se invece scarichi il pacchetto `spectrolith-macos` da una [release](https://github.com/morellid/spectrolith/releases) o dalla CI (scheda *Actions*, sezione *Artifacts*), macOS lo mette in quarantena e Live non lo carica. Togli la quarantena dopo averlo copiato:

```bash
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Spectrolith.vst3 ~/Library/Audio/Plug-Ins/Components/Spectrolith.component /Applications/Spectrolith.app
```

Fallo solo per file che vengono da questo repository.

## Installazione su Windows 10 e 11

1. Installa [Visual Studio 2022 Build Tools](https://visualstudio.microsoft.com/downloads/) con il carico di lavoro *Sviluppo di applicazioni desktop con C++*, poi CMake, Git e uv:

   ```powershell
   winget install Kitware.CMake Git.Git astral-sh.uv
   ```

2. Compila da *Developer PowerShell for VS 2022*:

   ```powershell
   git clone https://github.com/morellid/spectrolith.git
   cd spectrolith
   cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DSPECTROLITH_PLUGIN=ON
   cmake --build build --config Release --parallel
   ```

3. Copia `build\plugin\Spectrolith_artefacts\Release\VST3\Spectrolith.vst3` in `C:\Program Files\Common Files\VST3\`. Serve un prompt da amministratore. In alternativa compila con `-DSPECTROLITH_COPIA_PLUGIN=ON` da un prompt da amministratore. L'app Standalone è `build\plugin\Spectrolith_artefacts\Release\Standalone\Spectrolith.exe`: si avvia da dove si trova.
4. Prepara l'analizzatore: `cd analisi; uv sync`.
5. In Live 12 apri *Settings → Plug-Ins*, attiva *Use VST3 Plug-In System Folder* e fai *Rescan*.

Su Windows ci sono il VST3 e l'app Standalone: AU è un formato Apple. Il plugin non è firmato. Se scarichi il pacchetto `spectrolith-windows` da una release o dalla CI, sblocca lo zip **prima di estrarlo**: *Proprietà* del file zip › spunta *Annulla blocco*. Oppure in PowerShell, con il percorso completo:

```powershell
Unblock-File "$env:USERPROFILE\Downloads\spectrolith-windows-v0.1.0.zip"
```

Non lanciare `Get-ChildItem -Recurse | Unblock-File` dalla cartella utente: entra in cartelle di sistema protette e dà "accesso negato". `Spectrolith.vst3` è una cartella: copiala intera in `C:\Program Files\Common Files\VST3\`. SmartScreen può avvisare al primo avvio dell'app o della CLI: *Ulteriori informazioni → Esegui comunque*.

## Analizzare una sorgente

Ci sono tre modi, con lo stesso algoritmo, le stesse opzioni e lo stesso file `.sdif`:

1. **Nel plugin o nell'app Standalone.** Trascina il WAV sul plugin, oppure premi *Analizza…*. Le opzioni sono nella scheda *Analisi*. Vedi [Analizzare dal plugin](#analizzare-dal-plugin). Non serve Python.
2. **Con la CLI C++**, dalla radice del repository dopo la compilazione (su Windows `build\render\Release\spectrolith-render.exe`):

   ```bash
   build/render/spectrolith-render analizza ~/suoni/05-ganimede.wav --riferimento-hz 228
   ```

3. **Con il Python di riferimento**, dalla cartella `analisi`. È l'unico che disegna il PNG:

   ```bash
   uv run spectrolith analizza ~/suoni/05-ganimede.wav --riferimento-hz 228 --png
   ```

I due comandi scrivono `05-ganimede.sdif` accanto alla sorgente; `-o FILE.sdif` sceglie un altro nome. Il Python con `--png` scrive anche `05-ganimede.png`, con le traiettorie, gli esclusi in grigio, l'energia, gli eventi e le pause.

| Opzione | Predefinito | Quando cambiarla |
| --- | --- | --- |
| `--canale auto\|L\|R\|somma\|LR` | `auto`: somma dei canali per i file stereo | `LR` analizza i due canali separati e il plugin li risintetizza a sinistra e a destra. |
| `--inizio`, `--fine` | tutto il file | Solo una parte, in secondi. I tempi dell'analisi restano quelli del file. |
| `--banda MIN MAX` | 20 20000 | Per escludere rombo o fruscio fuori banda. |
| `--finestra-ms` | 85 | Più lunga (200-400) per separare toni vicini, più corta (30-50) per seguire una banda che sale in fretta. |
| `--passo-ms` | un quarto della finestra | Passo fra due finestre. |
| `--tipo-finestra hann\|blackmanharris` | `blackmanharris` | `hann` separa meglio toni vicini di livello simile. |
| `--zero-padding` | 2 | Moltiplica la lunghezza della FFT. |
| `--soglia-db`, `--dinamica-db` | -80, 60 | Alzale se compaiono troppi parziali deboli. |
| `--separazione-hz` | 0 | Distanza minima fra picchi simultanei. |
| `--tolleranza-cent` | 50 | Salto massimo fra due finestre. Alzala per glissandi veloci. |
| `--durata-minima-ms` | 50 | Scarta i parziali più brevi. Non finiscono nemmeno fra gli esclusi. |
| `--capacita` | 128 | Parziali simultanei per canale. Quelli in più finiscono fra gli esclusi. |
| `--riferimento-hz` | 0 | Riferimento musicale del materiale, anche ottave sotto la prima banda: per Ganimede 228. |
| `--bande-per-ottava` | 3 | Bande del residuo di rumore. |
| `--eventi-salita-db`, `--eventi-soglia-db`, `--eventi-distanza-ms`, `--eventi-coda-db` | 12, -40, 50, 30 | Sensibilità degli attacchi. |
| `--pausa-db`, `--pausa-minima-ms` | -40, 200 | Sensibilità delle pause. |

Differenze fra le due implementazioni:

- l'analizzatore C++ legge solo WAV: PCM a 16, 24 e 32 bit e float a 32 bit. Il Python legge anche AIFF e FLAC. I WAV PCM a 32 bit il C++ li porta a float a 32 bit, che tiene 24 bit significativi: oltre, i valori differiscono di poco da quelli del Python;
- il PNG e i comandi `info`, `grafico` e `confronta` ci sono solo in Python;
- la CLI C++ stampa anche il tempo d'analisi.

Altri comandi Python:

- `uv run spectrolith info FILE.sdif` riassume un'analisi;
- `uv run spectrolith grafico FILE.sdif` ridisegna il PNG, anche di un'analisi fatta nel plugin e salvata accanto alla sorgente;
- `uv run spectrolith confronta SORGENTE.wav RISINTESI.wav -o ab.wav --inizio 10 --fine 20` scrive A, una pausa e B allo stesso RMS, per confrontare sorgente e risintesi a volume comparabile.

**Tempi.** Analisi di 10 s di audio stereo a 48 kHz con le opzioni predefinite, misurata nella CI (passo *Tempo d'analisi*):

| Macchina | `--canale auto` (somma) | `--canale LR` (due canali) |
| --- | --- | --- |
| Runner GitHub Linux x86_64 | 0,33 s | 0,63 s |
| Runner GitHub macOS Apple Silicon | 0,25 s | 0,48 s |
| Runner GitHub Windows x86_64 (MSVC) | 0,48 s | 0,90 s, una volta 2,3 s |

Il Python impiega circa 7 s per lo stesso file.

## Usare il plugin in Live 12

La prima volta che apri l'editor parte una **guida passo passo**: oscura la finestra tranne il controllo di cui parla, che resta usabile, e spiega in 11 passi cartella progetto, caricamento del suono, grafico, scheda *Analisi*, accordatura, note, parametri, varianti e stato. Nei passi che chiedono un'azione segna *✓ Fatto* quando l'hai fatta, ma si può sempre andare *Avanti*. Se chiudi la finestra a guida aperta, alla riapertura riprende dallo stesso passo. Con *Fine* o *Chiudi guida* non si riapre più da sola (il computer lo ricorda, come la cartella progetto): si riapre dall'inizio con il pulsante **?** in alto a destra.

1. Metti Spectrolith su una traccia MIDI.
2. Imposta una volta per macchina la **cartella progetto** con il pulsante *Cartella progetto…*, cioè la radice di questo repository. Il plugin la ricorda e la usa per i percorsi relativi e per ritrovare i file spostati.
3. Trascina sul plugin il WAV della sorgente: l'analisi parte in background (vedi [Analizzare dal plugin](#analizzare-dal-plugin)). In alternativa trascina un `.sdif` già fatto, oppure usa *Apri analisi…*. Se la sorgente indicata nell'analisi si trova, l'uscita *originale* la suona. Altrimenti trascina anche il WAV insieme all'`.sdif`: così diventa la sua sorgente e non si rianalizza.
4. Trascina un'accordatura (`.ascl`, oppure `.kbm` con l'`.scl` accanto) o lascia il 12-TET. Vedi [Accordature](#accordature).
5. Suona. Ogni nota traspone il materiale per il rapporto fra la sua frequenza nell'accordatura e il *riferimento* del materiale. I rapporti interni fra i parziali restano quelli della sorgente. Con il 12-TET o un `.scl` senza mappa, la *Nota di riferimento* (60) suona proprio alla frequenza del riferimento, quindi legge il materiale alla sua altezza. Con un `.ascl` o un `.kbm` le frequenze dei tasti sono quelle del file: la nota a 228 Hz di Ganimede suona il materiale com'è se il riferimento è 228.

L'editor mostra:

- le traiettorie (tempo × frequenza logaritmica), con le testine delle voci in giallo e la regione ciclica in chiaro;
- lo stato di analisi, sorgente, accordatura e cartella progetto, con le dipendenze mancanti in rosso;
- voci attive, oscillatori ed esclusi per capacità, in giallo quando la capacità taglia qualcosa;
- le varianti A-D: *salva X* memorizza tutti i parametri, *X* li richiama;
- nella scheda *Parametri*, tutti i parametri, raggruppati come in [PARAMETRI.md](PARAMETRI.md);
- nella scheda *Analisi*, le opzioni d'analisi e i comandi per rianalizzare.

### Analizzare dal plugin

L'analisi gira su un thread in background a bassa priorità, mai su quello audio. Mentre lavora:

- il grafico e la barra della scheda *Analisi* mostrano la percentuale;
- si continua a suonare con l'analisi precedente, se c'è;
- *Annulla* la ferma in pochi millisecondi e resta l'analisi di prima. Un'analisi nuova annulla quella in corso.

Quando è pronta, il suono passa alla nuova analisi senza scatti: l'uscita scende a zero in 10 ms, il motore cambia modello, l'uscita risale in 10 ms. Le note tenute continuano dalla stessa posizione.

Nella scheda *Analisi*:

- le opzioni hanno gli stessi nomi e valori predefiniti della CLI. Il nome della CLI e la spiegazione sono nel suggerimento sopra ogni campo. *Fine* e *Passo* vuoti valgono "automatico";
- **intervallo e banda**: trascina un rettangolo sul grafico tempo-frequenza. *Inizio*, *Fine*, *Banda minima* e *Banda massima* prendono i suoi bordi; poi premi *Rianalizza*. *Tutto il file* li riporta a tutto il file e a tutta la banda;
- **Rianalizza** riapplica le opzioni alla sorgente della sessione. Serve che la sorgente si trovi: altrimenti trascina di nuovo il WAV;
- **Valori predefiniti** riporta tutte le opzioni a quelle della CLI;
- **Salva .sdif accanto alla sorgente** scrive l'analisi come file, con il nome del WAV. Non è necessario: l'analisi è già nello stato del Set. Il file serve alla CLI, al Python (`spectrolith grafico`) o a un altro Set.

Le opzioni si salvano nel Set con la sessione, quindi una rianalisi dopo la riapertura usa le stesse.

**Lettura.**

- *Testina*:
  - *libera*: ogni nota parte da *Posizione* e avanza a *Velocità di lettura*;
  - *posizione*: la testina segue il parametro *Posizione*, da muovere con una manopola, un'automazione o un LFO;
  - *trasporto*: la testina segue il tempo del Set.
- *Velocità* 0,5 raddoppia le durate senza trasporre. Una velocità negativa legge all'indietro. *Sosta* ferma la lettura e tiene lo spettro.
- *Raccordo* è il tempo di scorrimento morbido fra una posizione e l'altra.

**Uscite.** Oltre alla principale ci sono quattro uscite stereo separate: *Tonale*, *Rumore*, *Pedale* e *Originale*. In Live:

1. crea una traccia audio;
2. in *Audio From* scegli la traccia di Spectrolith;
3. nel secondo menu scegli l'uscita.

Tutte le uscite hanno lo stesso tempo, campione per campione. La principale è la loro somma. *Mono* somma la principale per il controllo in mono. *Livello originale* miscela la sorgente nella principale: a -60 dB è spenta.

**Automazione e controllo.** Tutti i parametri sono automatizzabili tranne *Voci* e *Oscillatori per lettura*, che riallocano il motore. Per manopole e pedali usa il MIDI Map di Live. Per le macro metti Spectrolith in un Instrument Rack e assegna i parametri alle Macro, con intervallo e direzione per ciascuno. I CC arrivano anche direttamente:

- CC1 (ruota) e CC74 (slide) sono sorgenti della matrice di modulazione;
- CC64 è il sustain;
- la pressione per nota è una sorgente MPE.

**Stato del Set.** Salvando il Set, Live salva la sessione completa:

- l'analisi incorporata, più percorso e SHA-256 se viene da un file;
- le opzioni d'analisi, per rianalizzare con le stesse;
- la sorgente come percorso relativo e SHA-256;
- l'accordatura copiata nel Set;
- parametri e varianti.

Riaprendo il Set su un'altra macchina basta impostare lì la cartella progetto. Una sorgente spostata o rinominata nelle maiuscole si ritrova per nome e SHA-256. Quello che manca compare in rosso e il resto suona lo stesso. Le automazioni e le assegnazioni MIDI e Macro le salva Live nel Set, come per ogni plugin.

## Usare l'app Standalone

L'app è lo stesso strumento senza Live: stessa interfaccia, stessi parametri, stesso motore. Serve per provare analisi, accordature e varianti con una tastiera MIDI collegata al computer.

1. Apri l'app e premi *Options → Audio/MIDI Settings…*. Scegli la scheda audio, la frequenza di 48 kHz e l'ingresso MIDI della tastiera.
2. Trascina il WAV da analizzare, o un'analisi già fatta, e l'accordatura, come nel plugin.
3. Le uscite usano i canali della scheda in quest'ordine:
   - 1-2: principale;
   - 3-4: tonale;
   - 5-6: rumore;
   - 7-8: pedale;
   - 9-10: originale.

   Con una scheda a due canali si sente solo la principale.

Senza un host mancano alcune funzioni:

| Funziona | Non funziona, o funziona diversamente |
| --- | --- |
| Materiale, lettura libera e a posizione, sosta, regione ciclica | *Testina = trasporto*: non c'è trasporto, la testina resta ferma |
| Polifonia, MPE dalla tastiera, CC | *Sincronizza*: non c'è un tempo dell'host. La griglia è un tempo interno di 120 BPM che parte da ogni nota, quindi le suddivisioni e le terzine restano giuste fra loro ma non seguono nessun altro strumento |
| Accordature, riferimento, pedale | Automazioni: non c'è un host che le registri e le riproduca. LFO e matrice di modulazione funzionano |
| Varianti A-D, esporta e apri sessione | Salvataggio nel Set: l'app ricorda l'ultimo stato quando si chiude. Per tenerne altri usa *Esporta sessione…* o *Options → Save current state…* |

## Accordature

Spectrolith legge accordature in formato Scala (`.scl`, con o senza mappa di tastiera `.kbm`) e ASCL di Ableton (`.ascl`). Esempio, l'accordatura di Ganimede usata nei test ([test/accordature/](test/accordature/)):

- `05-ganimede-juno.scl`: la scala in formato Scala, cioè titolo, numero di gradi e un grado per riga in cent o come rapporto. L'ultimo grado è l'ottava `2/1`. Per Ganimede sono 5 gradi: 299,1, 506,6, 696,9, 817,0 cent e 2/1.
- `05-ganimede-juno.kbm`: la mappa della tastiera Scala. Le righe significative dicono:
  - 5 tasti per ripetizione;
  - tasti da 0 a 127;
  - MIDI 60 suona il grado 0;
  - la nota di riferimento è il MIDI 60 a 228 Hz;
  - un tasto per grado, senza buchi.

  Quindi MIDI 60, 61, 62, 63, 64 = 228, 271, 305,5, 341, 365,5 Hz, MIDI 65 = 456 Hz, MIDI 55 = 114 Hz.
- `05-ganimede-juno.ascl`: la stessa scala nel formato ASCL di Ableton, cioè un `.scl` con righe `! @ABL`. `REFERENCE_PITCH 3 0 228` vuol dire ottava 3, grado 0, 228 Hz.

Ci sono due modi di usarle con Spectrolith. **Sceglierne uno solo per traccia**, altrimenti l'intonazione si applica due volte.

**A. Accordatura nel plugin (consigliato).**

1. Trascina l'`.ascl`, oppure il `.kbm` (l'`.scl` con lo stesso nome deve stare accanto), sul plugin.
2. Lascia *Intonazione* su *interna*.

Il plugin legge la nota MIDI così com'è e la intona da solo. Il KBM decide quale tasto suona quale grado. Per l'ASCL il grado 0 cade sulla *Nota di riferimento* del plugin, 60 per default. Se nel Set c'è un sistema di accordatura di Live, attiva *Bypass Tuning* sulla traccia di Spectrolith, oppure lascia il plugin senza MPE: così Live non manda pitch bend correttivi.

**B. Accordatura di Live (Tuning).**

1. Trascina l'`.ascl` nel Set di Live.
2. Attiva la modalità MPE del plugin dal menu contestuale della barra del titolo del dispositivo.
3. Nel plugin metti *Intonazione* su *dall'host (MPE)* e *Ampiezza bend* a 48 semitoni.

Live intona ogni nota con un pitch bend per canale, e il plugin calcola l'altezza da nota più bend. Questo modo segue l'accordatura scelta in Live anche cambiando scala nel Set. Live 12 legge `.ascl` e `.scl` ma non i `.kbm`, quindi l'assegnazione dei gradi ai tasti la decide Live.

In entrambi i modi il **riferimento** del materiale è separato dall'accordatura. È il parametro *Riferimento (Hz)* o, se vale 0, il `riferimento_hz` scritto nell'analisi. Per Ganimede 228 Hz: la prima banda a 912 Hz suona a 912 Hz sul tasto del grado 0, e a 912 × 271/228 = 1084 Hz sul grado 1. Un riferimento senza energia nella sorgente non produce suono. Per sentirlo accendi il *Pedale*, un oscillatore sinusoidale indipendente sul riferimento, con uscita propria.

Il pedale ha due comportamenti, scelti con *Il pedale suona*:

- **con le voci**, il default: si apre con la prima nota, segue l'inviluppo più alto fra le voci attive, rilascio compreso, e tace quando l'ultima voce è finita;
- **sempre**: un drone che suona finché il *Pedale* è acceso, anche senza note e a trasporto fermo.

*Livello pedale rispetto ai toni* è relativo all'RMS dei toni dell'analisi su un canale, non ai dBFS. Il default è -8 dB, quindi il pedale sta 8 dB sotto la risintesi di una voce qualunque sia il livello della registrazione. Con più voci la risintesi sale e il pedale resta dov'è.

## CLI di render

Dalla radice del repository, dopo la compilazione. Su Windows il programma è `build\render\Release\spectrolith-render.exe`.

```bash
build/render/spectrolith-render sessione --analisi ~/suoni/05-ganimede.sdif --accordatura test/accordature/05-ganimede-juno.ascl --radice ~/suoni --param velocita=0.5 --param pedale=1 --variante B densita=0.4,inclinazione=-3 --uscita ganimede.json
```

```bash
build/render/spectrolith-render render --sessione ganimede.json --partitura partitura.json --uscita ganimede.wav --stem --rapporto rapporto.json
```

- `render` scrive WAV a 48 kHz e 24 bit. Con `--stem` scrive anche `-tonale`, `-rumore`, `-pedale` e `-originale`, della stessa lunghezza.
- `analizza` analizza un WAV e scrive l'`.sdif`: vedi [Analizzare una sorgente](#analizzare-una-sorgente).
- `verifica` controlla le dipendenze di una sessione.
- `parametri` stampa la tabella dei parametri.
- La partitura è descritta in [FORMATO.md](FORMATO.md#3-partitura-json-per-la-cli-di-render).

Una sessione esportata dal plugin con *Esporta sessione…* si suona allo stesso modo.

## Che cosa vuol dire "verificato"

Una funzione è **verificata** quando un test automatico headless la controlla. Il test:

- genera da solo un segnale sintetico;
- prende i valori attesi dai requisiti, non dal codice;
- misura l'uscita con funzioni scritte a parte (`analisi/tests/misure.py`), non con l'analizzatore o il motore sotto test;
- passa su Linux, macOS e Windows nella CI.

Tutto ciò che si può provare solo in Live 12 o con un controller resta **non verificato** finché qualcuno non esegue la checklist manuale in fondo a questo documento, su macOS e su Windows.

| # | Requisito | Test | Criterio |
| --- | --- | --- | --- |
| 1 | Una banda che sale da 912 a 1462 Hz in 9 s, letta a metà velocità, percorre la stessa escursione in 18 s senza trasposizione globale | `test_e2e.py::test_meta_velocita_raddoppia_la_durata` | A ogni istante t fra 0,3 e 17,7 s l'uscita ha la frequenza della sorgente a t/2, entro lo 0,3%. Il rapporto mediano uscita/sorgente è 1 entro lo 0,1%. |
| 2 | Trasposizione a durata invariata | `test_e2e.py::test_trasposizione_a_durata_invariata` | +5 semitoni: rapporto 2^(5/12) entro lo 0,1% a ogni istante, con 1462 × 2^(5/12) Hz raggiunti a 9 s. |
| 3 | Con riferimento 228 Hz e prima banda a 912 Hz, pedale a 228 Hz da un oscillatore indipendente mentre una seconda voce suona 271, 305,5, 341 e 365,5 Hz | `test_e2e.py::test_pedale_indipendente_e_seconda_voce` | Sull'uscita pedale c'è 228 Hz. Sull'uscita tonale non c'è energia a 228 né a 271 Hz: almeno 60 dB sotto la voce. La seconda voce suona 912 × (271, 305,5, 341, 365,5)/228 Hz entro 1 Hz, mentre la prima tiene 912 Hz. Le altezze vengono dal file `test/accordature/05-ganimede-juno.ascl`. |
| 4 | 30 impulsi a circa 333,4 ms diventano 30 impulsi ogni 250 ms senza accorciare la coda | `test_e2e.py::test_trenta_impulsi_a_250_ms_con_la_coda_intatta` | 30 attacchi, pendenza 250 ms entro 0,5 ms. La coda a -30 dB di ogni colpo è uguale a quella della sorgente entro il 10%: una compressione temporale la ridurrebbe del 25%. |
| 5 | Due toni ravvicinati restano separati nell'analisi | `test_analisi.py::test_due_toni_vicini_restano_separati`, `test_e2e.py::test_toni_vicini_separati_anche_in_uscita` | 912 e 920 Hz: due parziali entro 0,5 Hz e due picchi nell'uscita. Con una finestra corta si fondono, a conferma che il compromesso è regolabile. |
| 6 | Export WAV a 48 kHz e 24 bit | `test_e2e.py::test_export_wav_48k_24bit` | Intestazione PCM a 24 bit e 48 kHz. Un tono a -107 dBFS, sotto il bit meno significativo dei 16 bit (-90 dBFS), sopravvive con il livello giusto. Le uscite separate hanno la stessa lunghezza. |
| 7 | Salvataggio e richiamo di una sessione completa | `test_e2e.py::test_sessione_completa_salva_e_richiama` e test C++ `sessione` | Dopo aver spostato o cancellato analisi, accordatura e sorgente, la sessione rifà un render identico bit per bit. Una sorgente spostata in un'altra cartella si ritrova per nome e SHA-256, quella cancellata viene segnalata. Le varianti si richiamano. |

I test end-to-end girano due volte: con l'SDIF scritto dal Python e con quello scritto da `spectrolith-render analizza`. I criteri sono gli stessi.

### Analisi dal plugin e analizzatore C++

| Richiesta | Test | Criterio |
| --- | --- | --- |
| Analizzatore C++ uguale al Python | `test_parita.py` su glissando 912→1462 Hz, toni a 912/920 Hz (finestra 400 e 85 ms), 30 impulsi, rumore bianco con e senza tono, stereo `LR` con intervallo, capacità e separazione, canale `R`, WAV PCM 24 bit | Stesso numero di parziali e di esclusi, stessi indici, primo frame e lunghezza. Frequenze entro 0,001 Hz, ampiezze entro 10⁻⁵ relativo, residuo per banda entro 10⁻⁴ relativo, energia entro 10⁻⁷, eventi e pause entro 1 µs, metadati numerici entro 10⁻¹². Oggi i due file coincidono bit per bit nei float32: le tolleranze lasciano spazio solo agli arrotondamenti delle due FFT. |
| SDIF C++ letto dal motore | test C++ `analizzatore: SDIF scritto e riletto` | Parziali, residuo, energia, eventi e metadati uguali dopo andata e ritorno. |
| Analisi dal plugin in background, nello stato | host di prova `analisi dal plugin` | Due parziali a 500 e 1500 Hz, quanti ne dà la CLI con le stesse opzioni. Lo stato contiene SDIF, sorgente e opzioni; richiamato in un'altra istanza suona le stesse frequenze. *Salva .sdif* scrive un file leggibile accanto alla sorgente. |
| Rianalisi durante il play senza scatti | host di prova `rianalisi durante il play`; motore `modello sostituito mentre si suona` | Finché la rianalisi lavora si sentono entrambi i toni; dopo, solo 1500 Hz (500 Hz sotto 0,002) con la stessa voce. La differenza fra campioni consecutivi non supera mai quella del suono stabile. Al più 20 ms di silenzio. Senza la dissolvenza il test del motore misura un salto di 0,196 e fallisce. |
| Annullamento | host di prova `analisi annullata` | Un minuto di rumore stereo annullato a metà: si ferma in meno di 500 ms (qui 4 ms) e resta il modello di prima. |
| Opzioni con gli stessi nomi e predefiniti della CLI | test C++ `opzioni d'analisi` | Le 23 opzioni e i loro predefiniti coincidono con quelli di `spectrolith analizza`; valori non validi danno un errore. |
| Guida passo passo | host di prova `guida` | Si apre da sola con la guida non ancora vista. Ogni passo con un controllo lo mette in evidenza dentro la finestra, il riquadro del testo non lo copre e il controllo resta cliccabile. L'ultimo passo ha *Fine*. Chiusa la finestra a metà, riprende dallo stesso passo. Dopo *Chiudi guida* non si riapre da sola, e il pulsante *?* la riapre dal primo passo. Con `SPECTROLITH_SCHERMATA=cartella` il test salva una schermata per passo. |
| Tempo d'analisi | test C++ `prestazioni` nella CI dei tre sistemi | 10 s stereo a 48 kHz, stampato nel log. Il test fallisce solo sopra 30 s; il requisito "pochi secondi" si legge dal tempo stampato. |


### Integrazione con Live 12: test o checklist

| # | Requisito | Verificato dai test | Solo nella checklist |
| --- | --- | --- | --- |
| 1 | Strumento in Live (VST3/AU) | pluginval livello 10 sul VST3 (Linux, macOS, Windows) e sull'AU (macOS), auval sull'AU | Comparsa nel browser di Live e caricamento come strumento, su macOS e Windows |
| 2 | Note, CC, polifonia, MPE | Host di prova: voci indipendenti, bend per canale con due note sullo stesso tasto, pedale. Motore: polifonia, bend, intonazione dall'host | MPE reale da Live e da un controller (Push 3, Roli, Linnstrument…), CC dal controller |
| 3 | Trasporto, sincronizzazione, terzine | Host di prova: testina che segue tempo e loop dell'host, impulsi sulle sedicesime. Motore: impulsi in 1/4T a 90 BPM con nota fuori griglia | Play/stop/loop reali di Live, cambi di tempo |
| 4 | Parametri automatizzabili | Host di prova: tutti i parametri nell'host con gli id della tabella e i flag di automazione, inclusi quelli richiesti. pluginval: automazione e thread safety | Corsie di automazione, MIDI Map, Macro di un Rack |
| 5 | Stato nel Set e dipendenze mancanti | Host di prova: stato salvato e richiamato con audio identico bit per bit, Set da Windows riaperto con percorsi POSIX, dipendenze ritrovate per relativo e SHA-256, mancanti segnalate. Motore: percorsi Windows↔POSIX in entrambe le direzioni. e2e: sessione completa | Salvare e riaprire un vero Set, *Collect All and Save*, Set copiato dall'altro sistema |
| 6 | 48 kHz, uscite multiple, riferimento comune, mono | Host di prova: principale = somma delle uscite campione per campione, bus spenti. e2e: WAV 48 kHz/24 bit, stem della stessa lunghezza | Instradamento delle uscite in Live, controllo mono con Utility |
| 7 | Accordature e convivenza con Tuning di Live | Motore: le accordature di prova in ASCL e SCL+KBM danno le stesse frequenze, valori di Ganimede e Sole, CRLF. e2e: pedale con ASCL. Host di prova: intonazione dall'host | Modo B con il Tuning di Live, corrispondenza ottava ASCL ↔ tasti in Live |
| 8 | Caricamento facile | Host di prova: caricamento per estensione, errori per file mancanti o sconosciuti, varianti, esporta e apri sessione. pluginval apre l'editor | Trascinamento reale dal Finder, da Esplora risorse e dal browser di Live |

### Che cosa i test non coprono

- **Live stesso.** Nessun test gira dentro Live: i punti della colonna "solo nella checklist" restano da provare a mano.
- **pluginval con un'analisi caricata.** pluginval apre il plugin vuoto: elaborazione, stato e automazione sono provati senza un'analisi. L'elaborazione con un'analisi la provano l'host di prova e la CLI.
- **Il validatore ufficiale VST3 di Steinberg** non è eseguito: pluginval lo salta se non gli si indica il programma.
- **Qualità d'ascolto.** I test misurano altezze, tempi, livelli e identità dei render, non il giudizio musicale. Il confronto A/B (`spectrolith confronta`) è per l'ascolto.
- **Prestazioni.** Nessun test misura il carico della CPU con 16 voci e 1024 oscillatori per lettura. Va nella checklist.
- **Sorgenti reali.** I test usano solo segnali sintetici: nessuna registrazione entra nel repository o nella CI.
- **Interfaccia dell'analisi.** L'host di prova apre l'editor con un'analisi caricata e lo disegna, ma non preme pulsanti né trascina rettangoli o file: quei gesti li prova la checklist. Le funzioni che chiamano (analizza, rianalizza, annulla, salva, opzioni) sono provate direttamente sul processore.
- **Parità su sorgenti reali.** La parità Python-C++ è provata su segnali sintetici. Sulle registrazioni reali ci si aspetta lo stesso, ma non entra nella CI.
- **Tempo d'analisi su un Mac reale.** La CI lo misura su un runner macOS di GitHub: su un Mac recente va annotato nella checklist.
- **App Standalone.** Si compila su tutti e tre i sistemi e su Linux si avvia. Il comportamento senza trasporto (120 BPM interni) lo prova l'host di prova. Le schede audio e MIDI reali restano nella checklist.
- **Firma e notarizzazione** sono fuori dal lavoro attuale.

## Checklist manuale in Live 12

Da eseguire su macOS e su Windows. Le differenze di Windows sono segnate con **Win**. Serve un'analisi vera, per esempio Ganimede: trascina un WAV, per esempio `05-ganimede.wav` di *Controtempo - Pianeti*, sul plugin (con *Riferimento* 228 nella scheda *Analisi*), oppure `build/render/spectrolith-render analizza 05-ganimede.wav --riferimento-hz 228`.

**1. Strumento**
- [ ] Dopo il *Rescan* Spectrolith compare fra i plug-in in *Controtempo*: VST3 e, su macOS, AU. **Win**: solo VST3, da `C:\Program Files\Common Files\VST3`.
- [ ] Si carica su una traccia MIDI come strumento e l'editor si apre e si ridimensiona.
- [ ] Alla prima apertura parte la guida. Nel passo *Cartella progetto* il pulsante in evidenza si può premere, e il passo diventa *✓ Fatto*. Trascinare un WAV a guida aperta lo analizza. Dopo *Chiudi guida*, un'altra istanza di Spectrolith non la riapre; il pulsante *?* sì.

**2. Note, CC, polifonia, MPE**
- [ ] Accordo di 4 note: 4 testine gialle nell'editor, *voci 4*.
- [ ] Nota nuova con *Nuova nota = prosegue*: la lettura continua da dove era.
- [ ] Modalità MPE attivata sul dispositivo e un controller MPE: bend, pressione e slide agiscono su una sola nota dell'accordo. Con la matrice assegna *slide (CC74) → densità* e *pressione → rumore*.
- [ ] CC1 e CC64 dal controller: la ruota modula se assegnata, il sustain tiene le note.

**3. Trasporto**
- [ ] *Testina = trasporto*: con il Set fermo la testina non si muove, in play segue la posizione, con il loop di Live torna indietro con il loop.
- [ ] *Pulsazione = impulsi sul suono*, *Sincronizza* acceso, *Divisione 1/8T*: gli impulsi cadono sulle terzine della griglia di Live a 90 e a 133 BPM. Con *Quantizzazione* a metà si spostano verso la griglia solo in parte.
- [ ] Cambio di tempo durante il play: gli impulsi seguono.

**4. Automazione**
- [ ] Si scrivono e si rileggono le automazioni di *Posizione*, *Velocità*, *Sosta*, *Inizio/Fine regione*, *Densità*, *Equilibrio spettrale*, *Dispersione*, *Attacco/Rilascio*, *Rumore*, *Pulsazione*, *Larghezza*.
- [ ] MIDI Map di una manopola su *Posizione*. Macro di un Instrument Rack su tre parametri, con intervalli e un verso invertito.

**5. Stato nel Set**
- [ ] Salva il Set, chiudi Live, riapri: stesso suono, stessa accordatura, varianti A-D presenti.
- [ ] *File → Collect All and Save*, poi copia la cartella del Set sull'altro sistema (macOS ↔ Windows), imposta lì la cartella progetto: il Set suona, la sorgente si ritrova, nessuna voce in rosso.
- [ ] Rinomina la sorgente: lo stato la dà mancante in rosso e il resto suona.

**6. Uscite e mono**
- [ ] Quattro tracce audio con *Audio From* = Spectrolith *Tonale*, *Rumore*, *Pedale*, *Originale*: ciascuna riceve solo la sua parte. Registrandole insieme restano allineate alla principale.
- [ ] *Mono* acceso, oppure Utility in mono sul master: nessun buco di fase con *Larghezza* al massimo.
- [ ] Set a 48 kHz, export a 24 bit di principale e stem.

**7. Accordature**
- [ ] Modo A: `.ascl` di Ganimede nel plugin, *Bypass Tuning* sulla traccia se il Set ha un Tuning. MIDI 60-64 suonano 228, 271, 305,5, 341, 365,5 Hz rispetto al riferimento: con un'analisi a 912 Hz l'accordatore legge 912, 1084, 1222, 1364, 1462 Hz.
- [ ] Modo A con `.kbm` (l'`.scl` accanto): stesse frequenze.
- [ ] Modo B: `.ascl` nel Tuning di Live, modalità MPE, *Intonazione dall'host*, *Ampiezza bend 48*. Annota quale tasto di Live suona 228 Hz: serve a confermare che `REFERENCE_PITCH 3 0` corrisponde a MIDI 60, l'ipotesi usata dal plugin.
- [ ] Modo A e B insieme sulla stessa traccia danno l'intonazione doppia: verifica che il messaggio del README basti a evitarlo.

**8. Caricamento**
- [ ] Trascinamento dal Finder (**Win**: da Esplora risorse) di `.sdif`, `.wav`, `.ascl`, `.kbm` e `.json` sul plugin.
- [ ] Trascinamento dal browser di Live.
- [ ] Un file sbagliato, per esempio un `.mp3`, dà un messaggio e non cambia lo stato.

**9. App Standalone** (macOS e **Win**)
- [ ] L'app si apre. Da *Options → Audio/MIDI Settings…* si scelgono scheda a 48 kHz e tastiera MIDI.
- [ ] Analisi trascinata, accordatura di Ganimede, accordo di quattro note: suona come nel plugin.
- [ ] Varianti A-D salvate e richiamate. *Esporta sessione…*, poi chiudi e riapri l'app: l'ultimo stato torna.
- [ ] *Pulsazione* sincronizzata in 1/8T: impulsi regolari a 120 BPM dalla nota. *Testina = trasporto* resta ferma: è il comportamento previsto.
- [ ] Con una scheda a più di due uscite, i canali 3-10 portano tonale, rumore, pedale e originale.
- [ ] **Win**: SmartScreen al primo avvio, poi l'app parte.

**10. Pedale**
- [ ] *Il pedale suona = con le voci*: si apre con la nota, scende con il rilascio e tace quando la voce è finita.
- [ ] *Il pedale suona = sempre*: continua senza note e a trasporto fermo.
- [ ] Con il livello predefinito, -8 dB rispetto ai toni, il pedale sta sotto la risintesi di Ganimede senza coprirla. Annota il valore che preferisci.

**11. Analisi dal plugin** (macOS e **Win**)
- [ ] Trascina `05-ganimede.wav` dal Finder (**Win**: da Esplora risorse) sul plugin vuoto: compare la percentuale sul grafico e nella scheda *Analisi*, poi le traiettorie. Annota quanto dura. La CPU di Live non ha picchi e l'audio delle altre tracce non si interrompe.
- [ ] Lo stesso dal browser di Live.
- [ ] Tieni un accordo e cambia *Finestra* a 200 ms, poi *Rianalizza*: durante l'analisi l'accordo continua uguale, poi cambia timbro senza scatti né buchi udibili.
- [ ] Trascina un rettangolo sul grafico attorno a una parte e a una banda: *Inizio*, *Fine*, *Banda minima* e *Banda massima* prendono i bordi. *Rianalizza* suona solo quella parte. *Tutto il file* e *Rianalizza* tornano a tutto il file.
- [ ] Su un file lungo premi *Annulla* a metà: l'analisi si ferma subito e resta quella di prima.
- [ ] Un valore non valido, per esempio *Finestra* = `abc`, diventa rosso con un messaggio e non cambia l'opzione.
- [ ] Salva il Set e riaprilo senza il WAV: l'analisi suona (è incorporata) e le opzioni sono quelle di prima. *Rianalizza* chiede la sorgente.
- [ ] *Salva .sdif accanto alla sorgente*: compare `05-ganimede.sdif` accanto al WAV e `uv run spectrolith grafico` lo disegna.
- [ ] App Standalone: le stesse prove senza Live, con il WAV trascinato sull'app.

**Funzioni essenziali che si provano solo suonando**
- [ ] *Sosta* e ripresa senza scatti con *Raccordo* 150 ms. Velocità negativa.
- [ ] Gruppo basso fermo (*Velocità basso* 0) mentre l'alto continua; *Riallinea* riporta i gruppi insieme.
- [ ] *Equilibrio spettrale* e *Pari/dispari* a 0 ridanno il timbro di partenza (configurazione neutra).
- [ ] Carico della CPU con 8 voci e *Oscillatori per lettura* 256 in un Set reale: annota il carico mostrato dal misuratore della CPU di Live, su entrambi i sistemi.

## Licenza

Spectrolith è distribuito con licenza [GNU AGPL v3](LICENSE). Il plugin usa [JUCE](https://juce.com) 8.0.15, che si può usare con licenza AGPLv3 oppure con una licenza commerciale: un repository pubblico con il plugin compilato richiede l'AGPLv3 o una licenza JUCE adatta.

Su Windows l'app Standalone supporta ASIO con l'SDK ASIO di Steinberg incluso in JUCE (GPLv3, compatibile con l'AGPLv3). Al primo avvio sceglie ASIO se c'è un driver installato; si cambia in *Options › Audio/MIDI Settings*.

Il motore, l'analizzatore e la CLI non dipendono da JUCE.

## Sviluppo e test

```bash
cmake -S . -B build -G Ninja -DSPECTROLITH_PLUGIN=ON -DSPECTROLITH_TEST=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

```bash
cd analisi
uv run mypy src tests
uv run pytest -v tests/
```

- Con `SPECTROLITH_PLUGIN=OFF`, il valore predefinito, si compilano solo motore, CLI e test del motore, senza scaricare JUCE.
- Su Linux il plugin richiede i pacchetti di sviluppo di ALSA, FreeType, Fontconfig e X11. L'elenco è nel workflow [ci.yml](.github/workflows/ci.yml).
- I test end-to-end e di parità Python cercano la CLI in `build/render/`, oppure nel percorso della variabile `SPECTROLITH_RENDER`.
- `SPECTROLITH_SCHERMATA=CARTELLA` fa salvare all'host di prova le schermate dell'editor, per controllarle a occhio.
- Il test di interoperabilità con libsdif parte solo con il gruppo `interop`: `uv sync --group interop`.

| Cartella | Contenuto |
| --- | --- |
| `analisi/src/spectrolith_analisi/` | `analisi.py` (STFT, picchi, tracciamento, residuo), `eventi.py`, `sdif.py`, `grafico.py`, `cli.py` |
| `analisi/tests/` | Segnali sintetici, misure indipendenti, test dell'analisi, parità con il C++ (`test_parita.py`), end-to-end e interoperabilità |
| `motore/` | `parametri` (tabella unica), `motore`, `analizzatore` (analisi e scrittura SDIF, tabella delle opzioni), `accordatura`, `sdif`, `sessione`, `percorsi`, `wav` |
| `plugin/` | `Processore`, `Editor`, `test_plugin.cpp` (host di prova) |
| `render/` | CLI |
| `test/` | Test doctest del motore e dell'analizzatore |

## Estensioni

Le funzioni avanzate dei requisiti hanno già un punto d'aggancio:

- **modifica delle traiettorie e accesso ai dati di analisi**: l'SDIF è documentato e leggibile da libsdif e pysdif3, quindi si possono trasformare i dati fuori e rileggerli;
- **tempo indipendente per parziale**: ogni parziale ha già lettore, scarto e velocità di gruppo, e i gruppi diventerebbero insiemi arbitrari;
- **attrazione verso una scala**: la frequenza di ogni oscillatore passa per un solo punto del motore, dove trasposizione e spostamento in Hz si applicano per parziale;
- **separazione di attacchi e residuo**: eventi e residuo sono già nell'SDIF e il rumore ha già un'uscita propria;
- **spazializzazione per parziale**: il pan è già calcolato per parziale;
- **modulazione guidata dal suono**: energia ed eventi della sorgente sono già nel motore come segnali, da aggiungere alle sorgenti della matrice.
