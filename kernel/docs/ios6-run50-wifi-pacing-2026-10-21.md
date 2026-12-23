# RUN50 — candidata Wi-Fi e pacing

Priorità utente: sospendere Edit, correggere Wi-Fi e stutter. Checkpoint7be51573; implementazione fbd4ebb8. Non dichiarare stutter fisici assenti senza nuova prova HTC.

## Correzioni reali

Wi-Fi6f66aa7c: sottoscrizione e gestione NDIS_LINK18 equivalente a LINK16 nel Linux htcleo originale. Conservati PSK, SSID, BSSID, epoch e disconnessioni. Suite127/127 ASan/UBSan rieseguita. Sul log HTC il firmware parte e arriva SUPP6 ma manca rawLINK: nessuna navigazione provata.

Pacingfbd4ebb8: il solo timer video Leo usa proper copyin con MACH_SEND_TIMEOUT,0. Quando il destinatario ha la coda piena salta un tick e riarma; non accumula notifiche oltre il normale limite della coda. SEND_ALWAYS per gli altri completamenti resta invariato. Il vecchio percorso poteva superare il limite normale fino al cap kernel, non crescere matematicamente senza limiti. Errori reali fermano il timer come prima; diritti SEND bilanciati; nessun fence DMA falsificato. Nessun intervento GPU/freedreno, frequenza CPU o caricatore.

## Verifiche

RED valido sul backlog della vera ipc_mqueue_send/callback, poi GREEN su consumo rallentato, ripresa, errori, cleanup e wire32/64. Due tentativi iniziali del fixture errati (tipi host, porta1 non allineata) conservati e non contati come RED valido. Suite display/Power/touch67/67. Revisione indipendente senza rilievi bloccanti; suggerimento copertura64bit integrato.

Build ARMv1 fallita per ordine delle definizioni C++, corretto in v2. Kernel finale784d625a953234083a1784406a906a4e58f02400f5395529c6cf645d481a0013; simboliee4fde06eaca3a9e32ed096d3f2422deb8202b9d800c1a0a7f9b0d5817425dc2;141binding/474relocazioni.

## Confezionamento locale

MAGLDR relink sul Mac con gli oggetti originali2a479fd scaricati in sola lettura dalla VM locale e libgccGCC13.2.1; linkerLLVMZig0.14.1 isolato nel progetto. Nessun kernel/sorgente inviato alla VM. DeviceTree/booter logica originali preservati; __payload_end corrisponde alla dimensione nuova. Nel linker omessa soltanto direttiva GNU obsoleta CONSTRUCTORS, senza input costruttori. ELF letto con nm/objdumpLLVM e unpackerAOSP originale:61pass,0fail. abootimg non disponibile sul Mac (informazione opzionale dichiarata). RuntimeADT è il fixture preservato della compilazione originale del booter; nessun nuovo harness runtimeDT eseguito.

zImage59e5c131b6d3dea2db80a9eb12e7a549ea4de7606edd4b022d32742ee0cf01fb,7653120byte. Rootfs byteidenticoRUN48:617fc1dbb570b5d1f79869f101a40196b882bed40a8e066855cd57d215dbbfe2. Build e consegne/HD2 - RUN50 - WIFI E PACING, tre cartelleios6/IOS7/XNU6P. Non usare contenitori test-only della precedente analisi Foto.

## VM e limiti

VM239/241 con rootfs di consegna raggiungono lockscreen. VM241 OPEN ristretto: GETSSID/GETBSSID qualificati, pcap con Discover/Offer/Request/ACK10.0.2.15. Non prova RF/WPA2 fisico o Internet. VM239 tre cicliPower con tutti pixel neri, lockscreen al wake e Home dopo gesto. Prima serie di swipe incontra dialogo contatti Phone e non prova scorrimento. Dopo chiusura dialogo, seconda paginaHome e Spotlight/tastiera verificati visivamente (run50-page2-actual.png e run50-spotlight-actual.png). Nessun dato di test nella consegna.

L’ultimo salvataggio di questo documento era stato bloccato dalla revisione automatica per quota, non da giudizio di pericolosità. Ora eseguito dopo nuova richiesta utente e ripristino del servizio.

FotoEdit sospeso e non risolto; audio/volume/multitouch ancora aperti. Batteria/carica mantengono codice già confermato dall’utente. Preservare gli originali e non pubblicare online. La build contiene una correzione concreta del meccanismo di pacing; assenza di stutter sul telefono non ancora certificata.

## Collaudo finale e consegna

48 gesti ripetuti conclusi (SCROLL-STRESS-239.json); uno screenshot finale era catturato durante transizione e non provava l’assestamento. Dopo altri3s Home completamente assestata, verificata visivamente in run50-stress-settled.png. Snapshot nativo:2670tentativi/completamenti,DIRECT2670,CPU0,copied0,fallimenti0,faulted0,late_pending0. Nessun user abort/exit SpringBoard o backboardd nel GUEST239-run50-after-scroll.txt. Sono contatori VM, non FPS hardware. Primo ispettore host ha tentato una letturaFP0 per stack assente; corretto soltanto il tool host e ripetuta acquisizione in sola lettura. VM239/241 lasciate in pausa.

Build completa locale verificata su tutti i quattro componenti; BUILD.json ora native_vm_verification_pending=false. ZIP e copia SD hanno ricevute separate: non inferire installazione dal solo BUILD.json. Backup completo della scheda in Build e consegne/Backup microSD/PRIMA-RUN50-20261021T114034Z, con log007464fc e kernelRUN48 preservati. Nessun CFG letto.

Copia SD conclusa e riletta integralmente: tutti i quattro SHA256 coincidono con BUILD.json; ricevuta locale COPIA-MICROSD-VERIFICATA.json identica a /Volumes/SENZA NOME/BUILD-RUN50.json. ROOTFS e startup già identici sono mantenuti in posizione per spazio limitato; nuova copia completa disponibile sul Mac. Kernel/log precedenti conservati anche nello staging PRECEDENTE della scheda. CFG non letto/modificato; sync eseguito; scheda montata, non espulsa. Avvio MAGLDR XNU6P. ZIP792633573byte, SHA256101522a296d59d3fd567477446798fc7e8bf8e2796b78758e5cb874837f947ef; CRC e quattro membri riletti. Questa ricevuta certifica copia, non test hardware.
