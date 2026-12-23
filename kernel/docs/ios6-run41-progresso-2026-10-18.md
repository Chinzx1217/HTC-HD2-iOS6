# RUN41 — Foto nativa, stato verificato al 18 ottobre 2026

## Obiettivo e consegne preservate

Priorità richiesta: aprire davvero Foto, conservando lo spegnimento/risveglio immediato già confermato sul telefono. Poi verificare il difetto grafico segnalato aprendo Note e dopo 6–7 minuti, e indicatore batteria/ricarica senza inventare valori o limiti. La correzione grafica RUN40 è congelata nel commit `76a13fd1` e in `Build e consegne/HD2 - RUN40 - RECUPERO GRAFICA`. RUN38 e tutti i backup restano disponibili. Nessuna nuova variante Foto è stata installata sulla microSD; nessun upload, cancellazione o espulsione. Al controllo del 18 ottobre 05:20 la scheda SENZA NOME non risulta montata.

Ramo: `codex-run41-photos-native`; checkpoint precedente `9f0ad09`. Gli artefatti sperimentali restano in `private-reference/analysis/ios6-run41-runtime-integrity-20261017`. Le modifiche non costituiscono ancora una consegna funzionale di Foto.

## Causa e architettura

Il primo errore di Foto è il rifiuto nativo di accesso alla libreria. La prova A/B precedente con HFS più grande riproduceva la stessa eccezione, quindi più spazio non corregge quel primo blocco. Non vengono sostituiti i risultati TCC, inventate estensioni Sandbox o simulate firme Apple.

Il nuovo supporto verifica i tre originali esatti MobileSlideShow/assetsd/tccd e i relativi CodeDirectory, metadati tipizzati e pagine, con una dichiarata autorità locale a manifest. Le credenziali ricevono etichette private con proprietà e durata native. SecTask seleziona il vero processo destinatario tramite audit token e controlli ripetuti. Dyld originale e cache RUN38 localmente modificata sono sigillati prima di qualsiasi processo utente; la cache senza firma Apple è controllata con hash locali espliciti, senza dichiararla firmata da Apple. VM/fault/pmap impediscono pagine eseguibili sconosciute, alterate o già scritte per i processi protetti; ptrace e rilassamenti CS sono negati soltanto per tale ambito.

Il servizio viene pubblicato dopo la verifica reale e prima che init possa essere eseguito. Il bootstrap abilita e attesta i normali controlli MAC su kernproc, che li trasmette per il percorso nativo di fork. Nessun ramo di successo fittizio sostituisce la verifica. L'integrazione genuina di Sandbox e AppleMatch è il passo successivo; il tool di relocation verifica tutti i 474 siti dei due moduli e le dipendenze per nome. Gli ABI e i risultati di autorizzazione devono comunque essere provati nel guest.

## Verifiche eseguite e limiti

- Provider: 51 test con originali, inclusi tutti i 137 code page e mutazioni, metadati immutabili, lifecycle delle credenziali, rifiuto esplicito se un record protetto non può essere costruito. Compilazione ARM reale e puntatore alla metaclasse verificati.
- Runtime: 5 gruppi / 14 scenari con ASan e UBSan, SHA256 standard e due cache complete, errori I/O, bootstrap non valido, scrittori o mapping preesistenti, credenziale/processo sbagliati, revoca permanente, riferimenti vnode/task/map bilanciati.
- VM: 7 test, comprese tutte le 37.591 pagine RX della cache e relative mutazioni, pmap ricevente diverso dal chiamante, protezioni Mach, mapping fisici contigui e corpo reale di ptrace.
- Primo kernel combinato: build ARM `build-release-20261018-002026.log`, exit0, MAGLDR 60/60. Guest151 ha esposto un errore dell'integrazione: hash di240MB con lettura cached prima del pageout daemon, RAM esaurita. Conservati log/screenshot e kernel; non consegnato.
- Correzione: streaming a64KiB con `IO_NOCACHE|IO_RAOFF` e ottimizzazione O2 del solo nuovo modulo, soft-float e vettorizzazione disattivata. Regressione prima fallita, poi passata. Kernel `build-release-20261018-051517.log`, exit0, MAGLDR60/60. Guest152 supera preparazione/servizio (status0) e avvia launchd.
- Guest152 espone poi il preflight di `shared_region_map_and_slide`: XNU chiede genericamente `VM_PROT_ALL, MAP_FILE` prima delle singole mappature. Scambiarlo per una vera richiesta W+X impediva a dyld di trovare libbsm nella cache. Correzione circoscritta alla cache già sigillata e verificata; le vere PTE RX restano autenticate e non scrivibili. Regressioni includono stato non pronto e revocato, che continuano a negare.
- Terzo kernel: `build-release-20261018-052002.log`, exit0, artefatti `kernel-provider-preflight`; prova guest successiva in preparazione. Non dichiarare Foto risolta dal solo avvio del servizio o dal link del kernel.

## Da completare prima della consegna

1. Confermare l'avvio completo del guest con i controlli locali attivi.
2. Collegare e provare i due moduli nativi originali con indirizzi/relocation verificati anche dopo il link definitivo, permessi separati e durata per tutto il boot.
3. Verificare veri rifiuti profilo/estensione, poi tccd/assetsd originali e Foto: libreria, operazioni reali e assenza di crash. Il solo processo vivo non basta.
4. Riprovare Note/tastiera/Spotlight e uso prolungato con contatori DIRECT/CPU; il guest non certifica il difetto hardware.
5. Produrre una build COMPLETA separata con hash, istruzioni essenziali e ripristino. Nessun esperimento intermediario sulla scheda.

La percentuale BB81100 resta un modello non calibrato; l'UI nativa non gestisce correttamente valori assenti/stimati e interpreta il solo cavo come carica. La precedente traccia non cattura i collegamenti successivi alla quota del log. Nessun controllo del caricatore o temperatura inventata: servono misure fisiche valide e limiti Linux verificati prima di abilitarlo. La persistenza RAM-COW al riavvio rimane un problema separato, non dichiarato risolto.

## Aggiornamento: prima esecuzione nativa delle policy

Il guest153 con `kernel-provider-preflight` raggiunge la lockscreen e Home con il servizio nativo attivo. Foto viene avviata ma terminata con SIGTERM15: non dichiarare l'app corretta, si sta verificando anche il controllo delle task port necessario alla gestione GUI.

Il kernel nativo `kernel-sandbox-link2` (build `build-release-20261018-052542.log`) verifica sul secondo link tutti i141 binding e474 relocation. Simboli SHA256 `94bb4507d7a70d7c2cfcd30f83b805fa5818343991ddc6ea86b81f64075c7bc5`; kernel distribuito sperimentale `5409aae89c49a739a6ac0bc7520cbf526de85c9e61741dc80764754c5a8f950d`; zImage `97b6478d59a0ec5ae95a276351cf6cb0b6d07e419a1a4b09d359fb1d95fc9d13`. MAGLDR60/60, kernel incorporato identico.

Guest154 esegue per la prima volta realmente le due policy: `calling mpo_policy_init for Sandbox`, `calling mpo_policy_initbsd for Sandbox`, `Security policy loaded: Seatbelt sandbox policy (Sandbox)`, stato originale Sandbox/AppleMatch0. Questo prova registrazione/esecuzione iniziale nel guest; non prova ancora enforcement di tutti i105 hook, estensioni valide/invalide, apertura di Foto o risultato sul telefono. Payload originale solo privato e ignorato da Git, sorgenti/relocator/test versionabili. Il loader conserva memoria e callback per tutto il boot, non supporta unload o retry dopo errore.

## Checkpoint 18 ottobre, 11:08: dipendenza sandboxd e SIGTERM

Abilitato esclusivamente in una copia privata HFS il plist originale di sandboxd (HostSpecialPort14), conservando anche l'originale nella directory disabled. Immagine sandboxd SHA256 `410bd8df07a25cd8b843294cf6e236009972b244be5a40edd5e60739e132466a`; nessun binario originale modificato. Il precedente SIGKILL per mancato get_sandboxd_port non si riproduce: i guest157/158 caricano il vero `Builtin profile: MobileSlideShow (sandbox)`. Foto torna comunque alla Home con SIGTERM15. Una cattura nativa del guest157 identifica launchd pid1 UID0 -> proc_info(callnum7) -> proc_terminate -> psignal(MobileSlideShow,15), ritorno errore0/retval15. La ragione userland della terminazione è ancora in analisi; nessun bypass del segnale o di TCC.

Il nuovo kernel include come sesta dipendenza sigillata sandboxd originale (SHA256 `5b1c1c7b6ce20cb8f6c49d1e45c390ae3c2cd0f1a2a82dbb9c6b731959811f81`,183 pagine). Non riceve metadati/entitlement: l'API metadata_candidate resta limitata ai tre originali; la distinta API runtime_candidate comprende la dipendenza. Il provider usa soltanto metadata_candidate per il marker di fallimento. Test completi: provider52/52 con originali, runtime6 gruppi/22 scenari, VM7/7, loader24/24 con originali e payload reale. Un primo comando dei test ha usato il kernel nuovo come fixture del rifiuto del provider assente: corretto l'input al RUN40, nessun cambiamento al codice del test.

Build ARM `build-release-20261018-105256.log` exit0, secondo link141 binding/474 relocation verificati. Kernel SHA256 `683721a88704f85e86e307d6e3fe2dc049f42a489eead3369e3185c9317d02a2`; zImage `9733dddb1f363f2c1e9c0ad84d4449febc577af3cc4b21c3aeb6c27195dfedfe`,7301152B. MAGLDR60/60 e kernel incorporato identico. Guest158 raggiunge lockscreen/Home e riproduce ancora SIGTERM di Foto; non è una build Foto corretta o una consegna sulla scheda.

Preparato un piccolo eseguibile ARM di nostra proprietà, ad hoc SHA1 legacy/zero entitlement/nessuna identità Apple, solo per guest privati: verifica policy inesistente, operazione ignota, token malformato e un vero profilo che nega la lettura di un proprio file. La prima immagine usa /Library/LaunchDaemons, non letta dal bootstrap iOS; una seconda copia separata usa System/Library/LaunchDaemons. I risultati nativi non sono ancora acquisiti. Non inserire tale helper nella consegna funzionale.

Nuovo strumento privato snapshot-cow ricostruisce una copia host dell'HFS dalla base immutabile e dalle pagine RAM-COW catturate a VM sospesa, poi riprende il guest. Non modifica la scheda o il disco guest e non simula fsync; i log possono ancora contenere dati cached. Recuperato così il mobile_installation.log: segnala anche entitlement mancanti di SpringBoard verso installd, ma il nesso con Foto non è stabilito. Il log DiagnosticMessages contiene solo timeout IOKit di configd, non la causa della terminazione.

## Prova A/B task-name (18 ottobre, 11:15)

Individuata e corretta una restrizione eccessiva introdotta dal nostro runtime: il callback debug era usato anche per get_task_name, che backboardd chiama nei costruttori BKProcess/BKProximityDetectionClient. Il nuovo runtime non aggiunge quel veto alle porte di sola identificazione; restano i normali controlli UID, le altre policy MAC/Sandbox e il rifiuto task-control/debug/CS relax. Revisione indipendente e un nuovo test ASan/UBSan dei veri convertitori IPC confermano che IKOT_TASK_NAME non passa convert_port_to_task/VM/IPC e che itk_nself è distinto. Runtime6 gruppi/22scenari e VM8/8 PASS.

Build `kernel-task-name/link2`, kernel SHA256 `5f1b031736e26175a5bbf743117107b44a97f933cfd4bcbf8457b5a916e6ef66`, zImage `62ff1df75f21d40b4d36ff6c53b27a5f245a13fb33a9c945a8e724258ae2d37c`;141binding/474relocation, MAGLDR60/60, incorporamento identico. Guest161 con identico rootfs-sandboxd: Foto supera il precedente SIGTERM, arriva a LEOGSC shm e inizializzazione dyld, poi incontra un diverso SIGBUS10 su heap anonimo01ee9238 appena allocato. Non dichiarare Foto corretta; il nuovo errore VM è in analisi.

Spiegata la mancata partenza degli helper nuovi: il launchctl originale legge i job dalla cache XPC a162 entry, anche con load di percorso esplicito. /etc/launchd.conf e submit inviano invece direttamente un job originale alla API nativa, senza cache/bootargs/policy alterati. Submit parte root e può riavviare il job: si prepara helper owned separato con drop reale gid/uid501 e modalità hold idle per non generare restart. Nessun risultato nativo dei test ancora disponibile.

## Aggiornamento 18 ottobre, 12:09 — fault reale e dipendenza Accessibility

RUN41 resta sperimentale, Foto non risolta. Correzione scoped di override_nx: niente execute implicito legacy nelle sole mappe protette,9testVM PASS; kernel8d809704... e zImage24a0f4ed...,141binding/474relocation e MAGLDR60/60. Guest162 raggiunge UI ma riproduce SIGBUS10: quindi NX non basta e non è dimostrata causa del fault. Nessuna consegna o scrittura sulla microSD.

Osservazione GDB del solo ramo reale di rifiuto vm_fault_enter: prot5, errore50, pagina firmata/validata senza taint, pager della dipendenza non approvata. Lettura vnode e parent identifica /System/Library/AccessibilityBundles/AccessibilitySettingsLoader.bundle/AccessibilitySettingsLoader. Non è un heap anonimo: il primo veto eseguibile osservato riguarda quel bundle. Sonde rimosse/detachOK, guest ripreso; una prima sonda aveva bloccato il proprio touch per doppia connessione QMP, interrotto soltanto quel subprocess e rimossa la sonda. Le prove successive usano connessione unica e nessuna modifica memoria.

Verificato intero rootfsRUN38 originale prima estrazione del bundle:44928B,SHA2564bfc3d07b1d2b79b020916da51f180718dfa479fb33632871fabf29631e4dee7,CDf5ffe668f412ca266f7fd44b554f2249ee6ada83,11pagine originali. Aggiunto come settima dipendenza sigillata/sola esecuzione, mai principal dei metadati. Tutti i read-only/VID/hash invariati, nessun grant ad altri bundle. Runtime6gruppi/26scenari PASS, inclusi scrittore/mapping/ultimo-bytealterato/dimensione errata della nuova dipendenza. Build kernel-axloader/link2 kernel6a11e9b4e1f23130258d145b3de70d3fe4291bc02ad21d381e0ee26223372cf5, zImage5d3deb58541b51c3dc368793b5bbb6b98ea1b7bed770409d739e9af264a580c4;141binding/474relocation, MAGLDR60/60. Guest164 in avvio con rootfs-sandboxd identico.

Helper nativi ownedv2 avviati davvero tramite /etc/launchd.conf submit in guest163, con drop setgroups/setgid/setuid501 verificato e attesa sleep. Test profilo: fileleggibileprima, sandbox_init originale, lettura negataEPERMdopo:PASS. Test estensione: issue genera198B,consume alterato ritorna0,originale0,release0; testFAIL, da indagare anche semantica consumer senza profilo (non prova di accesso con token alterato). Test negativo non produce ancora log acquisibile. Bootstraplaunchctl incontra ancheSIGBUS10 nel guest163; non considerare questo guest una build funzionale. Nessun helper/configdiagnostica nella consegna. Originali e tutte le copie precedenti conservati.

## Prova164 e servizi originali (18 ottobre, circa 12:10)

Con AccessibilitySettingsLoader sigillato, guest164 non riproduce il precedente SIGBUS: Foto procede e solleva nuovamente la precisa NSObjectInaccessibleException, `This application is not allowed to access Photo data.` Cattura originale objc_exception_throw, nessuna patch istruzioni, breakpoint rimosso/detach al termine: private-reference/analysis/ios6-run39-storage-20261017/PHOTOS-CASE-164.json. Questo è progresso del caricamento, non Foto risolta.

Identificati tccd e assetsd ancora disabilitati nel rootfs. Creata copia separata rootfs-photos-services con entrambi i plist originali riattivati, conservando copie disabled. SHA256 b69dc5e2f7c8595ffddc28c44e85d2321680b587571ef1d46131181ea8787374. Readback rawHFS conferma6binari critici identici al RUN38 e3plist (sandboxd,tccd,assetsd) identici ai rispettivi originali disabled. Nessuna DB TCC modificata o entitlement aggiunta. Guest165 con stesso kernelaxloader in avvio. Le immagini e kernel sperimentali non sono stati installati sulla microSD.


## Compatibilità scalare Sandbox (18 ottobre, 12:30)

Guest165 con i servizi originali tccd/assetsd riattivati ha esposto un panic reale nel Sandbox caricato a f1006468: vmov.i32 q8,#0 in kernel senza gestione NEON. L'audit completo dei due moduli trova solo due vere istruzioni vettoriali, vmov6468 e vstm6480, che inizializzano16byte; le altre116candidature sono metà di BL. AppleMatch non contiene FP, incluso helperARM. Non è prova che Foto abbia superato TCC: assetsd solleva ancora NSInternalInconsistencyException, `Application should be allowed to access the photo service, but can't.`

Aggiunta trasformazione opzionale esplicita armv7-no-kernel-neon-v1, vincolata all'intero donor approvato, bytes originali e paddingRX inutilizzato: NOP.W6468; B.W6480 verso1000; quattro STRr2 a offset0/4/8/12 e B.Wback6484. r2 è già zero nel percorso originale; preservati GPR/LR/SP/flag e16byte scritti, nessun uso successivo di q8. I cinque word cambiati sono elencati separatamente dalle474relocation. Il donor originale resta immutato, nessun check di autorizzazione rimosso, nessuna firma Apple dichiarata. Revisione indipendente con Capstone10014rami signed/boundary/random; tutti corretti. La prova CPSR dei test host è un modello statico, non esecuzione nativa.

Test loader28/28 PASS con donor originale, fixtureRUN40 e vero payload scalare, inclusa copia/hash/lifecycle; nuovi test verificano20byte soli, AppleMatch identico, tutti i binding/relocation invariati, rifiuto input/padding alterati. Kernel kernel-scalar/link2: SHA2562d31c652b453e476d7ab6ccd66ee7601fa14e9a109796626ff94dc978835ebd9; zImage2969d880d6936a5d84b91bcd91756278817423ba9e6578e7332f906b9ebef961,7301168B.141binding/474relocation sul secondo link, MAGLDR60/60 e kernel incorporato identico. Guest166 avviato con rootfs-photos-services per la verifica nativa successiva. Nessuna consegna funzionale o installazione fisica ancora; Foto non dichiarata corretta.


## Verifica nativa scalare e rifiuto IOKit (18 ottobre, circa12:40)

Commit806922b conserva il port scalare. In guest166 sono state osservate le vere istruzioni f1006480 e f1006484 con breakpoint hardware temporanei: r0..r14 identici, CPSR20000033 identico,16byte zero, bytes esterni e canary59414e41 invariati. Evidenza scalar-native-166/capture.json; tutti i breakpoint rimossi e VM ripresa. Non è più solo una simulazione host.

TCC raggiunge il vero daemon25, trova servizio valido e legge un audit token mobile dell'assetsd vivo; la richiesta SecTaskCreateWithAuditToken viene eseguita. Distinte100richieste non pertinenti di AssistiveTouch21 (correttamente NotFound) dalla richiesta assetsd65. Per quest'ultima IOServiceOpen ritorna e00002e2/NotPermitted; la sonda del vero mac_iokit_check_open, filtrata sulla credenziale reale del tccd25, ritorna EPERM1 con SP identico. File assets-open-166 e tccd-mac-open-166. Le precedenti prove apertura0 riguardavano AssistiveTouch, non tccd: nessun successo dell'API metadata per Foto è ancora acquisito.

La personalità AMFI originale usa AppleMobileFileIntegrityUserClient, mentre il nostro client aveva metaclasse LeoPhotosMetadataClient. Correzione minima del nome effettivo della classe C++, mantenendo stessi init/type0/metodo1, controlli token/vnode/credenziale, policy MAC originale e proprietà LocalManifestAuthority/AppleSignatureValidation=false. Nessun allow aggiunto, entitlement o consenso TCC inventato. Revisione indipendente conferma ambito; prova A/B167 con rootfs invariato b69dc5e2... in corso. Kernel-client-contract/link2 SHA4e04d843c8955054d45c5269aeb7af96a6f3ec555d5ebfbd53e48c5167fe3a5e; zImage070d476fbbd31405d6f858aba0c8214e05fcdb82c34ee5c7d715f259f9c38986;141binding474relocation/MAGLDR60/60. Testprovider52/52 con originali PASS. Foto rimane non dichiarata corretta, nessuna consegna sulla SD.

Note sulle sonde: una prima sonda generica non aveva inizializzato correttamente la sessione GDB; uscita timeout/detachOK senza breakpoint. Corretti handshake e cont esplicito QMP finale; un input normale era stato rifiutato perché il guest risultava fermo in QMP. Tutte le osservazioni successive registrano rimozione/detach; nessun dato, token, registro o istruzione guest riscritti.


## Versione PID autorevole (18 ottobre, circa12:48)

A/B167 conferma superamento del veto IOKit: il metodo1 riceve un vero token assetsd32, ma ritorna NotFound. Sonda successiva assets-copy-record-167 cattura assetsd41 con record originale verificato presente, CS101, vnode coerente e credenziale valida. Identificato offset errato della sola versionePID: codice C++stable legge p+270, mentre il vero proc_pidversion BSD legge p+26c. Nello snapshot26c=21 corrisponde al token;270=c0cdb604 è altro campo. Causa build: BSD CONFIG_EMBEDDED presente, IOKit assente, p_legacy_behavior condizionale in proc_internal.h sposta di4byte la coda. Revisione indipendente conferma tutti gli altri campi usati dal provider precedono la divergenza e restano coerenti.

Sostituita soltanto la lettura diretta con proc_pidversion(p), sotto il proc_lock già esistente. Non rimosso il controllo di versione/riusoPID. Regressione sul vero corpo stable con campo decoy/layout diverso: RED sull'originale, GREEN col bridge; include tokenPID/versione/UID/RUID sbagliati, credenziale sostituita, mancanzaCS_HARD, exec/exit, vnodeVID e record revocato. Provider completo53/53 con originali PASS. Kernel-pidversion-accessor/link2 SHAb9dede3f8a0833ab55b8fae4a2b25684099d24e631629e232918a2566927c8b0, zImage4eb0632aab080e708913d6b850e61bd6d42258069ffb76a89ebdb92c39d32447;141binding/474relocation, MAGLDR60/60, guest168 in avvio.

Guest167 raggiunge lockscreen autentica visibile in later.png,1145frameDIRECT/0CPU al campione243s; le precedenti catture nere erano durante caricamento prima dell'interfaccia stabilizzata. Questo non è prova del telefono né di Foto corretta. Tutti gli originali/guest precedenti conservati; microSD fisica non presente tra i volumi e non scritta.


## Dati dei formati Foto (18 ottobre, ripresa15:54)

Guest168 metadata-assets-168 conferma metodo1 originale chiamato da tccd: token assetsd47/versione39, risultato0/SP identico e521byteXML dei soli entitlement originali (Photos e AddressBook nell'array TCC). Il nuovo accessore supera quindi il rifiuto NotFound precedente. Assetsd prosegue fino a inizializzazione PLAssetFormats, poi SIGBUS10 a cache3637b2c4, ldr[r0] con r0=0. Osservazione hardware assets-null-168 conferma tabella null, non la precedente eccezione di autorizzazione.

Disassembly originale assets-formats-lookup.dis: prima MCCopyCheckpointValue(ImageSpecifications), poi fallback su /System/Library/Lockdown/Checkpoint.xml; se entrambi assenti il codice lascia la tabella nulla e la legge. Catalogo HFS conferma quel file mancante; esiste invece l'originale /System/Library/CoreServices/Checkpoint.xml,49541B,SHAdd7365d25ebb33c49b1504cfae61c59812012cf1152c888a07b403c9fda48844,con ImageSpecifications lista24elementi/12formati. Checkpointd originale è disabled.

Tool tools/leo-rootfs/photos-formats autentica l'intero sorgente, conserva esattamente il solo array originale e genera fallback minimale9495B,SHA8f938b9787aba3d1ca6316c49592f3fa1cf8ca08c753cf019fe37854b6571200. Non importa le altre capacità hardware contenute nel grande plist. Due regressioniREDprima,poiGREEN; mutazioni sorgente respinte. Aggiunto solo il nuovo file root:wheel0644 a una nuova copia privata rootfs-photos-formats, SHAba6882c9835dd8cd57a3c55d1f9ae56fe1ee8b46fb96f3ffd96df807d5d06fed. FSCKreadonly0/volumeOK (rdisknegato,fallbackblockOK);10binari/plist/risorsa originali byteidentici al parent. Inverso documentato: rimuovere soltanto il nuovo fallback da questa copia o ripristinare parentimmutabile. Nessun binario/firma/DB TCC modificato.

Guest169 creato con kernel-pidversion-accessor identico e nuovo rootfs, avviato alla ripresa15:54locale. Guest168 preservato in pausa. Foto e wallpaper ancora da verificare funzionalmente prima della consegna; non dichiarati risolti.


## Classe UI del modello HTC Leo (18 ottobre, circa16:05)

Guest169 mantiene assetsd27 vivo: il precedente fault PLAssetFormats non si riproduce dopo il fallback originale. Foto raggiunge schermata iniziale ma backboardd13 la termina con kill(SIGKILL9): cattura photo-kill-sender-169 conferma mittente/stack, nessun segnale bloccato. Due snapshot di Photo mainthread a3s/12s identici: cache3106b1e2, trap di CFEqual con argomentoNULL, chiamante PL36310a86 dopo MGCopyAnswer(DeviceClass). La disassembly CFEqual-null.dis prova il trap intenzionale, non lentezza normale. L'handler undefined del port non completa qui una normale terminazione finché interviene il watchdog; non è stato modificato per mascherare il bug.

MobileGestalt nativo determina la classe da prefissi hw.machine iPhone/iPod/iPad/AppleTV/iFPGA. Cattura device-class-input-169 all'ingresso confronto legge realmente `HTC Leo` (non un ID Apple), che resta sconosciuto e produceNULL. Aggiunto adattatore locale esatto per quel solo modello: conserva hw.machine/ProductType/InfoHTCHD2/seriale, classifica come famigliaUItelefono usando il percorso enum1 originale. Nessuna capacità radio/camera o autorizzazione inventata. Tool tools/leo-rootfs/htc-device-class autentica l'intero cache RUN38 unsigned, modifica soltanto38631680(4B) e62BpaddingRX38630800:CBZnullreplay,8LDRB/CMP/BNEinclusoNUL,match->originalphone386316b0,mismatch->MOVWoriginale+38631684. Nessuna call/SP/LR/r1-r14modifica, letture fermate al primo mismatch; testREDpoiGREEN e confronto completo cache/mutazioni.

Outputcache99cba4a9b24480cab864a8c3a598f26c48097ce993065138a4fa95122eff9f0d:nuovo pin distinto, non firmaApple. Generatoremanifest mantiene il pinRUN38 e ammette solo questo secondo hash verificato; restituisce identitàeffettiva e rigenera tutti37591hash di pagina, esattamente2diversi. Rootfsseparato rootfs-htc-phone SHAd88e1333b85a23e173476f27bbfe4cc545d3f9f61a86dd111646e94afa61c921;readback cacheinterobyteidenticooutput e inverso2pagine. Kernelcompatibile in compilazione; nessun esperimento sulla SDfisica. Foto non ancora corretta funzionalmente.

Nota sonde: il primo psignal usava per errore un indirizzo precedente inserito a mano e non ha intercettato nulla(timeout/rimosso/detachOK). Corretto con indirizzo risolto80368654; prima catturato normaleSIGSTOP17, poi filtroSIGKILL9 e vero mittentebackboardd. Nessun registro/istruzione/risposta guest riscritti.


Revisione indipendente del port HTC: Capstone e2057casi separati (tutti i prefissi terminati,255mutazioni per ciascuno degli8byte,NULL,modelli diversi) confermano destinazioni,nessuna lettura oltreNUL e r1-r14/SP/LR preservati. La classeUI cambia per tutti i consumatoriMobileGestalt del soloHTCLeo, non soloFoto; nessuna emulazione di hardwareApple dichiarata. Nuovo kernel-htc-phone/link2 SHA31d5c226e2dfd7e12f7152a36a6bc442c696be9164eac4b2da318352e4fcea76,zImage60b84657f94c3d81b057af1fd5d64d795fa5f7a85816851cc4c474052d67d7b3,7301168B;141binding474relocation/MAGLDR60/60/incorporamentoidentico. Guest170avviato,copia169preservatainpausa.

TestVM10/10PASS e loader28/28PASSconoriginali/payloadreale. Il primo testpagehash aveva ancora fixturecacheRUN38, rifiutata correttamente dal nuovo manifest; corretta alla copiahtc-phoneattiva,nessun hashcheck indebolito. Un primo script di sostituzione percorso non aveva trovato la stringa e si è fermato prima di modificare il file; ripetuto col percorsoesatto. Manifestdiff contiene soltantoSHA256integrale e2SHA1pagina,oltrecommento. Nessun altrohashdi pagina cambia.


## Collaudo funzionale Foto e grafica — 18 ottobre, 16:37

Il guest170 usa esattamente il kernel `kernel-htc-phone/link2` e il rootfs candidato `rootfs-htc-phone`: Foto originale si apre alla schermata Albums e rimane viva (pid28), insieme ad assetsd27 e tccd25. Le riaperture dalla Home e dopo il normale blocco/sblocco non riproducono i precedenti abort/panic/watchdog. Le catture `probe170/photos-open.png`, `photos-second-open.png` e `photos-after-consent.png` documentano il risultato. Questa è prova QEMU, non verifica sull'HTC.

Il normale tentativo Home+Power ha anche prodotto un vero screenshot: `/private/var/mobile/Media/DCIM/100APPLE/IMG_0001.PNG`,35475byte,320x480. Non era presente nella base. Una copia in sola lettura delle pagine RAM-COW conferma immagine PNG valida, record ZGENERICASSET completo e album Camera Roll con conteggio1 nel database scritto nativamente. Il dialogo TCC di SpringBoard è stato accettato attraverso il pulsante OK originale solo nel guest; nessun database di consenso è stato fabbricato o inserito nella consegna. Evidenza `probe170/photos-runtime/inspection/`.

Limite ancora osservato: il processo Foto già aperto non ha aggiornato l'elenco dopo quel salvataggio. Il tentativo di chiuderlo dal multitasking non ha effettivamente creato un processo nuovo (pid28 invariato); quindi il nome della cattura `photos-fresh-process.png` non prova un riavvio. Non considerare risolte le notifiche di aggiornamento in tempo reale.

Per verificare la lettura di un'immagine senza fabbricare asset, creato guest172 dalla vera copia RAM del guest170, chiusa offline con fsck su un clone separato. Il primo guest171 aveva correttamente rifiutato la copia ancora dirty, poiché il locator ammette solo HFS pulito: nessuna modifica a tale requisito. Snapshot originale e tentativo171 conservati. Guest172 avvia la stessa coppia kernel/cache, mostra **Camera Roll (1)**, miniatura e visualizzatore **1 of 1** con lo screenshot autentico. Catture `probe172/photos-saved-library.png`, `camera-roll.png`, `photo-opened-fullscreen.png`. La scritta No Photos contenuta nell'immagine a schermo intero appartiene allo screenshot salvato, non alla UI attuale: sono visibili i controlli Camera Roll/1of1/trashedit del visualizzatore. Nessuna immagine o database di test va nella consegna.

Sfondi: selettore stock, anteprima, Set Both e risultato reale sulla Home verificati nello stesso guest170 (`wallpaper-list`, `wallpaper-preview`, `wallpaper-set-options`, `wallpaper-applied-home`). Note si apre, mostra tastiera e accetta tocchi; Spotlight si apre dopo Note con tastiera leggibile. Non sono misure FPS hardware né prova del miglioramento degli stutter sul telefono.

Grafica: log a603s con10455frameDIRECT,CPU0,PPP10457completati/0timeout/0failure. Successiva lettura GDB **solo RAM** dopo Note/Spotlight conferma16620frameDIRECT/CPU0,`leo_bgra_active=1`,`leo_graphics_faulted=0`,`leo_graphics_late_pending=0`. Evidenza `processes-170-after-notes/capture.json`; nessuna scrittura registri/memoria o chiamata di funzione guest, detachOK. Quindi in questa prova reconfig BGRA8888 è attiva e non viene usato il fallback CPU; rimane necessaria verifica prolungata sull'HD2.

Verifica finale eseguita nuovamente sui sorgenti attuali e fixture originali: provider53/53,VM10/10,loader28/28,DeviceClass2/2,ImageSpecifications2/2, tutti PASS e nessuno skip. FSCK readonly del rootfs candidato exit0/volumeOK; readback finale18membri PASS, binari originali critici invariati, cache e fallback ai soli hash previsti, helper/job/testPNG assenti (`rootfs-htc-phone/FINAL-READBACK.json`, `FINAL-FSCK.json`). La mancata apertura raw-device è seguita dal fallback block-device riuscito, non da un fsck saltato.

Preparazione consegna RUN41 completa in una directory nuova, con tre cartelle `ios6`, `IOS7`, `XNU6P` e kernel/rootfs accoppiati. RUN38/RUN40 e tutti gli originali restano conservati. Nessun caricamento online; microSD fisica non presente tra i volumi durante questa verifica e non modificata.

Restano espliciti: aggiornamento live degli album non corretto; persistenza runtime al riavvio non implementata (RAM-COW volatile); percentuale batteria nativa e controllo caricatore non risolti, uscite caricatore invariate; WiFi/audio/modem/GPU non disponibili. Non convertire la stima BB81100 in percentuale misurata e non abilitare ricarica senza profilo termico/correnti verificati e prova fisica. Power istantaneo già confermato dall'utente nelle build precedenti è conservato; RUN41 richiede nuova prova sul telefono.


## Installazione fisica autorizzata RUN41 — 2026-10-18T14:48:39.668809+00:00

Richiesta diretta dell’utente dopo la preparazione: «Ho messo la microsd. Copiami la RU41 nella microsd». MicroSD identificata con UUID00000000-0000-0000-0000-000000000000,FAT32,disk5s1. Backup verificato di tutte le tre cartelle,sidecar e log aggiuntivi in `/workspace/HD2/Build e consegne/Backup microSD/PRIMA-RUN41-20261018T144204Z`. Precedente coppia RUN38 e log36cf104e… preservati; log decodificato separatamente,non confonderlo con un test RUN41.

Staging di tutti i quattro file,controllo assenza modifiche concorrenti,attivazione rootfsprima/kernelultimo,sync e rilettura completa SHA256 riusciti. Ricevuta installazione-completata in private-reference/analysis/ios6-run41-sd-install-20261018,sul Mac in consegna e backup e come BUILD-RUN41.json sulla scheda. Avvio MAGLDR:XNU6P,poi AD SD. Scheda lasciata montata,nessun’altra cartella rimossa o caricamento online. La copia non è una prova hardware di Foto o della grafica.
