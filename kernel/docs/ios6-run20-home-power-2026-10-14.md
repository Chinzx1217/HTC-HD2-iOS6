# Run20: Home, doppio Home e Fine/Power

La run19 è il riferimento (`294903d3ad0b221e07436ca8efe0f08b9cd2aa76`), preceduto dal checkpoint richiesto `ebe1a07bb4a3b33830b80b4c9f47a6ef0fad8e7f`. Il lavoro resta sul ramo locale `ios6-run20-buttons-battery`; il nome storico del ramo non implica l’attivazione della batteria. Le ultime istruzioni restringono il rilascio a Home e accensione. Batteria e ricarica sono differite; volume e audio non sono requisiti del rilascio.

Le copie del pacchetto completo run19 e del suo aggiornamento sono state conservate, verificate con SHA256 e protette in `/home/builder/Desktop/HD2 - BUILD CONSERVATE - run19`. Non sono state spostate o modificate successivamente. Nessun caricamento online, rimozione di originali o accesso/espulsione della microSD fisica durante questo lavoro.

## Tasti e contratto HID originale

Il riferimento Linux è `tytung/android_kernel_htcleo-2.6.32`, commit `52a4109e13f877d4bf97cbf03d3b640fa9cd98ce`; i sorgenti selezionati e la provenienza sono conservati in `private-reference/analysis/ios6-run20-hardware-20261014/linux-reference`. La matrice usa uscite GPIO33/32/31 e ingressi GPIO42/41/40. Home è posizione (2,1); Fine è (1,2). Power è anche GPIO94 diretto attivo basso: non transita dal microP. Le due fonti Power vengono combinate senza doppi eventi. Windows, Indietro e Chiamata sono ignorati. La mappatura volume già realizzata rimane disponibile, ma il suo indicatore non è verificato e l’audio non viene implementato.

Il driver aggiunge una seconda istanza di IOHIDEventService, con queue e notifiche proprie, collezione Consumer Control 0x0c/0x01 e usage Home0x40/Power0x30. Rileva pressione e rilascio con antirimbalzo5ms, scansione20ms e attesa40us dalla selezione di una colonna, come nel riferimento Linux. I registri GPIO vengono aggiornati preservando i bit estranei; non vengono scritti i pin caricatore16/22/109. Una lettura GPIO tutta a uno rappresenta correttamente l’assenza di pressioni. Il caso di ghost della matrice congela le sole posizioni della matrice e lascia attiva la sorgente indipendente GPIO94.

Il formato nativo è stato verificato nei binari originali: header16byte + corpo tastiera40byte, tipo3, totale56byte; pagina/usage uint16, down uint32 e senderID del servizio. I flag dell’evento fisico sono zero. Una FIFO privata32eventi mantiene l’ordine pressione/rilascio e il doppio clic; il multitasking è deciso da SpringBoard originale, senza sintetizzarlo nel driver. copyEvent filtra solo i quattro usage fisici riconosciuti e restituisce lo stato realmente campionato e antirimbalzato. Touch e pulsanti mantengono code separate.

## Retroilluminazione e backboardd

Il protocollo deriva dalla configurazione Linux HTCLEO_BACKLIGHT_LED: I2C0, microP0x66, comandi0x23 AUTO_BL_CTL,0x26 BL_EN,0x22 LCM_BL_MANU_CTL e livelli manuali quantizzati secondo il driver. Il livello richiesto da iOS viene conservato durante il display spento e ripristinato al risveglio. I trasferimenti condividono il lock del touch. Un errore parziale invalida la cache; non si dichiara applicata una luminosità non confermata. Alias brightness/backlight-level discordanti sono rifiutati.

La pulizia dopo un errore I2C usa solo address+STOP del medesimo target; non invia un byte aggiuntivo0xff e non ripete un comando potenzialmente parziale. Un bus che resta WRITE_FULL o fallisce la pulizia viene messo fuori servizio. Sono conservati timeout e propagazione degli errori. Il metodo nativo IOMobileFramebufferRequestPowerChange, selector12 con uno scalare, è collegato al controller; accetta esclusivamente gli stati supportati0/1. Nelle prove i cambiamenti effettivi passano dai comandi di luminosità di backboardd.

La diagnosi runtime mostra che SpringBoard, dopo il tasto, invia i messaggi6000000 e6000001 per impostare la retroilluminazione; entrambi ripassavano dal check dell’entitlement `com.apple.backboard.client`. Due sole chiamate nel backboardd run19, fileoffset0x3d1a e0x3d9e, ora invocano il gate di identità già presente. Il gate conserva i vincoli dell’audit token, UID501, PID/idversion, CDHASH dello SpringBoard originale e validazione dello slot entitlements5. L’helper comune dell’entitlement, Security.framework e gli altri handler non vengono alterati. Lo scopo aggiunto rispetto alla run19 riguarda quindi due RPC della retroilluminazione dello SpringBoard originale, oltre ai check-in precedenti.

La firma rimane ad hoc SHA1, CodeDirectory v0x20100, con CMS vuoto: nessuna firma Apple viene falsificata. Si aggiorna solo l’hash della pagina3. Requisiti, entitlements, payload del gate e dimensione dell’eseguibile restano identici. Il delta totale nella rootfs run19 è28byte: due istruzioni4byte e un hash20byte. Il tool rifiuta altre versioni e file già modificati. `codesign --verify --strict` e i controlli di firma passano.

## Correzione del blocco grafico

Durante una prova precedente, MDP poteva riasserire DMA_DONE al vsync tra cancellazione W1C e lettura. Il driver interpretava la riasserzione come guasto permanente, rendendo invisibili gli eventi correttamente consegnati. L’acknowledgement ora ripete il W1C al massimo8volte sul solo bit DMA_DONE. Un bit realmente persistente continua a produrre errore; non viene simulato un completamento. Restano invariati i controlli di configurazione/fatal, gli altri bit e il timeout DMA100ms. La regressione sul codice reale verifica riasserzione singola, bit bloccato, assenza di DONE e configurazione invalida con ASan/UBSan. Non è stata aggiunta accelerazione GPU o sospensione profonda della CPU.

## Verifiche e limiti

51test host passati:23abort-diag,14audit/CDHASH,9backboardd e5aggiornamento reversibile. RELEASE compilato; log `build-logs/build-release-20261014-145056.log`. GenericBooter60pass/0fail. Kernel incorporato SHA256 `0ac372d6686b3a3896e3ef9f635b2ce9b915432a46e40352386e1cc836cf6113`.

Probe47 usa il firmware originale, gli ingressi GPIO/touch del modello HD2 e nessun debugger o iniezione UI. Schermate e `UI-EVIDENCE.json` sono conservati in `private-reference/analysis/qemu-hd2-ls-20261013/probe47`:

- Impostazioni apre a pieno pannello; Home fisico ritorna alla Home con wallpaper.
- Due pressioni Home aprono la barra multitasking originale.
- GPIO94 e Fine della matrice spengono il display; una seconda pressione riporta la lockscreen originale con wallpaper.
- Log microP: livello0/enable0 e successivo livello512/enable1.
- 1642record CRC validi,0invalidi; nessuna uscita di SpringBoard/backboardd/Preferences nei record acquisiti. Le diagnostiche sono limitate, perciò non escludono arresti successivi non registrati.

Le prime acquisizioni durante la transizione Power erano premature; le prove riportate usano le schermate assestate. Il gesto di sblocco emulato mantiene brevemente il dito all’estremità prima del rilascio, perché il sensore deve campionare il movimento conclusivo. Non è stata modificata la logica del touch per aggirare il gesto.

Non c’è una nuova verifica sul telefono per la run20, né una misura FPS controllata. Il display spento non significa sospensione della CPU: il polling continua per il risveglio. Non sono dichiarati miglioramenti di autonomia o di fluidità. La geometria run19 e lo sfondo rimangono quelli verificati nell’emulatore. Il codice sperimentale read-only del gauge è conservato e compilabile ma il servizio non è registrato; non si pubblicano capacità/temperatura inventate e non si abilita o modifica la ricarica. Nessuna misura della tensione fisica è disponibile e non viene dedotta da QEMU.

## Pacchetti e prova sul telefono

Pacchetto locale `tester-package/ios6-run20-buttons-20261014`: cartelle `ios6`, `IOS7`, `XNU6`. Nuova ROOTFS SHA256 `a04c292bf6da78c50075c68343b931555d6959b891359887069282ec3b837c0a`; zImage `b83794d663d96d51ccb063446338bd5624e2fb410c387694b07c312f511dec3c`. I tre nomi devono essere mantenuti; ios6 è minuscolo. La nuova consegna sul Desktop è separata dalla cartella run19 protetta.

L’aggiornamento leggero `ios6-run20-update-20261014.zip` contiene il boot e il delta di28byte. `AGGIORNA.py` va eseguito sul computer con Python3.8+, indicando ROOTFS.HFS run19 e una cartella nuova. Verifica i file, copia e modifica solo la nuova rootfs, verifica l’hash finale e produce tutte e tre le cartelle bootabili. Provato sia con fixture ostili sia sull’intera rootfs reale, byte-identica alla build completa. Circa1,9GB liberi necessari. Non è sufficiente sostituire il solo kernel run19.

Prima di aggiornare una scheda, conservarne sul computer le tre cartelle precedenti. Copiare le nuove tre cartelle nella radice della microSD. MAGLDR: Services > BootSettings > AD SD Dir = XNU6; poi Boot AD SD. Verificare sul telefono: aprire Impostazioni e premere Home; premere Home due volte; Fine/Power per display spento e nuovamente per la lockscreen. Confermare anche che il touch resti operativo. Per ripristinare la run19, ricopiare le tre cartelle conservate insieme: kernel e rootfs vanno ripristinati come coppia.
