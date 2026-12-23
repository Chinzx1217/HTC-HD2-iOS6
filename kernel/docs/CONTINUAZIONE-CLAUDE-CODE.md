# HTC HD2 / iOS 6.1.6 — stato per continuare da Claude Code

Aggiornato il 18 ottobre 2026 con lo stato RUN41; cronologia RUN30–40 conservata sotto. Leggere questo file prima di modificare il progetto; aggiornare il diario sotto a ogni risultato verificato.

## RUN41 installata sulla microSD — 18 ottobre 2026

Su richiesta diretta dell'utente «Ho messo la microsd. Copiami la RU41 nella microsd», installata l'intera coppia RUN41 nelle tre cartelle ios6/IOS7/XNU6P. I quattro file sono stati riletti dopo sync e coincidono con il manifest:rootfsd88e1333…,zImage60b84657…,startup2ed98b85…,logvuoto2ff20dcb…. UUID00000000-0000-0000-0000-000000000000,disk5s1. La scheda è rimasta montata.

Backup completo verificato delle cartelle precedenti,sidecar e log hardware: `Build e consegne/Backup microSD/PRIMA-RUN41-20261018T144204Z`. ROOTFS precedente9f9a150d… e kerneld3b7b5b2… corrispondono alla RUN38; il log precedente36cf104e… contiene2047record ed è stato preservato/decodificato. Non attribuire quei risultati alla RUN41. Ricevuta `private-reference/analysis/ios6-run41-sd-install-20261018/INSTALLAZIONE-COMPLETATA.json`,copia nel backup,in consegna e `BUILD-RUN41.json` sulla scheda. Nessuna altra cartella rimossa e nessun upload. Il successivo passo necessario è il test sull'HTC avviando MAGLDR XNU6P,poi AD SD.

## Stato corrente RUN41 — 18 ottobre 2026 (prevale sulle sezioni storiche)

Worktree corretto: `/workspace/HD2/private-reference/worktrees/claude-run34`, ramo `codex-run41-photos-native`. Ultimo commit funzionale `395a454e`, rendiconto verificato `6d5ee52`. Leggere `docs/ios6-run41-progresso-2026-10-18.md` prima di proseguire. I vecchi rami RUN38/RUN39 descritti sotto non sono lo stato corrente.

Consegna normale completa locale: `Build e consegne/HD2 - RUN41 - FOTO E GRAFICA/`, tre cartelle ios6/IOS7/XNU6P. Kernel31d5c226…,zImage60b84657…,rootfsd88e1333…. Kernel e rootfs devono rimanere accoppiati: il nuovo manifest autentica il cache HTC-phone99cba4a9…. Origini e copie inverse sono conservate nella directory privata `analysis/ios6-run41-runtime-integrity-20261017`; non ripristinare un cache diverso lasciando il nuovo kernel.

Risultato nativo QEMU170: Foto originale si apre e rimane viva, servizio assetsd vivo, screenshot reale PNG e record database creati. QEMU172 avvia una copia privata di quel salvataggio e mostra Camera Roll(1), miniatura e immagine a schermo intero1of1. Foto non è più ferma al precedente errore TCC/CFEqual-null. Apertura e lettura immagine sono verificate nell'emulatore; non dichiarare prova hardware né aggiornamento live risolto. Il processo già aperto non ha aggiornato l'album dopo il salvataggio. Il tentativo UI di chiuderlo non l'ha effettivamente riavviato (pid28 invariato): non dedurre un nuovo processo dal nome photos-fresh-process.png.

Delta: originali Sandbox/AppleMatch con port scalare circoscritto della sola inizializzazione16B; client metadata con metaclasse nativa,proc_pidversion autorevole sotto lock; plist originali sandboxd/tccd/assetsd riattivati mantenendo disabled; solo ImageSpecifications originale ripristinato nel fallback; classeUIphone del solo modello esatto HTCLeo senza cambiare hw.machine. Tutti i controlli di integrità e lifecycle descritti nel diario restano obbligatori. Nessuna firmaApple o concessioneTCC fabbricata.

Sfondi stock SetBoth e risultato Home verificati. Dopo Note/tastiera/Spotlight:BGRA8888attivo,16620DIRECT/CPU0,faulted0,late_pending0; non certifica recuperoPPP/stutter sul telefono. I95test host attuali passano senza skip; kernel141binding/474reloc,MAGLDR60/60,HFSreadonlyOK,18readbackPASS. La consegna non contiene helper,job,PNG o DB di test.

Priorità rimaste: prova HTC della coppia completa; aggiornamento live della libreria Foto (indagare il percorso nativo PLChangeHub/notify senza inventare grant); persistenza solo dopo i bug,non attivare scrittureSD come effetto collaterale. Batteria percentuale/ricarica e WiFi restano aperti:nessuna percentuale stimata presentata come calibrata e nessun comando caricatore. Freedreno/GPU lasciati intatti. La microSD fisica non era montata durante la consegna RUN41; nessuna copia/eject/upload eseguiti.

## RUN38 installata sulla microSD su richiesta esplicita (17 ottobre 2026)

L’utente ha chiesto «Metti l’ultima build sulla microsd per favore»: autorizzazione attuale alla copia della build completa, successiva ai vecchi divieti storici. RUN38 installata nelle tre cartelle ios6/IOS7/XNU6P; quattro file letti di nuovo e SHA256 uguali al manifest congelato. Log nuovo per la prossima prova. Backup completo e verificato delle tre cartelle precedenti, inclusi log e originali, sul Mac: `Build e consegne/Backup microSD/PRIMA-RUN38-20261017T113606Z`. Nessuna altra cartella della scheda rimossa, nessuna espulsione. UUID00000000-0000-0000-0000-000000000000. Ricevuta `private-reference/analysis/ios6-run38-sd-install-20261017/INSTALLAZIONE-COMPLETATA.json`; altra copia nel backup e BUILD-RUN38.json sulla scheda.

Avvio MAGLDR: XNU6P, poi AD SD. ROOTFS9f9a… e zImage d3b7… invariati dalla consegna RUN38. Nessun aggiornamento leggero richiesto. La correzione ACR del commit d4a98f7b è solo nei sorgenti: non è in questo kernel; percentuale e controllo di ricarica restano aperti, come Foto. Questa copia non è una prova hardware del funzionamento.

## Batteria BB81100 — nuova indagine (17 ottobre 2026)

Ramo corrente `codex-battery-profile-study`, checkpoint50e88b0 da f486bba. L’utente identifica BB81100,1230mAh stock. Leggere `docs/ios6-batteria-BB81100-2026-10-17.md`: tool offline con curva1230 esplicita,576 confronti con C originale, nessuna percentuale UI o controllo di carica implementato. Una correzione reale di sola lettura nel decoder preserva ACR unsigned0..65535 secondo DS2746; fixture C++ reale RED/GREEN. La corrente resta signed. Nessun registro/GPIO toccato, nessuna nuova build ARM prodotta. RUN38 sulla scheda è conservata.

Il log fisico corrente è invariato;12 record completi, tutti VBUS assente e corrente negativa, PORF impostato. Manca la misura con cavo collegato richiesta dall’utente prima di abilitare ricarica. Non inferire SOC dall’ACR con origine non calibrata, non copiare l’ID ottenuto da temp_adc. Il profilo dichiarato consente la stima stock, non prova la calibrazione o la capacità residua. Priorità future Foto/persistenza restano come sotto.

## RUN39 CODEX — studio Foto e persistenza (17 ottobre 2026)

Sezione corrente: ramo `codex-run39-photos-storage-study`, checkpoint iniziale `02eab2e` da RUN38 `34d649c`. **Nessuna nuova patch/build:** RUN38 e microSD non modificate. Leggere `docs/ios6-run39-foto-storage-2026-10-17.md` e `docs/research/run39/` prima di lavorare su Foto.

Esperimento controllato QEMU147/148: stesso kernel e sei data fork applicativi/servizi/cache invariati; scheda virtuale 4→32 GiB, HFS realmente 1.66→3 GiB, libero iniziale 146→1518 MiB. Stessa NSObjectInaccessibleException «This application is not allowed to access Photo data.», chiamante canonico 0x3630d65c. Lo spazio aggiuntivo non elimina il primo blocco; database e vincoli successivi non sono ancora validati. Le VM sono ferme; l’immagine ingrandita è solo esperimentale.

Nuovo percorso candidato: genuine Sandbox+AppleMatch, provider locale autenticato per i sette import AMFI (sei funzioni+metaclass) e lettura SecTask separata. Non implementato: richiede credenziali con lifecycle/integrità reali, test negativi, verifica ABI/hook e identificatore derivato. Non usare grant/token inventati o alias C++ per sola somiglianza dei nomi. La transizione cs_allow_invalid è un punto da chiudere prima di attribuire metadati privilegiati.

Persistenza solo progettata, da implementare dopo i bug come richiesto: oggi COW RAM volatile ~28.57 MiB, non scrive i cambiamenti su SD. Proposta overlay durevole separato, poi valutazione `/private/var` journaled; vedi piano e limiti di flush/power-cut. **Non abilitare scritture persistenti come effetto collaterale dello studio Foto.**

## RUN38 CODEX — produzione conservata (17 ottobre 2026)

Questa sezione prevale sulle istruzioni storiche RUN30–37 sotto. Kernel corrente: worktree `private-reference/worktrees/claude-run34`, ramo `codex-run37-audio-failfast`, commit produzione `72ef94fd` (include `7974dc12`). Leggere `docs/ios6-run38-responsiveness-2026-10-17.md` per risultati e hash. L’utente ha confermato sul telefono Power immediato con RUN37: preservarlo. RUN38 aggiunge errore audio rapido comune, copia frame contigui e hardening delle pagine del nuovo SpringBoard; QEMU142 positivo, QEMU143 codice alterato rifiutato con SIGBUS10.

Wallpaper integrato dall’altro worktree `run23-touch-senza-wifi`, ramo `ios6-run33-photos-wallpaper`, commit `4eb443a`; salvataggio nativo e proprietà root verificati. Foto autentico resta bloccato da AMFI/Sandbox/TCC, nessun falso grant. BGRA reconfig già attivo nel log fisico (808 direct, CPU0); non reintrodurre RGB565. Build completa locale nuova, nessun upload, nessuna cancellazione/eject. L’utente ha copiato RUN37 manualmente; l’installazione automatica SD fu respinta da auto-review per un precedente divieto: non bypassare.

## Entrata storica RUN30 (superata)

La directory generale NON è un repository Git. La build normale XNU6P si sviluppa qui:

```sh
cd "/workspace/HD2/private-reference/worktrees/run23-touch-senza-wifi"
git status --short
git branch --show-current
git log -8 --oneline
```

Il nuovo lavoro parte dal ramo `ios6-run31-bugfixes`, creato dopo il commit di questo documento. Checkpoint consegnato: `78148bf`, ramo conservato `ios6-run30-pacing`. Sorgente del kernel RUN30: `484da4e7`. Fix Power: `f551230f`. Checkpoint precedente: `9a967ed`.

**Attenzione:** `/workspace/HD2/xnu-hd2` è un altro worktree dello stesso Git, sul ramo Wi-Fi `ios6-run29-wifi`, commit `9ac4fd0f`. NON scambiarlo con XNU6P. Nessuna nuova modifica Wi-Fi è inclusa nella RUN30 normale. I file __pycache__ non tracciati sono residui dei test: non cancellarli o includerli nei commit.

## Richiesta attuale e vincoli

L'utente è al lavoro e potrà provare sul telefono alle 13. Continuare autonomamente con attenzione; prima delle modifiche, salvare documento e commit. Vuole correzioni funzionali e build COMPLETE, non altre consegne di sola diagnostica. Non chiedere approvazioni tecniche di routine.

- Conservare tutti gli originali, build, log, rami e worktree; rendere ogni modifica reversibile.
- Non rimuovere/espellere automaticamente la microSD. Nessun lavoro sul Desktop.
- Non toccare GPU/freedreno: un altro gruppo se ne occupa. MDP PPP 2D già presente.
- Non cambiare caricatore/ricarica: mancano limiti verificati, batteria opzionale.
- Nessuna firma Apple falsificata, nessuna disattivazione globale delle protezioni.
- Nessun finto grant TCC o finto successo sandbox, nessuna falsa etichetta modem connesso.
- Upload RUN30 su GoFile autorizzato specificamente e già concluso; non pubblicare automaticamente nuove build.
- QEMU NON è prova hardware. Non dichiarare risolti i difetti fisici senza prova sul telefono.

## Consegna congelata RUN30

`/workspace/HD2/Build e consegne/HD2 - RUN30 - POWER E CADENZA/`

- `BUILD COMPLETA/` contiene le tre cartelle `ios6`, `IOS7`, `XNU6P`.
- `INIZIA QUI.txt`, `RENDICONTO.md`, `MANIFEST-BUILD.json`, `MICROSD-VERIFICATA.json`, `VERIFICHE/`.
- `BACKUP MICROSD PRIMA DI RUN30/` conserva RUN29; RUN29 completa e RUN28 sono in cartelle separate.
- `CONDIVISIONE TELEGRAM/HTC-HD2-iOS-6.1.6-RUN30P-COMPLETA.zip`, 772890704 byte.
- SHA256 ZIP: `277455c94aa99c6821bbe03d21e8e9a736af14e12983acd9796a75f4d4968661`.
- GoFile autorizzato: https://gofile.io/d/oTCRUzyf ; STATUS.txt e SHA256SUMS.txt separati. Upload verificato con MD5 restituito dal server; credenziali guest solo in private-reference/analysis/gofile-run30-20261016/, MAI includerle in pacchetti o documenti pubblici.
- Kernel zImage RUN30: `a77cfa253f3d00714008f55b09338217992bc19eac5cf635c3030e6335a7bba9`.
- ROOTFS f46 invariato: `f46e24a13d6f3a9ee204717ae39bb43caadf6da733ac6f34aaf8be48c43786eb`, 1782611968 byte.
- Startup XNU6P: `2ed98b858b77c5f6e341a25e683c3be94290f5baff9651501d903cc3f7b1096b`, 55 byte.
- Ultima scheda verificata: `/Volumes/SENZA NOME`, FAT32, UUID `00000000-0000-0000-0000-000000000000`. Ricontrollare identità e mount prima di scrivere; potrebbe essere stata rimossa fisicamente dall'utente.

## Stato: cosa è provato e cosa no

Il vero HTC ha già raggiunto lockscreen/Home originali, touch, Impostazioni/Info, Home e riconoscimento Power con la base precedente. La conferma della nuova RUN30 sul telefono è ancora pendente.

### 1 e 2 — Spotlight e pagine Home a scatti

RUN30 corregge un difetto dimostrato: il timer si riarmava a +16667us DOPO IPC e logging, accumulando ritardo. Ora usa deadline assolute per generazione e salta slot scaduti senza raffiche; timestamp realmente letti, un send per callback, proprietà SEND rights invariata. Fonte `IOS7LeoDisplay.cpp`, test `test_vsync_deadline.py`, commit `484da4e7`.

49 test host, ARM RELEASE, MAGLDR60/60 e QEMU probe81 passano. QEMU: Home, Spotlight con tastiera, ritorno Home con swipe e seconda pagina Stocks/Utilities. Alcune catture a8s erano intermedie: non chiamarle successo finché assestate. Non c'è confronto FPS fisico controllato.

Bottleneck da indagare (NON ancora correzioni): `primaryLock` viene tenuto durante il present sincrono e anche durante il DMAwait. Prima di liberarlo, dimostrare lifetime di backing/mapping, serializzazione, snapshot completo e nessuna race col prossimo disegno. Non abbassare semplicemente timeout o forzare completamenti. Dati RUN28W fisici:17151 directPPP, copieoutput0, fallbackCPU0; media backend15.038ms: copy2.319, clean0.125, PPP4.828, DMAwait7.733; massimo DMAwait269.043ms include possibile descheduling. NON sono FPS UI. BGR/BGRA verso RGB565 è già nel PPP hardware, non lavoro nuovo.

### 3 — Searching...

Aperto: è la telefonia/CoreTelephony/modem non implementata, non lo stato Wi-Fi. Non nascondere l'assenza con uno stato connesso fittizio. Riattivare CommCenter senza driver iPhone compatibili non è una soluzione dimostrata.

### 4 — Touch dopo inattività/blocco automatico e Power

RUN29 `f551230f` invia subito microP cmd0x26/data0 sul rilascio breve Power (<1s), fuori dal lock GPIO. Latch contro richieste di luminosità arretrate, massimo3 tentativi off, wake nativo prevale. Intento/requestedKnown persistono anche se I2C fallisce: prima il primo errore512/-4 rendeva Power1 NotReady e conservava lo stato sbagliato. Nessun reset o spegnimento del touch.

Due cicli manuali probe80 e uno probe81: nero con reale microP emulato a circa169/172/162ms dal rilascio, lockscreen al wake, sblocco touch. Non è prova del telefono. In probe81 il primo screenshot10s dopo wake era ancora nero; quello successivo dopo altri18s era lockscreen: non spacciare questi tempi host per latenza fisica.

Blocco AUTOMATICO NON riprodotto: base plist `SBDisableAutoDim=true`, `SBAutoLockTime=-1`. La sola scelta1Minute da Impostazioni nel probe80 non ha prodotto off dopo90s. Prossimo esperimento utile: clone ROOTFS/SD solo QEMU con override auto-dim rimosso e vero auto-lock nativo, prima di proporre fix al touch. NON alterare la RUN30 congelata. Linux `board-htcleo-ts.c:601..638` spegne il touch al suspend e resetta/rileva/abilita al resume; il nostro driver non lo spegne e continua polling. Copiare quel reset senza causa verificata può introdurre regressioni.

Ultimo log fisico: `private-reference/analysis/ios6-run28W-phone-20261016-071921/`. CRC tutte1820righe validi, singolo bootW, root letto integralmente f46. K1 inizialmente queue aperta e contatti letti; molti ff idle sono pacchetti invalidi, non prova di contatti persi. Ultimi Power mostrano off richiesto circa8s dopo il tasto; mancano nuove prove di touch dopo wake della buildP.

### 5 — Cambio sfondo, Foto, screenshot

Aperto. Eccezione nativa PhotoLibrary: `NSObjectInaccessibleException: This application is not allowed to access Photo data.` Il tccd stock è disabilitato. Un esperimento isolato che riattivava SOLO il daemon originale abortisce `sandbox_init("com.apple.tccd",1,...)`: `__mac_syscall("Sandbox",1,args)` torna ENOPOLICY103, “Policy not found”. CONFIG_MACF è1 ma la policy Sandbox non è registrata nel port.

Il profilo autentico tccd ESISTE dentro `/usr/libexec/sandboxd`:1586byte, SHA256 `e20d9547bd296a43abb9611f1cd67499296ceee066ca9d69e6d0ca69ace28b06`. sandboxd stock disabilitato offre HostSpecialPort14. Riattivare i servizi o creare un file.sb non implementa l'enforcement kernel mancante.

Donor `kernelcache.n88.macho` contiene Sandbox211.11, AppleMatch e AMFI; Sandbox è già linkato al donor e stripped.135import names compatibili NON verificano ABI, hook MAC, layout proc/vnode o dipendenzeAMFI. Passo autentico: audit offline e rebinding/port corretto; nessun stub che ritorni successo, grant inventato o bypass globale. Esperimento tccd ROOTFSa1ff escluso dalla consegna. Evidenza: `private-reference/analysis/ios6-run28-wallpaper-20261016/` (`RUNTIME-EXCEPTION.json`, `TCCD-INIT-FAILURE.json`).

### Wi-Fi e altri

Main worktree commit `9ac4fd0f`: scanner OCP salta solo backlink a bus antenati verificati, test sanitizzati e build ARM passati; NON confezionato/coperto da prova fisica. Log identifica BCM4329, stageA OK e cleanup OK, vecchio B0-15 al backlink radice. Nessun firmware/F2/RF/netif attivati. Tenerlo separato dal fix normale. Audio/Bluetooth/percentuale batteria reale non pronti. Nessuna nuova logica caricatore.

## Comandi di verifica e build

DENTRO il worktree normale:

```sh
python3 -m unittest discover -s tools/leo-rootfs/abort-diag -p 'test_*.py'
LEO_BUILD_LINK=/home/builder/.cache/xnu-hd2-run23-touch-src tools/build-leo.sh release
git diff --check
```

Non fare clean né cambiare a caso l'ottimizzazione: globalO0, solo5oggetti O2 già collaudati (`leo_scanout_fast.o IOS6LeoPPP.cpo IOS7LeoHFSFile.cpo leo_cow.o fat_locator.o`). Il tentativo RUN27P con modifiche a VM/quote diagnostiche/frame profiling provocava fault di childlaunchd/backboardd sul telefono: non reintrodurre quel ramo.

Packaging ed emulatore (percorsi riferiti alla directory generale):
- `private-reference/analysis/qemu-hd2-ls-20261013/rebuild-probe81.py`: copia/adatta per prossimo numero libero (82), non sovrascrivere. Usa oggetti del worktree normale e backup VM prima di MAGLDR. `ssh hd2vm` deve essere disponibile.60check e byte equality kernel incorporato.
- `prepare-run21-sd.py N`, poi `patch-run21-sd.py N`: clone SD e patch ROOTFSf46, hash integrale.
- BIOS ATAG rel_path XNU6P a0x124..0x180 come negli script/evidenza della sessione; non usare path Wi-Fi.
- QEMU provato: `private-reference/analysis/qemu-hd2-run16-20261013/bin/qemu-system-arm`.
- Machine htcleo, displaynone, backend adreno soft invariato; QMP socket `/private/tmp/hd2-ios6-lsN.sock`.
- `capture-probe.py N nome`, `snapshot-probe.py N` (prima di quit), tool `private-reference/qemu-hd2/tools/{touch,keys,qmon}.py`.
- Touch: `swipe:70,724,430,724,4000` sblocca; tap è `405,540,120`, NON `tap:...`.
- Power QMP `f12:220`; Home `home:200`; attendere/catturare UI assestata. qmon NON ha comando sleep, keys/touch sì.
- Chiudere QMP `quit` e controllare exit0 del processo. Tutti i probe80/81 sono chiusi.

## Workflow e consegna

1. Scrivere ipotesi e piano piccolo, riprodurre il difetto prima di cambiare codice.
2. RED/GREEN sui metodi reali C/C++ con ASan/UBSan; suite interessata, ARM RELEASE e revisione indipendente finale.
3. QEMU boot e regressioni Power/Home/touch; nessuna fake UI per simulare successo.
4. Build completa in nuova cartella numerata sotto Build e consegne, con provenienza e limiti.
5. Prima di scrivere SD: controllare UUID, acquisire/verificare log e backup file precedenti; scrivere, sync, leggere e confrontare hash. Non espellere.
6. Aggiornare questo file e il diario; commit espliciti, mai git add indiscriminato su artefatti/cache.

Ambiente Codex attuale read-only: mutazioni, compilatori e heredoc richiedono exec require_escalated; è un vincolo dello strumento, non una richiesta di approvazione ripetuta all'utente. Usare rg per cercare. Non stampare tree.json dei riferimenti Linux: è una singola linea enorme. Evitare glob zsh su path inesistenti. Non git clean, reset --hard o cancellazioni di worktree.

## Diario da questo checkpoint

- 16ottobre09:00: documentati tutti i bug, prove e vincoli prima delle nuove modifiche. RUN30 e archivio pubblico preservati. Si riparte da9a967ed/f551230/484da4e/78148bf con nuovo ramoRUN31.

- RUN31 Task1: aggiunta API sincrona di consumo sorgente al backend PE, senza ancora collegarla al servizio. Test reale8scenari RED/GREEN, suite50/50, ARM RELEASE101225 exit0. Piano docs/superpowers/plans/2026-10-16-run31-scanout-wait.md; proseguire Task2 lease/lock. Le analisi parallele sono nei rispettivi private-reference/analysis/ios6-run31-*; gli agenti hanno raggiunto un limite di utilizzo, quindi controllare artefatti/progressi e QEMU82 prima di riprenderli.

- RUN31 Task2: collegata notifica PE al servizio con presentationLock separato, private presentReferences e scanoutInFlight. Test vero con thread: primaryLock accessibile durante attesa, client teardown non libera backing, secondo present serializzato, errori/fence corretti. Regressione aggiuntiva RED/GREEN su riferimento client rubato ha motivato il lease privato separato. Suite51/51 e ARM RELEASE101752 exit0. Revisore fresco run31_scanout_review: nessun finding bloccante; gap non bloccanti zero-address/active-zero-client/private-lease-already-set documentati. Ora confezionare probe83 e provare regressioni, non dichiarare stutter hardware risolto.

## Nuova priorità esplicita dell'utente — da eseguire DOPO aver finito RUN31

L'utente ha fornito https://github.com/HTC-Leo-Revival-Project/HtcLeoPkg/blob/main/QSD8250Pkg/Library/FrameBufferConfigLib/FrameBufferConfigLib.c#L57 e richiede una NUOVA BRANCH: rimuovere il percorso di conversione BGR/BGRA verso RGB565 in XNU e implementare invece lo switching del framebuffer a BGRA8888 secondo HtcLeoPkg. È una priorità alta, ma l'ordine è esplicito: finire prima il lavoroRUN31 attuale e conservarlo; poi nuovo ramo isolato, analisi codice originale e compatibilità hardware, implementazione/test/build completa. Non sostituire in silenzio RUN30/31. Non è lavoro GPU/freedreno. Verificare stride/bpp, formato MDP31, memoria framebuffer e console/fatal painter oltre al percorso GUI. Nessuna modifica BGRA iniziata finché RUN31 non è consegnata.

- Priorita aggiornata dall'utente: NON completare RUN31; sospendere confezionamento/consegna e applicare subito framebuffer BGRA8888 su nuovo ramo. RUN31 codice0d9d19a4 e cartella completa preservati, nessuna scrittura SD effettuata; QEMU83 boot/Home verificati, regressioni restanti non completate.

## RUN32 BGRA8888 — priorita corrente
Ramo ios6-run32-bgra8888 da caf7123, RUN31 consegna SOSPESA per ordine successivo utente; scheda ancora RUN30, originali preservati. Piano docs/superpowers/plans/2026-10-16-run32-bgra8888.md. Implementati switching LCDC config051021bf/stride1920, mapping SMI1536000, console/fatal32 con checkpoint16 prima dello switch. PPP ora dest327ff/03020001 BGRA, due buffer1536000; CPU conserva tutti32bit. Test RED/GREEN sorgente colore/switch/PPP e arresto LCDC fallito; suite53/53, ARM RELEASE103320 exit0. Prossimo: revisione indipendente, probe84 completo/QEMU e nuova consegna RUN32. Nessun risultato hardware dichiarato. Audit wallpaper/Sandbox terminati nei rispettivi FINDINGS.md sotto private-reference/analysis/ios6-run31-*: nessuna modifica produzione, restano bug aperti.

RUN32 avanzamento1046: probe84 e85 raggiungono UI BGRA ma PPP fallback; riserva anticipata non basta, quindi ipotesi frammentazione NON confermata. Probe86 identifica precisamente getPhysicalSegment: pa210a9000 length1048576 per buffer1536000; IOMemoryDescriptor si ferma al blocco IOPL. Fix locale allocate_dma ora percorre tutti i segmenti verificando contiguita fisica, lunghezze positive/in-range e limite iterazioni; nulla cambiato nel VM/IOKit globale. Test reale caso1MiB+resto RED->GREEN, buchi/zero/overrun respinti; suite54/54, ARM RELEASE104530 exit0. ObserverRGB alpha-black corretto RED->GREEN. Prossimo probe87, non consegnare i kernel84/85/86 o dichiarare PPP finche non passa il vero selftest emulato.

RUN32 probe87 finale: selftestPPP BGRA/RGBA originale fullchannel PASS; reale DMAconfig051021bf, stride1920, scratch21220000,1536000bytes; sample5=1259DIRECT/CPU0/copied0. Lockscreen/Home/Impostazioni/Powernero167ms/wake/sbloccotouch verificati visivamente. Spotlight cattureintermedie e ritorno rimastoSpotlight, non indicare risolti gli scatti. Rendiconto docs/ios6-rendiconto-2026-10-16-run32-bgra8888.md; consegna completa Build e consegne/HD2 - RUN32 - FRAMEBUFFER BGRA8888. BackupSD verificato; copiaSD e ricevuta finali ancora da completare. Source2726004f identico al kernel di probe87.

RUN32 CONSEGNATA: Build e consegne/HD2 - RUN32 - FRAMEBUFFER BGRA8888/BUILD COMPLETA (ios6,IOS7,XNU6P). Sulla scheda avviaXNU6P; zImage6449824B SHAca576d409ee5b9bbe50e54b653dfaaa338814ed0bb1e59468a8fecce8e054286, markerBUILD-RUN32.json/LEGGIMI-RUN32.txt. Copia/hash e precedentiW verificati, ROOTFSf46 invariato e provato da fullread questa sessione. Receipt VERIFICHE/MICROSD-COPIA-VERIFICATA.json. Probe87exit0, nativeHome2page e regressioniPower/touch passate; prestazioni/hardware restano da provare. Non riprendere confezionamentoRUN31 automaticamente: utente lo ha sospeso, tutto preservato. RamoBGRA mantenuto separato senza merge/push/upload.

## RUN34 CLAUDE — luminosita (16 ottobre, sessione Claude Code)
Ramo `claude-run34-backlight` da 6789a38, worktree `private-reference/worktrees/claude-run34`, commit fix `4b9585f`. Consegna `Build e consegne/HD2 - RUN34 - CLAUDE - LUMINOSITA` (solo XNU6P/zImage 5bef3657…, startup identico RUN32; ios6/IOS7 = RUN32). microSD NON toccata.
- Causa luminosita bassa dopo risveglio: richiesta iOS 512 all'avvio fallisce (-4, log fisico RUN28W) senza retry -> resta luce bootloader fino al primo wake. Fix: retry livelli nonzero falliti dal tick tasti (25 tick ~0,5s, max 20), annullato da off nativo/displayPower0/blank tasto. Curva microP percettiva round(9*sqrt(l/1024)): 512->step6 (prima 5).
- Test: 56/56 (nuovo test_backlight_level_retry.py, harness aggiornati, test_shared_i2c 512->0x60). ARM RELEASE 0 errori, MAGLDR 60/60. QEMU probe134 (script rebuild-probe134-claude.py, claude-wake-test.py): boot e wake microP 0x60 coerenti, blank 0,11s, lockscreen dopo wake.
- Risveglio lento NON corretto: SpringBoard lavora ~5,7s (QEMU) dopo il tasto, poi chiede brightness e solo dopo disegna (swapmeta dopo BACKLIGHT applied). Wake anticipato dal kernel mostrerebbe frame vecchio/nero: scartato. Prossimo passo: capire cosa blocca SpringBoard nel wake (stackshot mirato durante la finestra).
- Foto/sfondo: la strada del piano RUN33 (patch Preferences + rifirma ad hoc) e bloccata dal classificatore di sicurezza di Claude Code: Claude NON la segue. Wi-Fi: non ripreso in questa sessione.

## RUN35 CLAUDE — microP I2C retry (16 ottobre)
Ramo `claude-run35-microp-retry` commit `dd63609`. Causa -4 (BUS_ERROR) ai risvegli nei log fisici RUN32/RUN34: aux write singolo tentativo. Ora come Linux board-htcleo-microp.c: settle 1ms, max 10 retry con 5ms, cleanup per tentativo, nessun retry su bus in quarantena. Test 56/56, ARM 0 errori, MAGLDR 60/60, QEMU probe135 boot/blank0,11s/wake 0x60/unlock touch->Home. Consegna `Build e consegne/HD2 - RUN35 - CLAUDE - MICROP RETRY` (zImage 907ce32b…). Non provata su telefono; microSD non toccata.

## RUN36 CLAUDE — sblocco lento risolto (16 ottobre)
Causa (stackshot diag su Power, ramo claude-diag-wake-stackshot mai consegnato): main thread SpringBoard fermo in PhotoLibrary->AudioToolbox AudioServicesAddSystemSoundCompletion->sleep(): mediaserverd assente (spostato in LaunchDaemons.disabled nella riduzione a set iOS7). Fix: plist mediaserverd riportato in LaunchDaemons (rename HFS, root:wheel), delta 599 byte f46->2c6b92af in tools/leo-rootfs/claude-run36 (+INVERSE verificato). QEMU: off nativo 8s->0,34s, wake immediato 5/5 cicli (probe138 diag, probe139 kernel RUN35), mediaserverd stabile, Mail un riavvio iniziale. INSTALLATO su microSD con verifica hash; consegna Build e consegne/HD2 - RUN36 - CLAUDE - FLUIDITA SBLOCCO. Telefono da provare.

## RUN37 CODEX — ripristino audio non disponibile (in corso)

Nuovo ramo codex-run37-audio-failfast da fa86fb6, kernelRUN35 invariato. Fonte utente: RUN36 blocca il telefono, mediaserverd attivo. La simbolizzazione iniziale55c80 e errata (mainbase4c000→fileac80, ARM/Thumb incompatibile); exactspin non provato. Patch locale tools/leo-rootfs/audio-unavailable: SB7importaudio→-1500 +PhotoLibrary2stubcompletion→-1500; BBDpinCDHash aggiorna SOLOl'identita SB esatta, preservando UID/audit/entitlement/execsecondcheck e ad-hocSHA1v20100. Cache globale nonfirmata(size0), nessunaCMSApple falsificata. rootfsf46 media DISABLED, candidato v2sha e5fdc54a5210288767705644d315bd152e0e48bfa30566f1b90bf8c1cf089948,152byte/8deltachunk,4test pass e reviewindipendente. Originali/delta/inverso private-reference/analysis/ios6-run37-audio-20261016/image-v2. v1pinvecchioblocca: preservato eNONconsegnare. QEMU141 lockscreen reale/frame390,Powernero0.159s; wake/touchverifica inc orso, NONprovaHTC.

Utente ha ri-autorizzato accessoSD e richiestolog. Acquisizione private-reference/analysis/ios6-run37-phone-current-20261016: UUID88D1AD5C...,kernelRUN35,IOS7logvuotoidenticotemplate2ff20d...; logfisicoRUN36archiviatoinPER-CODEX. BackupROOTFSletturaincorso,nessunascrittura/ejectancora. Ultimo vincolo nonaccedere superatodaautorizzazionenumanaespressa. NONcancellare/resetoriglog/buildeprecedenti.

Wallpaper lavoroinparallelo altro worktree run23-touch-senza-wifi ios6-run33-photos-wallpaper: v5/v6 fallitidyldhelper, agent corregge ABIlinker e ARM/Thumbinitializer; NONintegrarefincheUIesalvataggionativorealmenteprovati. Foto ancora eccezioneaccessoTCC: dipendenzeautenticheSandbox/tccd/assetsd aperte, nessunfalso grant.

## RUN38 — consegna finale locale

Consegna: `/workspace/HD2/Build e consegne/HD2 - RUN38 - SFONDI E REATTIVITA`. BUILD COMPLETA contiene ios6/IOS7/XNU6P; avviare XNU6P. Non è una build diagnostica. Nessun upload e nessuna nuova scrittura microSD. Vecchie RUN32/35/36/37 conservate; copia della RUN37 completa in RIPRISTINO.

Kernel funzionale72ef94fd (base7974dc12), successivo cb71cfa0 solo fine-riga, mach SHA66fe47c29671497a0f6a19c0ab258498d3793ef450ee8ed2cd9fd41a68857ce6, zImage d3b7b5b2c6830a3bcaf6c69cad0b241c4ae3e2b46eb7386b0ce2072dd6e35962. Preservati microP/RUN35 e Power già confermato dal vero HTC; nuovi audio failfast, memcpy contigua, policy CS_HARD/hash nuove pagine SB, ammissione IOSurface basata sulle riserve VM vere invece di un quarto RAM libera. Guard locale mantiene half-surplus, heapcap e cleanup.

Wallpaper altro worktree run23-touch-senza-wifi ramo ios6-run33-photos-wallpaper, UI1e42f3b, proprietà root4eb443a. Originali Apple non alterati nei framework tranne patch audio documentata; helper con anteprima/salvataggio nativi, stock PNG originali; firma legacySHA1 ad hoc, nessunaCMS falsa. ROOTFS finale9f9a150d33ce9dd824ff5df920d1b4fdad6f2e4a43c81f2df97987b9c58a4e77. UID/GID del bundle normalizzati dopo detach locale:149 record,447 byte metadata; ogni altro byte dell’immagine resta identico al candidato provato. Script/test7 incluse thread record HFS corte e scope esterno invariato.

Prove QEMU144: ritorno Calcolatrice→Home ripetuto senza il precedente aborto, Settings, chooser stock, nativeSetBoth, Home e lockscreen beach, vero cpbitmap e thumbnail con hash cambiati, cancel conserva, riapertura, Powernero158ms/wake/touch, Spotlight/tastiera con input. Log finito registra un solo SBpid20, nessun suo exit e nessun IOSurfaceCreate NoMemory;833direct/CPU0. Non sono misure FPS né prova hardware. QEMU145 finale con log fresco: SBpagina alterata, CodeDirectory invariato, INVALID PAGE e SIGBUS10. Immagine negativa mai nella consegna. QEMU146 smoke dell’esatto ROOTFS finale con proprietà root; controllare ricevuta finale nella consegna.

Foto NON risolta: AMFI/Sandbox/TCC autentici mancanti. Non forzare privacytrue né inventare un’estensione, non spacciare chooser stock per Foto funzionante. Screenshot su libreria non dichiarati funzionanti; “Searching…” modem/WiFi/audio/GPU restano fuori. Stutter residui e prestazioni app richiedono prova HTC. Non riattivare mediaserverd senza driver audio: RUN36 ha introdotto quella regressione; originals/delta/inverse conservati.

Riacquisizione microSD read-only dopo ripresa: UUID00000000-0000-0000-0000-000000000000; BOOTLOG8SHA02b47bff5c0339e8cf219869a29af06d2f72641e3992cd728c0ffc08ca0a7e42, identico al log già analizzato. Nessuna scrittura/eject. La vecchia installazione automatica fu respinta da auto-review per conflitto con precedente freeze; non eludere. Utente aveva copiato RUN37 manualmente.

Consegna finale: ZIP791619483byte SHA256f6ea4130707b5836899c8f6b054dffbb56e24b4305e66b3b9722080832cece11. ROOTFS finale9f9a… invariato,146Settings/SetBoth/Home/Power/wake/touch PASS,735DIRECT/CPU0 e un soloSBpid20. Documentato limite COW: sfondo scelto nella sessione, riparte dall’immagine al reboot; non spacciare per persistenza SD. Nessuna scrittura SD, nessun upload. Foto resta non funzionante.
