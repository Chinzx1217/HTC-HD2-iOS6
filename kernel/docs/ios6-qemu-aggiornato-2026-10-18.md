# Emulatore HD2 aggiornato e regressione RUN42 — 18 ottobre 2026

## Stato concreto

RUN42 resta la build completa per il telefono, già sulla microSD in XNU6P. In questa ripresa non sono stati modificati kernel/rootfs, caricatore, radio o GPU; non è stata creata una RUN43 e nessun nuovo payload è stato installato sulla scheda. La conferma Foto/screenshot sull’HTC resta necessaria.

È stato compilato e provato QEMU11.1.0 al commit upstream `bb53b5bdd997c5e9c1e27bf3d903906f68d770c0` (fix gdb stub always disconnecting). Il precedente checkout `df5eb219e6b57c1f21abd65268085ac6a0387180`, il vecchio binario e tutti i guest sono conservati. Il nuovo checkout separato `private-reference/qemu-hd2-20261018` è pristine. Origine verificata con fetch Git, non con il README web in cache.

Binario macOS ARM64: `private-reference/analysis/qemu-hd2-update-20261018/bin/qemu-system-arm`, SHA256 `22fa7887b17b9c1034fa45789720692c1c670c0daa0138b80eec154367f29549`. Vecchio binario `private-reference/analysis/qemu-hd2-run16-20261013/bin/qemu-system-arm`, SHA256 `835e5e084bad7d852fa298f0cc87d07cb086d9980c05f73421b11cbc40a13c9b`. Non sostituire retroattivamente il binario nelle prove precedenti.

## Prova sul nuovo emulatore

Guest178 nuovo, clone della SD virtuale di base; esatta coppia RUN42: kernel `1f39f1215b4ed8b5a10d1e3481b24b7d0fbe3371b84e6bcdd07ffdda7acc2952`, zImage `c0a7464d0ed6580d2de39e7ddd40de4dc8edd24310b3a73536e4d830b44cdc09`, rootfs `d88e1333b85a23e173476f27bbfe4cc545d3f9f61a86dd111646e94afa61c921`. Rendering emulato esplicitamente software; nessun lavoro freedreno.

Verificati visivamente e tramite ispezione readonly:

- Lockscreen originale, Power nero, risveglio e touch dopo sblocco.
- Foto già aperta e vuota → AssistiveTouch Device/More/Screenshot → Camera Roll(1) live → miniatura → visualizzatore1of1. Nessun asset o record TCC inserito dall’host.
- Impostazioni → Brightness & Wallpaper → Wallpaper2 → Preview → Set Both: sfondo spiaggia effettivamente applicato a Home e lockscreen. Questa è una prova degli sfondi preinstallati, non di importazione arbitraria da Impostazioni.
- Note, tastiera e Spotlight esercitati. Dopo tali passaggi BGRAactive=1, graphics_faulted=0, late_pending=0, frame DIRECT3384 e CPU0. Sono contatori di percorso del guest, non FPS o stabilità hardware provati.
- Connessioni GDB readonly ripetute dopo boot/Foto/grafica riescono. Processi finali: SpringBoard20, assistivetouchd21, tccd25, assetsd27, Foto29, Preferences31, Note34.

La rotazione AssistiveTouch Left modifica visibilmente l’orientamento dell’immagine. La successiva cattura dei controlli del visualizzatore è però nera: supporto completo della rotazione non dimostrato, né accelerometro/rotazione automatica implementati. Non promuovere questa prova parziale a fix hardware.

Prove e SHA delle immagini in `private-reference/analysis/qemu-hd2-update-20261018/ACCEPTANCE-RUN42.json`; immagini e SD virtuale in `private-reference/analysis/qemu-hd2-ls-20261013/probe178`. Guest178 lasciato in pausa con memoria/dati preservati, come guest177. Nessuna prova di persistenza al riavvio: rimane RAM-COW.

## Batteria: limite dell’emulatore individuato

Anche upstream aggiornato restituisce result−3 per la lettura del gauge nel kernel RUN42. Nel sorgente `msm_i2c.c`, STATUS espone buffer pieno/bus/errori ma non RX_STATE=3<<11; il trasporto reale `leo_touch_transport.c` attende esattamente RX_STATE per la lettura di un solo byte del registro status DS2746. La macchina virtuale quindi non può ancora validare questo percorso senza un’analisi del modello e una correzione separata con regressioni. Non modificare il driver funzionante sul telefono solo per soddisfare il modello incompleto.

Il modello DS2746 simula capacità/corrente e cavo: non prova tensioni reali, temperatura calibrata, sicurezza o ricarica dell’HTC. Nessun registro gauge o GPIO caricatore scritto da questa ripresa. Percentuale UI, gestione unknown/freshness dei consumer e controllo caricatore restano aperti.

## Altre osservazioni da non trasformare in patch speculative

Nel guest compaiono errori IOSurface selector10/17/18. La disassemblazione statica locale degli originali (non una sessione REA) conferma17 IncrementUseCount e18 DecrementUseCount, invocati alle transizioni0→1/1→0 del contatore locale. ClientGetUseCount è invece un semplice caricamento locale a0x34f44710: non identificare selector10 con questa API. La causalità tra tali errori e stutter/transizioni resta non provata. Non aggiungere risposte fittizie di successo.

È stato letto anche il fixture Preferences del vecchio studio RUN23: include TCC Photos/manager. Non è stato ancora verificato come identico al file nella RUN42, né è stato osservato un diniego privacy per Preferences. Nessuna nuova identità è stata aggiunta al provider sulla base di questo indizio.

WiFi resta sul ramo separato ios6-run33-wifi, con download firmware/SDPCM/CDC/IO80211 ancora da realizzare e verificare sul telefono; nessuna connessione simulata è stata presentata come radio HTC funzionante.

## Scheda e riproduzione

Il kernel riletto dalla microSD coincide con lo zImage RUN42 sopra. IOS7/BOOTLOG8.BIN ha SHA256 `2ff20dcb0b92d7f8d372391feb0baedc33e6bc9fa175d5fb644460bd32a914e3`, identico al logger fresco consegnato: quel file non contiene un nuovo test HTC. Nessuna scrittura o espulsione della scheda in questa ripresa.

Compilazione ARM-only con Python3.11, VNC/pixman, OpenGL/SDL/GTK disabilitati; configurazione e log in qemu-hd2-update-20261018. QEMU non supporta percorsi con spazi: copia APFS dei soli sorgenti in `/private/tmp/hd2emu-20261018-source-native`, build in `/private/tmp/hd2emu-20261018-build-native`. I sorgenti duraturi sono nel nuovo checkout; il binario/log/config duraturi nell’analisi del progetto. Non dipendere dai file temporanei per la consegna.

Per un altro test creare un numero guest nuovo con il prepare-probe.py conservato, usando kernel-run42-estimate/link2 e rootfs-htc-phone/ROOTFS.HFS; non riavviare un’immagine già aperta da un altro QEMU. Usare il nuovo binario e gli stessi argomenti del guest178, incluso `-global msm-adreno.backend=soft`, QMP/GDB con socket distinti e `-nic none`. Non confondere il WiFi emulato con quello fisico.

Prossimo passaggio principale: prova HTC della RUN42 già consegnata, poi acquisizione dei nuovi log. Restano percentuale/ricarica, WiFi, rotazione completa e animazioni Home; la persistenza va implementata dopo gli altri fix secondo la sequenza richiesta dall’utente.
