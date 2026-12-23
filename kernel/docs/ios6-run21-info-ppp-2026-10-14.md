# Run21 — Info e MDP31 PPP, 14 ottobre 2026

La pagina originale Impostazioni > Generali > Info si apre nell'emulatore con la correzione di configd; scorrimento, ritorno e riapertura sono stati verificati. Il motore MDP31 PPP converte il frame finale BGRA/RGBA in RGB565 e lo porta da 320×480 a 480×800. La nuova build non è ancora stata provata sul telefono: fluidità, filtro FIR, cache e clock reali richiedono la prova hardware.

## Conservazione

Baseline prima delle modifiche: commit `275ddc987cbe1987a8ab735fdb11028db453092e`. Lavoro sul ramo `ios6-run21-about-ppp`.

Copie della build completa run20 e del suo aggiornamento: `/home/builder/Desktop/HD2 - BUILD CONSERVATE - run20`, file di sola lettura. Originali e precedenti consegne conservati. Nessun caricamento online, nessuna espulsione della scheda.

## Causa e correzione di Info

Riproduzione originale: probe48 raggiunge Generali ma resta sulla riga About evidenziata, con Preferences vivo. La lettura passiva del thread principale identifica `SCNetworkInterfaceCopyAll → SCDynamicStoreNotifyWait`, in attesa di `Plugin:InterfaceNamer`. La risposta MobileInstallation è presente: non è quella l'attesa bloccante.

Il configd originale ha completato l'avvio di InterfaceNamer: notifiche e timer esistono, mentre il collegamento a IONetworkStack è nullo. Il dizionario privato contiene i veri `*START*`, `*QUIET*` e `*TIMEOUT*`; QUIET è registrato 0,003387 s dopo START e TIMEOUT 300,004578 s dopo START. Probe54 registra anche «InterfaceNamer: No network stack object». Il ramo senza stack torna senza pubblicare il dizionario: la pagina resta in attesa nonostante l'esito esista già.

Patch binaria misurata sul configd originale 499.5: una chiamata di quattro byte nel solo ramo senza IONetworkStack passa dalla stampa dell'errore alla funzione nativa `updateStore()`. Pubblica lo stesso dizionario e i suoi veri timestamp; non crea interfacce, MAC, numeri seriali o esiti fittizi. La pagina continua a mostrare N/A o campi vuoti quando il dato hardware manca.

- Offset file `0xe30c`, indirizzo nativo `0xf30c`: `15f042ec → 01f036f8`.
- Target nativo `updateStore = 0x1037c`; legge `S_state = 0x28568` e usa SCDynamicStoreSetValue.
- Ritorno Thumb, stack e registri verificati indipendentemente.
- Cambia anche il solo digest SHA1 della pagina di codice 14: 24 byte complessivi previsti nella ROOTFS.
- Firma ad hoc già presente: CodeDirectory 0x20100, flags 2, SHA1. Requisiti, entitlement e CMS vuoto restano identici; nessuna firma Apple falsificata. `codesign --verify --strict` passa.
- Patcher vincolato allo SHA256 originale; rifiuta versioni diverse e riapplicazione. ROOTFS copiata in un file nuovo, fork HFS riletto e hash completo verificato.

Configd originale SHA256 `79ba13d65b96a0d884abccfdfec707c49ff34ad0f032851bca43a747d0ae0e0d`; nuovo `b4634745297637cbfcea81ad0cff37ae6ca7557ba902a68755ff38411a206c23`.

ROOTFS run20 `a04c292bf6da78c50075c68343b931555d6959b891359887069282ec3b837c0a`; run21 `f46e24a13d6f3a9ee204717ae39bb43caadf6da733ac6f34aaf8be48c43786eb`.

Dettagli e patcher: `tools/leo-rootfs/configd-state/`. Originale estratto ed evidenze passive conservati in `private-reference/analysis/ios6-run21-configd-20261014/` e `qemu-hd2-ls-20261013/probe48/` nella cartella superiore al repository. Il configd Apple pubblico 453.19 serve da riferimento storico; indirizzi e decisione derivano dal binario 499.5 effettivo e dalle letture passive.

## PPP e CPU

Registri e 128 coefficienti FIR confrontati con il Linux htcleo fissato al commit `52a4109`. PPP limitato alla conversione e allo scaling del frame finale. Disegno delle app e composizione restano software; non è un driver GPU Adreno.

Il driver usa due buffer fisicamente contigui separati, controlla indirizzi e lunghezze prima della DMA, pulisce la sorgente verso PoC e legge l'uscita senza cache. PPP non scrive nel framebuffer del pannello: il fatal painter conserva la proprietà del display. Copia delle righe e completamento DMA_P esistenti mantengono i controlli precedenti.

Un test colori BGRA e RGBA 16×16 deve riuscire prima dell'uso. Completamento PPP osservato sul vero bit 0, separato dal bit 14 di DMA_P. Timeout nominale 100 ms con attesa che cede la CPU; in caso di errore o completamento mancante i buffer restano riservati e il driver torna permanentemente alla CPU. Nessun reset o valore di clock globale ipotizzato. Il test 16×16 non certifica il filtro a pieno schermo sul telefono.

Modalità CPU migliorata: su 800 righe fisiche esegue 480 conversioni, copiando le altre 320 dalla riga precedente con lo stesso risultato pixel per pixel. BGRA, RGBA, stride con padding, limiti e canary verificati con ASan/UBSan. Un microbenchmark sul Mac indica meno tempo nel convertitore, ma le letture aggiuntive dal framebuffer senza cache possono cambiare il risultato sull'HD2. Nessun incremento di FPS dichiarato.

L'opzione di avvio `leo_ppp=0` disabilita PPP prima dell'allocazione. `XNU6/startup_CPU.txt` contiene l'opzione; usare una sua copia rinominata `startup.txt`, conservando il file normale per tornare al PPP. Il passaggio MAGLDR/ATAG_CMDLINE è verificato.

## Verifiche

Compilazione RELEASE conclusa con exit 0, log `build-release-20261014-194404.log`. Booter MAGLDR: 60 controlli riusciti, zero errori, kernel incorporato confrontato integralmente. Probe55 usa quel kernel e la ROOTFS run21, con BOOTLOG nuovo; probe56 usa gli stessi file e cambia solo l'opzione CPU.

Suite finali: 60 test riusciti — 26 diagnostica/driver, 14 audit/firme, 9 backboardd, 5 installer run20, 1 patch configd, 5 installer run21. Log `build-logs/run21-final-tests-20261014.log`. Revisione indipendente PPP/CPU e patch configd conclusa senza blocker.

Probe55: lockscreen, sblocco touch, sfondo, Home, Impostazioni e Generali; Info apre, scorre, torna e riapre. Nessuna modifica ai pixel o alla memoria guest per ottenere le schermate. Tasti inviati attraverso matrice/GPIO emulati e touch attraverso il sensore emulato. Probe55 verifica anche Home, doppio Home, Power con schermo nero/risveglio e retroilluminazione 0/512. Probe56 conferma lockscreen, sblocco, Home, Impostazioni e Info con lo stesso kernel/ROOTFS e PPP disabilitato. Probe53 aveva già verificato Home, doppio Home e Power nella modalità CPU.

Le tracce temporanee Preferences/configd usate per la diagnosi sono conservate separatamente ed escluse dal kernel di consegna. Le prove con log ereditato di probe49 sono escluse dalla verifica funzionale; le prove finali usano log nuovi.

## Consegna e prova sul telefono

Cartella di consegna: `/home/builder/Desktop/HD2 - RUN21 - INFO E PPP`. Build completa con `ios6`, `IOS7`, `XNU6`, archivio completo e aggiornamento leggero. `ios6` deve essere minuscolo. MAGLDR: Services > BootSettings > AD SD Dir = XNU6, poi Boot AD SD.

Lo ZIP leggero è stato estratto ed eseguito sulla ROOTFS run20 reale: ROOTFS generata e tutti i file di boot coincidono con la build completa; hash originale invariato.

L'aggiornamento leggero prepara sul computer una nuova build dalla ROOTFS run20 verificata; non si avvia direttamente sul telefono e non sovrascrive la copia originale. Non basta sostituire il kernel: serve anche la nuova ROOTFS per Info.

Prova essenziale: Info deve aprirsi, scorrere e riaprire; Home deve tornare alla Home, doppio Home aprire il multitasking, Power spegnere/riaccendere lo schermo. Confrontare poi le stesse animazioni con startup normale e modalità CPU, annotando eventuali colori errati, artefatti o peggioramenti. Per ripristinare tutto, usare le tre cartelle della run20 conservata. Nessuna nuova prova hardware è ancora disponibile.

## Ricevuta della consegna

Commit di implementazione `4a7c55987bda8ab2fa4c010ea7b6531438604e8f`. Archivio completo 652.505.216 byte, SHA256 `6f08f27ea40255132f2c43ae3e338168a172fb7333e1c2723f2ac0f1a6b574b8`; ZIP leggero 2.740.144 byte, SHA256 `982af06492eb047564f84a6e522295411e8d2adac343c21270937ccffe120f9c`. Tutti i file di contenuto dell’archivio sono stati confrontati dopo decompressione; metadati AppleDouble standard del Mac riconosciuti e verificati separatamente. ZIP estratto ed eseguito sulla ROOTFS reale, risultato identico alla build completa. Le copie protette run20 sono immutate e di sola lettura. Ricevuta completa sul Desktop: `VERIFICA-CONSEGNA.json`. Ramo e workspace conservati; nessun push, upload o rimozione.
