# RUN30 — Power e correzione della cadenza

Base conservata9a967ed, implementazione484da4e7. La build include Power f551230f.
Consegna completa separata, tre cartelle ios6/IOS7/XNU6P. Nessun upload o espulsione.

## Correzioni effettive
1. Rilascio Power breve: vero microP BL_EN=0 immediato, latch contro callback
   arretrati, retry finito, intento distinto dallo stato hardware; wake nativo.
2. Il timer del display prima aspettava16667us DOPO aver terminato il gestore:
   IPC, logging e ritardo accumulavano deriva. Ora wakeAtTime segue una scadenza
   assoluta per generazione, salta i periodi passati con aritmetica limitata e invia
   una sola notifica con timestamp reale. Non cambia la proprietà dei diritti Mach.

49 test host GREEN, regressione RED/GREEN sui metodi reali, ARM RELEASE
build-release-20261016-075008.log exit0, MAGLDR60/60. Revisione indipendente senza
finding bloccanti; limiti non bloccanti del modello clock/ABI/concorrenza in REVIEW.txt.
QEMUprobe81: lockscreen/Home; microPoff e tutti pixel neri al campionamento162.3ms;
risveglio nativo assestato sulla lockscreen e sblocco touch. La prima cattura dopo10s
al wake era ancora nera; la successiva dopo18s mostrava la lockscreen. Non spacciare
questa latenza host per misura fisica. Spotlight mostra campo ricerca/tastiera;
le prime catture intermedie non dimostrano eliminati gli scatti. Nessun FPS inventato.

## Lista dell'utente: stato preciso
1. Spotlight a scatti: difetto di pacing corretto, scatti fisici non ancora verificati.
2. Stutter pagine Home: stesso miglioramento di cadenza; non dichiarato risolto.
3. Searching: aperto. È attesa della telefonia/CoreTelephony, non prova di Wi-Fi.
   Mancano driver e servizi compatibili per modem; nessuna etichetta fittizia.
4. Touch dopo blocco automatico: aperto. Due cicli manualiRUN29 e unoRUN30 passano.
   ControlloRUN29QEMU con Auto-Lock1Minute non ha riprodotto l'off dopo90s: la base
   contiene SBDisableAutoDim e SBAutoLockTime=-1. Non equivale al caso fisico.
   Linux htcleo sospende davvero l'alimentazione touch e al resume resetta/rileva/
   abilita nuovamente; il nostro driver non spegne il touch e mantiene il polling.
   Non copiare quel reset senza dimostrare che il controller viene spento realmente.
5. Cambio sfondo: aperto. Eccezione originale PhotoLibrary autorizzazione; tccd
   originale abortisce sandbox_init con ENOPOLICY103 (Policy not found), perché
   CONFIG_MACF c'è ma manca la policy kernel Sandbox. Il profilo tccd esiste già
   dentro sandboxd (1586byte, SHAe20d9547bd296a43abb9611f1cd67499296ceee066ca9d69e6d0ca69ace28b06).
   sandboxd stock è disabilitato, HostSpecialPort14; riattivare soltanto i servizi
   non crea l'enforcement kernel. Il modulo donorSandbox211.11 è già rilocato al
   kernel originale, stripped, dipende anche da AMFI/AppleMatch; corrispondenza dei
   nomi di135import non dimostra compatibilità ABI né protezione corretta. Serve
   audit/porting autentico prima di reintegrare i servizi. Nessun grant/policy fake.

Wi-Fi scannerfix9ac4fd0f resta separato, non consegnato al posto delle correzioni.
Foto/screenshot restano aperti. Non modificati GPU/freedreno, ricarica, firme o
protezioni globali. Backup e file manifest consentono ripristino dellaRUN29/28.

Spotlight assestato, ritorno con swipe e seconda pagina Stocks/Utilities verificati
visivamente in probe81; nessuna misura di fluidità fisica. Kernel finale:
a77cfa253f3d00714008f55b09338217992bc19eac5cf635c3030e6335a7bba9.
MicroSD aggiornata e riletta, W invariata. Scritture terminate, scheda non espulsa.
