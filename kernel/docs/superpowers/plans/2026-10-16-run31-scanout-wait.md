# RUN31 — liberare le superfici durante l'attesa DMA

> Esecuzione inline con executing-plans; TDD su funzioni reali, revisione indipendente unica finale.

**Goal:** rimuovere il blocco globale delle operazioni IOSurface durante un'attesa DMA che non legge più la superficie sorgente, preservando fence, backing e ordinamento.
**Architecture:** un lock separato serializza l'intero present. Un riferimento temporaneo protegge la superficie offscreen. Una nuova API PE privata sincrona notifica il consumo della sorgente solo dopo copia/conversione completa e kick DMA riuscito; il callback libera primaryLock, che viene ripreso per pubblicare risultato e ritirare backing. La vecchia API resta wrapper senza callback. Un flag protetto impedisce che wait_owned riconosca come completato il present ancora in volo.
**Tech Stack:** XNU ARM, IOKit, MDP31 PPP/DMA, C/C++ ASan/UBSan e mutex pthread nei test host, QEMU/MAGLDR.
**Spec:** docs/CONTINUAZIONE-CLAUDE-CODE.md, cinque bug utente e autorizzazione a proseguire autonomamente. Checkpoint e614783; RUN30 congelata.

## Vincoli globali
Nessun cambiamento GPU/freedreno, caricatore, firme/protezioni, permessi TCC o stato modem. Non cancellare o espellere, non sovrascrivere RUN30 pubblica. Niente callback asincrono con contesto stack, niente completamenti finti, timeout o soglie più permissive. Nessuna allocazione aggiuntiva per frame. Nuova build completa solo dopo test e QEMU; beneficio fisico da confermare.

## Evidenza e limiti
IOS7LeoDisplay.cpp tiene primaryLock per tutto ios7leo_display_present, mentre describeOffscreen/release/unlock vogliono lo stesso lock. Il backend ha già copiato tutti i pixel in buffer posseduti prima di kick/poll DMA. Il log fisico RUN28W dà DMAwait medio7.733ms e massimo269ms; non dimostra che questo sia l'unico motivo degli scatti.

## Review Focus
- Rilascio client durante DMA: il backing e l'identità del target restano validi.
- Secondo present concorrente: nessun accesso parallelo allo staging/output PPP.
- Errore prima del callback o timeout dopo: lock e riferimenti rilasciati una volta sola, nessuna fence di successo.
- Fatal painter e configurazione DMA: invariati guard IRQ, realDONE e quarantine.
- Fallback CPU/PPP disabilitato: callback solo dopo tutti i pixel copiati, mai durante accesso alla sorgente.

## Task 1 — backend sincrono con notifica di consumo
Files: due IOS7LeoDisplayBackend.h (PE/IOKit) identici; pe_qsd8250_leo.c; nuovo test_scanout_source_release.py.
API: ios7leo_display_present_with_source_release(stessi7argomenti, void(*source_consumed)(void*), void*cookie). Return/fence restano originali. La vecchia funzione richiama nuova con0,0.
- [x] RED eseguendo il metodo reale: a kick/poll sorgente già interamente copiata ma callback assente nella vecchia API.
- [x] GREEN callback sincrono esattamente una volta dopo copia e kick, prima del poll; success/fail/noDONE/fallback/argomento errato. Free/poison della sorgente nel callback non causa accessi successivi (ASan); nessun falso completion.
- [x] Test esistenti backend e header duplicati identici.

## Task 2 — lease e lock del servizio
Files: IOS7LeoDisplay.cpp; nuovo test_scanout_lease.py.
- [x] RED su vero present_owned: mutex primary ancora occupato durante attesa controllata.
- [x] GREEN presentationLock serializza; ref temporaneo offscreen resiste a release concorrente, callback libera primary solo dopo copia, finish riacquisisce e pubblica solo successo vero.
- [x] Errori prima/dopo callback, target rilasciato, overflow ref, primary path, target inesistente, vecchio active ritirato correttamente, wait non riconosce in-flight.
- [x] Suite interessata, revisione finale e fix eventuali RED/GREEN, commit.

## Task 3 — build e consegna
- [ ] ARM RELEASE con allowlist O2 invariata; MAGLDR60 e kernel incorporato uguale agli oggetti.
- [ ] QEMU nuovo probe83: lock/Home, Spotlight/pagine, Power nero/wake/touch; nessuna dichiarazione di fluidità hardware risolta.
- [ ] Build completa separata, provenienza e test, handoff/diario aggiornati; backup/UUID/hashes se scheda presente. Nessun upload automatico.
