# Risintesi

Strumento di risintesi spettrale per Controtempo - Pianeti. Copre le "Funzioni essenziali del sistema" di [requisiti-risintesi.md](../notes/requisiti-risintesi.md). Le funzioni avanzate restano fuori, ma l'architettura ha già i punti dove aggiungerle (vedi [Estensioni](#estensioni)).

Le parti sono quattro:

| Parte | Dove | Che cosa fa |
| --- | --- | --- |
| Analizzatore | [analisi/](analisi/), Python | Legge un WAV, trova e segue i parziali, misura il residuo rumoroso, gli eventi e le pause. Scrive un file `.sdif`. Fuori tempo reale. |
| Motore | [motore/](motore/), C++17 senza dipendenze audio | Risintesi additiva in tempo reale: lettura, gruppi di parziali, spettro, intonazione, inviluppi, pulsazione, modulazioni. Lo usano il plugin e la CLI. |
| Plugin | [plugin/](plugin/), JUCE | Strumento VST3 (macOS e Windows) e AU (macOS) per Live 12, più un'app Standalone che si usa senza Live. |
| CLI di render | [render/](render/) | Suona una sessione con una partitura e scrive WAV a 48 kHz/24 bit, anche separati per componente. Serve ai test e all'export senza Live. |

```
sorgente.wav ──analizzatore──▶ analisi.sdif ──▶ plugin in Live ──▶ audio
                                       │              │ stato del Set = sessione JSON
                                       └──▶ CLI di render ──▶ WAV e stem
```

I formati di analisi, sessione e partitura sono in [FORMATO.md](FORMATO.md), i parametri in [PARAMETRI.md](PARAMETRI.md).

## Installazione su macOS

Serve macOS 11 o successivo, con Apple Silicon o Intel: il plugin è un binario universale.

1. Installa Xcode dall'App Store e aprilo una volta, oppure gli strumenti da riga di comando con `xcode-select --install`.
2. Installa CMake e uv, per esempio con Homebrew:

   ```bash
   brew install cmake uv
   ```

3. Compila dalla radice del repository:

   ```bash
   cd risintesi
   cmake -S . -B build -DRISINTESI_PLUGIN=ON -DRISINTESI_COPIA_PLUGIN=ON
   ```

   ```bash
   cmake --build build -j8
   ```

   La prima configurazione scarica JUCE 8.0.9, circa 100 MB, con git. Con `RISINTESI_COPIA_PLUGIN=ON` il VST3 va in `~/Library/Audio/Plug-Ins/VST3/` e l'AU in `~/Library/Audio/Plug-Ins/Components/`. L'app Standalone è in `build/plugin/Risintesi_artefacts/Release/Standalone/Risintesi.app`: trascinala in *Applicazioni*.

4. Prepara l'analizzatore:

   ```bash
   cd analisi && uv sync
   ```

5. In Live 12 apri *Settings → Plug-Ins*. Attiva *Use Audio Units v2* oppure *Use VST3 Plug-In System Folders*, poi *Rescan*. Risintesi compare fra gli strumenti sotto *Controtempo*.

### Plugin non firmato

Il plugin non è firmato né notarizzato: firma e notarizzazione sono fuori dal lavoro attuale. Se lo compili sul tuo Mac non serve altro. Se invece scarichi il pacchetto `risintesi-macos` dalla CI (scheda *Actions* della PR, sezione *Artifacts*), macOS lo mette in quarantena e Live non lo carica. Togli la quarantena dopo averlo copiato:

```bash
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Risintesi.vst3 ~/Library/Audio/Plug-Ins/Components/Risintesi.component /Applications/Risintesi.app
```

Fallo solo per file che vengono da questo repository.

## Installazione su Windows 10 e 11

1. Installa [Visual Studio 2022 Build Tools](https://visualstudio.microsoft.com/downloads/) con il carico di lavoro *Sviluppo di applicazioni desktop con C++*, poi CMake, Git e uv:

   ```powershell
   winget install Kitware.CMake Git.Git astral-sh.uv
   ```

2. Compila da *Developer PowerShell for VS 2022*, nella radice del repository:

   ```powershell
   cd risintesi
   cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DRISINTESI_PLUGIN=ON
   cmake --build build --config Release --parallel
   ```

3. Copia `build\plugin\Risintesi_artefacts\Release\VST3\Risintesi.vst3` in `C:\Program Files\Common Files\VST3\`. Serve un prompt da amministratore. In alternativa compila con `-DRISINTESI_COPIA_PLUGIN=ON` da un prompt da amministratore. L'app Standalone è `build\plugin\Risintesi_artefacts\Release\Standalone\Risintesi.exe`: si avvia da dove si trova.
4. Prepara l'analizzatore: `cd analisi; uv sync`.
5. In Live 12 apri *Settings → Plug-Ins*, attiva *Use VST3 Plug-In System Folder* e fai *Rescan*.

Su Windows ci sono il VST3 e l'app Standalone: AU è un formato Apple. Il plugin non è firmato. Se scarichi il pacchetto `risintesi-windows` dalla CI, sblocca i file prima di copiarli:

```powershell
Get-ChildItem -Recurse .\risintesi-windows | Unblock-File
```

In alternativa apri *Proprietà* del file zip e spunta *Annulla blocco*. SmartScreen può avvisare al primo avvio dell'app o della CLI: *Ulteriori informazioni → Esegui comunque*.

## Analizzare una sorgente

Tutti i comandi partono da `risintesi/analisi`. I percorsi funzionano allo stesso modo su macOS e Windows.

```bash
uv run risintesi analizza ../../sources/edits/05-ganimede.wav --riferimento-hz 228 --png
```

Il comando scrive `05-ganimede.sdif` e `05-ganimede.png` accanto alla sorgente. `sources/edits/` è esclusa da Git, quindi anche le analisi restano fuori dal repository. Il PNG mostra le traiettorie, gli esclusi in grigio, l'energia, gli eventi e le pause.

| Opzione | Predefinito | Quando cambiarla |
| --- | --- | --- |
| `--canale auto\|L\|R\|somma\|LR` | `auto`: somma dei canali per i file stereo | `LR` analizza i due canali separati e il plugin li risintetizza a sinistra e a destra. |
| `--inizio`, `--fine` | tutto il file | Solo una parte, in secondi. I tempi dell'analisi restano quelli del file. |
| `--banda MIN MAX` | 20 20000 | Per escludere rombo o fruscio fuori banda. |
| `--finestra-ms` | 85 | Più lunga (200-400) per separare toni vicini, più corta (30-50) per seguire una banda che sale in fretta. |
| `--tipo-finestra hann\|blackmanharris` | `blackmanharris` | `hann` separa meglio toni vicini di livello simile. |
| `--soglia-db`, `--dinamica-db` | -80, 60 | Alzale se compaiono troppi parziali deboli. |
| `--separazione-hz` | 0 | Distanza minima fra picchi simultanei. |
| `--tolleranza-cent` | 50 | Salto massimo fra due finestre. Alzala per glissandi veloci. |
| `--durata-minima-ms` | 50 | Scarta i parziali più brevi, che restano visibili fra gli esclusi. |
| `--capacita` | 128 | Parziali simultanei per canale. Quelli in più finiscono fra gli esclusi. |
| `--riferimento-hz` | 0 | Riferimento musicale del materiale, anche ottave sotto la prima banda: per Ganimede 228. |
| `--eventi-*`, `--pausa-*` | vedi `--help` | Sensibilità di attacchi e pause. |

Altri comandi:

- `uv run risintesi info FILE.sdif` riassume un'analisi;
- `uv run risintesi grafico FILE.sdif` ridisegna il PNG;
- `uv run risintesi confronta SORGENTE.wav RISINTESI.wav -o ab.wav --inizio 10 --fine 20` scrive A, una pausa e B allo stesso RMS, per confrontare sorgente e risintesi a volume comparabile.

## Usare il plugin in Live 12

1. Metti Risintesi su una traccia MIDI.
2. Imposta una volta per macchina la **cartella progetto** con il pulsante *Cartella progetto…*, cioè la radice di questo repository. Il plugin la ricorda e la usa per i percorsi relativi e per ritrovare i file spostati.
3. Trascina sul plugin il file `.sdif`, oppure usa *Analisi…*. Se la sorgente indicata nell'analisi si trova, l'uscita *originale* la suona. Altrimenti trascina anche il WAV.
4. Trascina un'accordatura (`.ascl`, oppure `.kbm` con l'`.scl` accanto) o lascia il 12-TET. Vedi [Accordature](#accordature).
5. Suona. Ogni nota traspone il materiale per il rapporto fra la sua frequenza nell'accordatura e il *riferimento* del materiale. I rapporti interni fra i parziali restano quelli della sorgente. Con il 12-TET o un `.scl` senza mappa, la *Nota di riferimento* (60) suona proprio alla frequenza del riferimento, quindi legge il materiale alla sua altezza. Con un `.ascl` o un `.kbm` le frequenze dei tasti sono quelle del file: la nota a 228 Hz di Ganimede suona il materiale com'è se il riferimento è 228.

L'editor mostra:

- le traiettorie (tempo × frequenza logaritmica), con le testine delle voci in giallo e la regione ciclica in chiaro;
- lo stato di analisi, sorgente, accordatura e cartella progetto, con le dipendenze mancanti in rosso;
- voci attive, oscillatori ed esclusi per capacità, in giallo quando la capacità taglia qualcosa;
- le varianti A-D: *salva X* memorizza tutti i parametri, *X* li richiama;
- tutti i parametri, raggruppati come in [PARAMETRI.md](PARAMETRI.md).

**Lettura.**

- *Testina*:
  - *libera*: ogni nota parte da *Posizione* e avanza a *Velocità di lettura*;
  - *posizione*: la testina segue il parametro *Posizione*, da muovere con una manopola, un'automazione o un LFO;
  - *trasporto*: la testina segue il tempo del Set.
- *Velocità* 0,5 raddoppia le durate senza trasporre. Una velocità negativa legge all'indietro. *Sosta* ferma la lettura e tiene lo spettro.
- *Raccordo* è il tempo di scorrimento morbido fra una posizione e l'altra.

**Uscite.** Oltre alla principale ci sono quattro uscite stereo separate: *Tonale*, *Rumore*, *Pedale* e *Originale*. In Live:

1. crea una traccia audio;
2. in *Audio From* scegli la traccia di Risintesi;
3. nel secondo menu scegli l'uscita.

Tutte le uscite hanno lo stesso tempo, campione per campione. La principale è la loro somma. *Mono* somma la principale per il controllo in mono. *Livello originale* miscela la sorgente nella principale: a -60 dB è spenta.

**Automazione e controllo.** Tutti i parametri sono automatizzabili tranne *Voci* e *Oscillatori per lettura*, che riallocano il motore. Per manopole e pedali usa il MIDI Map di Live. Per le macro metti Risintesi in un Instrument Rack e assegna i parametri alle Macro, con intervallo e direzione per ciascuno. I CC arrivano anche direttamente:

- CC1 (ruota) e CC74 (slide) sono sorgenti della matrice di modulazione;
- CC64 è il sustain;
- la pressione per nota è una sorgente MPE.

**Stato del Set.** Salvando il Set, Live salva la sessione completa:

- l'analisi incorporata, più percorso e SHA-256;
- la sorgente come percorso relativo e SHA-256;
- l'accordatura copiata nel Set;
- parametri e varianti.

Riaprendo il Set su un'altra macchina basta impostare lì la cartella progetto. Una sorgente spostata o rinominata nelle maiuscole si ritrova per nome e SHA-256. Quello che manca compare in rosso e il resto suona lo stesso. Le automazioni e le assegnazioni MIDI e Macro le salva Live nel Set, come per ogni plugin.

## Usare l'app Standalone

L'app è lo stesso strumento senza Live: stessa interfaccia, stessi parametri, stesso motore. Serve per provare analisi, accordature e varianti con una tastiera MIDI collegata al computer.

1. Apri l'app e premi *Options → Audio/MIDI Settings…*. Scegli la scheda audio, la frequenza di 48 kHz e l'ingresso MIDI della tastiera.
2. Carica analisi, sorgente e accordatura come nel plugin, con i pulsanti o trascinando i file.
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

Ogni scheda di [tunings/](../tunings/) ha tre file con lo stesso numero. Esempio, 05 Ganimede:

- `05-ganimede-juno.scl`: la scala in formato Scala, cioè titolo, numero di gradi e un grado per riga in cent o come rapporto. L'ultimo grado è l'ottava `2/1`. Per Ganimede sono 5 gradi: 299,1, 506,6, 696,9, 817,0 cent e 2/1.
- `05-ganimede-juno.kbm`: la mappa della tastiera Scala. Le righe significative dicono:
  - 5 tasti per ripetizione;
  - tasti da 0 a 127;
  - MIDI 60 suona il grado 0;
  - la nota di riferimento è il MIDI 60 a 228 Hz;
  - un tasto per grado, senza buchi.

  Quindi MIDI 60, 61, 62, 63, 64 = 228, 271, 305,5, 341, 365,5 Hz, MIDI 65 = 456 Hz, MIDI 55 = 114 Hz.
- `05-ganimede-juno.ascl`: la stessa scala nel formato ASCL di Ableton, cioè un `.scl` con righe `! @ABL`. `REFERENCE_PITCH 3 0 228` vuol dire ottava 3, grado 0, 228 Hz.

Ci sono due modi di usarle con Risintesi. **Sceglierne uno solo per traccia**, altrimenti l'intonazione si applica due volte.

**A. Accordatura nel plugin (consigliato).**

1. Trascina l'`.ascl`, oppure il `.kbm` (l'`.scl` con lo stesso nome deve stare accanto), sul plugin.
2. Lascia *Intonazione* su *interna*.

Il plugin legge la nota MIDI così com'è e la intona da solo. Il KBM decide quale tasto suona quale grado. Per l'ASCL il grado 0 cade sulla *Nota di riferimento* del plugin, 60 per default. Se nel Set c'è un sistema di accordatura di Live, attiva *Bypass Tuning* sulla traccia di Risintesi, oppure lascia il plugin senza MPE: così Live non manda pitch bend correttivi.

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

Dalla cartella `risintesi`, dopo la compilazione. Su Windows il programma è `build\render\Release\risintesi-render.exe`.

```bash
build/render/risintesi-render sessione --analisi ../sources/edits/05-ganimede.sdif --accordatura ../tunings/05-ganimede-juno.ascl --radice .. --param velocita=0.5 --param pedale=1 --variante B densita=0.4,inclinazione=-3 --uscita ganimede.json
```

```bash
build/render/risintesi-render render --sessione ganimede.json --partitura partitura.json --uscita ganimede.wav --stem --rapporto rapporto.json
```

- `render` scrive WAV a 48 kHz e 24 bit. Con `--stem` scrive anche `-tonale`, `-rumore`, `-pedale` e `-originale`, della stessa lunghezza.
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

Tutto ciò che si può provare solo in Live 12 o con un controller resta **non verificato** finché Davide non esegue la checklist manuale in fondo a questo documento, su macOS e su Windows.

| # | Requisito | Test | Criterio |
| --- | --- | --- | --- |
| 1 | Una banda che sale da 912 a 1462 Hz in 9 s, letta a metà velocità, percorre la stessa escursione in 18 s senza trasposizione globale | `test_e2e.py::test_meta_velocita_raddoppia_la_durata` | A ogni istante t fra 0,3 e 17,7 s l'uscita ha la frequenza della sorgente a t/2, entro lo 0,3%. Il rapporto mediano uscita/sorgente è 1 entro lo 0,1%. |
| 2 | Trasposizione a durata invariata | `test_e2e.py::test_trasposizione_a_durata_invariata` | +5 semitoni: rapporto 2^(5/12) entro lo 0,1% a ogni istante, con 1462 × 2^(5/12) Hz raggiunti a 9 s. |
| 3 | Con riferimento 228 Hz e prima banda a 912 Hz, pedale a 228 Hz da un oscillatore indipendente mentre una seconda voce suona 271, 305,5, 341 e 365,5 Hz | `test_e2e.py::test_pedale_indipendente_e_seconda_voce` | Sull'uscita pedale c'è 228 Hz. Sull'uscita tonale non c'è energia a 228 né a 271 Hz: almeno 60 dB sotto la voce. La seconda voce suona 912 × (271, 305,5, 341, 365,5)/228 Hz entro 1 Hz, mentre la prima tiene 912 Hz. Le altezze vengono dal file `tunings/05-ganimede-juno.ascl`. |
| 4 | 30 impulsi a circa 333,4 ms diventano 30 impulsi ogni 250 ms senza accorciare la coda | `test_e2e.py::test_trenta_impulsi_a_250_ms_con_la_coda_intatta` | 30 attacchi, pendenza 250 ms entro 0,5 ms. La coda a -30 dB di ogni colpo è uguale a quella della sorgente entro il 10%: una compressione temporale la ridurrebbe del 25%. |
| 5 | Due toni ravvicinati restano separati nell'analisi | `test_analisi.py::test_due_toni_vicini_restano_separati`, `test_e2e.py::test_toni_vicini_separati_anche_in_uscita` | 912 e 920 Hz: due parziali entro 0,5 Hz e due picchi nell'uscita. Con una finestra corta si fondono, a conferma che il compromesso è regolabile. |
| 6 | Export WAV a 48 kHz e 24 bit | `test_e2e.py::test_export_wav_48k_24bit` | Intestazione PCM a 24 bit e 48 kHz. Un tono a -107 dBFS, sotto il bit meno significativo dei 16 bit (-90 dBFS), sopravvive con il livello giusto. Le uscite separate hanno la stessa lunghezza. |
| 7 | Salvataggio e richiamo di una sessione completa | `test_e2e.py::test_sessione_completa_salva_e_richiama` e test C++ `sessione` | Dopo aver spostato o cancellato analisi, accordatura e sorgente, la sessione rifà un render identico bit per bit. Una sorgente spostata in un'altra cartella si ritrova per nome e SHA-256, quella cancellata viene segnalata. Le varianti si richiamano. |


### Integrazione con Live 12: test o checklist

| # | Requisito | Verificato dai test | Solo nella checklist |
| --- | --- | --- | --- |
| 1 | Strumento in Live (VST3/AU) | pluginval livello 10 sul VST3 (Linux, macOS, Windows) e sull'AU (macOS), auval sull'AU | Comparsa nel browser di Live e caricamento come strumento, su macOS e Windows |
| 2 | Note, CC, polifonia, MPE | Host di prova: voci indipendenti, bend per canale con due note sullo stesso tasto, pedale. Motore: polifonia, bend, intonazione dall'host | MPE reale da Live e da un controller (Push 3, Roli, Linnstrument…), CC dal controller |
| 3 | Trasporto, sincronizzazione, terzine | Host di prova: testina che segue tempo e loop dell'host, impulsi sulle sedicesime. Motore: impulsi in 1/4T a 90 BPM con nota fuori griglia | Play/stop/loop reali di Live, cambi di tempo |
| 4 | Parametri automatizzabili | Host di prova: tutti i parametri nell'host con gli id della tabella e i flag di automazione, inclusi quelli richiesti. pluginval: automazione e thread safety | Corsie di automazione, MIDI Map, Macro di un Rack |
| 5 | Stato nel Set e dipendenze mancanti | Host di prova: stato salvato e richiamato con audio identico bit per bit, Set da Windows riaperto con percorsi POSIX, dipendenze ritrovate per relativo e SHA-256, mancanti segnalate. Motore: percorsi Windows↔POSIX in entrambe le direzioni. e2e: sessione completa | Salvare e riaprire un vero Set, *Collect All and Save*, Set copiato dall'altro sistema |
| 6 | 48 kHz, uscite multiple, riferimento comune, mono | Host di prova: principale = somma delle uscite campione per campione, bus spenti. e2e: WAV 48 kHz/24 bit, stem della stessa lunghezza | Instradamento delle uscite in Live, controllo mono con Utility |
| 7 | Accordature di `tunings/` e convivenza con Tuning di Live | Motore: le 16 accordature in ASCL e SCL+KBM danno le stesse frequenze, valori di Ganimede e Sole, CRLF. e2e: pedale con ASCL. Host di prova: intonazione dall'host | Modo B con il Tuning di Live, corrispondenza ottava ASCL ↔ tasti in Live |
| 8 | Caricamento facile | Host di prova: caricamento per estensione, errori per file mancanti o sconosciuti, varianti, esporta e apri sessione. pluginval apre l'editor | Trascinamento reale dal Finder, da Esplora risorse e dal browser di Live |

### Che cosa i test non coprono

- **Live stesso.** Nessun test gira dentro Live: i punti della colonna "solo nella checklist" restano da provare a mano.
- **pluginval con un'analisi caricata.** pluginval apre il plugin vuoto: elaborazione, stato e automazione sono provati senza un'analisi. L'elaborazione con un'analisi la provano l'host di prova e la CLI.
- **Il validatore ufficiale VST3 di Steinberg** non è eseguito: pluginval lo salta se non gli si indica il programma.
- **Qualità d'ascolto.** I test misurano altezze, tempi, livelli e identità dei render, non il giudizio musicale. Il confronto A/B (`risintesi confronta`) è per l'ascolto.
- **Prestazioni.** Nessun test misura il carico della CPU con 16 voci e 1024 oscillatori per lettura. Va nella checklist.
- **Sorgenti reali.** I test usano solo segnali sintetici. Le 16 sorgenti di Pianeti sono fuori da Git e non entrano nella CI.
- **App Standalone.** Si compila su tutti e tre i sistemi e su Linux si avvia. Il comportamento senza trasporto (120 BPM interni) lo prova l'host di prova. Le schede audio e MIDI reali restano nella checklist.
- **Firma e notarizzazione** sono fuori dal lavoro attuale.

## Checklist manuale in Live 12

Da eseguire su macOS e su Windows. Le differenze di Windows sono segnate con **Win**. Serve un'analisi vera, per esempio Ganimede: `uv run risintesi analizza ../../sources/edits/05-ganimede.wav --riferimento-hz 228 --png`.

**1. Strumento**
- [ ] Dopo il *Rescan* Risintesi compare fra i plug-in in *Controtempo*: VST3 e, su macOS, AU. **Win**: solo VST3, da `C:\Program Files\Common Files\VST3`.
- [ ] Si carica su una traccia MIDI come strumento e l'editor si apre e si ridimensiona.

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
- [ ] Quattro tracce audio con *Audio From* = Risintesi *Tonale*, *Rumore*, *Pedale*, *Originale*: ciascuna riceve solo la sua parte. Registrandole insieme restano allineate alla principale.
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

**Funzioni essenziali che si provano solo suonando**
- [ ] *Sosta* e ripresa senza scatti con *Raccordo* 150 ms. Velocità negativa.
- [ ] Gruppo basso fermo (*Velocità basso* 0) mentre l'alto continua; *Riallinea* riporta i gruppi insieme.
- [ ] *Equilibrio spettrale* e *Pari/dispari* a 0 ridanno il timbro di partenza (configurazione neutra).
- [ ] Carico della CPU con 8 voci e *Oscillatori per lettura* 256 in un Set reale: annota il carico mostrato dal misuratore della CPU di Live, su entrambi i sistemi.

## Licenza di JUCE

Il plugin usa [JUCE](https://juce.com) 8.0.9. JUCE si può usare con licenza AGPLv3 oppure con una licenza commerciale. Secondo le condizioni di JUCE 8, il piano gratuito *Starter* copre chi fattura meno di 50.000 dollari l'anno.

Davide ha confermato che vanno bene il piano gratuito o l'AGPLv3. L'ipotesi è che Risintesi resti uno strumento personale per l'album, non distribuito a terzi. Se un giorno il plugin si distribuisse, bisognerà:

- con l'AGPLv3, pubblicare il sorgente;
- altrimenti, verificare la licenza JUCE adatta.

Il motore, l'analizzatore e la CLI non dipendono da JUCE.

## Sviluppo e test

```bash
cd risintesi
cmake -S . -B build -G Ninja -DRISINTESI_PLUGIN=ON -DRISINTESI_TEST=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

```bash
cd analisi
uv run mypy src tests
uv run pytest -v tests/
```

- Con `RISINTESI_PLUGIN=OFF`, il valore predefinito, si compilano solo motore, CLI e test del motore, senza scaricare JUCE.
- Su Linux il plugin richiede i pacchetti di sviluppo di ALSA, FreeType, Fontconfig e X11. L'elenco è nel workflow [risintesi.yml](../.github/workflows/risintesi.yml).
- I test end-to-end Python cercano la CLI in `build/render/`, oppure nel percorso della variabile `RISINTESI_RENDER`.
- Il test di interoperabilità con libsdif parte solo con il gruppo `interop`: `uv sync --group interop`.

| Cartella | Contenuto |
| --- | --- |
| `analisi/src/risintesi_analisi/` | `analisi.py` (STFT, picchi, tracciamento, residuo), `eventi.py`, `sdif.py`, `grafico.py`, `cli.py` |
| `analisi/tests/` | Segnali sintetici, misure indipendenti, test dell'analisi, end-to-end e interoperabilità |
| `motore/` | `parametri` (tabella unica), `motore`, `accordatura`, `sdif`, `sessione`, `percorsi`, `wav` |
| `plugin/` | `Processore`, `Editor`, `test_plugin.cpp` (host di prova) |
| `render/` | CLI |
| `test/` | Test doctest del motore |

## Estensioni

Le funzioni avanzate dei requisiti hanno già un punto d'aggancio:

- **modifica delle traiettorie e accesso ai dati di analisi**: l'SDIF è documentato e leggibile da libsdif e pysdif3, quindi si possono trasformare i dati fuori e rileggerli;
- **tempo indipendente per parziale**: ogni parziale ha già lettore, scarto e velocità di gruppo, e i gruppi diventerebbero insiemi arbitrari;
- **attrazione verso una scala**: la frequenza di ogni oscillatore passa per un solo punto del motore, dove trasposizione e spostamento in Hz si applicano per parziale;
- **separazione di attacchi e residuo**: eventi e residuo sono già nell'SDIF e il rumore ha già un'uscita propria;
- **spazializzazione per parziale**: il pan è già calcolato per parziale;
- **modulazione guidata dal suono**: energia ed eventi della sorgente sono già nel motore come segnali, da aggiungere alle sorgenti della matrice.
