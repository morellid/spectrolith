# Parametri

Tabella generata con `spectrolith-render parametri` da `motore/src/parametri.cpp`, l'unica fonte per plugin, sessioni e CLI. Gli `id` sono stabili: si salvano nei Set di Live e nelle sessioni. L'ordine è quello dei parametri nell'host. I valori continui si arrotondano a cinque cifre significative.

| id | nome | intervallo | predefinito | automatizzabile |
| --- | --- | --- | --- | --- |
| `modo_testina` | Testina | 0 libera, 1 posizione, 2 trasporto | 0 | sì |
| `velocita` | Velocità di lettura | -4 ... 4 x | 1 | sì |
| `posizione` | Posizione | 0 ... 1  | 0 | sì |
| `sosta` | Sosta | 0 / 1 | 0 | sì |
| `raccordo_ms` | Raccordo | 1 ... 5000 ms | 150 | sì |
| `ciclo` | Regione ciclica | 0 / 1 | 0 | sì |
| `ciclo_inizio` | Inizio regione | 0 ... 1  | 0 | sì |
| `ciclo_fine` | Fine regione | 0 ... 1  | 1 | sì |
| `rilascio_coda` | Al rilascio verso la coda | 0 / 1 | 0 | sì |
| `ripartenza` | Nuova nota | 0 riparte, 1 prosegue | 0 | sì |
| `dispersione_s` | Dispersione temporale | -5 ... 5 s | 0 | sì |
| `riallinea` | Riallinea i gruppi | 0 / 1 | 0 | sì |
| `divisione_1_hz` | Divisione basso/medio | 20 ... 20000 Hz | 500 | sì |
| `divisione_2_hz` | Divisione medio/alto | 20 ... 20000 Hz | 2000 | sì |
| `g1_livello_db` | Livello basso | -60 ... 12 dB | 0 | sì |
| `g1_muto` | Muto basso | 0 / 1 | 0 | sì |
| `g1_solo` | Solo basso | 0 / 1 | 0 | sì |
| `g1_pan` | Pan basso | -1 ... 1  | 0 | sì |
| `g1_velocita` | Velocità basso | -4 ... 4 x | 1 | sì |
| `g1_scarto_s` | Scarto basso | -10 ... 10 s | 0 | sì |
| `g1_trasposizione_st` | Trasposizione basso | -24 ... 24 st | 0 | sì |
| `g1_spostamento_hz` | Spostamento basso | -1000 ... 1000 Hz | 0 | sì |
| `g1_ritardo_ms` | Ritardo ingresso basso | 0 ... 10000 ms | 0 | sì |
| `g1_coda` | Coda basso | 0.1 ... 10 x | 1 | sì |
| `g1_pulsa` | Pulsazione basso | 0 / 1 | 1 | sì |
| `g2_livello_db` | Livello medio | -60 ... 12 dB | 0 | sì |
| `g2_muto` | Muto medio | 0 / 1 | 0 | sì |
| `g2_solo` | Solo medio | 0 / 1 | 0 | sì |
| `g2_pan` | Pan medio | -1 ... 1  | 0 | sì |
| `g2_velocita` | Velocità medio | -4 ... 4 x | 1 | sì |
| `g2_scarto_s` | Scarto medio | -10 ... 10 s | 0 | sì |
| `g2_trasposizione_st` | Trasposizione medio | -24 ... 24 st | 0 | sì |
| `g2_spostamento_hz` | Spostamento medio | -1000 ... 1000 Hz | 0 | sì |
| `g2_ritardo_ms` | Ritardo ingresso medio | 0 ... 10000 ms | 0 | sì |
| `g2_coda` | Coda medio | 0.1 ... 10 x | 1 | sì |
| `g2_pulsa` | Pulsazione medio | 0 / 1 | 1 | sì |
| `g3_livello_db` | Livello alto | -60 ... 12 dB | 0 | sì |
| `g3_muto` | Muto alto | 0 / 1 | 0 | sì |
| `g3_solo` | Solo alto | 0 / 1 | 0 | sì |
| `g3_pan` | Pan alto | -1 ... 1  | 0 | sì |
| `g3_velocita` | Velocità alto | -4 ... 4 x | 1 | sì |
| `g3_scarto_s` | Scarto alto | -10 ... 10 s | 0 | sì |
| `g3_trasposizione_st` | Trasposizione alto | -24 ... 24 st | 0 | sì |
| `g3_spostamento_hz` | Spostamento alto | -1000 ... 1000 Hz | 0 | sì |
| `g3_ritardo_ms` | Ritardo ingresso alto | 0 ... 10000 ms | 0 | sì |
| `g3_coda` | Coda alto | 0.1 ... 10 x | 1 | sì |
| `g3_pulsa` | Pulsazione alto | 0 / 1 | 1 | sì |
| `densita` | Densità | 0 ... 1  | 1 | sì |
| `inclinazione` | Equilibrio spettrale | -24 ... 24 dB/ott | 0 | sì |
| `pari_dispari` | Pari/dispari | -1 ... 1  | 0 | sì |
| `tono_rumore` | Toni/soffio | -1 ... 1  | 0 | sì |
| `rumore_db` | Rumore | -60 ... 12 dB | 0 | sì |
| `profilo` | Profilo dinamico misurato | 0 ... 1  | 1 | sì |
| `riferimento_hz` | Riferimento del materiale | 0 ... 20000 Hz | 0 | sì |
| `nota_riferimento` | Nota di riferimento | 0 ... 127  | 60 | sì |
| `trasposizione_st` | Trasposizione voce | -48 ... 48 st | 0 | sì |
| `fine_cent` | Intonazione fine | -100 ... 100 cent | 0 | sì |
| `fonte_intonazione` | Intonazione | 0 interna, 1 dall'host (MPE) | 0 | sì |
| `bend_semitoni` | Estensione bend | 1 ... 96 st | 48 | sì |
| `pedale` | Pedale | 0 / 1 | 0 | sì |
| `pedale_modo` | Il pedale suona | 0 con le voci, 1 sempre | 0 | sì |
| `pedale_db` | Livello pedale rispetto ai toni | -60 ... 12 dB | -8 | sì |
| `pedale_st` | Trasposizione pedale | -48 ... 48 st | 0 | sì |
| `attacco_ms` | Attacco | 0 ... 20000 ms | 10 | sì |
| `decadimento_ms` | Decadimento | 0 ... 20000 ms | 200 | sì |
| `sostegno` | Sostegno | 0 ... 1  | 1 | sì |
| `rilascio_ms` | Rilascio | 0 ... 30000 ms | 500 | sì |
| `velocity` | Sensibilità velocity | 0 ... 1  | 0.5 | sì |
| `pulsazione` | Pulsazione | 0 spenta, 1 eventi della sorgente, 2 impulsi sul suono, 3 impulsi con nuove letture | 0 | sì |
| `intervallo_ms` | Intervallo | 10 ... 10000 ms | 333.4 | sì |
| `sincronizza` | Sincronizza al trasporto | 0 / 1 | 0 | sì |
| `divisione` | Divisione | 0 1/1, 1 1/2, 2 1/4, 3 1/8, 4 1/16, 5 1/32, 6 1/2T, 7 1/4T, 8 1/8T, 9 1/16T, 10 1/32T | 8 | sì |
| `quantizzazione` | Quantizzazione | 0 ... 1  | 0 | sì |
| `numero_impulsi` | Numero di impulsi (0 = senza fine) | 0 ... 1024  | 0 | sì |
| `imp_attacco_ms` | Attacco impulso | 0 ... 1000 ms | 1 | sì |
| `imp_durata_ms` | Durata impulso (0 = dalla sorgente) | 0 ... 10000 ms | 0 | sì |
| `imp_coda_ms` | Coda impulso | 1 ... 20000 ms | 30 | sì |
| `imp_intensita` | Intensità impulso | 0 ... 1  | 1 | sì |
| `imp_accento` | Accenti della sorgente | 0 ... 1  | 0 | sì |
| `larghezza` | Spazio | 0 ... 1  | 1 | sì |
| `mono` | Controllo mono | 0 / 1 | 0 | sì |
| `livello_db` | Livello | -60 ... 12 dB | 0 | sì |
| `originale_db` | Originale nel mix (-60 = spento) | -60 ... 12 dB | -60 | sì |
| `lfo1_forma` | Forma LFO 1 | 0 seno, 1 triangolo, 2 rampa su, 3 rampa giù, 4 casuale smussato, 5 campiona e tieni | 0 | sì |
| `lfo1_hz` | Frequenza LFO 1 | 0.01 ... 20 Hz | 0.25 | sì |
| `lfo1_sync` | Sincronizza LFO 1 | 0 / 1 | 0 | sì |
| `lfo1_divisione` | Divisione LFO 1 | 0 8/1, 1 4/1, 2 2/1, 3 1/1, 4 1/2, 5 1/4, 6 1/8, 7 1/16, 8 1/4T, 9 1/8T | 3 | sì |
| `lfo2_forma` | Forma LFO 2 | 0 seno, 1 triangolo, 2 rampa su, 3 rampa giù, 4 casuale smussato, 5 campiona e tieni | 0 | sì |
| `lfo2_hz` | Frequenza LFO 2 | 0.01 ... 20 Hz | 0.25 | sì |
| `lfo2_sync` | Sincronizza LFO 2 | 0 / 1 | 0 | sì |
| `lfo2_divisione` | Divisione LFO 2 | 0 8/1, 1 4/1, 2 2/1, 3 1/1, 4 1/2, 5 1/4, 6 1/8, 7 1/16, 8 1/4T, 9 1/8T | 3 | sì |
| `m1_sorgente` | Sorgente mod 1 | 0 nessuna, 1 LFO 1, 2 LFO 2, 3 velocity, 4 pressione, 5 slide (CC74), 6 ruota (CC1), 7 inviluppo | 0 | sì |
| `m1_destinazione` | Destinazione mod 1 | 0 posizione, 1 velocità, 2 altezza, 3 densità, 4 equilibrio spettrale, 5 rumore, 6 dispersione, 7 spazio, 8 livello | 0 | sì |
| `m1_quantita` | Quantità mod 1 | -1 ... 1  | 0 | sì |
| `m2_sorgente` | Sorgente mod 2 | 0 nessuna, 1 LFO 1, 2 LFO 2, 3 velocity, 4 pressione, 5 slide (CC74), 6 ruota (CC1), 7 inviluppo | 0 | sì |
| `m2_destinazione` | Destinazione mod 2 | 0 posizione, 1 velocità, 2 altezza, 3 densità, 4 equilibrio spettrale, 5 rumore, 6 dispersione, 7 spazio, 8 livello | 0 | sì |
| `m2_quantita` | Quantità mod 2 | -1 ... 1  | 0 | sì |
| `m3_sorgente` | Sorgente mod 3 | 0 nessuna, 1 LFO 1, 2 LFO 2, 3 velocity, 4 pressione, 5 slide (CC74), 6 ruota (CC1), 7 inviluppo | 0 | sì |
| `m3_destinazione` | Destinazione mod 3 | 0 posizione, 1 velocità, 2 altezza, 3 densità, 4 equilibrio spettrale, 5 rumore, 6 dispersione, 7 spazio, 8 livello | 0 | sì |
| `m3_quantita` | Quantità mod 3 | -1 ... 1  | 0 | sì |
| `m4_sorgente` | Sorgente mod 4 | 0 nessuna, 1 LFO 1, 2 LFO 2, 3 velocity, 4 pressione, 5 slide (CC74), 6 ruota (CC1), 7 inviluppo | 0 | sì |
| `m4_destinazione` | Destinazione mod 4 | 0 posizione, 1 velocità, 2 altezza, 3 densità, 4 equilibrio spettrale, 5 rumore, 6 dispersione, 7 spazio, 8 livello | 0 | sì |
| `m4_quantita` | Quantità mod 4 | -1 ... 1  | 0 | sì |
| `voci` | Voci | 1 ... 16  | 8 | no |
| `capacita` | Oscillatori per lettura | 8 ... 1024  | 256 | no |
