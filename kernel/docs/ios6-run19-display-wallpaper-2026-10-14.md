# Run19: sfondo originale e applicazioni a pieno pannello

Prima delle modifiche è stato creato il checkpoint `ebe1a07bb4a3b33830b80b4c9f47a6ef0fad8e7f`, con sorgenti, patch, test e rendiconti della run18 confermata su hardware. Gli archivi run18 sono conservati separatamente. Nuovo lavoro sul ramo `ios6-run19-display-wallpaper`. Nessuna microSD fisica aggiornata o rimossa dall’agente.

## Causa e correzione

Il framebuffer precedente espone480×800 a iOS6, mentre le applicazioni del firmware3GS mantengono la geometria nativa320×480. La prova precedente a scala1,5 causava un’asserzione nel buffer temporaneo originale di SpringBoard.

SpringBoardUI legge `LockBackground.cpbitmap` e `HomeBackground.cpbitmap` nella Library/SpringBoard dell’utente; Home può ripiegare su Lock. Nella rootfs iniziale quei file non esistono. La migrazione originale è invocata durante applicationDidFinishLaunching: e risolve il nome dell’immagine di default dai bounds UIScreen. Con480×800 cerca `default-800h-480w.png`, assente; con320×480 usa l’esistente `default.png`. Analisi statica del cache originale: SBWallpaperPerformMigrationIfNecessary36625a40, resolver36631804; callsiteSpringBoard597c, stub213d38. Disassemblati salvati nella cartella probe37.

La variante espone un canvas coerente320×480@1 nel display e nei descrittori delle superfici. La composizione resta quella originale Apple su CPU. Solo l’ultimo invio al pannello espande i pixel a480×800 con nearest-neighbor e converte BGRA/RGBA in RGB565. I controlli fisici di bootvideo, proprietà del framebuffer, protocolloMDP, DMA_DONE, timeout e fatal painter restano effettivi. Il nuovo contratto backend porta esplicitamente larghezza e altezza sorgente e rifiuta le altre geometrie prima di scrivere pixel.

La rootfs consegnata è byte-identica alla run18; nessun nuovo eseguibile o asset viene installato. Il lookup nativo rende utilizzabile lo sfondo stock tramite la migrazione originale. La persistenza rimane quella precedente: RAMCOW volatile.

L’espansione sull’intero pannello ha fattori1,5×orizzontale e1,6667×verticale: l’immagine risulta allungata verticalmente dell’11,11% rispetto alla proporzione originale e ha pixel ingranditi. È una scelta per riempire il pannello senza attivare la scala frazionaria che arrestava SpringBoard. I tocchi normalizzati seguono il canvas; posizione dell’icona, gesto di sblocco, apertura Generali vicino al bordo destro, scorrimento e ritorno superiore sono verificati.

## Prestazioni e GPU

Il canvas riduce da384000 a153600 i pixel da comporre per frame, pari al60%; il buffer BGRA primario passa da1536000 a614400byte. L’output rimane384000pixelRGB565 e768000byte. Questo non implica una riduzione del60% del tempo totale o un aumento equivalente degli FPS.

Il vecchio oggetto ARM a-O0 chiamava leo_scanout_rgb565384000volte per frame; l’attributo always_inline elimina il helper separato nel nuovo oggetto. Nessun uso di NEON nel kernel, modifica della coerenza cache o completamento DMA simulato. Il benchmark del solo convertitore su RAM del Mac non mostra un guadagno significativo; non viene presentato come prova hardware. Coppie di scritture32bit, framebuffercached e driverAdreno restano differiti: il vantaggio non è dimostrato e le ultime due opzioni richiedono ulteriore gestione VFP/cache o un vero driver. MDP31 è lo scanout, non accelerazioneGPU del compositor.

Campioni diagnostici QEMU di backendcompletato: prova35 mediana13,763ms su33campioni, prova36 mediana5,676ms su14campioni. Sono esecuzioni diverse, non un benchmark controllato della fluidità totale, e non predicono gli FPS sul telefono. La stima utente5–10fps per la run18 resta una valutazione visiva.

## Verifiche

39testhost passati:17abort-diag,14audit/CDHASH,8backboardd. Il test nuovo verifica converter reale, BGRA/RGBA, canvasnativo/legacy, pitchpadded, allocazione insufficiente/overflow, canary e inputimmutato. Una regressione nei campioni del bufferprimario è stata riprodotta prima della correzione; il test estrae l’osservatore reale ed esegue ASan. La revisione indipendente ha inoltre provato32casi full-frame con ASan/UBSan e non ha individuato problemi di bounds. Due rilievi diagnostici/lineending risolti e ricontrollati. gitdiffcheck pulito.

RELEASE compilatoexit0; GenericBooter60pass/0fail; kernelincorporato verificato. Probe37senza debugger: lockscreenstockconwallpaper, Homeconwallpaper, swipepagina2/ritorno, Impostazioniapienopannello, Generali/scorrimento/ritorno. Log1102recordCRCvalidi e0invalidi; Preferences osservato nel log; nessun arresto segnalato dei tre processiUI nei record acquisiti. Quote diagnostiche possono escludere messaggi successivi: le schermate e i gesti sono prova distinta. Nessuna nuova prova hardware perrun19.

## Consegna e ripristino

Pacchetto `tester-package/ios6-run19-wallpaper-native-20261014`: cartelle `ios6`, `IOS7`, `XNU6`. BootMAGLDR: AD SD Dir=XNU6, Boot AD SD. Archivio completo tar.xz611400996byte, SHA256fe15e7d5b15470e715d649d0817e3682bddad2df4ee04a5509e1bf5a4f86538c.

AggiornamentoZIP2733405byte: soltanto nuoveXNU6, logIOS7vuoto e istruzioni. Per una scheda run18 non serve ricopiare ROOTFS.HFS. Conservare sul computer la precedenteXNU6 e BOOTLOG8.BIN; ripristinarli per il rollback. Il bootargument leo_ui_native=0 seleziona inoltre il canvas precedente; questo knob è verificato nel codice/tests, non mediante una prova hardware separata. Ripristinare l’archivio run18 è il riferimento provato.

Richiesta di verifica sul telefono: foto lockscreen/Home/Impostazioni, tocchi ai bordi, swipe e ritorno; video del medesimo gesto su run18/run19 se possibile per misurare fluidità. Nessun cambiamento alla firmaad hoc compatibileiOS6 di backboardd o all’eseguibile originaleSpringBoard.
