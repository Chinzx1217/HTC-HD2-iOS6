# Run23 — CPU selettiva e HTC HD2 in Info — 15 ottobre 2026

Build completa pronta per la prova sul telefono. Commit di implementazione `4b009293fcc29848c8a39ff9a5a3440a59f363a2`, checkpoint precedente `4d8c4fa`, ramo locale `ios6-run23-cpu-about`. Nessun upload/push, nessuna scrittura o espulsione microSD, nessuna cancellazione degli originali.

## File e avvio

Sul Desktop: **HD2 - RUN23 - CPU E HTC HD2**. Usa la cartella `BUILD COMPLETA` oppure estrai `ios6-run23-cpu-about-20261015.tar.xz`. Conserva la build precedente sul computer e copia **ios6, IOS7, XNU6** nella radice della microSD. `ios6` minuscolo; non copiare soltanto la cartella contenitore. MAGLDR: Services > BootSettings > AD SD Dir = **XNU6**, poi Boot AD SD. La build completa basta da sola. Non è stato prodotto un aggiornamento leggero.

Archivio: 653066016 byte, SHA256 `ab917ba8bc5580e4ed2f4e98406aef397699085ccf33ab8fc92602a04fdf8716`. Riletto interamente: tutti9 file corrispondono alla cartella e al manifesto.

- ROOTFS: `f46e24a13d6f3a9ee204717ae39bb43caadf6da733ac6f34aaf8be48c43786eb`, identica alla run22.
- zImage: `07636819064f160fe43613b5dce3d7113306a0d5999178bfd218f39754d37b77`.
- Kernel: `3fd2e0de20a2ce40d10bc22c9130847fb7a9a12ec661c48a0510b41446c55860`.

## Ottimizzazione CPU

La base ARM usa O0. Ora soltanto cinque oggetti RELEASE ARM QSD8250_LEO usano **O2**: `leo_scanout_fast.o`, `IOS6LeoPPP.cpo`, `IOS7LeoHFSFile.cpo`, `leo_cow.o`, `fat_locator.o`. Sono lavoro puro sulle righe video, preparazione PPP, percorso HFS/cache, COW e localizzazione degli extent FAT.

Le funzioni sulle righe sono separate in un’unità ottimizzabile, usando gli stessi helper e gli stessi pixel della run22. Mantengono gli accessi volatile alla memoria del display, i limiti di geometria del chiamante e la maschera IRQ per riga. Controllo DMA, bootstrap, clock, driver SDCC, touch e il resto del kernel conservano le impostazioni precedenti. Soft-float rimane; vettorizzazione loop e SLP esplicitamente disabilitate. Nessuna nuova istruzione VFP/NEON trovata nel disassemblato dei cinque oggetti.

Il profilo usa i per-object CFLAGS_RM/CFLAGS_ADD esistenti. I soli cinque oggetti vengono ricompilati a ogni build, evitando oggetti obsoleti quando il profilo passa1→0→1. `LEO_CPU_OPT=0` è un’opzione di compilazione per sviluppatori, non un bootarg.

Disegno delle app e composizione rimangono software. Non cambia il binario di SpringBoard/QuartzCore. Questo può ridurre il lavoro dei percorsi kernel interessati, ma **non dimostra ancora un guadagno FPS o di latenza sul telefono**. Timer, logging e clock non sono stati alterati in questo confronto. Nessun intervento su GPU/freedreno, Wi-Fi, audio o ricarica.

## Modello HTC HD2 nella pagina originale

La causa di N/A era un `model-number` ereditato di16 byte tutti zero. Il codice originale AboutController legge questa proprietà come CFData su **IOPlatformExpertDevice**, la converte in stringa e usa N/A se vuota. Aggiunge anche il suffisso commerciale Apple `RegionInfo`; l’ADT ereditata conteneva `IP/A`.

Il driver Leo pubblica sul provider i dati OSData corretti: prima `region-info` con un solo NUL, poi `model-number` con gli8 byte `HTC HD2` più NUL. Se la prima pubblicazione fallisce non procede alla seconda. La proprietà è copiata da IORegistryEntry, senza puntatori temporanei.

**Info mostra esattamente HTC HD2**, verificato visivamente nel programma originale nelle tre modalità. Scorrimento, ritorno e riapertura riusciti. Wi-Fi/Bluetooth continuano a mostrare N/A e il seriale resta quello precedente; nessun identificativo inventato.

Non sono modificati Preferences, localizzazioni, configd, backboardd, firme, ROOTFS, hw.machine, ProductType, gIODTModelKey o preferenze dell’utente per lingua/paese. La proprietà `region-info` svuotata è metadato commerciale Apple ereditato; altri chiamanti MobileGestalt RegionInfo possono ora ricevere una stringa vuota. Non si dichiara un audit completo di tutti i consumatori di quella query. Questa scelta evita di attribuire all’HTC un codice commerciale Apple. Evidenza nativa e test: `tools/leo-rootfs/about-model/README.md`; originali conservati in private-reference/analysis/ios6-run23-about-20261015.

## Verifiche

- Compilazione finale RELEASE exit0: `build-logs/build-release-20261015-084200.log`. Comandi effettivi confermano esattamente i cinque oggetti O2, con soft-float e vettorizzazione disabilitata.
-75 unittest host passati (66 precedenti,5 profilo CPU/righe,4 pubblicazione modello), più suite cache/COW con sanitizzatori. Gli stessi test PPP e cache/COW sono passati anche ricompilati O2 con ASan/UBSan. Test RED→GREEN osservati per flag, wrapper, cambio profilo e proprietà modello/suffisso.
- Audit ARM dei cinque oggetti: nessun mnemonico VFP/NEON trovato.
- Booter MAGLDR:60 controlli riusciti, zero errori; kernel incorporato confrontato byte per byte.
- QEMU finale: probe61 PPP diretto,62 PPP con copia,63 CPU. Stesso kernel e ROOTFS, soli argomenti nativi di avvio diversi. Lockscreen/sfondo, sblocco, Home, Impostazioni, Generali e Info HTC HD2, scorrimento/ritorno/riapertura verificati nelle tre modalità.
- Nel diretto provati Home fisico da un’app, doppio Home/multitasking e Power con schermo nero e successivo risveglio alla lockscreen. Il PPM nero contiene soli pixel RGB zero. I contatori registrano brightness0 e512 senza errori I2C; non è una nuova prova sul pannello reale.
- Contatori di presentazione senza fatal/fallimenti nelle tre modalità, con percorso DIRECT/COPIED/CPU previsto. Le prove non certificano prestazioni o coerenza cache dell’hardware reale.
- Nessuna iniezione di pixel o memoria del guest: input solo attraverso touch, matrice tasti e GPIO emulati. La prima prova60 è conservata separatamente; la consegna usa la61 definitiva.
- Revisione indipendente run23_final_review: nessun difetto critico/importante nei sorgenti; nota minore sul registro avanzamento risolta. Verifica archivio9file completata dopo compressione.

Prove, screenshot e log sul Desktop in `PROVE EMULATORE`; ricevute `PROVE-RUN23.json`, `VERIFICA-CONSEGNA.json`, `FINAL-COMPILE-FLAGS.json`, `FINAL-ARM-AUDIT.json` e `HOST-TESTS.json`.

## Prova essenziale sul telefono

1. Avvia la build completa normalmente. Apri Generali > Info: Modello deve essere HTC HD2; scorri, torna e riapri.
2. Confronta le stesse app/animazioni della run22. Prova Home da un’app, doppio Home e Power/risveglio. Annota artefatti, blocchi o differenze percepite senza convertirle automaticamente in FPS.
3. Se serve confrontare i percorsi video, conserva startup.txt e usa una copia di startup_PPPcopy.txt oppure startup_CPU.txt chiamata startup.txt. Entrambi fanno parte di questa build CPU ottimizzata. Per il confronto con kernel non ottimizzato usa l’intera run22 conservata.
4. Salva **IOS7/BOOTLOG8.BIN** dopo la sessione, prima di sostituirlo con un file nuovo.

La run22 è rimasta intatta e ha una copia aggiuntiva verificata in sola lettura sul Desktop, `HD2 - BUILD CONSERVATE - run22`, archivio SHA256 `3315315635869237321dc463588772c67fb044cf325120515df8fa18e568d9e1`. Per tornare indietro ripristina le sue tre cartelle.

Resta da verificare sull’HTC: guadagno di reattività, stabilità e spegnimento fisico del display. La batteria resta la telemetria in sola lettura della run22; nessuna percentuale inventata o ricarica nuova.
