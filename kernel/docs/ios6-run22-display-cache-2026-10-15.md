# Run22 — display, cache e telemetria — 15 ottobre 2026

Build completa pronta per la prova hardware. Implementazione commit `5630d2b0`, ramo locale `ios6-run22-display-storage-telemetry`. Checkpoint richiesto prima delle modifiche: `9de2276`; analisi hardware run21 `6578cfc`. Nessun push, upload, cancellazione di originali o intervento su freedreno. MicroSD non scritta né espulsa; puoi espellerla dal Finder e rimuoverla.

## Consegna e avvio

Cartella nuova sul Desktop: `HD2 - RUN22 - DISPLAY E CACHE`. Usa `BUILD COMPLETA` oppure estrai `ios6-run22-display-cache-20261015.tar.xz`. Conserva una copia della precedente scheda sul computer, poi copia **ios6, IOS7 e XNU6** nella radice della microSD. `ios6` minuscolo. MAGLDR: Services > BootSettings > AD SD Dir = **XNU6**, poi Boot AD SD. La build completa basta da sola.

Archivio completo: 653056540 byte. SHA256 `3315315635869237321dc463588772c67fb044cf325120515df8fa18e568d9e1`. ROOTFS identica byte per byte alla run21 con Info corretto: `f46e24a13d6f3a9ee204717ae39bb43caadf6da733ac6f34aaf8be48c43786eb`. Nuovo zImage `3cd45bdeb6f36be21393c217ea2c375046c328c0cac1dbab7db2157ce707c6c2`; kernel `d3c7f5127d796f74045e89765b2e3da27fa22000eead176070d9892b4eedcacc`.

L’aggiornamento leggero era già preparato e resta conservato, ma su tua richiesta la consegna principale è **intera**. Non serve copiare anche l’aggiornamento.

## Cosa cambia

1. **PPP diretto:** due buffer RGB565 contigui e non cache alternano l’uscita PPP; solo dopo il vero completamento il display può leggerne direttamente uno. Elimina la copia finale di 768.000 byte per presentazione. Il framebuffer originale resta il fallback CPU e il bersaglio separato del fatal painter. Un buffer non viene riutilizzato con DMA pendente; errori PPP mettono i buffer in quarantena. Il secondo buffer costa circa 750 KiB; se allocazione o test colori falliscono, resta la CPU.
2. **Attese e misure:** l’attesa DMA cede la CPU quando gli IRQ sono abilitati, mantenendo timeout e verifica del vero DONE. Contatori separano copia sorgente, pulizia cache, PPP, copia finale, drain precedente, attesa display e totale. Pochi campioni riservati arrivano al log senza fare I/O dalla presentazione. Questi tempi non sono FPS dell’interfaccia.
3. **Cache microSD:** anche le letture contigue usano la cache già esistente di64 settori; evitano di rileggere prefissi già presenti e popolano solo dopo successo completo. Priorità COW, confini degli extent, errori e limiti memoria restano rispettati. Nessun cambio al clock SD, prefetch o scrittura aggiunta al filesystem base.
4. **Power:** nuovi contatori distinguono evento accodato, richieste native/brightness e risultato I2C. Nell’emulatore Power porta a schermo nero e poi alla lockscreen, con livello0 e512. Nel test è brightness che cambia; P0 resta0. Un enqueue non prova la ricezione di SpringBoard e un successo I2C non prova lo spegnimento fisico. **Bug sul telefono ancora da verificare, nessuna correzione del protocollo inventata.**
5. **Batteria:** attivato il servizio DS2746 in sola lettura sul bus I2C serializzato, con tensione/corrente/ADC/ACR e presenza cavo, validità e rimozione dei dati numerici obsoleti. Nell’emulatore la lettura gauge restituisce errore-3, dichiarato invalido. Serve il telefono per verificarne la risposta. Non viene pubblicato IOPMPowerSource: mancano calibrazione del pacco per SOC/temperatura e classificazione USB/AC. **Nessuna percentuale vera ancora, nessun controllo di ricarica e nessun valore fittizio.**

Backboardd, configd e firma della ROOTFS restano quelli run21: nessuna nuova patch binaria o firma in run22. Info è già confermato risolto sul telefono dall’utente.

## Verifiche eseguite

- Compilazione RELEASE exit0, ripetuta nel log `build-release-20261015-071002.log`; kernel identico a quello dei test.
-66 unittest host passati; suite cache C99/C++11 con ASan/UBSan passata. Comprendono output alternati, limiti, fatal restore reale, completamenti/timeout, backlight, logger e invalidazione gauge.
- Booter MAGLDR:60 controlli riusciti, zero errori; kernel incorporato confrontato byte per byte.
- QEMU probe57 diretto,58 PPP con copia,59 CPU: stesso kernel/ROOTFS, cambiano soltanto gli argomenti nativi di avvio. Lockscreen con sfondo, sblocco, Home, Impostazioni e Info verificati visivamente nelle tre modalità. Nel diretto verificati Home fisico, doppio Home/multitasking e Power nero/risveglio alla lockscreen. Nessuna iniezione memoria o simulazione della UI: solo touch/tasti/GPIO emulati.
- Nel diretto il campione osserva4183 presentazioni DIRECT, zero COPIED/CPU e copia finale0; BOOTOBS riporta4109 completamenti, zero fallimenti, zero righe copiate. Letture MMIO rilevano l’alternanza reale di0x290d1000 e0x2918d000. Nelle altre modalità i contatori mostrano il percorso COPIED o CPU previsto. Contatori di presentazione senza errori nelle tre prove.
- Archivio completo riletto integralmente e tutti9 file confrontati con la cartella, ROOTFS compresa. ZIP già creato controllato con CRC e hash; file di avvio corrispondenti.

Screenshot e log sono in `PROVE EMULATORE`; dati strutturati in `PROVE-RUN22.json` e `VERIFICA-CONSEGNA.json`. Questi test **non provano aumento FPS su HD2, coerenza cache/FIR del PPP reale o spegnimento del pannello fisico**.

## Confronto sul telefono

Avvia prima normalmente, poi prova sempre le stesse app e gli stessi gesti. Per PPP con copia, conserva startup.txt e usa una copia di `XNU6/startup_PPPcopy.txt` chiamata startup.txt. Per CPU usa allo stesso modo `startup_CPU.txt`. Per tornare al diretto ripristina startup.txt normale. La build intera contiene tutto; non serve cambiare ROOTFS o zImage per il confronto.

Verifica Info e scorrimento, Home da un’app, doppio Home, Power con attesa10 secondi e secondo Power. Annota se lo schermo si spegne fisicamente, eventuali artefatti e differenze di reattività. Dopo la sessione conserva **IOS7/BOOTLOG8.BIN** prima di sostituire il log. Una sessione con cavo e una senza consentiranno di controllare la telemetria gauge, senza abilitare ricarica.

Per tornare a run21 ripristina IOS7/XNU6 precedenti; ROOTFS identica. La consegna run21 si trova ora in Documents/HD2 - RUN21 - INFO E PPP e non è stata modificata da questo lavoro.

## Decisioni e limiti della revisione

La revisione indipendente non trova problemi critici o importanti e considera la build candidata al test hardware.

- Decisione: mantenere il protocollo microP esistente e misurare il caso Power prima di cambiarlo. Una modifica non provata potrebbe rompere il risveglio funzionante.
- Decisione: servizio gauge in sola lettura, senza IOPMPowerSource o percentuali non calibrate; evita di mostrare dati inventati, ma l’icona batteria resta da completare.
- Minore rinviato: il log riservato Power non scatta per variazioni isolate dei soli contatori P1/invalid/notready. I contatori appaiono al successivo evento tracciato; un evento isolato potrebbe non arrivare alla SD. Limite24 record per preservare il budget.
- Copertura residua: test reale del binding/fatal restore e test separati di late DMA; manca un unico fixture che interrompa una presentazione completa con fatal. L’osservazione dei pixel è non atomica, come già documentato.

Nessuna prova nuova sul telefono: prestazioni e comportamento Power reali restano il prossimo passo.
