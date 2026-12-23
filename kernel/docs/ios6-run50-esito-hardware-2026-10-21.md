# RUN50: esito negativo sul telefono, analisi del 21 ottobre

## Verdetto

La RUN50 non risolve gli stutter e il Wi-Fi sul dispositivo; l’utente segnala schermo nero aprendo Foto. Non raccomandarla come build corretta. Le modifiche erano reali e testate, ma mancava la dimostrazione che affrontassero le cause hardware. I test QEMU non sono stati un criterio sufficiente di efficacia fisica. Non prodotta un’altra build in questa analisi.

## Acquisizione immutabile e limiti

private-reference/analysis/ios6-run50-regression-20261020/hardware-run50-20261021T120237Z/INPUTS.json: kernel7653120byteSHA59e5c131b6d3dea2db80a9eb12e7a549ea4de7606edd4b022d32742ee0cf01fb, esatta RUN50 consegnata; log2054e16a7d08a26646a531bcc418be7772eca59336de26c29dfadc62aebef0ae,1818recordLEOREC01CRCvalidi, un BOOT_START, nessun settore record con CRC errato. Kernel/log/startup/ricevuta copiati sul Mac. Non letti CFG o credenziali, non modificata né espulsa la scheda. ROOTFS non riletto integralmente in questo passaggio: non attribuire una nuova verifica hash al suo contenuto.

## 1. Crash del compositore e Foto

private-reference/analysis/ios6-run50-regression-20261020/hardware-run50-20261021T120237Z/console.txt:1753: il kernel rileva un tentativo di eseguire una pagina read/write di backboardd13. PC1ed6fb98, fault di permesso; uscitaSIGBUS10 e ripartenzaPID24 a1772. Una protezione correttamente intervenuta non va disattivata per nascondere il problema.

private-reference/analysis/ios6-run50-regression-20261020/hardware-run50-20261021T120237Z/console.txt:2713 e2923: abort di notifyd19 a00ae773c e leo-wifi-dhcp15 a6e6f6974. Quest’ultimo valore ha byte ASCII little-endian `tion`; è compatibile con un puntatore di controllo errato, non prova quale componente lo abbia generato. Non è dimostrata una causa unica dei fault.

private-reference/analysis/ios6-run50-regression-20261020/hardware-run50-20261021T120237Z/console.txt:3166: secondo backboardd24 data-abort a1. Segue riavvio dell’ambiente UI. A3233 launchd ferma MobileSlideShow39; a3240 esce con SIGTERM15. Nessuna eccezione autonoma di Foto nel campione: l’app può essere stata una vittima del riavvio, non è corretto attribuirle un nuovo bug indipendente già dimostrato. Il rapporto dell’utente è valido, la causalità precisa resta aperta.

Simbolicazione in FAULT-SYMBOLICATION.json: trapMach originale ARM, svc aentry+16 e PCsuccessivo+20 verificati; slide02069000. LR del primo fault punta alla continuazione CoreFoundation dopo un BLXr9. Il nome dell’export precedente NON identifica il nome della funzione interna. Non provato se il puntatore sia stato corrotto da heap/lifetime/ABI, kernel/pmap/cache, oppure altro percorso. Non patchare callback o autorizzare memoria RWX per tentativi. La cache di riferimento è quella della consegna, non un nuovo dump RAM fisico.

## 2. Percorso grafico e limiti prestazionali

private-reference/analysis/ios6-run50-regression-20261020/hardware-run50-20261021T120237Z/console.txt:3323:1313frameDIRECT,CPU0,copied0. Il percorso diretto resta attivo nel campione hardware: non supporta l’ipotesi del ritorno generalizzato al fallback CPU. A3325 il massimo completo osservato è80.994ms e il massimo DMAwait67.810ms; non sono FPS e non includono tutto il lavoro UIKit/CoreAnimation precedente alla presentazione. Il massimo dei backend nei campioni swapmeta è81.024ms. I contatori riguardano chiamate completate; non provano che tutti i blocchi siano assenti o che ogni pausa derivi dai crash.

private-reference/analysis/ios6-run50-regression-20261020/hardware-run50-20261021T120237Z/console.txt:2981:1721invii,1721successi,0errori al campioneM103. Non c’è evidenza in quel campione che la coda piena fosse la causa fisica degli stutter. La correzione backpressure è una proprietà del protocollo verificata nei test, non una correzione del sintomo confermata dall’HTC.

## 3. Wi-Fi: punto di blocco più ristretto

private-reference/analysis/ios6-run50-regression-20261020/hardware-run50-20261021T120237Z/console.txt:349–358:FLAGS1(join),5(rawLINK),9(SUPP6,rawLINKperso); a388 FLAGSb(SSID+KEYED senzaLINK). A623 scadenza associazione-2; a646 secondo tentativo confault-16,CONTROL3. Non qualificato link, nessun DHCP o Internet fisico. La modifica NDIS è presente, ma non sufficiente.

Il codice xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/leo_wifi_sdio.c:780–786 azzera evidenzaLINK/SSID quando un evento identitario esplicito cambia peer; PSK_SUP6 vi partecipa a783. La sequenza è compatibile con questo ramo. Il log non conserva tipo e MAC di ogni evento, quindi non dimostra quale indirizzo differisca né autorizza a ignorare identità estranee. Verificare prima la semantica reale dell’indirizzoPSK_SUP e il peer corrente dal firmware, preservando autenticazione e query SSID/BSSID. Inoltre il servizio DHCP ha un crash distinto da risolvere prima di promettere Safari funzionante.

## Decisione tecnica

C’è margine d’indagine concreto: associazione Wi-Fi ormai circoscritta e crash del compositore realmente osservati. Non c’è una prova sufficiente per promettere stutter assenti o una prossima build risolutiva. Prima viene la stabilità di backboardd e degli altri servizi sul dispositivo, poi la misurazione degli scatti; mantenimento dello stato Wi-Fi va verificato separatamente. Un’altra ottimizzazione generica, un tweak Cydia o l’assenza della GPU non sono una causa dimostrata dai dati raccolti.

Nessuna nuova patch, build, ripristino o scrittura sulla microSD in questo passaggio. Gli originali e la RUN50 fallita sono conservati. Nessun caricamento online.
