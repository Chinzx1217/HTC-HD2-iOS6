# RUN48 — Wi-Fi e stabilità Home

Ramo: `codex-run48-wifi-stability`. Checkpoint prima modifiche: `2ae7429b`; parent funzionale RUN47 `1d09ae42`. Nessun caricamento online, cancellazione o intervento GPU/freedreno. Originali conservati. Audio, volume fisico e multitouch non risolti da questa modifica.

## Evidenza del telefono

Acquisizione immutabile: `private-reference/analysis/ios6-run48-hardware-20261020T130254Z`. BOOTLOG8 SHA256 `4764ad874a3f9f88b5a108b2534f2984a75a263f49fe8fe83d791ce3ac27d9e3`,1835 record CRC validi,un boot. Kernel fisico verificato uguale RUN47. Non sono state lette o archiviate credenziali HD2WIFI.CFG.

Firmware Wi-Fi risponde; SUPP6/RX18,ma nessun link qualificato,DHCP o Internet. Secondo tentativo fault -16. Il log non contiene indirizzi degli eventi,quindi non prova che zero-address KEYED o il deadline di verifica siano l'esatta causa RF. Entrambi i difetti sono riprodotti separatamente nel backend reale con risposte simulate.

SpringBoard21 ha EXC_BAD_ACCESS0x43f00000 aPC0xf66ca e riparte comePID32. Le pause prima di submit sono lunghe,mentre il backend di quelle chiamate costa14–28ms. Nessuna attribuzione di tutti gli scatti al display. Il percorso grafico rimane DIRECT/PPP e non segnala timeout/failure nel campione finale. Il codice statico dell'eseguibile esatto non coincide con il contesto atteso del fault: nessuna patch arbitraria a SpringBoard.

## Correzioni funzionali

- La qualificazione Wi-Fi esegue GETSSID e GETBSSID in fasi separate nel worker serializzato,ciascuna col vero budget di controllo2s,fuori dal budget di poll1s. Un valido reply dopo1,1s non avvelena più il trasporto. I timeout SDIO reali restano errori.
- Per WPA2 serve ancora KEYED6. L'evento senza MAC non basta: servono LINK e SETSSID concordi e interrogazioni firmware correnti che corrispondano alla rete configurata. Un MAC esplicito discordante non qualifica.
- I candidati sono invalidati da nuovi eventi,disconnessioni,cambio peer o tentativo,anche durante una query. Scadenza30s verificata anche dopo la query. Gli eventi noti in coda vengono drenati prima del join e non vengono ammessi prima dell'effettivo invio SETSSID. Il protocollo firmware non fornisce un epoch sul filo: questa limitazione non viene nascosta.
- Un cambio BSSID revoca il link e l'evidenza del peer precedente. I sei ordini di eventi con KEYED aMAC esplicito vengono verificati; un evento senza identità non autentica da solo un nuovo peer. Eventi SETSSID invalidi non mutano la connessione valida.
- Il pmap Leo mancava della sincronizzazione D/I prima di pubblicare pagine utente eseguibili. Ora pulisce la pagina tramite alias kernel e invalida I-cache/predizione con DSB/ISB prima della PTE,anche nel percorso stesso-PN. Nessuna invalidazione distruttiva della D-cache,nessuna modifica a firma/protezioni o policy di cache. Costo: pulizia pagina e invalidazione I-cache per pubblicazione eseguibile; non si promette un aumento FPS. La causalità del crash hardware resta da confermare.
- I log VM riusciti non eseguono più backtrace e readback illimitati su ogni allocazione/free della regione storicamente diagnostica. Quote atomiche sature16successi+16errori per adapter,prima del lavoro diagnostico. Operazioni VM e risultati invariati.

## Verifiche eseguite prima della consegna

118test Wi-Fi;28casi controller+6mutazioni intenzionali rilevate;16test runtime VM;66test Power/touch/display. Test RED→GREEN per deadline,peer,ordine eventi,budget log e contratto cache. Harness indipendente estrae il vero leo_enter ed esegue10casi,inclusi stesso-PN,sostituzione,allocazione retry e mapping inattivo.

ARM due passaggi:141binding+474relocazioni verificati. Kernel `30cde8599c0b2eb25b84a032a5d6ae173362eebe3522a64d112d57fdc3ede608`; simboli `dab050c0714e1588c659f4f2de0ba8bce048d75368352e6e744054995dea689b`. MAGLDR60/60; zImage `7a67ccc07f816fe2587ef85087c70a6f5a45adcd95db349923a5574df659d573`.

Rootfs invariato SHA256 `617fc1dbb570b5d1f79869f101a40196b882bed40a8e066855cd57d215dbbfe2`. La build completa contiene IOS7,XNU6P,ios6; avvio MAGLDR→AD SD→XNU6P. La cartella rootfs è `ios6` minuscolo. Non occorre aggiornamento separato.

Prove native concluse: guest213 raggiunge lockscreen/Home/Foto. Dopo la disponibilità effettiva del client touch,tre cicli verificati: tutti i pixel neri allo spegnimento,lockscreen al risveglio,Home dopo swipe. La prima serie anticipata includeva uno swipe non acquisito prima della piena disponibilità del client: conservata,non contata come tre sblocchi riusciti. Otto swipe Home e ingresso Spotlight;1145record CRC validi nel log finale,nessun abort/exit SpringBoard nel campione conservato. Questo non è un benchmark FPS hardware.

Guest215: modello BCM4329 ristretto,connessione OPEN realmente qualificata con GETSSID/GETBSSID,link1fault0. Pcap mostra Discover/Offer/Request/ACK10.0.2.15 e successivi annunci ARP. La rete ristretta non prova navigazione Internet. La prova WPA2 resta nei test di eventi;QEMU non dimostra RF fisica.

Commit funzionale `baaef26f`. Consegna `Build e consegne/HD2 - RUN48 - WIFI E STABILITA`. Ricevuta microSD separata,da creare solo dopo copia verificata. QEMU usa modelli: non prova WPA2 radio reale,audio,tasti o fluidità sul telefono.

## Fonti primarie e ripresa

Fonti Linux v2.6.32 cache/fault ARM e manifest SHA nella sottocartella frame-agent; Broadcom htcleo pinned commit52a4109e nella precedente analisiRUN43. Contratto cache ARM: https://developer.arm.com/community/arm-community-blogs/b/architectures-and-processors-blog/posts/caches-and-self-modifying-code ; Linux https://www.kernel.org/doc/html/v6.12/core-api/cachetlb.html . Le conclusioni hardware non derivano dai soli documenti.

Prossimo test richiesto sul telefono: almeno10minuti Home/Spotlight/tastiera e tre cicliPower;poi SafariHTTP conconfigurazioneWPA2esistente. Attendere2–3minuti per firmware eassociazione. Copia suSD preserva log/CFG e versioni precedenti. Non usare output intermedi v1/v2: l'artefatto finale è `kernel-run48-wifi-exec-publication-v3/link2`.

## Consegna microSD verificata

RUN48 installata;ricevuta locale `Build e consegne/HD2 - RUN48 - WIFI E STABILITA/COPIA-MICROSD-VERIFICATA.json` uguale a `/Volumes/SENZA NOME/BUILD-RUN48.json`. Verifica finale di tutti e quattro i file con SHA256,rilettura completa del rootfs. Rootfs e startup già identici sono mantenuti in posizione: la scheda aveva soltanto459MiB liberi. Kernel e log precedenti conservati anche sotto `/Volumes/SENZA NOME/.RUN48-STAGING-20261020T171952Z/PRECEDENTE`;backup completo precedente `/workspace/HD2/Build e consegne/Backup microSD/PRIMA-RUN48-20261020T171742Z`. File CFG non letto/modificato,scheda lasciata montata.

ZIP completo770822659byte,SHA256`78018aa0b6b8e4cece86b76376f7d2db3f54dc284513bdccc115b6abb46363b7`;CRC e SHA dei quattro membri verificati dopo compressione. Il BUILD.json interno descrive il pacchetto prima della scrittura SD;la ricevuta separata attesta l'installazione. Non occorre un aggiornamento aggiuntivo.
