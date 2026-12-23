# RUN45 — Wi-Fi operativo SDIO e stato dei bug UI/audio

Branch `codex-run45-ui-wifi-audio`, checkpoint prima delle modifiche `53f7be64`. Gli originali RUN44, il rootfs consegnato e la microSD sono conservati. Nessun upload, modifica GPU/freedreno o nuova patch binaria del rootfs.

## Correzione implementata

Il log fisico della RUN44 contiene tre avvii distinti e 2047 record validi. Nel primo il firmware supera il vecchio errore DATAEND: 70464 byte verificati, poi scade il limite complessivo di 120 secondi. Il driver restava al profilo di enumerazione 144 kHz/1 bit. Nessun rilascio ARM o collegamento riuscito sul telefono è dimostrato da quel log.

Prima del download esplicito il driver ora legge la velocità dalla FUNCE CIS comune e negozia un profilo non high-speed, massimo 25 MHz e 4 bit, come nel Linux htcleo fissato a tytung commit 52a4109e13f877d4bf97cbf03d3b640fa9cd98ce. Frequenze inferiori rispettano il limite della scheda; tuple mancanti, riservate, duplicate o incoerenti vengono rifiutate. La diagnostica di sola enumerazione resta a 144 kHz/1 bit.

CCCR_IF viene aggiornato preservando gli altri bit e verificato prima della larghezza del controller. Gli errori di RPC, R5, readback e ripristino restano distinti dal risultato primario. Non vengono cambiati timeout, verifica dei byte firmware/NVRAM/token, SDCC2, clock globali o protezioni. PROFILE_HZ indica il clock richiesto al firmware, non una misura elettrica.

## Verifiche eseguite

- 106 test Wi-Fi sul codice C reale, compresi 19 sul profilo; ASan/UBSan. I casi principali hanno prima fallito senza la correzione. Caso duplicate FUNCE invalid-first corretto dopo revisione indipendente.
- 37 test del vero adattatore BSD: nessuna perdita di mbuf/ifnet/lock/oggetti.
- 45 test audio SMEM/DAL/SMD passati; i componenti audio restano esclusi dalla build attiva.
- 63 test abort-diag passati prima della ripresa; nessuna modifica successiva a quel sottosistema.
- Kernel nativo compilato, 141 binding/474 relocation verificati, 60/60 controlli MAGLDR.
- QEMU199: firmware completo 251976 byte e NVRAM 660 byte verificati, token verificato, risposta firmware e MAC reali del modello, profilo richiesto 25 MHz/4 bit con readback. DHCP Discover/Offer/Request/Ack coerenti, IP 10.0.2.15. AP OPEN isolato, restrict=on: non dimostra WPA2/RF/Internet sul telefono.
- QEMU199: Home, Impostazioni e Power nero/risveglio lockscreen osservati. Una copia senza CFG (197) resta nera dopo lunga attesa/risveglio; la nuova copia201 senza CFG completa lockscreen, Home, Impostazioni, Foto, Power nero/risveglio e touch dopo il risveglio. Il caso197 non si riproduce nella copia nuova; nessuna modifica basata su quel solo caso.

## UI: cosa è stato escluso e cosa resta aperto

Il video mostra pause reali, non solo un effetto disattivato. Nel log fisico campionato i buchi da 7.20/6.04/3.67 secondi precedono SwapEnd; le relative presentazioni finali durano 15–35 ms. Nessuna prova giustifica completamenti falsi o timeout DMA ridotti.

Le routine originali di animazione sono intatte. Tracce del guest195 mostrano durata 0.4s, UIKit animationsEnabled=1, zoomView, IOSurface e CGImage non nulli. Fra commit e cleanup il contatore delle presentazioni sale 1392→1416, tutte dirette BGRA, senza nuovi rifiuti. La cattura dello schermo però resta senza una chiara riduzione intermedia: non dichiarare la chiusura ripristinata. I tempi host sotto debugger non sono FPS hardware. Non è ancora provata la causa del difetto.

Audio non funzionante: esistono componenti di trasporto testati, ma mancano integrazione hardware SMD/SMSM, DMA, codec, calibrazione autentica e HAL. Non riattivare mediaserverd o inventare completamenti PCM. Foto Modifica e persistenza restano aperte. Foto consultazione, screenshot e batteria conservano il rootfs RUN44 già provato dall'utente.

## Artefatti e ripresa

Evidenze locali: `private-reference/analysis/ios6-run45-scroll-20261019/` (log fisico, frame-agent, animations, tracce195, test e DHCP199). Kernel: `private-reference/analysis/ios6-run41-runtime-integrity-20261017/kernel-run45-sdio-profile/link2/`.

mach_kernel SHA256 f35abff010e1ed9a09ba6cd48dce196dcb9202d4577a0d2617c6c03a788233b8.
zImage SHA256 b9855e2875faf9ce945c5e9ab4666c8500d3ab9cffc38a54f94fbb77e64b6f2f.
Rootfs conservato SHA256 617fc1dbb570b5d1f79869f101a40196b882bed40a8e066855cd57d215dbbfe2.

Preparare solo una consegna completa con IOS7, XNU6P e ios6 minuscolo, log nuovo e nessun CFG personale. La microSD non è ancora stata aggiornata alla RUN45. Prima di copiare conservare il log corrente e un backup reversibile; avvio MAGLDR → AD SD → XNU6P. Il test sul telefono deve confermare prima download completo e associazione, poi DHCP e traffico bidirezionale. Il pannello Wi-Fi iOS non è ancora integrato con IO80211.

## Ulteriore verifica di singola chiusura e consegna

TRACE-ANIMATION-195-v9-payload.json accoppia nella stessa chiusura24 payload0xD8 e24 campioni pixel sorgenti all'ingresso della presentazione finale: cambia solo transaction1464→1487, superficie1, altri layer0, mask1 e geometrie320x480 costanti. Tutti i campioni sorgenti sono identici (4strisce da128byte, non hash intera immagine). L'ipotesi geometria di zoom ignorata dal display non spiega questa sequenza: proseguire a monte nel compositor/ordinamento dei contesti, senza dichiarare ancora la causa esatta.

Consegna completa locale: Build e consegne/HD2 - RUN45 - WIFI SDIO. Quattro file boot nelle tre cartelle IOS7, XNU6P e ios6, rootfs identico RUN44, log nuovo. ZIP verificato e senza CFG personale. La microSD fisica rimane RUN44; nessuna installazione automatica è avvenuta in questa fase.
