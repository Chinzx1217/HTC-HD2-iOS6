# Leo: pubblicazione delle PTE prima dell'invalidazione TLB

## Correzione locale effettiva

Il percorso Leo aggiorna la tabella delle pagine e invalida il TLB senza una barriera di completamento fra le due operazioni. Le routine ARMv7 hanno DSB/ISB dopo TLBI: ciò completa l'invalidazione ma non pubblica retroattivamente lo store PTE prima che avvenga. Un table-walk può così leggere il descrittore precedente e ripopolare una traduzione obsoleta. È un difetto architetturale raggiungibile, non ancora la causa dimostrata dei singoli crash dell'HTC.

Il ramo diretto di leo_enter che scrive zero prima del rimpiazzo chiama immediatamente pmap_flush_tlbs sotto i lock; anche remove/protect sono raggiungibili. Le PTE sono in memoria Normal write-through: gli store possono essere bufferizzati. Lock, registri TTBR e byte di coerenza ASID non sostituiscono DSB. La preparazione delle istruzioni eseguibili avviene prima dello store PTE, quindi non risolve questo ordine.

Aggiunta una sola chiamata arm_drain_writebuf() dentro if(flush_self), protetta da BOARD_CONFIG_QSD8250_LEO, prima di scegliere invalidazione globale o ASID. L'helper originale contiene DSB sy. DSB/ISB successivi, protezioni, firme, verifica pagine, caching, permessi, clock, display e ricarica sono invariati. Nessuna pretesa di aumento FPS; la barriera ha un costo necessario per la correttezza.

Il [Linux htcleo originale pinned52a4109e](https://raw.githubusercontent.com/tytung/android_kernel_htcleo-2.6.32/52a4109e13f877d4bf97cbf03d3b640fa9cd98ce/arch/arm/include/asm/tlbflush.h) richiede TLB_WB per ARMv7 e DSB prima di TLBI. La revisione indipendente ha confrontato anche la sequenza UP in [Arm DDI0406C.d, B3.10, pagina B3-1380](https://documentation-service.arm.com/static/5f8daeb7f86e16515cdb8c4e); l'intero manuale non è stato scaricato dal tool, il riferimento è stato verificato tramite l'estratto indicizzato. Fonte Linux integrale e hash conservati localmente in tlb-order-study.

## Prove e limiti

Checkpoint prima del codice e test RED: a5747799; baseline e9a4cd37. Originali pmap.c/cpufunc-v7.s conservati in private-reference/analysis/ios6-run51-wifi-auth-20261021/tlb-order-study/originals.

Il test compila il vero dispatcher C e assembla le routine ARM originali. Sostituisce soltanto l'effetto hardware PTE/buffer/TLB, con un table-walk avverso consentito dopo TLBI. Il modello non riproduce la temporizzazione osservata dello Scorpion e non prova il crash del telefono. Baseline originale:6fallimenti/9casi,0errori; versione corretta:9/9. Suite memoria/VM completa:32/32,ASan/UBSan.

Due rilievi della revisione sono corretti: pending_valid separa un descrittore zero dall'assenza di store; test di rimozione e break-before-make presenti. L'attivazione di un pmap inattivo usa l'assembly reale di arm_context_switch. Togliendone soltanto il primo DSB in un clone test, fallisce esattamente il caso inattivo. Prima mutazione con NOP non supportato dal decoder conservata e non contata come prova. Altri errori preliminari del fixture sono conservati e distinti dal RED valido.

Kernel ARM RELEASE compilato in2passaggi;141binding e474rilocazioni verificati. mach_kernel SHA7d013c670b13b1cb729d9159dfecbfd70f7812bd15972d4f428de0fa463760e3; simboli5a0a1c52f45a60d35f45c4bb043866315f0fa7f59f6506049612ab0ac8ecbe98. Warning del toolchain e del pmap preesistente persistono; build non dichiarata warning-free.

Disassembly del compilato conferma la chiamata drain a800c7264 prima di tutti i tre siti TLBI. Il bit Thumb è verificato nell'oggetto pmap.o n_desc8. La prima lettura del C in ARM, usando i flag impoveriti del kernel.sys e un confine troppo breve, è errata e conservata come preliminare: usare NATIVE-PMAP-VERIFIED.json; i leaf ARM di NATIVE-INSTRUCTIONS.json sono corretti. Non usare quell'errore dell'ispettore come prova di corruzione sul telefono.

Confezionamento MAGLDR locale:61controlli passati,0falliti,zImage b6a589302b77c43a3aa6f3a451c565a216d7ed909f308d1209ba181cc60017d2. Bootloader/DT originali mantenuti. Nessun file copiato sulla microSD.

Revisori tlb_order_review e pte_patch_review: nessun problema bloccante residuo dopo i due miglioramenti ai test. CORRECTION-VERDICT.json raccoglie gli esiti.

## Stato della consegna

VM247 senza NIC e VM249 con reteOPEN sintetica restrict=on avviate su rootfs617fc1dbb570b5d1f79869f101a40196b882bed40a8e066855cd57d215dbbfe2,verificato nei dischi virtuali. Collaudo UI/Power/DHCP ancora in corso a questo checkpoint; non è già una build consegnata. La qualifica WPA RUN51 è mantenuta, ma Wi-Fi reale, crash DHCP/backboardd e stutter fisici restano da confermare separatamente. Nessuna nuova prova richiesta all'utente in questa fase.

## Collaudo nativo concluso

VM247: Home, seconda pagina, Safari originale, Spotlight con tastiera, Power con tutti i1152000byte RGB neri e lockscreen al wake verificati visivamente. Primo gesto Spotlight non contato; secondo capture conferma. Prime schermate Safari nere durante autoblocco non sono contate come prova di avvio; nuova sequenza breve Power/sblocco/Home/tap mostra realmente Safari. VM249 raggiunge lockscreen al wake e completa Discover/Offer/Request/ACK con XID0e7bf67a,IP10.0.2.15 su OPEN restrict=on. Nessuna prova RF/WPA2/Internet fisica.

Entrambe conservate in pausa. Snapshot247:3055DIRECT,CPU0,errori0;249:1963DIRECT,CPU0,errori0. Non sono FPS. SpringBoard21/backboardd13 presenti in entrambe,nessun user-abort nei log campionati;1206recordCRCvalidi247 e1083record249. VERIFICHE finali in CORRECTION-VERDICT-FINAL.json/VM-VERIFICATION.json. La causa fisica dei crash e gli stutter restano da confermare. Nessuna scrittura sulla microSD.

## Build completa locale RUN52

Build e consegne/HD2 - RUN52 - ORDINE MEMORIA E WIFI contiene BUILD COMPLETA conios6/IOS7/XNU6P,BUILD.json,SHA256SUMS,istruzioni italiane e stato inglese,continuazioneClaudeCode eVERIFICHE. Nessun aggiornamento leggero necessario. ROOTFS invariato,log nuovo,CFG personale assente.

ZIPHTC-HD2-iOS6-RUN52-COMPLETA.zip:806409778byte,SHA25675534675797b1a66ef0f5bc9ced5ea794720a62faf0fcb20b81f17b608a156db. Tutti gli8membri riletti con CRC eSHA corrispondenti. RicevutaZIP-VERIFICATO.json. Nessun upload o copia fisicaSD. Questa è una candidata funzionale completa: non certifica il Wi-Fi o gli stutter dell’HTC.
