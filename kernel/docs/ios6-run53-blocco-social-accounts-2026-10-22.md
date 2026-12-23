# RUN53: blocco fisico della Home nel percorso Accounts/Social

## Esito e limiti

La RUN53 ha fallito la prova fisica di stabilità: Home ferma a metà cambio pagina; l'utente conferma che Power spegne il display ma non lo riaccende. Non è dimostrato che l'ottimizzazione COW abbia causato una regressione rispetto alle build precedenti. Il nuovo log ha invece permesso di isolare un'attesa permanente del main thread di SpringBoard in un servizio originale disabilitato nel rootfs.

Ripristinare il solo plist originale di **accountsd** risolve il blocco riprodotto delle chiamate Accounts/Social nella VM. La prova sul telefono, l'eliminazione di tutti gli stutter e il Wi-Fi reale restano aperti. Nessun aumento FPS dichiarato. Il collaudo prolungato della candidata funzionale senza helper è concluso nella VM265:557s di tempo guest,100gesti tra le pagine,Spotlight con tastiera,Foto con screenshot realmente salvato e visualizzato,tre cicli Power/wake con touch dopo sblocco. La VM è conservata in pausa.

## Evidenza hardware nuova

Acquisizione immutabile: `private-reference/analysis/ios6-run53-hardware-freeze-20261022/hardware-20261022T055102Z`.

- BOOTLOG: 1677 record CRC validi, zero errati, non pieno; SHA256 `f8a91f3a6e18020fc230c241fcfc81ec6ac9dce9c17a7718e425d8584f2b6977`.
- Kernel fisico verificato RUN53: `db448dc08a1479659e6b9b05ee8231f4c29167689b47c4cc2ea31d1c4aed3c95`.
- Rootfs fisico letto integralmente e con stat stabile: 1782611968 byte, SHA256 `617fc1dbb570b5d1f79869f101a40196b882bed40a8e066855cd57d215dbbfe2`, identico alla consegna RUN53. Non è una copia sbagliata.

M102 e M103, distanti circa120s, mostrano SpringBoard21/TID0x90 con stesso semaforo e527, PC/LR/SP e backtrace. `_semaphore_wait_trap` static39273f04; il caller static3087b4b0 segue `dispatch_semaphore_wait(..., UINT64_MAX)` a3087b4ac nel metodo originale `-[ACAccountStore accountTypeWithAccountTypeIdentifier:]`, IMP3087b390. Il simbolo esportato più vicino ACLogV non è il metodo reale: identificazione tramite metadata ObjC.

I tre caller0334f9e3/0334e6bf/0334e71f corrispondono, con un unico basepagina0334b000, a SocialWeeApp: `-[SLWeeAppTwitterPost canPost]`, `_shouldShowViews`, `_setWeeAppVisibilityOnStartupWithSetting:`. Il selector della prima chiamata è `accountTypeWithAccountTypeIdentifier:`. La base è una ricostruzione statica forte, non una mappa dyld acquisita sul telefono.

Kernel, logger e polling continuano. Nell'intervallo SD: una richiesta,8settori,2ms aggiuntivi. Questo non sostiene una lettura SD lunga in corso come causa di quei120s. La coda di notifiche grafiche satura (`MACH_SEND_TIMED_OUT`): conseguenza compatibile con il main thread fermo, non prova di un guasto PPP o GPU. Power può eseguire il blank immediato del driver mentre il risveglio dipende ancora dai servizi utente.

Non sono i vecchi quattro fault RUN50. Nessun nuovo abort esplicito SpringBoard/backboardd nel log acquisito. Nessuna scrittura, cancellazione, espulsione o lettura delle credenziali della microSD.

## Causa riprodotta e confronto controllato

La cache XPC originale contiene già il job Accounts. Il plist esiste però soltanto in `LaunchDaemons.disabled`; i quattro MachServices originali non sono resi utilizzabili da un daemon funzionante nel caso osservato. Non descrivere il job come completamente assente dalla cache.

Confronto261/263: identico kernel RUN53, cache e bootstrap; il solo job DHCP di nostra proprietà esegue temporaneamente un helper nostro, identico nelle due VM, con drop reale a uid/euid501. Ogni chiamata originale è eseguita in un figlio separato, con limite60s; il padre poi resta inattivo. Firma ad hoc SHA1 legacy, zero entitlement, nessuna identità Apple dichiarata. Nessun helper appartiene alla candidata funzionale.

| Chiamata originale | Plist disabilitato, VM261 | Plist originale attivo, VM263 |
| --- | --- | --- |
| Account type Twitter | Stesso PC39273f04 e caller3087b4b1 dell'hardware; timeout60s | Oggetto non nullo, status0,5s incluso avvio |
| SocialWeeApp Twitter `canPost` | Timeout60s | Ritorna false, status0,3s |

`canPost=false` è un risultato valido completato, non un errore del test. Log finali e assert in `ACCOUNTS-RED-GREEN.json`, `VM261-NATIVE-FINAL.log`, `VM263-NATIVE-RESULT1.log`, `VM261-BASELINE-EXACT-CALL.json`. Il recupero delle due chiamate è provato nella VM; il recupero fisico dello scorrimento e del wake richiede il telefono.

## Modifica minima e reversibilità

Checkpoint precedente alle modifiche: `0bb42991`. Correzione versionata: `7f87501c`.

Candidato locale: `private-reference/analysis/ios6-run53-hardware-freeze-20261022/rootfs-original-accountsd/ROOTFS.HFS`, SHA256 `0244a7f2092fac2121ff7da1f9bbe0e9313c51493b84a2d5b8c25ba6e749d031`.

Unica aggiunta: copia del plist Accounts originale nella directory attiva, conservando l'originale disabilitato e i suoi metadati. SHA plist `569828ac6ee8ac77354213ffada053eae70732aef562ed9c622da72b926c01a1`. Tutti i34559 file precedenti mantengono contenuto, permessi, Finder metadata e resource fork. Nessun binario Apple, firma, cache, kernel, GPU/freedreno o ricarica modificato. Nessun database account o risultato fabbricato.

Delta661run/1365byte e inverso verificati contro entrambe le immagini. `fsck_hfs -fn` in sola lettura: volume OK, hash invariato. Strumento versionato in `tools/leo-rootfs/accounts-service`: richiede hash esatto, crea esclusivamente una nuova immagine locale, rifiuta output su `/Volumes` o `/dev`. Applicazione e inverso realmente eseguiti: candidato0244...d031 e ritorno617f...bfe2. Corretto anche il rischio concorrente segnalato dalla revisione: un file creato durante l'hash sorgente viene rifiutato e preservato.

Revisione indipendente conferma stack, delta/inverso e significato dei risultati. Non sostituisce la prova hardware.

## Tentativi esclusi e strumenti

- VM255: i nuovi plist helper assenti dalla cache XPC vengono ignorati; non è un testRED della chiamata.
- VM257/259: submit da launchd.conf avvia le chiamate ma causa il crash di launchctl prima del bootstrap servizi. Confronto invalido, immagini conservate e mai consegnate. Non ripeterlo.
- Prima lettura ObjC fallita per bitflag entsize, poi corretta mascherando i2bit bassi; nessuna conclusione dal parse fallito.
- REA Hopper non ha prodotto analisi valide: timeout di readiness/cleanup incompleto. Evidenze REA-DOCTOR.json e REA-SOCIAL-CANPOST.json conservate. Le analisi qui citate usano parser locali/LLVM/Capstone, non una sessione REA riuscita. Non ripetere lo stesso tentativo senza risolvere il bridge Hopper.

## Wi-Fi: conclusione separata

Il nuovo log raggiunge un evento KEYED fresco; la prima query GETSSID25 esaurisce il budget runtime2s nella ricezione CDC, prima di BSSID e qualifica finale. Il limite65536 operazioni è escluso dal conteggio massimo40001 per quella ioctl. SUPP6 è un evento, non una risposta valida della query firmware; FLAGSb post-fault è modificato da session_result e non prova un evento LINK perso. Nessuna qualifica WPA, DHCP o navigazione fisica dimostrata. Non aumentare timeout o produrre build diagnostiche senza un'ipotesi verificabile.

## Collaudo finale della candidata completa senza helper

VM265 usa esattamente il rootfs candidato e il kernel RUN53, senza alcuna sostituzione del daemon DHCP. `VM265-FUNCTIONAL-VERIFIED.json`:557.036s dall'inizio del logger,1450record CRCvalidi,nessun user-abort catturato. I100gesti sono input sottoposti; non sono100cambi pagina sincronizzati misurati né un benchmark FPS. Le immagini mostrano Home,seconda pagina,Spotlight/tastiera e Home nuovamente dopo la sequenza. I tentativi con promptcontatti o schermata iniziale errata sono esclusi. Nella VM pressioni tap0.4s/key0.45s sono state affidabili; i tentativi più brevi non sempre attivavano le azioni. Nessun driver cambiato per questo.

Foto31 resta vivo: screenshot creato dall'AssistiveTouch originale,CameraRoll(1),viewer1of1 che mostra realmente lo screenshot dell'album prima vuoto. Tre catture Power contengono ciascuna1152000byteRGBzero; seguono tre lockscreen al wake e Home col touch funzionante. SpringBoard21 e backboardd13 conservano iPID; accountsd28 attivo. Main SpringBoard in normale ricezione Mach,event loop static39273eb4,non nel semaforo39273f04.

Contatori nativi:8284tentativi/8284completamenti,0fallimenti,0fault grafici,0latepending;8284DIRECT e CPUfallback0. Questi sono risultati software QEMU,non prova del PPP/IRQ/cache reale o dei tempi sulloScorpion. Nessuna prova di Wi-Fi fisico aggiunta. Il nuovo rootfs deve essere incluso nella build completa: copiare soltanto XNU6P lascerebbe il vecchio problema. MicroSD originale e nuovo log fisico sono conservati senza scritture.

## Consegna completa RUN54

`Build e consegne/HD2 - RUN54 - SBLOCCO ACCOUNTS` contiene le tre cartelle ios6/IOS7/XNU6P, istruzioni, status inglese, rendiconto, evidenze e modifica/inverso. Kernel identico RUN53; rootfs corretto0244...d031. ZIP `HTC-HD2-iOS6-RUN54-COMPLETA.zip`:807676264byte, SHA256 `581e83ecf50d4f3164ba3d8cf33b0baf09f1b00abc79917fe03c230f1754962e`. Tutti29membri riletti integralmente con CRC e SHA256 verificati. Nessun helper diagnostico o configurazione Wi-Fi personale nel pacchetto.

Preparata sul Mac, non installata sulla microSD: RUN53 e nuovo log fisico restano intatti. Per applicare la correzione serve il nuovo ROOTFS.HFS nella cartella ios6; il solo XNU6P non cambia Accounts. Avvio sempre XNU6P. Conservare prima il log precedente: il log incluso nel pacchetto è vuoto per la prossima prova. L'esito sul telefono è ancora da verificare; Wi-Fi e tutti gli altri stutter non sono dichiarati risolti.
