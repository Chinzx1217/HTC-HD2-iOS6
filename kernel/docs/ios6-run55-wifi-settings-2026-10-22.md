# RUN55: Wi-Fi e integrazione in Impostazioni

## Richiesta e risultato verificato

L'utente chiede una RUN55 completa con integrazione Wi-Fi visibile in Impostazioni. La scelta tecnica comunicata è un pannello nativo di stato con Refresh. La configurazione resta nel file HD2WIFI.CFG nella radice FAT32. Non sono implementati ricerca reti, password, interruttore o compatibilità IO80211 del pannello Apple.

Il driver espone una normale interfaccia BSD e proprietà di stato, ma non un endpoint mutabile per il pannello Apple. Evitata la riattivazione di wifid e qualsiasi falsa indicazione di connessione o privilegio aggiuntivo. Nessuna patch a Preferences, binari Apple, cache o firme Apple.

## Codice e immagine

Ramo codex-run55-wifi-settings nel worktree private-reference/worktrees/claude-run34. Checkpoint e4af41b5; implementazione d4823212; generatore rootfs 0d8dfd06. Sorgenti e test in tools/leo-wifi-settings.

Il kernel è quello della correzione RX e01ff005, già compilato e verificato prima della richiesta: SHA256 861b0dddb4d1f49ff4d542c54b7d1179af13127e560516bb88df94a951527634. Il contenitore MAGLDR zImage ha un hash diverso: a1e2cfd3d3817544ef5ddbfc5405218a6957b5d14e760adadf98a83c75c7e39b. Nessuna nuova modifica kernel speculativa. Il lavoro RX pendente sopravvive all'ACK W1C e alle slice fino al vero header vuoto. RED sul vero C: CDC lasciata in FIFO dietro un frame DATA; GREEN dopo correzione. Le 139 prove RX, 141 binding, 474 relocazioni e 61 controlli boot già conclusi non sono stati ripetuti senza motivo.

Rootfs RUN54 di partenza: 0244a7f2092fac2121ff7da1f9bbe0e9313c51493b84a2d5b8c25ba6e749d031. Rootfs RUN55 verificato: 714a5179ce8f8ac35ff95062df82a3c8925f4b5ea083c6bc5b45ff7853cfbefa, 1782611968 byte. Modifica unica a file precedente: Applications/Preferences.app/Settings.plist, riga WIFI reindirizzata al bundle nostro e rimosso il getter Apple wifiNetwork:. Tre file aggiunti nel bundle HD2WiFiSettings. Tutti gli altri 34559 file precedenti sono identici per contenuto e metadati registrati. Metadati originali del plist ripristinati. Il servizio accountsd originale della RUN54 resta attivo.

Binary SHA256 0af1050bfce9de0166942f2629aa0d37c099fb445b2aba051509bb4e07526310; CDHash 00911bd80dada7d80024afa4d2656978b3ce0c83. Firma ad hoc nostra SHA1 legacy, CodeDirectory0x20100, CMS vuoto, zero entitlement. La verifica codesign strict riguarda il Mach-O esatto, non un resource envelope del bundle. Le risorse hanno hash separati. La prima verifica host dentro il bundle aveva rifiutato l'envelope mancante: conservata come tentativo fallito, non scambiata per prova runtime.

## Correttezza del pannello

Legge solo proprietà pubbliche del controller e indirizzi della stessa interfaccia. Tipi CF verificati e valori mancanti conservativi; un worker fermo, un firmware non pronto o una configurazione non valida non diventano collegamento. L'associazione qualificata e la generazione provengono da NetworkConfiguration. Dopo getifaddrs la generazione viene riletta, scartando IP e interfaccia se il link cambia. Un IP locale non prova Internet. Nessuna lettura delle credenziali CFG o operazione SDIO sul main thread di Impostazioni.

ABI ricavata dalla cache originale e modello di PSListController verificato: cache della sottoclasse retained, guardia di rientranza, pubblicazione tramite super.setSpecifiers, nessuna chiamata al getter superclass che autocarica il plist con target errato. Sette callback Objective-C e import reali controllati. Codice ARM/MRC.

14 test modello/build passati dopo RED valido. Coprono stati, associazione, generazione, classificazione IPv4, compilazione ARM, import e firma. Non forniscono copertura mock completa di ogni percorso CF/getifaddrs di read_state. Il caricamento reale, noCFG e link+IPv4 sono invece provati nelle VM sotto.

## Prova nativa della stessa candidata

Evidenze: private-reference/analysis/ios6-run55-wifi-settings-20261022. Le VM usano gli stessi byte rootfs/kernel della consegna, nessun helper temporaneo, GPU soft del modello invariata.

- VM271, nessun CFG: riga Wi-Fi visibile, pannello aperto e Refresh funzionante; No configuration, nessuna interfaccia/IP. 1181 record CRC validi, nessun abort o uscita Preferences/SpringBoard/backboardd catturato. 2227 frame completati, zero fallimenti/fault/late pending, percorso DIRECT e CPU fallback0.
- VM273, OPEN sintetico e restrict=on: DHCP Discover/Offer/Request/ACK, XID b805582f; pannello reale mostra IP assigned, en0, 10.0.2.15. Refresh e uscita/riapertura verificati visivamente. 1213 record CRC validi, nessun abort o uscita UI catturato. 2473 frame completati, zero fallimenti/fault/late pending, DIRECT e CPU fallback0.
- SpringBoard21 e backboardd13 restano vivi in entrambe. VM conservate in pausa. Il primo schermo nero era inattività/autoblocco: il successivo Power ha mostrato la lockscreen e lo sblocco la Home; non era un esito negativo del loader.

Questo è un collaudo software nativo. QEMU riasserisce il bit RX: la specifica proprietà del latch è verificata dal fixture C, non dal modello. Non è prova fisica di RF, WPA2, router, Internet, wake Scorpion o eliminazione degli stutter. Nessun benchmark FPS eseguito.

## Reversibilità e revisione

Rootfs-v1 è fallita nel generatore, perché il record della radice HFS CNID2 ha parent1; conservata e mai consegnata. Rootfs-v2 esclude quella radice durante il percorso di metadati. La revisione ha richiesto anche chmod0755 esplicito per non dipendere dalla umask; la candidata esistente è stata verificata root:root0755, file binario0755 e plist0644. Il codice del generatore include controlli finali. Nessun ulteriore blocco concreto trovato dal revisore.

Delta di 19301 byte in 5104 run. Inverso applicato a una copia separata: hash identico alla RUN54. fsck_hfs -fn sul device virtuale attach readonly: exit0 e immagine invariata. La chiamata preliminare su file raw è stata rifiutata per block size ioctl e non è contata come controllo riuscito. Il detach riguarda solo questa immagine nostra, mai la microSD fisica.

## Consegna e limiti

Destinazione: Build e consegne/HD2 - RUN55 - WIFI E IMPOSTAZIONI. Tre cartelle boot ios6, IOS7 e XNU6P; avvio XNU6P. La consegna comprende istruzioni italiane, stato inglese, configuratore locale senza credenziali incluse, originali/delta/inverso, evidenze e ZIP completo. Il risultato di confezionamento e gli hash definitivi sono in BUILD.json e ZIP-VERIFICATO.json della consegna. Non aggiungere un aggiornamento leggero.

RUN54 originale e copia congelata restano conservate. Nessuna installazione automatica sulla scheda, nessun upload. Il precedente format/install RUN54 sulla microSD risultava incompleto dopo la scomparsa del dispositivo; non dichiararlo completato. Backup integrale e originali precedenti restano sul Mac. Non riusare il vecchio numero disk16 senza reidentificazione.

Audio ancora aperto e fail-fast conservato; nessuna modifica di GPU/freedreno o ricarica. Nessuna nuova correzione di Edit Foto, tasti volume, multitouch o persistenza. Wi-Fi fisico ancora da provare: non presentare la RUN55 come Internet già funzionante.

## Consegna completa verificata

RUN55 completata localmente. ZIP HTC-HD2-iOS6-RUN55-COMPLETA.zip: 806905667 byte, SHA256 3344d2787a0421a03b6239aacc63d70a3a475569124e563b565ca38d665684ee. Tutti i 34 membri riletti con CRC/SHA e tutti i quattro file di avvio riletti con SHA. RUN54 intatta e nessuna installazione microSD o upload. I limiti fisici sopra restano validi.
