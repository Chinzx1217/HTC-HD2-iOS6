# RUN39 — Foto, spazio e salvataggi persistenti

17 ottobre 2026. Studio con esperimento controllato: **Foto non è ancora corretta**. Nessuna nuova build di produzione. RUN38 e microSD fisica conservate senza modifiche da questo studio.

## Risposta alla richiesta

Abbiamo verificato davvero l’ipotesi dello spazio: una seconda scheda virtuale da **32 GiB**, contenente un ROOTFS realmente ingrandito a **3 GiB**, riproduce la stessa prima eccezione dell’app Foto originale. Aumentare lo spazio non elimina il blocco attuale. Questo risultato non esclude esigenze di spazio o errori del database che potrebbero apparire dopo il ripristino dell’autorizzazione.

La capacità della scheda, la dimensione del filesystem HFS e l’area temporanea delle scritture sono tre cose diverse. Cambiare scheda senza ridimensionare il filesystem non aumenta lo spazio visto da iOS; ridimensionare HFS non rende persistenti le scritture.

## Esperimento A/B eseguito

| Grandezza | QEMU 147: riferimento RUN38 | QEMU 148: spazio ampliato |
|---|---:|---:|
| Scheda virtuale | 4 GiB | 32 GiB |
| ROOTFS/HFS reale | 1.6602 GiB | 3 GiB |
| Spazio HFS libero prima dell’avvio | 146.414 MiB | 1518.383 MiB |
| Spazio HFS libero dopo il tentativo Foto | 136.281 MiB | 1508.258 MiB |
| Pagine usate nell’overlay RAM | 1647 / 7315 | 1660 / 7315 |
| Eccezione originale | NSObjectInaccessibleException | NSObjectInaccessibleException |
| Chiamante nativo, senza slide ASLR | 0x3630d65c | 0x3630d65c |

In entrambi i casi il motivo letto nell’oggetto eccezione originale è:

> This application is not allowed to access Photo data.

Il punto è `-[PLPhotoLibrary initWithTransientContext:]`, prima del normale utilizzo della libreria. I contatori dell’overlay sono contemporanei al tentativo: non bastano da soli a dimostrare ogni successiva scrittura corretta, ma l’eccezione osservata è identica con oltre dieci volte lo spazio libero.

Il clone HFS è stato ridimensionato offline, non modificando soltanto il numero di blocchi annunciato. `fsck_hfs` ha controllato catalogo, extents, bitmap e informazioni del volume, con esito 0 e volume OK, tramite un dispositivo virtuale di sola lettura poi scollegato. La scheda FAT32 virtuale ha MBR e filesystem effettivi, cluster da 32 KiB; il guest ha riconosciuto 67108864 settori e ROOTFS da 3221225472 byte. Non è una simulazione del solo contatore di spazio libero.

Stessi kernel e applicativi nei due casi: hash dei data fork di MobileSlideShow, assetsd, tccd, SpringBoard, backboardd e dyld shared cache identici. Nessuna patch per concedere accesso, nessun cambio di servizi o istruzioni applicative fra A e B. Il breakpoint all’eccezione non modifica il codice. Le due VM sono state fermate dopo la raccolta. Queste sono prove in emulatore, non prove sull’HTC.

Evidenza sintetica versionata: [risultato](research/run39/storage-ab-result.json), [input e hash dei sei componenti](research/run39/storage-ab-inputs.json), [eccezione 147](research/run39/photos-case-147.json), [eccezione 148](research/run39/photos-case-148.json).

Evidenza completa locale, inclusi immagini e log: `private-reference/analysis/ios6-run39-storage-20261017/`. File principali: RESULT.json, UNCHANGED-CODE-AND-GEOMETRY.json, FSCK-LARGE-DEVICE.log, RUNTIME147.log, RUNTIME148.log, ROOTFS.large.HFS, virtual-sd32gb.img. Sono copie sperimentali private: non consegnarle come una correzione.

## Causa e percorso per Foto autentico

L’app originale ha già l’entitlement Photos richiesto. Il problema non si risolve aggiungendo quella chiave. Il percorso nativo richiede le letture dei metadati autenticati attraverso Security/SecTask, la decisione TCC e l’emissione/consumo di vere estensioni Sandbox. L’infrastruttura attualmente manca; anche assetsd e la creazione del database sono passaggi da ripristinare e verificare dopo questo primo blocco.

Lo studio dei binari ha trovato una strada più circoscritta rispetto al trapianto completo AMFI: Sandbox e AppleMatch originali con un provider locale di credenziali/metadati, sei funzioni e un vero servizio/metaclass, più l’interfaccia di sola lettura richiesta da SecTask. È una proposta tecnica fondata su contratti disassemblati, **non un componente già implementato o validato**. Il trapianto AMFI completo aggiungerebbe anche una dipendenza effettiva dal provider crittografico Samsung PKE.

Il provider locale dovrà derivare le risposte esclusivamente da manifest approvati dei binari originali, verificare integrità del codice e mantenere correttamente le credenziali durante exec/fork/exit. Non dovrà dichiararsi validatore generale di firme Apple, restituire grant costanti, inventare token Sandbox o attribuire al processo chiamante i privilegi del processo richiesto. Restano da verificare il produttore dell’identificatore di firma, le ABI e tutti gli hook necessari. Un percorso attuale `cs_allow_invalid` può rilassare CS_HARD: le future credenziali autenticate dovranno rifiutare quella transizione; controllare solo il CDhash non basta.

Sequenza successiva: provider isolato con test di rifiuto e lifetime; verifica ABI e hook Sandbox/AppleMatch; emissione/consumo e revoca reali delle estensioni; tccd e assetsd originali; infine apertura Foto, database, importazione/lettura/eliminazione e condizioni di spazio esaurito. Non riattivare indiscriminatamente servizi per far sparire l’errore. Contratti, indirizzi e limiti: [studio completo](research/run39/photos-authorization-contracts.md).

## Perché oggi i cambiamenti non durano

Il ROOTFS sulla scheda resta in sola lettura. Le scritture normali vengono sovrapposte in RAM: nella configurazione osservata, al massimo 7315 pagine da 4096 byte, circa 28.57 MiB di payload. Anche metadati e modifiche a file esistenti consumano questa capacità; eliminare un file non restituisce pagine all’overlay. Al riavvio l’overlay scompare.

Una scheda da 32 GB non rimuove questo limite e non rende durevoli preferenze, sfondi o libreria. Inoltre un singolo file su FAT32 resta inferiore a 4 GiB: non possiamo trasformare semplicemente ROOTFS.HFS in un file da 32 GB.

Come chiesto dall’utente, **la persistenza viene progettata ora e implementata dopo la stabilizzazione dei problemi funzionali**. Proposta iniziale: overlay persistente separato, preallocato, legato all’hash della base immutabile, con controllo di proprietà degli extents, commit/checksum, recupero dopo scritture interrotte e possibilità esplicita di avviare la base senza cancellare dati. Per dati utente più grandi è da valutare successivamente un volume journaled dedicato a `/private/var`.

Non basta scrivere la RAM sulla scheda allo spegnimento. Occorre recuperare correttamente anche dopo reset, rendere visibili gli errori di sincronizzazione e verificare i limiti della scheda reale. Lo studio ha rilevato anche un ramo HFS non journaled che ignora il risultato di DKIOCSYNCHRONIZECACHE durante F_FULLFSYNC: va corretto e testato quando si implementerà la persistenza. Un log atomico a blocchi non rende automaticamente atomiche le operazioni multiple del filesystem HFS non journaled.

Prove di accettazione future: preferenze, sfondo, foto e database identici dopo avvio a freddo; fsync/F_FULLFSYNC ed errori reali propagati; pieno controllato; recupero da scritture interrotte; hash della base e dei file estranei invariati; procedura di ripristino senza eliminazione silenziosa dei dati. Nessuna di queste prove è dichiarata completata. [Architettura e piano dettagliati](research/run39/persistence-architecture.md).

## Checkpoint e consegna

Ramo di studio: `codex-run39-photos-storage-study`, checkpoint iniziale `02eab2e` da RUN38 `34d649c`. Questa fase aggiunge solo documentazione ed evidenza JSON, non codice di produzione. I file __pycache__ preesistenti non vengono rimossi o inclusi.

RUN38 conservata in `Build e consegne/HD2 - RUN38 - SFONDI E REATTIVITA/`. ROOTFS originale SHA256 `9f9a150d33ce9dd824ff5df920d1b4fdad6f2e4a43c81f2df97987b9c58a4e77`; kernel `66fe47c29671497a0f6a19c0ab258498d3793ef450ee8ed2cd9fd41a68857ce6`. La build sulla microSD non è stata sostituita; nessun upload o espulsione.
