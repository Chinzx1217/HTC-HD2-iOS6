# RUN28 — difetti hardware e riproduzione dello sfondo

> Esecuzione coordinata con subagent-driven-development; TDD su ogni modifica funzionale e revisione indipendente prima della consegna.

**Obiettivo:** correggere le cause dimostrate dei difetti segnalati e consegnare una build completa testabile; ottenere osservazioni mancanti per risveglio e rifiuti grafici senza fingere una correzione.
**Architettura:** partire dalla RUN23P effettivamente avviata (b9db303 / kernel5373fe), nuovo ramo isolato ios6-run28-fixes, checkpointc8c1f92. Repro QEMU76 stock; diagnostiche RAM con persistenza finita; patch minima del percorso Wallpaper solo dopo errore riprodotto e identificato.
**Tecnologie:** XNU ARMv7, IOKit, iOS6 originale, HFS COW, QEMU HD2/MAGLDR; host C/C++ sanitizzati e unittest.
**Spec:** segnalazione utente16ottobre2026: Spotlight a scatti, stutterHome, Searching, touch perso dopo blocco, cambio sfondo crash, Wi-Fi non riconosciuto. Log acquisito in private-reference/analysis/ios6-run28-hardware-20261016-000855.

## Vincoli
Nessun upload, cancellazione originali o espulsione della scheda. Build complete; copie dei precedenti prima di scritture. Nessun lavoro GPU/freedreno o caricatore, clock SD/CPU invariati, protezioni e firme intatte. Non riapplicare la vecchia ottimizzazione diagnosticaVM della RUN27 fallita: causa del fallimento non provata. Searching riguarda il modem non implementato; non falsificare rete o servizi. Nel primo log mancava XNU6W; la seconda acquisizione 002631 contiene il suo avvio e il rifiuto sicuro del bridge OCP830.

## Evidenza iniziale
Un avvio,1861record. Nessun crash Preferences nel testo disponibile; quota console raggiunta prima delle prove tardive. Touch osservato solo fino a204s; off/on a737/757s. Backend2590frame diretti, alcuni rifiuti prima delbackend; primi16eventi grafici esauriti da successi. Nuove misure devono sopravvivere alla quota e non variare polling/rendering.

## Task1 — risveglio
- [x] Primo RED logger/transporte reale: evento0/1 oltre737s, follow-up2s, quota indipendente12 coppie, erroreappend nonconsuma.
- [x] Snapshot interno v3, risultato/diag/status e operazioni aux; HID224B invariato.
- [x] GREEN, suite e revisione. Nessun reset/rilascioqueue non giustificato.

## Task2 — rifiuti grafici
- [x] RED verohelper:16successi,19rifiuti=>8conservati,11persi; sequenze/ripetizioni/commit errato/saturazione.
- [x] Store RAM indipendente con metadata actualmethod e peek/commit dopoappend.
- [x] Integrare logger dopo Task1, prova vera persistenza postquota e payload436B.
- [x] GREEN, suite e revisione; nessuna modifica di comportamento grafico senza causa.

## Task3 — sfondo
- [x] Riprodurre Settings > Brightness & Wallpaper > scelta sfondo in QEMU76, raccogliere eccezione e dipendenza mancante.
- [x] Confrontare binari, servizi e filesystem originali. AssetPNG presenti, bundleWallpaper nelcache originale.
- [ ] Se causa provata, test RED/patch minima reversibile/GREEN; altrimenti dichiarare esattamente dati mancanti, niente patch inventata.
- [ ] Provare anche blocco/risveglio e input nativo nell’emulatore.

## Task4 — consegna
- [x] Test completi e revisione finale, buildRELEASE,60controlliMAGLDR.
- [x] Boot nuova immagine, verifica lock/Home/Settings e cambi realmente testati, chiusuraemulatore ordinata.
- [x] Due build complete ove opportuno (normale eWiFi diagnostica), manifesthash e backupSD, rileggerescritte, scheda lasciata montata.
- [x] Rendiconto separa risolto/riprodotto/nonprovato/nonimplementato. Prova fisica finale resta all’utente.

## Verifica integrazione
89 test unittest e fixture C/C++ passano (46 abort-diag,43 altre suite), inclusi ASan/UBSan. Corretto il solo confine di estrazione di due vecchi test dopo aggiunta di nuovi metodi. Kernel e input/rendering invariati salvo osservazione RAM finita e relativa persistenza.

## Consegna e limiti finali
Build complete normaliP62130956 eWa9ebd891, entrambeRELEASE/MAGLDR60/QEMUlock+Home ehashSD verificati. Pacchetto Build e consegne/HD2 - RUN28 - TOUCH E WIFI. Scatti e touch al risveglio non ancora corretti: necessarie osservazioni dal telefono. Crash sfondo riprodotto eprima causaPhotoaccessdenied provata; soloabilitarestocktccd fallisceperPolicy not found in sandbox_init. Candidate ROOTFSesclusa; nessun bypass. Foto/screenshotnonrisolti. La correzione della dipendenza nativa resta lavoro futuro distinto dalla diagnostica di questa consegna.
