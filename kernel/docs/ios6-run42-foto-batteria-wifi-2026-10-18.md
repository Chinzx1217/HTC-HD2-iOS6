# RUN42 — Foto, screenshot e stima batteria

18 ottobre 2026. Ramo `codex-run42-photos-live`, worktree `private-reference/worktrees/claude-run34`.

## Risultato e consegna

La coppia finale kernel/rootfs supera in QEMU la prova nativa completa: Foto già aperta e vuota → Screenshot da AssistiveTouch → Camera Roll (1) → miniatura → visualizzatore “1 of 1”. Il risultato sul telefono HTC resta da confermare.

La build completa è in `Build e consegne/HD2 - RUN42 - FOTO E SCREENSHOT`, anche come ZIP locale verificato. Contiene le tre cartelle `ios6`, `IOS7`, `XNU6P`; nessun aggiornamento leggero aggiuntivo. È già installata e riletta sulla microSD. In MAGLDR selezionare **XNU6P**, poi **Boot AD SD**. La cartella dati deve chiamarsi **ios6**, minuscolo.

RUN41, i suoi sidecar e i log della scheda sono conservati nel backup verificato `Build e consegne/Backup microSD/PRIMA-RUN42-20261018T163238Z`. Nessun upload, nessuna espulsione e nessun'altra cartella rimossa.

## Causa verificata e modifica

Il provider locale riconosceva soltanto Foto, assetsd e tccd. AssistiveTouch e SpringBoard conservavano nel proprio binario originale gli entitlement necessari, ma la loro identità non era riconosciuta dal provider.

- La richiesta reale per AssistiveTouch nella RUN41 restituiva `0xe00002f0` (NotFound). Il server Accessibility di SpringBoard controlla `com.apple.assistivetouch.daemon` per il comando Screenshot.
- Nel guest174 il comando raggiungeva la policy screenshot consentita, la cattura UIImage valida e il saver originale. Il successivo callback nil/nil era però quello di timeout: non provava il salvataggio.
- La sonda `photo-save-privacy-result` ha misurato **accessAllowed=0** nel callback originale di PLAssetsSaver. SpringBoard possiede già nel proprio entitlement originale `com.apple.private.tcc.allow` l'accesso a Photos, AddressBook, Calendar e Reminders.

RUN42 espone soltanto i metadati dei cinque eseguibili originali, con pin dell'intero file, CodeDirectory, entitlement, UID e identità runtime. Non scrive TCC.db, non crea consensi o firme Apple, non modifica i cinque binari originali. Restano attivi i controlli MAC, delle pagine, NX, delle credenziali e delle porte task.

Proteggere SpringBoard richiedeva anche le sue dipendenze eseguibili. Sono sigillati quindici plugin/widget originali dalla stessa immagine rootfs verificata, senza conferirgli identità metadata. Il guest175 ha inizialmente rifiutato correttamente WeatherNotifications, causando SIGBUS: la sonda sul ramo di diniego VM ha identificato il vnode esatto. Sono stati inclusi i tre widget originali Social, Stocks e Weather. Non è stato allentato il controllo per il codice sconosciuto.

Commit funzionali reversibili:

- `67c63bd9`: identità originale AssistiveTouch.
- `c6b3dc1a`: identità originale SpringBoard e dipendenze sigillate.
- `aac20fcb`: stima BB81100 nel servizio readonly.

## Prove e limiti di Foto

Il guest176 dimostra il caso completo; il guest177 ripete la prova con il kernel finale che include anche la stima batteria. All'ispezione conclusiva sono vivi SpringBoard20, Foto29, assetsd27, tccd25. `FINAL-QEMU-ACCEPTANCE.json` conserva gli input esatti e gli hash delle schermate. Le prove sono copiate nella cartella `VERIFICHE` della consegna.

L'immagine di prova raffigura la precedente pagina “No Photos”: nel visualizzatore è una foto dello schermo, non una libreria vuota. Usare il conteggio Camera Roll e le barre “1 of 1” per distinguere gli stati.

Una copia RAM successiva del guest176 contiene tre record ZGENERICASSET e tre percorsi DCIM creati dal sistema. Il catalogo HFS acquisito senza forzare sync riporta però i fork PNG a zero byte: quella copia non prova file sincronizzati o persistenza. Il rootfs continua a usare RAM-COW; non dichiarare durevoli foto, screenshot o impostazioni dopo riavvio. Nessun asset di test è inserito nella build consegnata.

La prima immagine del ritorno Home può conservare il vecchio contenuto fino a un ridisegno. Il difetto delle animazioni/transizioni resta aperto. Rotazione AssistiveTouch e automatica non sono dichiarate risolte. Il cambio sfondo mantiene il lavoro RUN41, senza una nuova rivendicazione di verifica HTC.

## Batteria

L'utente ha identificato la BB81100 stock da1230mAh. Il modello usa le tabelle Linux pinned, una previsione iniziale KADC compensata per carico/temperatura e le successive differenze del contatore ACR. Non usa ACR assoluto come percentuale e non scrive nel gauge.

La stima è integrata nel solo servizio IOService readonly: proprietà esplicitamente stimate e non calibrate, scala percentuale0.01%, capacità nominale1230mAh; valori scaduti o invalidi rimossi. Non è ancora un IOPMPowerSource e **la percentuale nella barra di stato non è risolta**. Nessuna modifica al caricatore, nessuna temperatura calibrata o stato Full inventato. Cavo presente e corrente entrante restano osservazioni distinte.

Il modello di sessione non rileva in modo affidabile la sostituzione a caldo della batteria o un reset del gauge con PORF invariato. L'epoch di produzione è limitata al boot. Prima del publisher UI servono gestione conservativa della perdita d'identità e uno stato unknown dimostrato nei consumer iOS6. Questi non interpretano semplici proprietà mancanti o ErrorCondition come indicatore non disponibile; il cavo da solo può far apparire erroneamente “charging”.

Il log fisico RUN41 acquisito mostra3572→3474mV e corrente−262..−429mA, con cavo assente nei campioni completi. Non prova il comportamento in carica. Nessuna ricarica attiva è stata implementata.

## Grafica, WiFi e altri punti aperti

Il log fisico RUN41 salvato in `ios6-run41-phone-20261018T151653Z` contiene1866record. Nel campione a600s:3905DIRECT, CPU0, PPP3907completati, zero timeout/failure. RUN42 conserva quel percorso grafico; non aggiunge lavoro GPU/freedreno e non rivendica miglioramenti FPS.

WiFi rimane sul ramo sperimentale separato. L'ultimo vero riscontro radio è RUN28W: discovery SDIO incompleta, nessuna prova di download firmware/RF/IO80211. Nessuna scansione o connessione sintetica dichiarata come reale. Il normale XNU6P non abilita il WiFi.

Restano aperti: prova HTC della RUN42; percentuale UI e ricarica; WiFi/audio/modem; rotazione; transizioni Home; persistenza.

## Verifiche

109 gruppi di test PASS:55provider,11VM,28loader,15batteria. I tre test artefatto inizialmente saltati dal loader sono stati eseguiti separatamente con donor originale e payload finale. Il test negativo usa il kernel RUN38 conservato privo del provider. Il modello batteria viene verificato sul vero header di produzione, inclusi3888confronti differenziali con Linux.

ARM compila;141binding e474relocazioni verificati; MAGLDR60/60; kernel incorporato byte per byte uguale all'input. Revisione separata di `4c64919..aac20fcb`: nessun problema importante o critico. Il revisore ha controllato gli originali AssistiveTouch/SpringBoard, i rifiuti UID e i quindici pin; non ha rieseguito build, suite complete o hardware.

## Artefatti e ripresa

Kernel finale: `private-reference/analysis/ios6-run41-runtime-integrity-20261017/kernel-run42-estimate/link2`.

- zImage SHA256: `c0a7464d0ed6580d2de39e7ddd40de4dc8edd24310b3a73536e4d830b44cdc09`.
- mach_kernel SHA256: `1f39f1215b4ed8b5a10d1e3481b24b7d0fbe3371b84e6bcdd07ffdda7acc2952`.
- Rootfs invariato RUN41: `d88e1333b85a23e173476f27bbfe4cc545d3f9f61a86dd111646e94afa61c921`.
- ZIP792422929byte: `b4992562bad3368d374bf2b34d369d5bd5fb5c78e68a5b552250aeb01bb93cc7`, CRC e SHA dei quattro payload verificati.

MicroSD UUID `00000000-0000-0000-0000-000000000000`: tutti e quattro i file riletti e verificati. Rootfs/startup già identici, quindi non riscritti; kernel e logger installati solo dopo il backup completo. Ricevute nella consegna, nel backup, in `ios6-run42-sd-install-20261018` e sulla scheda come BUILD-RUN42.json.

Analisi e sonde: `private-reference/analysis/ios6-run42-photos-live-20261018`. Consultare `CONTINUAZIONE-CLAUDE-CODE.md` nella consegna. Conservare ogni originale e log. Per rollback copiare le tre cartelle del backup nella radice della microSD.

## Ripresa con emulatore aggiornato

Ripetuta la prova completa con upstream QEMU bb53b5b nel guest178: Foto/screenshot live, sfondo preinstallato Home/Lock e Power verificati nel guest; BGRA attivo,3384DIRECT/0CPU dopo Note e Spotlight. Build telefono e microSD invariate, risultato HTC ancora pendente. Rotazione completa non dimostrata; batteria UI/ricarica e WiFi aperti. Dettagli e riproduzione in [ios6-qemu-aggiornato-2026-10-18.md](ios6-qemu-aggiornato-2026-10-18.md).
