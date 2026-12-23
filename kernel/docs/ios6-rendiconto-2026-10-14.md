# Rendiconto iOS6/HD2 — 14 ottobre2026

La build finale run18 raggiunge nell'emulatore HD2 la lockscreen autentica senza richiesta di codice, la Home, lo scorrimento alla seconda pagina e ritorno, l'app Impostazioni e il pannello Generali. Prova finale35 eseguita con controller touch e senza debugger. PreferencesPID25 resta attivo; le schermate native sono incluse nel pacchetto. Alla chiusura delle prove in emulatore non era ancora disponibile una prova hardware; vedere l’aggiornamento seguente. Nessuna microSD fisica modificata o rimossa dall’agente in questa sessione.

## Correzioni e causa del blocco

La copia posseduta dei nomi e valori del device tree elimina i riferimenti a memoria temporanea del bootloader sul solo targetLEO. Configurazione hardware e font originali vengono nuovamente caricati. Il formato nativoiOS6 del touch e la coda limitata restano invariati rispetto alla Home verificata.

La richiesta di codice era spuria sul nuovo fixture senza keybag. Un servizio dichiaratamente di stato legge soltanto inizializzazione/stato3, con marker root0400, genitori fidati, rootHFS/COWvolatile e directory keybag vuote riconvalidate ogni volta. Autenticazione, modifica codice e crittografia non sono implementate; richieste diverse vengono rifiutate. La radice del fixture è stata ristretta da root:admin01775 a root:wheel0755, modificando tre byte dei metadati di catalogo. Nessun dato protetto è stato sbloccato o eliminato.

Dopo Home, il tocco terminava correttamente ma SpringBoard attendeva workspaceDidSuspend nella transazione SBAwayController. L'originale backboardd rifiutava il secondo collegamento per com.apple.backboard.client: osservato tramite debugger con confronto dei byte del metodo e token audit euid/ruid501,PID20,idversion12. L'entitlement esiste nella firma originale; il verificatoreSecTask dipende dal servizio AMFI mancante.

La patch finale di backboardd cambia soltanto le due chiamate dei collegamenti iniziali, file2608c e1016e. Payload440byte nel paddingRX esistente; nessuna nuova sezione o permissione. Controlli originali tentati per primi. Il fallbackworkspace usa il vero getter audit originale, riconosce prologo/stub del firmware e impone sempre uid501, token attuale, CDHASH originale, validitàCS_VALID, hash del blob entitlement3908 e ricontrollo finale. I pagehash e CS_HARD dello SpringBoard originale sono applicati dal kernel. Nessun helper comune viene sostituito.

La revisione ha trovato e riprodotto un caso limite nella prima variante416byte: un secondo helper positivo poteva saltare il controllo pinned dopo il rifiutoXPC. La versione440byte lo elimina e il test ora copre proprio quella divergenza. Solo la versione440 è consegnata; la prova35 la verifica realmente.

Firma daemon: ad hoc legacyv0x20100/SHA1; requisiti, entitlement, CMSvuoto e dimensione333120 originali conservati. Nessun certificato Apple falsificato. SpringBoard eseguibile byte-identico all'originale.

## Verifiche e limiti

37 test host passati; kernelRELEASE compilato con exit0; GenericBooter60passati/0falliti, kernel incorporato verificato; codesign--verify--strict del daemon passato; fsckHFS in sola lettura: volumeOK. Log finale con 1114 recordCRCvalidi e0invalidi. Le quote del logger possono escludere messaggi successivi: l'apertura di Preferences e le schermate sono anche verificate direttamente.

La scala1.5 è stata scartata: causa un'asserzione del buffer grafico dello SpringBoard originale. Impostazioni resta centrata320×480 sul pannello480×800. I gesti dentro Impostazioni sono verificati aprendo Generali. Telefonia, Wi-Fi, Bluetooth, sospensione del telefono e persistenza non sono verificati; il root è volatile.

## Pacchetto e ripristino

Pacchetto tester-package/ios6-run18-home-settings-20261014: cartelleIOS6,IOS7,XNU6, avvioMAGLDR, loggernuovo abbinato al nonce del kernel. In MAGLDR scegliere AD SD Dir=XNU6 e Boot AD SD. Copiare soltanto le tre cartelle attive nella radice della microSD FAT32, conservando prima le proprie copie sul computer.

ROLLBACK contiene anche il precedente pacchetto run16 completo e gli eseguibili originali. SOURCE conserva snapshot corrente, diff rispetto aHEAD e backup disponibili; REPORTS contiene log, provenienza, schermate e manifest. Gli originali del progetto restano inoltre in private-reference. Nessuna scheda fisica è stata aggiornata durante questa sessione.

## Aggiornamento: prova hardware fornita dall’utente

L’utente riferisce che la build funziona sul telefono e fornisce le foto 197291.jpg (Home sul dispositivo HTC HD2) e 197290.jpg (Impostazioni sul dispositivo). Le immagini documentano queste due schermate sull’hardware reale; non documentano direttamente la lockscreen, la fluidità, la stabilità nel tempo o il funzionamento delle radio. Lo sfondo della Home appare nero e Impostazioni resta in un’area più piccola del pannello.

L’utente segnala che la cartella della rootfs deve chiamarsi `ios6`. Il sorgente IOS7LeoHFSFile.cpp indica `IOS6/ROOTFS.HFS`; fat_locator.c cerca il nome breve FAT `IOS6       ` e `ROOTFS  HFS`. Su una normale microSD FAT32 la visualizzazione minuscola `ios6` corrisponde allo stesso nome breve. Convenzione consigliata per le istruzioni: `ios6/ROOTFS.HFS`, `IOS7/BOOTLOG8.BIN`, `XNU6/startup.txt` e `XNU6/zImage`, nella radice della scheda. La cartella selezionata in MAGLDR rimane `XNU6`. Non attribuire un’eventuale correzione del boot alla sola differenza di maiuscole senza un confronto della struttura effettiva della scheda.
