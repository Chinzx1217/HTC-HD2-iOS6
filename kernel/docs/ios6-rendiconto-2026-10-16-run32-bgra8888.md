# RUN32 — framebuffer BGRA8888, 16 ottobre2026

L'utente ha sospeso la consegna RUN31 e richiesto immediatamente uno switching del framebuffer sul nuovo ramo ios6-run32-bgra8888. Checkpoint prima delle modifiche caf7123; implementazione a55ede5e, riserva prima della pubblicazione e osservatoreRGB c10c346d, validazione IOPL completa2726004f. RUN30 e RUN31 conservate; niente upload.

## Implementazione

XNU valida il contratto originale del loader (128byte,480x800RGB565), mappa l'intero framebuffer SMI da1536000byte, ferma LCDC e imposta configurazione051021bf, stride1920, indirizzo originale e8bit per canale; riaccende LCDC dopo readback. Sequenza derivata dal ReconfigFb(32) HtcLeoPkg. Il limite superiore03b00000 e controllato includendo l'intera dimensione. Ripristino del tuple precedente su readback fallito; nessuna riconfigurazione se lo stop non riesce. Console e fatal painter usano32bit dopo lo switch; i primi checkpoint16bit del loader restano compatibili. Non c'e conversione dei frame iOS versoRGB565 nel kernel.

Canvas iOS invariato320x480BGRA, uscita480x800BGRA. PPP conserva8bit per canale, dstcfg327ff/pack03020001 e due output1536000 ciascuno, sorgente614400. Memoria di boot dedicata/retained anche dopo timeout, cache sorgente pulita, reale DONE, serializzazione e lease superfici mantenuti. CPU fallback32bit con scaling intero e riuso righe. Nessuna allocazione perframe. Nessun lavoro GPU/freedreno, radio/Wi-Fi, charging, firme o TCC.

## Causa del problema PPP scoperto nei test

Prove84/85 raggiungevano la UI32bit ma usavano CPU. La riserva anticipata NON risolveva: frammentazione non dimostrata. Probe86: getPhysicalSegment per buffer1536000 restituiva pa210a9000, length1048576. Il descrittore termina il segmento al confine IOPL pur con memoria fisicamente contigua. Il vecchio criterio primo_segmento>=intero_buffer era errato per questa dimensione. Fixlocale: scorrere tutta la catena, verificando pa=base+offset, lunghezze positive entro rimanente e limite di iterazioni; buchi/zero/overrun restano respinti. Nessuna modifica all'allocatoreVM/IOKit globale.

## Verifiche effettive

Suite54test passati (run32-all-tests.log), ASan/UBSan e funzioni produzione estratte; RED/GREEN su perdita dei bit colore, switching assente, stopLCDC fallito, uscitaPPP32, segmentazioneIOPL e pixel nero con alpha. Il precedente osservatore contava alpha comeRGB: ora maschera00ffffff. Test limitiSMI con indirizzo ereditato coerente03989000 (sicuro)/03989004 (oltre), ripristino dopo enablefallito, canary e colorediagnostico16/32. ARM RELEASE104530 exit0, stessa allowlistO2 gia usata. MAGLDR60/60; kernel incorporato uguale al compilato. ROOTFSf46 invariato.

Probe87: reale selftestPPP BGRA/RGBA fullchannel passato, completamentiPPP reali e LCDC cfg051021bf/stride1920. Frame DMA punta a scratch21220000 anziche framebufferSMI; memoria dump1536000 e proof JSON conservati. Lockscreen, Home e Impostazioni originali confermate visivamente. Power breve: microPcmd26/data00 e nero completo a167,3ms dal rilascio nel campionamentoQEMU; lockscreen al wake e sblocco touch fino aHome verificati visivamente. BOOTFRAME sample5:1259frame tuttiDIRECT, zeroCPU/copie. Spotlight accetta gesto e tastiera ma le catture includono transizioni intermedie e il ritorno e rimasto suSpotlight: nessuna dichiarazione di stutter risolto. Cambio alla seconda paginaHome (Stocks/Utilities) confermato visivamente. QEMU chiuso regolarmente exit0. Build completaRUN32 copiata e verificata sulla microSD UUID00000000-0000-0000-0000-000000000000: XNU6P/zImage6449824byte SHA256 ca576d409ee5b9bbe50e54b653dfaaa338814ed0bb1e59468a8fecce8e054286. ROOTFSf46 identico al bundle, letto integralmente questa sessione81,8s e rimasto invariato; log e vecchio kernel salvati in BACKUP MICROSD PRIMA DI RUN32. XNU6W rimasto identico. Scheda non espulsa. AvviareXNU6P; nessun aggiornamento leggero necessario.

Revisore indipendente a55ede5e: nessun altro blocco rendering; finding osservatore corretto conRED/GREEN. Prove successive su IOPL fatte sul driver reale e nuova compilazione. Nessuna modifica dell'emulatore per forzare risultato.

## Limiti e prova telefono

Nessuna nuova prova hardwareRUN32. Il traffico framebuffer e doppio rispetto16bit: rimuovere quantizzazione non prova un aumentoFPS. Confermare suHD2 colori rosso/blu, avvio, Powernero/wake/touch, Home/Impostazioni, scorrimento/Spotlight e touch dopo inattivita. Restano aperti crashsfondo/Foto/screenshot, touchautolock, Searching (modem assente), Wi-Fi e stutterresidui. I log e le copie precedenti non sono eliminati e la scheda non viene espulsa.
