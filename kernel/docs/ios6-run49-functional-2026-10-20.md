# RUN49 — correzioni dopo la prova fisica RUN48

Checkpoint prima modifiche d0937775,ramo codex-run49-native-fixes;RUN48funzionale baaef26f. L'utente conferma nessun beneficio percepito,Wi-Fi assente,FotoEditcrash,volumeassente. Nessuna di queste condizioni viene dichiarata risolta dai soli test emulati. Cydia è autorizzata come opzione;preferenza nativa,nessun tweak non giustificato.

## Log fisico preservato

`private-reference/analysis/ios6-run49-functional-20261020/hardware-20261020T174741Z`. Log SHA256cf82cd66bcab6673b5edc26d9908be322ca2a76f1b498a66729deece87998cbf,1881record CRC validi. zImage7a67ccc07f816fe2587ef85087c70a6f5a45adcd95db349923a5574df659d573,esatta RUN48. MicroSD inserita dall'utente,rilevata dopo il secondo controllo;nessuna scrittura o espulsione. CFG non letto.

Wi-Fi: clock operativo25MHz,4bit e readback confermati. Firmware verificato241280/251976byte poi PREPARE-16,stage6,token invalidato ma non verificato,ARM mai rilasciato. Totale121.561889648s. Nessun tentativo associazione. Il problema di questa prova precede WPA2/DHCP;non è corretto imputarlo soltanto a configurazione Safari.

Crash:SpringBoard21 DFAR10;backboardd13 DFAR1100;backboardd36 DFAR24. L'ultimo è realmente `_dispatch_sync` con queueNULL in BKProximitySensorInterface `_existingClientForPID`,non prova di guasto GPIOvolume. Altri contesti/opcode discordanti richiedono analisi cache/dati e mapping esatti,non patch arbitrarie alle app.

Volume:15fronti catturati RUN48 durante riavvio della UI;logRUN47ha16fronti consumati conSBgiàspawned. Mappatura/lettura GPIO presente;HUD/audio downstream non verificati. Non presentare un remap come soluzione.

## Correzione nativa Wi-Fi implementata

`wr()` manteneva50us dopo ogni registro SDCC1 anche a25MHz. Fonte Linuxhtcleo pinned52a4109e,msm_sdcc.c225–230:attesa`1+floor(3e6/clk_rate)`us per almeno3cicli. Il driver conserva50us fino al successo RPCclock+CCCRwidth+readbackhost,poi usa1us a25MHz. Stato privato viene copiato nella sessione persistente. Cleanup torna50us PRIMA della richiesta di abbassareclock,anche quando questa fallisce. Nessuna modifica al budget120s,ai limiti dei comandi,ai controlli reset o al readback completo firmware/NVRAM/token.

Test RED:contratto operativo fallisce;modello sintetico di schedulinglento scade con-16e228992byteverificati. GREEN:quattrotest realdriver ASan/UBSan,compresorestoredelayinfaseseparata,RPCrestorefallita e mutant che rimuove il reset50 rilevato. Il modello non è calibrato sulla temporizzazione del telefono. Reviewindipendente senzafindingproduzione.122testWi-Fipassano,28controller+6mutazionirilevate. La correzione è plausibile per questo timeout fisico,non ancora provata RF.

ARMduepassaggi141binding/474relocazioniverificati;kernelc2dd57b92a4d51b8b7c1c6468b9e3a80c5a0f86700dcf7922a5bc88a953ba715,symbolsf78ffbd66de65913efcc16661d9cf45bd2ab5f726258b9307fcf10e546384a94. Artefattointermedio`kernel-run49-wifi-clock/link2`:nonancoraconsegnato e nessuna modifica microSD.

## Lavoro aperto

FotoEdit:assente nel nuovo log fisico;percorso staticoPLEditPhotoController→CIContext→IOSurface ha potenzialenullsurface/CFRelease prima del fallbackCGImage,ma causalità non provata. Serve riproduzione normale su screenshot reale. Mediaserverd non viene riattivato senza driveraudio.

Fluidità:indagare cause concrete dei crash,non dichiarare che la precedente I-cachefixabbia risolto il telefono. Non disabilitare globalmente caching/protezioni,nessun GPU/freedreno.

Prove guest e pacchetto finale ancora in corso;nessuna build o cambiamento PhotoEdit/volume dichiarati funzionanti.

## Copia parziale memoria: correzione verificata

Il vero pmap_copy_part_page usava `src_offset` anche per l'indirizzo di destinazione. Percorso raggiungibile:vm_map_copy_overwrite_unaligned→vm_fault_copy→vm_page_part_copy→helperARM. Offset sorgente e destinazione sono calcolati indipendentemente. Correzione:solo secondooffset diventa dst_offset. Nessuna modifica a cache/protezioni/firme.

RED4fallimenti/7casi:offsetdiversi inentrambeledirezioni,adapterVMdestinazionefinepagina,copiaoverlapsamepage.3controllipassavano. GREEN7/7indipendente ASan/UBSan conoracolobyteperinterepagine/adiacenti;VMsuite23/23. Questo prova la corruzione della destinazione nel percorso,non che ogni crash/stutter fisico abbia quella causa. Per prova nativa vm_copy deve superare msg_ool_size_small,altrimenti usa la copia breve che evita questo helper.

Reviewindipendente conferma nessun ulteriore intervento cache necessario per questa correzione. Rischio e prova richiesti:verificare UI/foto/copielunghe nel kernel finale e poi sul telefono,senza dichiarare gli stutter eliminati.


## Kernel finale e verifica funzionale

Artefatto finale: `private-reference/analysis/ios6-run41-runtime-integrity-20261017/kernel-run49-wifi-memory/link2`.
Il precedente kernel Wi-Fi-only è intermedio e non viene consegnato.
Sorgenti funzionali: `ef8a0e67` (include `97d1a840`); checkpoint `d0937775`.

- `mach_kernel`: `51440784d7167b0d2dca3ad403ec123a151aa9dc282b65662af734dd1d60c1b9`.
- `mach_kernel.sys`: `78984434648afdcf499975a34d9dca44770832c8891aac346645dc659d5a26b5`.
- `zImage`: 7653104 byte, `b210197fc61b6fd3b11634b5dfe3ece9b119d83981fc72e6f119103ee0b3d2cd`.
- Rootfs: 1782611968 byte, `617fc1dbb570b5d1f79869f101a40196b882bed40a8e066855cd57d215dbbfe2`, identico RUN48.

Build ARM su due passaggi; 141 binding e 474 rilocazioni verificati. MAGLDR 60/60.
Suite ripetute sullo stato finale: VM 23/23, Wi-Fi 122/122. Precedenti regressioni dello stesso stato: display/touch/power 66/66, controller 28 casi e 6 mutazioni rilevate.

QEMU219: lockscreen nativa, home e tre cicli spegnimento completamente nero / risveglio / swipe touch. Non è prova hardware. Il tentativo screenshot in QEMU219 resta bloccato nel salvataggio; comportamento riprodotto anche nel precedente guest RUN48, da non occultare come successo screenshot RUN49.
QEMU221, rete BCM4329 emulata OPEN e isolata: firmware251976, NVRAM660 e token verificati; ARM avviato; link attivo. Cattura pacchetti con DHCP Discover, Offer, Request e ACK per10.0.2.15. Caricamento45.316s contro97.123s del precedente modello RUN48. Non prova RF, WPA2, Internet o miglioramento FPS sul telefono.

## Foto Edit: crash ora riprodotto

QEMU223 usa lo stesso kernel RUN49 e una copia isolata del filesystem runtime di QEMU185 con uno screenshot nativo realmente salvato (IMG_0001.PNG,290495byte). Fsck esclusivamente sulla copia virtuale; originale e microSD intatti. Questa fixture NON entra nel pacchetto telefono.

La UI apre Album, Camera Roll(1), thumbnail e immagine. Premendo Edit, MobileSlideShow29 termina con SIGBUS10: DFAR0, PC3348250e, cache slide01f5d000, PC statico3152550e nel CoreImage originale. L'istruzione è `ldr r0,[r4]` conr4=0, dopo il caricamento del contesto grafico. Questo smentisce la precedente ipotesi statica di CFRelease(NULL) come causa provata: non è il crash osservato. Il selettore software CI_NO_ACCEL viene letto dal codice originale; confronto isolato ancora in corso, nessuna patch Foto consegnata in RUN49.

Prove: `GUEST223-edit-triggered.txt/json`, `photo-study/EDIT-FAULT-MAPPED.json`, screenshot inprobe223. Non dichiarare Edit risolto. Volume: fronti HID già rilevati, HUD downstream/audio ancora aperti. Nessuna modifica GPU/freedreno, firma Apple o protezioni globali.

## Consegna e rollback

Cartella locale `Build e consegne/HD2 - RUN49 - WIFI E MEMORIA`, pacchetto completo con IOS7, XNU6P e ios6. Avvio MAGLDR AD SD Dir=XNU6P, poi Boot AD SD. `ios6` resta minuscolo. Configurazione personale Wi-Fi non inclusa e non letta.
Backup completo e log fisico precedente verificati in `Build e consegne/Backup microSD/PRIMA-RUN49-20261020T180529Z`, ricevuta `BACKUP-CARD-FINAL.json`. Prima di ogni scrittura scheda verificare UUID00000000-0000-0000-0000-000000000000 e hash attuali. Nessuna espulsione o cancellazione autorizzata. L'eventuale installazione finale deve avere ricevuta separata, non inferirla dalla preparazione della cartella locale.


## Installazione microSD conclusa

La ricevuta `Build e consegne/HD2 - RUN49 - WIFI E MEMORIA/COPIA-MICROSD-VERIFICATA.json` e `BUILD-RUN49.json` sulla scheda coincidono. Tutti e quattro gli SHA256 letti dalla microSD corrispondono alla build completa. Rootfs e startup erano già byte-identici e sono stati mantenuti dopo lettura/hash completo; kernel e log aggiornati con rinomina atomica e precedenti conservati anche sulla scheda. Non è un aggiornamento incompleto: i quattro file finali coincidono con il pacchetto completo. Backup locale precedente integrale verificato. CFG non letto/modificato; sync completato; scheda non espulsa. Avvio: XNU6P.

ZIP completo verificato CRC e SHA256 di tutti e quattro i membri: `HTC-HD2-iOS6-RUN49-COMPLETA.zip`,770824199byte, SHA256 `5c98130c4164294f57e2069ee94e53c5c4470044a303c6cfc10e8421b17caf6e`.

La prova CPU successiva per Foto NON è inclusa: evita il primo contesto nullo ma termina in dyld strcmp/parseLoadCmds. Report separato `docs/ios6-run49-photo-edit-software-study-2026-10-20.md`, copiato nella cartella consegna come `FOTO-EDIT-STUDIO-CPU-NON-CONSEGNATO.md`. Nessun codice GPU o tweak Cydia aggiunto. Rimane necessaria la prova hardware per connessione Wi-Fi reale e stutter; nessuna pretesa di risoluzione completa.
