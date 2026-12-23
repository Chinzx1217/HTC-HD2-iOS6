# RUN50 — regressione hardware RUN49, recupero e indagine

Checkpoint prima modifiche:fea482b8. Ramo codex-run50-hardware-regression. Nessuna modifica sorgente di produzione ancora eseguita. L'utente riporta due avvii RUN49 con schermo nero retroilluminato, poi spento. La prova fisica prevale sull'accettazione QEMU: RUN49 non è raccomandata per il telefono.

## Acquisizione conservata

`private-reference/analysis/ios6-run50-regression-20261020/hardware-20261020T213056Z`.
Log SHA2563f50e4b03e70704c3eed4a08ce2c4a1617dc59f734e73b959bf727e5dfaab5ce. Kernelb210197fc61b6fd3b11634b5dfe3ece9b119d83981fc72e6f119103ee0b3d2cd =RUN49 esatta. Rootfs letto integralmente:617fc1dbb570b5d1f79869f101a40196b882bed40a8e066855cd57d215dbbfe2,1782611968byte; esclude copia incompleta/alterata. CFG non letto o modificato.

Decodifica rivista:1922record dati CRCvalidi, escluso headerLEOLOG01 che il parser ad hoc precedente aveva contato come record. BOOT_START1 e1771 separano1770record del primo boot e152del secondo. Non attribuire i774frame tardivi del primo boot al secondo; la UI visibile non è provata dai conteggi.

## Evidenza hardware

Primo boot:SpringBoard21 prefetch abort PC2fe0570c,LR2fe0f6fb,CPSR80000030,IFSR7. Dyld base2fe07000,all_image_info2fe28bf0. PC è prima della base dyld corrente. Confronto binario esatto:LR meno slide7000 =2fe086fb, interno a una Thumb32 in addImagesToAllImages; nessuna causa ancora provata. Non correggere PC/arbitrariamente dyld o mascherare il fault. Il witness delle copie codice usa offset/canonicalbase della precedente immagine iOS7: le maschere di confronto non provano qui una corruzione della dyld iOS6.

SpringBoard ripartepid24,backboardd13 continua. Il driver registra solo frame neri ai campioni iniziali; poi richieste native luminosità0 e RequestPowerChange0, con successo microP. L'oscuramento successivo è comandato dalla UI, non prova di guasto backlight. Touch già risponde con NACK-5: problema osservato da conservare, non dichiarato nuovo né causale.

Wi-Fi:PREPARE0successo,firmware251976/NVRAM660/tokenverificati,ARM_UP1,F2abilitata,versione/MACverificati. Firmware reale finalmente avviato. Associazione ancora non completata:raw_link mai qualificato,SUPP6 e poi timeout-16. Nessun lease/IP/Internet provato. Tenere distinta la correzione caricamento dalla connessione funzionante.

## Recupero

Ripristino dell'esatta RUN48 in XNU6P, con rootfs/startup invariati (già identici e hash verificato). Kernel/log/manifest RUN49 sono preservati sia localmente sia in una nuova cartella sulla scheda. Ricevuta finale attesa `RIPRISTINO-RUN48-VERIFICATO.json`. Non chiamarlo RUN50 corretta: è un rollback funzionale alla precedente base, con i suoi problemi noti. Nessuna espulsione/cancellazione.

## Prossimo confronto

RUN49 cambia soltanto timingSDCC e offsetdestinazione pmap_copy_part_page. Il contratto corretto dell'offset è dimostrato dai test host, che però sostituiscono ovbcopy con memmove del Mac. Prima di attribuire il crash, eseguire anche i byte ARM reali di bcopy/ovbcopy con offset indipendenti e sentinelle. Questo non modella le cache fisiche Scorpion e non può provare l'avvio sul telefono. Evitare di annullare una correzione semantica vera come se fosse una causa già dimostrata.


## Recupero verificato e approfondimento ARM

Ricevuta locale `RIPRISTINO-RUN48-VERIFICATO.json` identica a `BUILD-RIPRISTINO-RUN48.json` sulla microSD. Kernel attivo7a67ccc07f816fe2587ef85087c70a6f5a45adcd95db349923a5574df659d573, esattaRUN48; startup/rootfs byte-identici al pacchetto completo RUN48. I file sostituiti RUN49 sono in `.RIPRISTINO-RUN48-20261020T213636Z/RUN49-PRESERVATA` sulla scheda e nell'acquisizione locale. Log nuovo per la prossima prova; nessun CFG letto/modificato; sync concluso; scheda montata, non espulsa. Avvio richiesto sempre XNU6P. Questo non è una nuova build RUN50 né prova che il crash RUN49 sia corretto.

Banco locale `native-copy-scalar.py`: estrae gli820byte della vera bcopy compilata nella RUN49 (SHA25604f9690be950c5badd338f82abc69f2f8ae3caf9abb55e421d013bbf183622bd), li collega all'helper pmap_copy_part_page reale e usa un oracolo byte indipendente con verifica completa delle quattro pagine, inclusi prefissi, suffissi e pagine adiacenti. Offset differenti, coppie di allineamenti, lunghezze0..4096, entrambi i limiti di pagina e overlap nei due versi. Esecuzione nel QEMU ARM locale, rete disabilitata:4705casi (hex1261),uscita0. La stessa bcopy nella RUN48 ha lo stesso hash.

Controllo RED reale `native-copy-original-offset.py`: helper originale dal commitd0937775, stessi byte ARM. Fallisce come previsto sul primo caso di lunghezza1:src_offset37,dst_offset173, byte erroneamente scritto aoffset37nella destinazione. EsitoEXIT1 atteso. Non modificato alcun sorgente produzione per il confronto. Questo conferma che la correzione semantica è valida anche con la copia ARM reale; non prova né esclude un problema di cache fisica Scorpion o che quella modifica sia la causa del nero.

Due primi tentativi del banco sono scaduti (90s/12s): la configurazione freestanding non inizializzava VFP/NEON usati dall'autovettorizzazione del codice del test. Smoke di sola uscita funzionante, banco scalare ricompilato con-mfpu=none,-mfloat-abi=soft e vettorizzazione disabilitata funzionante. Si tratta del banco di prova, non di una correzione del kernel. Conservati gli artefatti dei tentativi falliti; non considerarli test kernel superati.

La revisione automatica ha respinto il trasferimento dei file di prova a hd2vm tramiteSSH, per autorizzazione alla destinazione non riconosciuta. Non ripetuto né aggirato: banco compilato conXcode ed eseguito interamente sul Mac, senza rete o trasferimenti. Nessun blocco residuo per questa prova locale.

Evidenze: `arm-copy-local-scalar/{INPUTS.json,RESULT.log,case.elf,test.c,bcopy.bin}` e `arm-copy-local-original-offset/RESULT.log`. Nessun cambiamento di produzione aggiuntivo, nessuna nuova build diagnostica messa sulla scheda. Prossimo passo: isolare il fault hardware con una base avviabile e modifiche singole; non reintrodurre la RUN49 finché il sintomo non è stato verificato sul telefono.


## 21 ottobre — copia dyld e ripartenza SpringBoard

`DYLD-WITNESS-BYTE-MATCH.json` confronta i tre campioni acquisiti sul telefono con il file dyld SHA2566623eebdda4dc76bb18fd60afd4bf87e90e2f7d02eca92776fb1f938d9a1f672: offsetbc1c(16byte),bf38(12byte),13fec(4byte) sono identici. La maschera1 deriva dai vecchi valori attesi iOS7. Questo NON certifica tutta la dyld né la cache istruzioni, ma non è evidenza di copia corrotta.

Test di recupero nella copia locale QEMU227, kernel RUN49 e fixture Foto preesistente: modificato soltanto il PC salvato del main thread di SpringBoard20 in RAM, impostandolo0 per provocare un SIGSEGV controllato. `threads-227-deliberate-fault/FORCED-FAULT.json` conserva prima/dopo. Nessun binario, firma, rootfs di consegna o microSD modificato. SpringBoard20 esce signal11; launchd avvia SpringBoard27. Dopo l'auto-lock lo schermo è nero; Power risveglia la lockscreen e lo swipe completo apre la home. Screenshot `probe227/recovery-after-power.png` e `probe227/recovery-wake-unlock.png`, entrambi ispezionati visivamente. VM infine in pausa. Il riavvio dopo crash funziona nel modello; non è una riproduzione del mancato avvio fisico né una correzione della causa del primo abort.

Il main thread acquisito durante il Power stava eseguendo una richiesta Mach nella catena dei servizi display; non era un ciclo CPU100%. Non interpretare il singolo screenshot nero catturato dopo l'auto-lock come mancata ripartenza. Log `GUEST227-recovery-resumed.*` e `GUEST227-recovery-after-power.*` sono nell'analisi RUN49 perché l'estrattore scrive lì.

MicroSD lasciata con recupero RUN48. Nessuna nuova build RUN50 rilasciata. Audio, volume e Photo Edit non risolti da queste prove.

Prossimo lavoro locale circoscritto: confronto Linux per evento BCM4329 NDIS_LINK18. Il driver Linux pinned abilita NDIS_LINK in dhd_linux.c e lo gestisce assieme a LINK in wl_iw.c7905; il port non lo abilita né lo tratta. Verificare RED/GREEN con gli eventi sintetici reali della fixture, preservando WPA2, identità e disconnessione. Il log fisico non contiene il tipo dei singoli eventi: non attribuire a questa omissione la causa hardware senza nuova prova. Nessuna scrittura sulla scheda pianificata.


## Correzione locale della compatibilità eventi Wi-Fi

Checkpoint prima del codice `aa0f887e`. Il decoder valida prima Ethernet/BCM vendor/event version e poi converte NDIS_LINK18 nel tipo LINK16 già gestito; ogni controllo di identità, stato, epoch e down usa così lo stesso percorso. La maschera event_msgs include18 preservando gli altri bit. Non modificati PSK_SUP, soglie, stato supplicant, SSID/BSSID, deadline, potenza RF o dati di configurazione.

Riferimenti locali pinned52a4109e: `primary/include_proto_bcmevent.h:95` (NDIS_LINK18), `primary/wl_iw.c:7905` (stessa gestione dei due tipi), copia Linux `dhd_linux.c:2315` (sottoscrizione esplicita). I tentativi web sui raw URL non hanno restituito contenuto; la verifica usa le copie locali e relativi SHA256 in `NDIS-VALIDATION.json`, non una citazione web riuscita.

Prima della correzione `test_ndis_link.py`:5metodi,5fallimenti incluse due subcase open/WPA2; falliscono esattamente sottoscrizione, up e down. Il caso negativo handshake fallito già passava e resta un controllo di non regressione. Dopo:5/5verdi; suite Wi-Fi completa127/127 ASan/UBSan; controller28casi; SDCC ALL PASS; cache storage pass. I test esercitano il C reale con firmware/MMIO sintetici: non sono un collegamento RF fisico.

Kernel ARM RELEASE locale compilato in due passaggi,141binding/474rilocazioni verificati. Artefatto `private-reference/analysis/ios6-run41-runtime-integrity-20261017/kernel-run50-ndis-local/link2`. SHA256 mach_kernel `70d546e5d4136b50aa58337480de76370b1010ebf7ab9fba29e549a37f3be54a`; simboli `09a448c17700bc596033978e035dc49245686b2e7d8d4733e7b6b6db82cd1424`. Compilazione senza errori, con warning preesistenti del toolchain/header (freorder-blocks ignorato, funzioni statiche non usate e union C/C++), non dichiarata warning-free. Non ancora confezionato zImage né avviato questo kernel: nessun trasferimento SSH, nessuna nuova build completa rilasciata.

Il log hardware non registra i singoli tipi evento; FLAGSb non dimostra l'arrivo di NDIS_LINK. Questa è una discrepanza di protocollo verificata e corretta, non prova di causa né di Internet sul telefono. Resta inoltre non chiarita la differenza fra identità SSID e KEYED nel campione. Non allentare i controlli WPA2 per ottenere un link apparente.

Verifica finale microSD: XNU6P/zImage sempre SHA2567a67ccc07f816fe2587ef85087c70a6f5a45adcd95db349923a5574df659d573 (RUN48); BOOTLOG8.BIN ancora2ff20dcb0b92d7f8d372391feb0baedc33e6bc9fa175d5fb644460bd32a914e3, template vuoto del ripristino. Nessun nuovo log fisico da quella consegna. Scheda lasciata montata. Per verificare il recupero serve un avvio fisico della XNU6P già sulla scheda; nessuna candidata RUN50 può essere chiamata risolutiva del nero a questo punto.


Revisione indipendente `run50_ndis_review`: nessun difetto bloccante nella modifica, confermati bit maschera, normalizzazione prima di tutti i rami e verifiche WPA2/identità preservate. Non rieseguita la suite dal revisore; risultati sopra eseguiti dall'implementatore. Copertura NDIS specifica di SSID errato/status errore/permutazioni peer non aggiunta: normalizzazione iniziale unica ed equivalenti casi LINK già coperti. Precisata la descrizione del test per non promettere una mutation coverage di ogni ramo. Revisione non giudica RF, Internet, crash RUN49 o rilascio hardware.
