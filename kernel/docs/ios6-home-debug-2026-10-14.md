# iOS 6 su HTC HD2: verifica Home e Impostazioni

Obiettivo attivo: correggere la richiesta di codice sul fixture nuovo, raggiungere Home, verificare scorrimento e apertura Impostazioni; poi riprovare la geometria. Termine richiesto: 06:00 Europe/Rome del 14 ottobre 2026. Nessuna prova sul telefono in questa sessione; nessuna microSD fisica rimossa.

## Evidenze già presenti

La lockscreen autentica è documentata dalla schermata QMP `private-reference/analysis/qemu-hd2-ls-20261013/probe5/ios6-lockscreen.png`. Il touch proviene dal controller emulato e dal pacchetto nativo iOS 6. SpringBoard resta byte-identico all’originale. Questo non costituisce prova hardware.

Il servizio sperimentale di stato espone solo inizializzazione e lettura dello stato di un fixture nuovo, esplicitamente provisionato e senza keybag. Non implementa autenticazione, operazioni sul codice o crittografia Apple. Ogni interrogazione riconvalida root HFS/COW, marker root:wheel 0400, genitori fidati e directory keybag vuote. Fixture separato: `ROOTFS.plain-state-test.HFS`, SHA256 `2e871401effb775b493474ef3238a594362dc5bc4aa819e6a185a0b154e5329d`.

## Regressione riprodotta e isolamento

Probe14: il controllo sul componente vuoto del parser IOKit ripristina la radice corretta per `IODeviceTree:/`. SpringBoard supera l’asserzione sulla configurazione NULL, ma poi termina con SIGABRT: `SBUIRootView requires a GLES 2.0 device`. Il log precedente mostra timeout delle capacità GraphicsServices.

Probe15: le aperture di `GSCapabilities` falliscono con ENOENT; nessuna creazione viene osservata. Non è un errore di autorizzazione a quel segmento.

Probe18/19: il profilo originale copiato sotto `qsd8250,htcleo.plist` esiste, ha proprietà OpenGL ES 2 e permessi corretti, ma SpringBoard non lo apre. Nessun eseguibile Apple viene modificato durante questa analisi.

Probe20: ripristinare la proprietà di scala originaria non elimina la regressione.

Probe21: lo stesso kernel con il rootfs originale della lockscreen presenta il medesimo errore. Esclusa la nuova immagine del fixture come causa.

Probe22: omettere la pubblicazione del servizio sperimentale non elimina la regressione. La diagnosi sulla radice mostra `compatible` come OSData di 15 byte e `model` come OSData di 8 byte, entrambi con contenuto vuoto a circa 26 secondi. Anche i nomi dei nodi diventano vuoti. È una perdita dei dati, non una capacità OpenGL disabilitata nel plist.

Probe16 e Probe17 non sono stati avviati: il kernel diagnostico non compilava e gli script avevano confezionato il kernel precedente. Sono esplicitamente etichettati NOT-BOOTED; non sono build distribuite o prove valide delle modifiche proposte.

## Correzione in verifica

`IODeviceTreeSupport.cpp:MakeReferenceTable` usava nomi e OSData senza copia quando mancava il record DeviceTree nel memory-map del bootloader. Quei riferimenti non conservano i dati quando il buffer viene riutilizzato. Il nuovo test estrae la funzione reale, azzera il buffer iniziale e riproduce il fallimento prima della modifica.

Solo per BOARD_CONFIG_QSD8250_LEO attivo viene ora usato il percorso già presente che copia nomi e valori in memoria posseduta da IOKit. La decisione separata di liberare il buffer originale non cambia. Il test passa sul target HD2 e verifica il comportamento precedente sul target non HD2. Non sostituisce i valori hardware con identificativi Apple.

Probe23 è stato compilato e confezionato con 60/60 controlli e verifica del kernel incorporato. È avviato sul rootfs originale della lockscreen, mantenendo ancora omessa la pubblicazione del servizio di stato, per cambiare una sola variabile rispetto a Probe22. L’effetto runtime della copia è ancora da verificare. Il punto preciso che riutilizza il buffer del bootloader non è ancora identificato.

## Stato reale

Home, scorrimento e Impostazioni non sono ancora verificati. Scala 1.5 ancora sperimentale e non dichiarata corretta. Nessuna build finale successiva è stata consegnata come riuscita. Originali, immagini, log e pacchetti diagnostici restano separati e reversibili.

## Aggiornamento Probe23

La prova runtime conferma la correzione: compatible=qsd8250,htcleo e model=HTC Leo integri; apertura del profilo con successo; creazione e lettura di GSCapabilities con successo. SpringBoard torna alla UI autentica Enter Passcode, senza SIGABRT/respawn osservato sino a circa 93 secondi. Schermata e record CRC verificati in `probe23/DT-OWNERSHIP-EVIDENCE.json`. Tutti i 15 test abort-diag passano (35 complessivi con 14 audit/CDHASH e 6 backboardd).

Probe24 riattiva soltanto la pubblicazione del servizio di stato e usa il fixture nuovo con marker. Home e Impostazioni restano da verificare.

## Probe24 e variante di provisioning

Il servizio viene trovato nel percorso stock e aperto da SpringBoard, ma il controllo del fixture restituisce NotReady. Il catalogo HFS e il mount in sola lettura mostrano la directory radice root:admin (gid80), mode01775: è scrivibile dal gruppo e viene correttamente rifiutata. Gli altri genitori del marker sono root:wheel0755 e il marker root:wheel0400, un collegamento.

La nuova immagine `ROOTFS.plain-trusted-test.HFS` restringe la sola radice a root:wheel0755. Confronto completo: esattamente tre byte cambiati nei campi gid/mode del record root CNID2; nessun payload, codice o keybag modificato. SHA256 `5e602dd174dec8e907504e8557c7ad53844f3b3ae0ed6b79f4d8a92894e9c92a`. SpringBoard e backboardd mantengono gli hash previsti. Il controllo rimane invariato; test aggiuntivo della modalità01775 rifiutata. Probe25 avvia questo fixture con lo stesso kernel di Probe24. Esito ancora da verificare.

## Probe25: Home raggiunta

La variante con radice0755 supera i controlli del fixture: selector0 e17 riusciti; selector14 crittografico rifiutato. SpringBoard arriva direttamente alla lockscreen senza richiesta di codice. Il gesto reale sul controller emulato raggiunge la Home autentica; verificato scorrimento alla seconda pagina e ritorno alla prima, con immagini QMP salvate.

Impostazioni non è ancora verificata. I tocchi brevi sulle icone non modificano il contatore di spawn/exit, che resta18; ispezione in sola lettura dei PID e nomi non mostra Preferences. Un contatto prolungato attiva la modifica icone. Si verifica quindi il rilascio del touch, senza attribuire ancora la causa certa al formato del pacchetto.

Probe26 cambia soltanto la fine del contatto: touch=false, pressione0, posizione reale precedente conservata, range valido; nessun evento su idle-up o errore del trasporto. Maschera up6 anziché7. È un esperimento per distinguere touch-end da range-leave/cancel nel lettore iOS6. I sette test del formato passano, kernel compilato e60/60 controlli del pacchetto superati. La variante è avviata separatamente sullo stesso fixture. Non è ancora una correzione dichiarata riuscita.

La documentazione moderna Apple distingue inRange, touch e relative variazioni; è riferimento semantico, non prova del comportamento del traduttore privato iOS6: https://developer.apple.com/documentation/hiddriverkit/iohiddigitizertouchdata .

## Esperimenti successivi

Probe26: la variante di rilascio con range conservato lascia una schermata nera dopo lo sblocco; nessun nuovo processo o arresto di SpringBoard osservato. Esperimento scartato; sorgente e test sperimentali conservati in `experiments`, formato del Probe25 ripristinato.

Probe27: DT e stato del fixture restano corretti; la scala1.5 è attiva (chosen trovato, display-scale assente). Il log ripete risorsa mancante FolderSwitcherBG-533h e errori nella creazione delle strisce linen; poi SpringBoard termina con SIGABRT6. Il firmware 3GS contiene soltanto FolderSwitcherBG~iphone.png,320×360 pixel. Non è ancora identificato il messaggio finale perché il limite32 dei log è consumato dai messaggi precedenti. Probe28 amplia solo il limite diagnostico a64, mantenendo massimo1536byte/copia e tutti i controlli dei descrittori invariati. Non si dichiara risolta la geometria.

## Probe29/30: errore grafico isolato e lancio osservato

Il blocco di revisione automatica per limite di utilizzo ha impedito il primo avvio29. Dopo il nuovo Riprova del proprietario, l'avvio è riuscito. La variante29 aggiunge esclusivamente una copia byte-identica di FolderSwitcherBG~iphone.png chiamata FolderSwitcherBG-533h~iphone.png, fuori dalle regole Resources della firma originale. I messaggi linen mancanti scompaiono; l'arresto esatto è NSInternalInconsistencyException: slotLength35712 insufficiente per contesto78.6667×82.6667@1.5. Scala1.5 scartata; originale SpringBoard invariato; variante separata conservata. Il blocco chosen/display-scale sperimentale è stato tolto dal sorgente, tornando al valore intero della prova Home.

Probe30 ripete la build25, con nuova scheda virtuale e logger vuoto. Home autentica nuovamente raggiunta. Il debugger locale, dopo aver misurato main-base0003c000/slide0003b000 dal log, osserva touchesBegan e touchesEnded, senza touchesCancelled/touchesMoved nel tap. Tutti i controlli di SBIconView permettono iconTapped. SBIconController arriva a _launchIcon, ma la funzione22e38 restituisce0. Il motivo verificato è currentTransaction non completata: SBAppToAlertWorkspaceTransaction, alert=SBAwayController, milestone2=workspaceDidSuspend. Non è quindi provato un difetto del formato di rilascio; nessuna patch ulteriore al touch viene applicata. I breakpoint sono temporanei, rimossi; nessun valore o risultato viene forzato. Settings e hardware ancora non verificati.

## Probe32: causa workspace confermata

Il debugger osserva l'originale BKWorkspaceServerManager::handleIncomingConnection, con confronto dei byte per scartare collisioni ASLR di altri processi. XPCConnectionHasEntitlement restituisce0 per il peer audit euid/ruid501, pid20, idversion12. Il blob firmato originale contiene realmente com.apple.backboard.client; è lo stesso entitlement richiesto da questo punto di collegamento. Il verificatore XPCObjects usa il getter audit originale e poi SecTask/AMFI.

Nuova compatibilità circoscritta: solo la chiamata del primo collegamento workspace (file1016e) e il precedente Mach check-in2608c. Nessun helper comune o controllo successivo viene sostituito. La verifica originale XPC viene tentata per prima; il fallback legge il vero token attraverso il getter originale, riconosce il layout dell'import mediante prologo e16byte dello stub, poi riutilizza il controllo uid501/audit/CDHASH originale/entitlement firmato/final-recheck. Payload416byte in paddingRX; requisiti, entitlement, CMSvuoto e dimensione daemon333120 preservati. Hash del nuovo backboardd395786f689c30c71cbefb52605f593fdef0818d8812325de9b54f5183f30656f. Test delle condizioni negative e della firma/scope passati. Rootfs separato ROOTFS.plain-workspace-test.HFS, permessi root0755 e marker0400 verificati. Probe33 prova questo root con lo stesso kernel25; esito ancora da verificare.

## Verifica finale35

La variante definitiva440byte corregge il caso limite trovato in revisione: dopo il rifiutoXPC il fallbackworkspace non tenta scorciatoie attraverso il secondo helper, ma impone sempre original_springboard_gate. Red/green del caso XPCfalse/SecTasktrue/peeruid0 verificato; revisione indipendente finale senza altri rilievi.

Kernel34 compilato da sorgenti finali e confezionato60/60; prova35 sul rootfinale5bd2a7f713a9f1804f31c39aaacfdd20ee3371952ae96d6be7a42bd54540293d con daemon4968da3dea219d3480727ebcd440456233e8d7ef3b120cf5499e45ee86444816. Nessun debugger in questa prova. Lockscreen, Home, swipepagina2/ritorno, Impostazioni e Generali verificati visivamente; PreferencesPID25 osservato attivo. Il pacchetto definitivo è run18, cartellaMAGLDR XNU6. La geometria resta quella provata, Impostazioni centrata320×480; nessuna prova hardware. Dettagli ed evidenze nel rendiconto2026-10-14 e nel pacchetto.
