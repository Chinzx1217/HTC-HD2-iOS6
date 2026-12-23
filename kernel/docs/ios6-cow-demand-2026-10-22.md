# COW: eliminare letture SD prima di una scrittura RAM

## Evidenza e decisione

RUN52 c6045a00 resta conservata, non installata sulla microSD. Il log fisico acquisito è ancora RUN50; la rilettura SHA del BOOTLOG è invariata. Nessun nuovo crash ricontato.

Nel nuovo avvio2 M100→101:3316 richiesteSD,15755settoriSD,12721settori file,281CMD18,5.771s trascorsi nelle letture su10.049s. M101→102:7895richiesteSD,39326settoriSD,32048settori file,617CMD18,20.450s su50.133s. Differenze3034/7278settori compatibili con379/909nuove pagineCOW lette in8richieste singole più2/6altre letture. Non è un'attribuzione certa di tutti i settori, né una misura dello scorrimento. SD_BUSY include descheduling. FAST=0 indica assenza di motivi di rifiuto, non percorso veloce disattivato.

leo_cow_prepare_write legge sempre8settori originali per ogni nuova pagina, persino prima di sovrascriverli tutti. IOS7LeoHFSFile tiene il mutex durante queste letture. È un costo riproducibile distinto dalla causalità degli stutter hardware.

Scelta tecnica autonoma: mantenere l'allocazione per pagina e usare8bit inutilizzati di flags per la validità dei settori scritti. prepare riserva soltanto; read usa RAM solo se il settore è valido, altrimenti la base immutabile con la cache esistente; write copia512byte prima di pubblicare la validità. Nessuna memoria extra, variazione budget, scrittura SD, persistenza nuova, clock, GPU o ricarica. overlay resta volutamente per pagina per non eludere dati sporchi nel loop bulk.

Alternativa scartata: saltare le letture solo per richieste di pagina completa senza validità; readBytes può fallire a metà e farebbe esporre dati non inizializzati. Non aggiungere rollback o cancellazione delle prenotazioni: già restano dopo un descrittore corto. I fallimenti della base emergono alla lettura effettivamente necessaria, preservando codice esatto e faulted del wrapper. Una scrittura RAM non deve dipendere dalla leggibilità dei byte vecchi che sostituisce.

Revisione indipendente cow_cost_review: nessun blocco intrinseco; richiesti test poison, tutti gli8offset, capacità/hash, errori/descrittori corti e vero loop bulk. È possibile spostare letture a settori originali richiesti dopo: nessuna promessa FPS o assenza stutter.

## Stato

RED reale su baseline c6045a00:9fallimenti/11casi,2controlli passati. Test compila COW, cache, FAT e metodo I/O effettivo senza riscriverne le istruzioni; IOKit/media/completion sono sostituiti al confine host. Errori preliminari del fixture (IOLog unused e geometria FAT incompleta) conservati e non contati come RED. Nessuna modifica di produzione; GREEN e integrazione nativa ancora da eseguire. Nessuna modifica sulla microSD.

## Correzione e test conclusi sul sorgente

Checkpoint08f07f83 prima del codice. Diff minimo:8bit validità a8..15,prepare senza letture,read base per settori non scritti,validità pubblicata dopo512byte copiati. Strutture/budget invariati; wrapper e loop bulk originali. Nessun altro consumer degli entryflags trovato.

Suite storage completa:cache precedente più13casiCOW tutti passati,compilazioneC99/C++11,Wall/Wextra/Werror,ASan/UBSan. Revisione cow_cost_review senza blocchi; fixture hash corretto a slot minimi (cap3→8slot,pagine0/16 collidono). Caso aggiuntivo richiesto:lettura settore scritto poi base fallita completa512byte,conserva suffix caller e faulted. Tutto passato. Sul sorgente baseline originale gli stessi13casi falliscono11volte,2controlli passano. Due mutanti in copie isolate rilevati:overlay per settore permette bypass bulk e arena letta senza validità espone poison. Log e originali conservati in cow-demand-study.

Il costo provato eliminato è8callback di lettura base per ogni nuova pagina riservata sul percorso di scrittura. Non è una riduzione misurata del tempo dello Scorpion o la dimostrazione degli stutter fisici. Settori originali richiesti in seguito possono richiedere letture singole. file_overlay_sectors indica instradamento per pagina,non hitRAM.

Integrazione ARM e build completa ancora da eseguire. RUN52 conservata e microSD invariata.

Nota strumenti forensi: il vecchio analysis/.../snapshot-cow.py accetta solo flags1/3 e viene respinto dai nuovi bit. È conservato per i vecchi kernel. Per RUN53 copiare esclusivamente i settori validi di ogni pagina sulla base immutabile; mai tutta l'arena di una pagina parzialmente scritta. Nuova cattura sparse-aware in cow-demand-study/capture-sparse-cow.py; richiede VM già in pausa. Non è un formato persistito né una nuova funzione di salvataggio sul telefono.

## Integrazione ARM e verifica funzionale nativa

Kernel RELEASE compilato in2passaggi,141binding e474rilocazioni verificati. CC leo_cow.o osservato nel log; non solo relink di codice vecchio. Warning preesistenti del toolchain/header/linker persistono. mach_kernel41087f20dc9aec98bf61ea5f1e99227b9e77c0290052f92b7f43c271142737b5,simbolicef358586c0029c8ca0b9d31b1a403036422f80f7a1d86a1a2fa9d094f62fecd. Confezionamento MAGLDR61controlli passati,0falliti,zImagedb448dc08a1479659e6b9b05ee8231f4c29167689b47c4cc2ea31d1c4aed3c95.

VM251 e253 avviate sul rootfs originale617fc1db...bfe2,entrambe conservate in pausa. UI251:Home,pagina2,Safari originale,Spotlight con tastiera,Foto con screenshot AssistiveTouch creato in CameraRoll(1),thumbnail e visualizzatore1of1. Power1152000byteRGBneri e lockscreen al wake. I tentativi precedenti bloccati da autoblocco/promptcontatti o gesto non concluso sono conservati,non contati; accesso contatti negato. VM253:lockscreen e DORA completo su BCM4329 OPEN restrict=on,nessuna prova WPA2/RF/Internet.

Snapshot251:3078DIRECT,CPU0,errori0;253:1028DIRECT,CPU0,errori0. Non sono FPS. SpringBoard21/backboardd13 presenti;1165recordCRCvalidi251 e1015record253,nessun user-abort nei log acquisiti. Verifiche in VM-VERIFICATION.json e VM253-DHCP.json. Prima snapshot COW253:1819pagine tutte dirty,14531settori validi,3pagine sparse,budget7315 invariato. Nessuna promessa di latenza fisica o rimozione completa degli stutter. RUN52 e microSD intatte.

## Consegna completa RUN53

Build e consegne/HD2 - RUN53 - COW SENZA LETTURE INUTILI contiene BUILD COMPLETA conios6/IOS7/XNU6P,istruzioni,status inglese,manifestSHA,verifiche e continuazioneClaudeCode. ZIPHTC-HD2-iOS6-RUN53-COMPLETA.zip:806410778byte,SHA25671dfd44c408a93982291ff18a06827c451578c0b86a4f3d6a317dbe77bc64ab9. Tutti i9membri riletti conCRC/SHA verificati. Rootfs identicoRUN52. Nessuna installazione SD,upload,cancellazione oespulsione.

Snapshot locale251 dopo Foto/screenshot:2007pagine,16035settori validi e21non scritti;253:1819pagine,14531validi e21non scritti. Comparati realmente tutti i settori delle pagine riservate:validi uguali all'arena catturata,non scritti uguali alla base originale. Nessun sync forzato né test di persistenza; sono ricostruzioni forensi del runtime. Budget7315pagine invariato. Risultati SNAPSHOT-SECTORS-VERIFIED.json.

RUN53 è una candidata funzionale con un costo evitabile riprodotto e rimosso,non una sonda. Resta da verificare sul telefono se tale costo fosse causa degli stutter. Wi-Fi fisico/WPA2/Internet e causalità crash non dimostrati. Non produrre altre build o ripetere questi test senza una nuova domanda verificabile.

## Installazione microSD richiesta dall’utente — 2026-10-22

Dopo la consegna locale, l'utente ha chiesto espressamente «Mettila sulla microsd». Installazione completata alle 05:06:36 UTC su /Volumes/SENZA NOME, UUID 00000000-0000-0000-0000-000000000000; avvio MAGLDR da XNU6P. I quattro file della build sono stati riletti integralmente sulla scheda e confrontati con SHA256 del manifest. Il rootfs era già identico ed è rimasto invariato; kernel, startup e log nuovo sono stati attivati con i precedenti file conservati. Nessun cambio ai sorgenti o nuova build.

Backup completo verificato sul Mac: Build e consegne/Backup microSD prima RUN53 - 20261022T050208Z. Ricevute BACKUP.json e INSTALLED-RUN53.json. Precedenti tre file piccoli conservati anche sulla scheda in .RUN53-STAGING-20261022T050407Z/previous. Nessun file cancellato, HD2WIFI.CFG non letto né modificato, scheda non espulsa. ZIP e build RUN52/RUN53 originali rimangono conservati.

Kernel installato SHA256 db448dc08a1479659e6b9b05ee8231f4c29167689b47c4cc2ea31d1c4aed3c95. Il BOOTLOG8.BIN vuoto incluso ha SHA256 2ff20dcb0b92d7f8d372391feb0baedc33e6bc9fa175d5fb644460bd32a914e3: il suo cambio rispetto al vecchio log 677ab2d8549fb77ec748841cf1a77bf8252a91a87de4c617d18a52bc525962aa è dovuto all'installazione, non a un test sul telefono. Nessuna nuova evidenza hardware al controllo immediatamente successivo. Non azzerarlo o reinstallare automaticamente; attendere log reali successivi alla prova dell'utente.
