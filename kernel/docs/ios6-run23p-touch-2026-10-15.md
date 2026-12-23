# RUN23P: variante parallela senza Wi-Fi

Base esattaRUN23 b870abc, checkout/branch separati. Il file MakeInc.leo-cpu è byte-identico all'originale: stessi5oggettiO2, soft-float e vectorizerdisabilitati. PPP, modelloHTCHD2, paginaInfo, tasti e ROOTFS non modificati. Non sono presenti i sorgenti/registrazione del driver diagnosticoWi-Fi della run24/26.

## Correzione concreta

Un NACK ricevuto soltanto sull'ultimo byte di una scrittura I2C veniva ignorato quando il bus risultava già inattivo. I test sul vero trasportoC hanno riprodotto il falso successo prima della correzione, separatamente per comando enabletouch e scritture ausiliarie. Ora i due completamenti verificano ERROR_MASK e conservano il risultato di errore. La NACK intenzionale alla fine di una lettura rimane ammessa. Non sono cambiati comandi, indirizzi, livelli, corrente/carica o whitelist.

Questa è una correzione di protocollo dimostrata nei test, non la prova che quel NACK abbia causato il touch assente sull'HTC. Nessun reset su ID55555555/idle55 o rilascio sintetico: il precedente log funzionante contiene gli stessi avvisi iniziali.

## Osservabilità e prestazioni

Il GPIO92 era già letto a ogni poll: ora vengono conservati livello e conteggi di lettureIRQ/fallback insieme ai contatori esistenti. Nessuna letturaMMIO o polling più veloce. Snapshot internoRAM versione2/144byte, mentre i pacchetti e la codaHID nativi restano identici. Il logger scrive recordIRQ separati e tre campioni finiti a5/30/120s anche quando non viene prodotto alcun contatto, indipendenti dalla quota console. Le pubblicazioni idle sono limitate a una ogni32poll.

Sono inclusi solo gli osservatori passivi dei primi errori launchd/launchctl per non perdere una nuova causa di bootstrap. Nessuna protezione disattivata, puntatore riparato a intuito, modifica ASLR/SDclock o algoritmo di rendering.

## Verifiche e uso

Baseline32test verdi. Suite finale84unittest e fixtureC SDCC/cache/COW verdi, con ASan/UBSan sulle nuove prove; buildRELEASE184253 exit0. Revisione indipendente: un Important sul caso touch semprefermo corretto RED→GREEN tramite vero metodo logger; nessun altro Critical/Important aperto. Suite BBD/configd inizialmente fallita per percorsi fixture mancanti nel worktree, risolta collegando le fixture originali e ripetendo i test, senza alterarle.

Avvio MAGLDR: cartella **XNU6P**. Consegna completa separata con ios6/ROOTFS.HFS, IOS7/BOOTLOG8.BIN e XNU6P/zImage. Prova fisica richiesta: swipe da lockscreen, tap Impostazioni, Home; conservare IOS7/BOOTLOG8.BIN prima di un altro boot. Nessun aumentoFPS dichiarato e touch hardware ancora da confermare.

## Esito della consegna

Build completa verificata e già installata sulla microSD, cartelle XNU6P(varianteRUN23 senzaWiFi), XNU6D(bootstrap), XNU6W(provaidentitàWiFi). Prova prima XNU6P. ROOTFS intera riletta ancora prima della consegna, SHA256 invariato; tutti i file scritti riletti e confrontati con le rispettive build. Backup originali/log in `HD2 - RUN26 - AVVIO E WIFI MAGLDR/SD PRIMA DELLA RUN26`. Scheda lasciata montata.

QEMU72 della variante parallela ha verificato lockscreen, swipe, tap120ms su Impostazioni e ritornoHome con tasto fisico; BOOTTOUCHIRQ registra correttamente IRQbasso durante il gesto e fallbackGPIOalto durante inattività. RecordK5/K6/K7 persistono anche senza contatti. QEMU70/71 della principale verificano lock/Home e gateMAGLDR default-off/folder-on. Tutti gli emulatori di questa prova chiusi ordinatamente, dischi e screenshot conservati.

Nessuna conferma del fix touch/crash sul telefono, nessuna connessioneWiFi dichiarata. Il prossimo log hardware è necessario.
