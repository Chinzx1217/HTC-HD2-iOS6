# RUN29 — Power funzionale e problemi ancora aperti

Checkpoint precedente: 2e0f819; correzione funzionale f551230f.
Il GPIO segnala i fronti al controller backlight fuori dal lock della coda HID.
Sul rilascio breve manda il vero comando microP 0x26/data0; i callback di luminosità
arretrati non riaccendono la luce. Al massimo tre tentativi off, cancellati al wake
nativo. Intento e stato applicato separati anche dopo errore I2C. Nessun reset touch.

Verifiche: 48 test host con casi reali C/C++ ASan/UBSan, RELEASE ARM, MAGLDR60/60.
QEMU probe80: lockscreen/Home, due cicli Power con BL_EN0 e tutti pixel neri entro
i campionamenti a171.6ms e168.7ms dal rilascio; ritorno alla lockscreen, sblocco touch
in entrambi i cicli, Impostazioni e Home. Questa non è prova del tempo sull'HTC.
Revisione indipendente: finding retry riarmabili riprodotto RED, corretto e GREEN;
nessun Important/Critical residuo. Hash, immagini e log in VERIFICHE della consegna.

Build completa: Build e consegne/HD2 - RUN29 - POWER IMMEDIATO/BUILD COMPLETA,
cartelle ios6, IOS7, XNU6P. Già sulla microSD, hash kernel808fc199832c00724ec3894ae015d506c8df5f87ce6bb948aeecc12f40b90c9d.
ROOTFSf46 identico verificato con lettura integrale della scheda; W28 invariata.
Backup build/log fisici in BACKUP MICROSD PRIMA DI RUN29. Nessuna espulsione/upload.

## Lista vincolante dell'utente, 16 ottobre
- [ ] Scatti pesanti verso Spotlight: in analisi pipeline e cadenza vsync.
- [ ] Stutter fra pagine Home: in analisi; non dichiarato risolto dal cambio Power.
- [ ] Searching su XNU6P: stato telefonia, non Wi-Fi; niente stato connesso fittizio.
- [ ] Touch dopo blocco automatico: due wake manuali QEMU passano, ma non bastano;
  riproduzione automatica e confronto Linux necessari. Nessun reset a tentativi.
- [ ] Crash cambio sfondo: eccezione reale accesso Foto, tccd abortisce per policy
  sandbox assente; serve implementazione autentica, non concessioni TCC inventate.
- [ ] Wi-Fi non disponibile: scannerfix9ac4fd0f conservato separato, non consegnato
  al posto della correzione funzionale. Foto e screenshot pure restano aperti.

Non modificare freedreno/GPU, ricarica o protezioni globali. Conservare originali.
