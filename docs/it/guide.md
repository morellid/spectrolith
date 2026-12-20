---
layout: doc
lang: it
ref: guide
title: Guida
lead: Da un file WAV a uno strumento da suonare. Gli stessi passi sono nella guida passo passo dentro Spectrolith, che si apre al primo avvio e torna con il pulsante ?.
---

## Come funziona

Spectrolith **analizza** un suono registrato e ne trova le **parziali**: singole frequenze che cambiano nel tempo, ognuna con la sua ampiezza. Quello che non rientra nelle parziali (fiato, sfregamenti, fruscio) resta come **residuo di rumore**. Poi **risintetizza** il suono a partire da questa descrizione, in tempo reale, come strumento polifonico.

Siccome il suono viene ricostruito e non riprodotto, tempo e altezza sono indipendenti: ogni nota traspone il materiale, mentre una testina separata decide quale momento del suono senti e a che velocità avanza.

## Imposta la cartella progetto

Premi **Cartella progetto…** e scegli la cartella in cui tieni i suoni e le accordature dei tuoi progetti. Si fa una volta per computer. Spectrolith salva i percorsi relativi a questa cartella, così il progetto ritrova i file anche se lo apri su un altro computer o sposti la cartella.

Non è obbligatoria, ma senza i progetti non ritrovano i file spostati.

## Carica un suono

Trascina un file **WAV** sulla finestra di Spectrolith, oppure premi **Analizza…**. L'analisi gira in background: il suono di prima continua a suonare finché il nuovo non è pronto, poi subentra senza clic. Puoi annullarla quando vuoi.

Se hai già un'analisi in un file `.sdif`, trascinala o usa **Apri analisi…**: insieme al suo WAV, la sorgente non viene rianalizzata.

## Leggi il grafico

<figure><img src="{{ '/assets/img/it-guida.webp' | relative_url }}" width="1400" height="1044" alt="La guida integrata che evidenzia il grafico tempo-frequenza, con la spiegazione in un riquadro sotto." loading="lazy"></figure>

Ogni linea del grafico tempo-frequenza è una parziale: in orizzontale il tempo della sorgente, in verticale la frequenza in scala logaritmica. Mentre suoni, le testine delle voci compaiono in giallo; la regione ciclica, se attiva, è in chiaro.

**Trascina un rettangolo** sul grafico per scegliere l'intervallo di tempo e la banda di frequenza della prossima analisi.

## Regola l'analisi

<figure><img src="{{ '/assets/img/it-analisi.webp' | relative_url }}" width="1400" height="1044" alt="La scheda Analisi: i pulsanti per rianalizzare e azzerare, e le opzioni dell'analisi su tre colonne." loading="lazy"></figure>

La scheda **Analisi** contiene le opzioni dell'analisi, con gli stessi nomi e valori della riga di comando. Passa con il mouse su un campo per la spiegazione. Dopo aver cambiato un'opzione, o trascinato un rettangolo sul grafico, premi **Rianalizza**.

- **Tutto il file** annulla intervallo e banda.
- **Valori predefiniti** riporta tutte le opzioni ai valori iniziali.

L'analisi resta salvata nel progetto. Il `.sdif` accanto alla sorgente serve solo se vuoi usarla altrove, per esempio in SPEAR o AudioSculpt.

## Scegli l'accordatura

Premi **Accordatura…** o trascina un file di accordatura: un `.ascl` di Ableton, oppure un `.kbm` di Scala con il suo `.scl` nella stessa cartella. **12-TET** torna al temperamento equabile.

- Con il 12-TET **la nota 60 suona il materiale alla sua altezza originale** (il *riferimento*).
- Con un `.ascl` o un `.kbm` valgono le frequenze del file.
- Se l'host accorda già le note, per esempio l'accordatura di Live 12 con MPE, lascia il 12-TET in Spectrolith. Altrimenti l'intonazione si applica due volte.

## Suona

**Nel DAW**, metti Spectrolith su una traccia MIDI e suona la tastiera o una clip. **Nell'app autonoma**, apri *Options › Audio/MIDI Settings…*, scegli scheda audio, frequenza di campionamento e ingresso MIDI, poi suona una nota.

Sotto il grafico vedi le voci e gli oscillatori attivi, e quanti ne sono stati esclusi per il limite di oscillatori: il contatore diventa giallo quando il limite taglia qualcosa. Se succede spesso, alza **Oscillatori per lettura** o abbassa la **Densità**.

## I parametri

<figure><img src="{{ '/assets/img/it-parametri.webp' | relative_url }}" width="1400" height="1044" alt="La scheda Parametri con i controlli di lettura aperti: testina, velocità di lettura, posizione, sosta, raccordo e regione ciclica." loading="lazy"></figure>

La scheda **Parametri** contiene tutti i controlli, e l'host li può automatizzare tutti. L'elenco completo, con intervalli e valori predefiniti, è in [PARAMETRI.md]({{ site.repo }}/blob/main/PARAMETRI.md). I primi da provare:

### Testina e tempo

- **Velocità di lettura**: `1` è la velocità originale, `0,5` raddoppia le durate senza trasporre, i valori negativi leggono al contrario.
- **Sosta** ferma la testina e tiene lo spettro di quel momento.
- **Testina**: *libera* (ogni nota parte da *Posizione*), *posizione* (la muovi tu, a mano o con l'automazione) o *trasporto* (segue la timeline dell'host).
- **Regione ciclica** con inizio e fine; il **Raccordo** smussa i salti della testina.
- **Dispersione temporale** dà a ogni parziale un momento della sorgente leggermente diverso.

### Tre gruppi di parziali

Le parziali si dividono in **basso**, **medio** e **alto** a due frequenze di divisione. Ogni gruppo ha livello, muto, solo, pan, velocità, scarto nel tempo, trasposizione, spostamento in frequenza, ritardo d'ingresso e coda. **Riallinea i gruppi** li rimette insieme.

### Spettro

- **Densità** dirada le parziali, tenendo le più forti.
- **Equilibrio spettrale** inclina lo spettro, in dB per ottava.
- **Pari/dispari** favorisce le armoniche pari o dispari.
- **Toni/soffio** bilancia parziali e residuo di rumore; **Rumore** ne regola il livello.
- **Profilo dinamico misurato** segue l'intensità dell'originale, o la appiattisce.

### Pedale

Il **Pedale** aggiunge un suono puro all'altezza di riferimento del materiale, insieme alle voci o sempre acceso, con livello e trasposizione propri, su un'uscita separata.

### Inviluppo, pulsazioni e modulazioni

- Attacco, decadimento, sostegno, rilascio e sensibilità alla velocity, come in qualsiasi sintetizzatore.
- **Pulsazione** riattacca il suono dagli eventi della sorgente, oppure con impulsi a intervallo fisso o sincronizzati al tempo dell'host, con quantizzazione e accenti.
- Due **LFO** e una **matrice di modulazione** a quattro slot: le sorgenti sono gli LFO, velocity, pressione, slide (CC74), ruota e inviluppo; le destinazioni sono posizione, velocità, altezza, densità, equilibrio spettrale, rumore, dispersione, spazio e livello.

## Varianti A-D

**salva A** memorizza tutti i parametri nella variante A; il pulsante **A** li richiama. Le varianti sono quattro e si salvano nel progetto insieme all'analisi, alla sorgente e all'accordatura.

## Salvataggio e file mancanti

Nel DAW, Spectrolith salva la sessione completa con il progetto: analisi, opzioni, riferimenti a sorgente e accordatura, varianti. Nell'app autonoma usa **Esporta sessione…** e **Apri sessione…** per tenere più stati; l'app ricorda l'ultimo quando la chiudi.

Il riquadro di stato mostra analisi, sorgente, accordatura e cartella progetto in uso. Se riapri un progetto e un file non si trova, compare in rosso e il resto suona lo stesso. Imposta la cartella progetto, o trascina di nuovo il file mancante.

## Uscite separate

Oltre al mix principale, Spectrolith ha uscite separate per **Tonale** (le parziali), **Rumore**, **Pedale** e **Originale** (la sorgente così com'è, utile per i confronti). Prendile come uscite aggiuntive dello strumento nel mixer dell'host. **Originale nel mix** fa sentire la sorgente anche nell'uscita principale.

## Riga di comando

`spectrolith-render` fa la stessa analisi senza DAW e rende sessioni con una partitura in WAV a 48 kHz / 24 bit, anche a stem.

```bash
spectrolith-render analizza suono.wav --riferimento-hz 228        # scrive suono.sdif
spectrolith-render sessione --analisi suono.sdif --accordatura scala.ascl --uscita sessione.json
spectrolith-render render --sessione sessione.json --partitura partitura.json --uscita out.wav --stem
spectrolith-render verifica --sessione sessione.json
spectrolith-render parametri                                      # tabella dei parametri
```

I formati di analisi, sessione e partitura sono descritti in [FORMATO.md]({{ site.repo }}/blob/main/FORMATO.md). Il file di analisi è SDIF standard (tracce di parziali `1TRC`).

## Lingua

Interfaccia, guida integrata e messaggi sono in inglese, o in italiano quando la lingua del sistema è l'italiano. Per sceglierla a mano, imposta la variabile d'ambiente `SPECTROLITH_LINGUA` a `en` o `it`.
