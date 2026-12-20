# Formati dei dati

Spectrolith usa tre file:

1. l'**analisi** (`.sdif`), scritta dall'analizzatore (Python, oppure C++ nel plugin e in `spectrolith-render analizza`) e letta dal motore;
2. la **sessione** (`.json`), cioè lo stato completo dello strumento. È anche lo stato che il plugin salva nel Set di Live;
3. la **partitura** (`.json`), che dice alla CLI di render quali note e automazioni suonare.

## 1. Analisi: SDIF

[SDIF](https://sdif.sourceforge.net/) (Sound Description Interchange Format) è il formato di IRCAM e CNMAT per i modelli sinusoidali. L'hanno scelto per tre motivi:

- è un formato documentato che leggono anche altri programmi: AudioSculpt, SPEAR, libsdif e la sua interfaccia Python pysdif3;
- tiene in un solo file i parziali, il residuo e i metadati;
- è binario e compatto. Un minuto di analisi pesa qualche MB, e il plugin può incorporarlo nel Set.

Il test `analisi/tests/test_interop_libsdif.py` rilegge con libsdif i file scritti da Spectrolith.

### Struttura

Tutti i numeri sono **big-endian**. Il file comincia con `SDIF`, poi:

- una dimensione di 8 byte;
- la versione SDIF 3;
- la versione dei tipi 1.

Seguono i frame, in ordine di tempo. Ogni frame ha:

- firma, dimensione, tempo (float64), stream (int32) e numero di matrici;
- le matrici, ciascuna con firma, tipo dei dati, righe e colonne, poi i dati allineati a 8 byte.

| Frame | Stream | Tempo | Contenuto |
| --- | --- | --- | --- |
| `1NVT` | -3 | -DBL_MAX | Metadati: matrice di testo (tipo `0x0301`, una colonna). Ogni riga è `chiave\tvalore\n`. |
| `1TYP` | -2 | -DBL_MAX | Dichiarazione dei tipi `X…` sotto, nella sintassi di libsdif. |
| `1TRC` | 0, 1 | centro della finestra | Parziali **inclusi** del canale A (0) e B (1). Una riga per parziale attivo: `Index, Frequency (Hz), Amplitude (lineare, picco), Phase (rad)`. |
| `1TRC` | 2, 3 | centro della finestra | Parziali **esclusi** per capacità. Stesse colonne. Il motore non li suona; l'editor li mostra in grigio. Gli stream ci sono solo se qualche parziale è escluso. I parziali più brevi della durata minima invece non si scrivono affatto. |
| `XRES` | 4, 5 | centro della finestra | Residuo del canale A/B. Matrice `XNOI` (`LowHz, HighHz, RMSAmplitude`, una riga per banda di 1/3 d'ottava) e matrice `XENV` (`RMSAmplitude` del segnale nella finestra, una riga). |
| `XEVT` | 6 | tempo dell'evento | Un evento della sorgente: `Time, Accent (0-1), Tail (s, fino a -30 dB), Attack (s)`. |
| `XPAU` | 7 | inizio della pausa | `Start, End` in secondi. |

**Tempi.** Sono in secondi dall'inizio del file sorgente, anche se si analizza solo una parte con `--inizio/--fine`. Così si possono confrontare con le note e le misure in `analysis/`.

**Indici.** Un indice identifica un parziale finché resta acceso. Un indice che ricompare dopo un vuoto è un parziale nuovo.

**Due canali.** Con `--canale LR` i parziali di L e R sono analizzati e salvati in due stream. Con `L`, `R`, `somma` o `auto` c'è il solo canale A.

### Metadati (`1NVT`)

| Chiave | Significato |
| --- | --- |
| `formato`, `versione_formato` | `spectrolith-analisi`, `1` |
| `analizzatore`, `data` | Chi ha scritto il file (`spectrolith-analisi 0.1.0` per il Python, `spectrolith-motore 0.1.0` per il C++) e data UTC |
| `sorgente_percorso`, `sorgente_nome`, `sorgente_sha256` | Il file analizzato. Servono a ritrovarlo su un'altra macchina. |
| `sorgente_hz`, `sorgente_canali` | Frequenza di campionamento e canali della sorgente |
| `canale` | `mono`, `L`, `R`, `somma` o `LR` |
| `inizio_s`, `fine_s` | Parte analizzata |
| `finestra_campioni`, `finestra_tipo`, `fft`, `passo_campioni` | Parametri della STFT |
| `soglia_db`, `dinamica_db`, `separazione_hz`, `tolleranza_cent`, `durata_minima_ms`, `capacita` | Parametri di picchi e tracciamento |
| `banda_min_hz`, `banda_max_hz` | Banda analizzata |
| `riferimento_hz` | Riferimento musicale del materiale (es. 228 per Ganimede). 0 se non indicato. Il motore lo usa se il parametro `riferimento_hz` è 0. |
| `rms_sorgente` | RMS della parte analizzata, per confrontare i livelli |

### File di altri programmi

Il motore legge anche file SDIF scritti da altri programmi:

- usa i frame `1TRC`, `1HRM` e `RBEP` di qualsiasi stream e ignora gli altri;
- senza metadati, ricava il passo dalla mediana degli intervalli fra i frame;
- scarta i parziali più corti di due frame.

## 2. Sessione: JSON

La sessione è un documento JSON in UTF-8. La scrivono il plugin (`getStateInformation`, cioè il Set di Live, e il pulsante *Esporta sessione*) e la CLI (`spectrolith-render sessione`). La leggono gli stessi due. Si legge anche `"formato": "risintesi-sessione"`, il nome del formato prima che lo strumento si chiamasse Spectrolith.

```json
{
 "formato": "spectrolith-sessione",
 "versione": 1,
 "cartella_progetto": "/Users/davide/progetto",
 "analisi": {
  "percorso": "/Users/davide/progetto/analysis/05-ganimede.sdif",
  "relativo": "analysis/05-ganimede.sdif",
  "nome": "05-ganimede.sdif",
  "sha256": "9f2c…",
  "incorporata": "U0RJRgAAAAg…"
 },
 "sorgente": { "percorso": "…", "relativo": "sources/edits/05-ganimede.wav", "nome": "05-ganimede.wav", "sha256": "…" },
 "accordatura": { "tipo": "ascl", "nome": "05-ganimede-juno.ascl", "percorso": "…", "scl": "! 05-ganimede-juno.ascl\n…", "kbm": "" },
 "parametri": { "velocita": 0.5, "riferimento_hz": 228.0, "…": 0 },
 "varianti": { "A": { "…": 0 }, "B": { "…": 0 } },
 "variante_attiva": "B",
 "note": "",
 "opzioni_analisi": { "canale": "auto", "inizio": "0.0", "fine": "", "banda-min": "300.0", "…": "" }
}
```

**Analisi.** `incorporata` contiene l'SDIF in base64. Il plugin la scrive sempre, così il Set funziona anche dove il file manca. La CLI la omette con `--non-incorporare`. Se manca, l'analisi si cerca come la sorgente.

**Sorgente.** Si cerca per l'uscita *originale* e per *Rianalizza*. Senza sorgente la risintesi funziona lo stesso.

**Analisi fatta nel plugin.** Ha solo `incorporata`: percorso, nome e SHA-256 restano vuoti finché non la si salva con *Salva .sdif accanto alla sorgente*. `opzioni_analisi` contiene le opzioni con cui è stata fatta, come testo e con i nomi della CLI senza `--` (`banda-min` e `banda-max` per `--banda`). Un valore vuoto vuol dire automatico (`fine`, `passo-ms`). La chiave manca nelle sessioni scritte prima di questa funzione e in quelle della CLI: allora valgono i predefiniti.

**Accordatura.** Il testo dei file è copiato nella sessione, quindi non serve ritrovare il file. `tipo` vale `12tet`, `scl`, `scl+kbm` o `ascl`.

**Parametri.** Ogni parametro si salva con il suo `id` e il valore reale, non normalizzato (vedi [PARAMETRI.md](PARAMETRI.md)). Un parametro sconosciuto si ignora e uno mancante prende il valore predefinito: una sessione vecchia si apre anche dopo che si sono aggiunti parametri.

**Versione.** Una sessione con `versione` più alta di quella che il programma conosce viene rifiutata con un messaggio.

### Come si ritrovano le dipendenze

Per analisi e sorgente, in quest'ordine:

1. il `percorso` assoluto, se esiste e lo SHA-256 coincide;
2. il percorso `relativo` sotto ciascuna radice. Le radici sono, nell'ordine:
   - la cartella progetto impostata nel plugin su questa macchina;
   - le `--radice` della CLI;
   - la `cartella_progetto` salvata;
3. un file con lo stesso `nome` sotto le radici, fino a 8 livelli di profondità, con lo stesso SHA-256.

I separatori `\` e `/` sono equivalenti. Il confronto dei nomi e dei prefissi non distingue maiuscole e minuscole, come i file system predefiniti di macOS e Windows. Per questo un Set salvato su Windows (`C:\Users\…\pianeti\sources\…`) si riapre su macOS, e viceversa, purché la cartella progetto sia impostata.

Le dipendenze introvabili, o trovate con contenuto diverso, compaiono nell'editor in rosso e nel rapporto della CLI. La CLI esce con codice 3.

## 3. Partitura: JSON per la CLI di render

```json
{
 "durata": 20.0,
 "trasporto": { "bpm": 90, "in_riproduzione": true, "inizio_ppq": 0 },
 "eventi": [
  { "t": 0.0, "nota": 60, "durata": 18.0, "velocity": 100, "canale": 1 },
  { "t": 0.5, "nota": 61, "durata": 1.5, "canale": 2 },
  { "t": 2.0, "bend": 0.25, "canale": 2 },
  { "t": 3.0, "cc": 74, "valore": 90, "canale": 2 },
  { "t": 4.0, "pressione": 0.6, "canale": 2 },
  { "t": 5.0, "param": "densita", "valore": 0.5 },
  { "t": 6.0, "param": "velocita", "da": 1.0, "a": 0.25, "durata": 4.0 },
  { "t": 12.0, "variante": "B" },
  { "t": 15.0, "nota_off": 60 }
 ]
}
```

- `bend` va da -1 a 1. L'ampiezza in semitoni la decide il parametro `bend_semitoni`, oppure 48 con l'intonazione dall'host.
- `pressione` va da 0 a 1.
- `canale` va da 1 a 16. Con più canali la partitura è MPE: ogni nota ha il suo bend, la sua pressione e il suo CC74.
- Senza `trasporto` la CLI non simula un host e la sincronizzazione al tempo resta spenta.
