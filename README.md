# Risintesi

Strumento di risintesi spettrale per Controtempo - Pianeti. Copre le "Funzioni essenziali del sistema" di [requisiti-risintesi.md](../notes/requisiti-risintesi.md).

*Documento in costruzione: installazione e uso arrivano con il plugin.*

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

## Checklist manuale in Live 12

*Arriva con il plugin.*
