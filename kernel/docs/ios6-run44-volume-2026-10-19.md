# RUN44: tasti volume — percorso fisico e limite audio

Esito: nessun difetto dimostrato nella mappatura GPIO o nel pacchetto HID; nessuna modifica di produzione applicata. I nuovi test verificano il percorso esistente di entrambi i tasti separatamente. Questo non dimostra che il telefono abbia ricevuto una pressione né che l'HUD funzioni.

Il riferimento Linux conservato `private-reference/analysis/ios6-run20-hardware-20261014/linux-reference/arch/arm/mach-msm/board-htcleo-keypad.c` assegna VolumeUp a (colonna0,riga0), VolumeDown a (0,1). `IOS6LeoButtons.h` usa GPIO33/32/31 e ingressi42/41/40, trasforma quelle posizioni nei bit4/8 della maschera, con settle40µs e debounce5ms. `IOS6LeoButtonWire.h` produce Consumer page12 usage0xe9/0xea, down/up, corpo40B/header16B, options0. `IOS7LeoHIDTouch.cpp` pubblica entrambe le usage e mantiene gli eventi nella FIFO nativa indipendente.

Nel log fisico `private-reference/analysis/ios6-run43-phone-20261019T130128Z/IOS7-BOOTLOG8.BIN.txt`, riga1207, il servizio è aperto/ready; riga2816 registra Power0x30 e righe2819–2820 il passaggio backboardd→SpringBoard. I campioni disponibili non contengono una pressione volume. Riga3334 annuncia stop console ordinaria a record1792; ci sono più boot e la quota finale è2047. L'assenza di Volume nel log quindi non prova un errore del GPIO.

## Percorso nativo verificato offline

Evidenze e script riproducibile: `private-reference/analysis/ios6-run44-volume-20261019/`. REA non è disponibile in questa sessione (nessun tool, CLI o registrazione); le disassembly sono evidenza statica del parser locale e Capstone, non Evidence REA né esecuzione osservata.

Il confronto autentica la consegna `Build e consegne/HD2 - RUN43 - BATTERIA E WIFI - CANDIDATA/BUILD COMPLETA/ios6/ROOTFS.HFS` SHA256 `617fc1dbb570b5d1f79869f101a40196b882bed40a8e066855cd57d215dbbfe2`. SpringBoard SHA256 `33f201d19a81114c5de5a10435482588058cfff8c082b997f64a5008f266b7e6`; cache SHA256 `d2e9fae6b4d1db4f0df31a55f31aa1c550a502ea70792b2496b255429bc4a8ae`. `DELIVERY-IDENTITY.json` verifica anche l'assenza del plist mediaserverd attivo e la presenza della copia disabilitata. I segmenti Celestial esaminati sono identici alla cache originale (`CELESTIAL-DELIVERY-COMPARISON.json`). Indirizzi seguenti canonici, senza ASLR:

- SpringBoard `volumeChanged:`0xe148 → SBUIController `handleVolumeEvent:`0x18614 → VolumeControl `handleVolumeEvent:`0x63b9c: selezione degli eventi volume e increase/decrease.
- VolumeControl `_changeVolumeBy:`0x636b0 usa AVSystemController per categoria e capacità della route; il ramo senza route né mute esce a0x63846. L'operazione di cambio può anch'essa fallire e uscire allo stesso punto.
- Celestial AVSystemController `changeActiveCategoryVolumeBy:fallbackCategory:resultVolume:affectedCategory:`0x33d5390c chiama `FigShared_VolumeOperationForCurrentCategory`, e converte lo status0 in vero. Non presenta direttamente l'HUD.
- MediaToolbox `FigShared_VolumeOperationForCurrentCategory`0x321fe934 sceglie il percorso tramite il bit0x20 della topologia; il ramo alternativo può restituire default nativi senza generare alcun nuovo feedback visivo. Questo dettaglio impedisce di equiparare status0 a volume hardware realmente applicato.
- VolumeControl registra `AVSystemController_EffectiveVolumeDidChangeNotification` a0x63e18. `_effectiveVolumeChanged:`0x641bc legge categoria/volume/motivo, controlla la visibilità, poi richiede `_presentVolumeHUDWithMode:volume:`0x645c8. La ricezione di un pacchetto HID da sola non forza questa notifica/HUD.

Il backend audio reale è assente e mediaserverd resta disabilitato dopo la regressione documentata RUN37. Il percorso sopra spiega perché non si può promettere l'HUD cambiando soltanto i tasti. Non stabilisce il punto esatto di arresto durante una pressione sul telefono: manca quella cattura fisica. Non sono stati riattivati daemon, falsificati volume/completamenti o inventato un HUD. Nessuna scrittura SD, upload, avvio/modifica di guest o build kernel.

## Verifica

Nuovo `tools/leo-rootfs/abort-diag/test_volume_pipeline.py`: esegue i veri header di produzione per ogni posizione volume, verifica debounce down/up, nessun repeat durante hold, ordinamento FIFO, usage/timestamp/options/ABI e filtro copyEvent. È una caratterizzazione che passa sul codice esistente, non un test RED/GREEN di una correzione inesistente. `python3 -m unittest discover -s tools/leo-rootfs/abort-diag -p 'test_volume_pipeline.py' -v`:1/1 PASS; test esistente `test_buttons.py`:1/1 PASS. Entrambi compilano con AddressSanitizer e UndefinedBehaviorSanitizer. Nessuna modifica di produzione giustifica build o suite estese.
