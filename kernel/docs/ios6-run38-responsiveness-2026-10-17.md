# RUN38 — reattività, stato del 17 ottobre 2026

## Base hardware confermata

L’utente conferma che RUN37 spegne e riaccende immediatamente lo schermo tramite Power sul vero HTC. Conservare il comportamento microP/backlight. Il log acquisito in `private-reference/analysis/ios6-run38-phone-20261017/` contiene due boot; l’ultimo mostra 808 frame diretti, CPU fallback 0, PPP/DMA completati 808, errori 0. Lo switching BGRA8888 è attivo e verificato per readback. Il compositing delle app rimane software: il PPP accelera il passaggio finale al display.

## Modifiche di produzione

1. Il CodeDirectory approvato dello SpringBoard modificato riceve sia CS_HARD sia verifica reale degli hash delle pagine. L’identità originale rimane protetta. Nessun bypass globale.
2. Il collegamento AudioToolbox `0x30bd4510` restituisce il proprio errore nativo -1 nel profilo HD2 senza audio. I suoi undici chiamanti diretti mantengono le rispettive uscite di errore e cleanup. La guardia di inizializzazione `0x30bd4fcc` rimane intatta; nessun completamento audio fittizio e mediaserverd disabilitato.
3. Per un frame contiguo con stride 1280 il backend copia 614400 byte con una memcpy anziché 480 chiamate. Righe con padding, pulizia cache, fence, lease e controlli del vero DONE restano invariati. È una piccola ottimizzazione, non una misura FPS né prova che tutti gli stutter siano risolti.

Sorgenti commit `7974dc12`, ramo `codex-run37-audio-failfast`, worktree `private-reference/worktrees/claude-run34`. Build ARM RELEASE completata; confezionamento MAGLDR 60/60 controlli. Kernel mach SHA256 `35bf36f0a9310ebc40eaabd23d26571606331bd06a79d161a204921cb183fdd6`; zImage SHA256 `1826b4eaee770f3d0c174bb7a601f0574743ff4b312fbb4b21e1c445d283e651`.

Test: policy C reale con due identità, 320 mutazioni e null; blit reale con ASan/UBSan, righe contigue e padded, limiti e mancato DONE; quattro test audio/firma; suite preesistente abort-diag 56/56. Revisione indipendente senza finding funzionali bloccanti.

## Prove eseguite

ROOTFS audio-only `0098ea73847511e48f339af8ee67b415a2cd84695fbaa87e599da9d745fe5e11`.

- QEMU142, kernel di produzione: check-in nativo, lockscreen, Home e Calcolatrice originale; 1 + 2 produce 3. Non è misura di velocità hardware.
- QEMU143, stesso kernel: una copia privata ha un byte dello SpringBoard a offset file 0x3188 alterato mantenendo il CodeDirectory approvato. Il kernel segnala INVALID PAGE a offset 0x3000 e termina SpringBoard con SIGBUS (10). La precedente previsione SIGKILL non era il risultato osservato. Artefatto negativo escluso dalla consegna.
- Prova Power142 valida v2: schermo inizialmente visibile, nero a circa159ms dal rilascio, microP comando0x26/data00. Il primo tentativo era già nero prima della pressione e NON vale come prova; conservato separatamente. Wake/touch in verifica.

Ricevuta: `private-reference/analysis/ios6-run38-kernel-final-20261017/HARDENING-REGRESSION.json`. Build di produzione senza nuovi hook diagnostici; queste sono prove private.

## Sfondi e Foto

Altro worktree `run23-touch-senza-wifi`, ramo `ios6-run33-photos-wallpaper`: helper proprietario, ARM e ABI1.0 verificati. Il modello Unknown rende vuota la lista originale degli sfondi. Candidate v11 enumera coppie reali PNG/thumbnail sotto /Library/Wallpaper/iPhone, senza PhotoLibrary né autorizzazioni inventate; usa preview e scrittura native iOS. Salvataggio effettivo, annullamento e riapertura ancora da provare prima dell’integrazione.

Foto resta aperto: mancano servizio AMFI SecTask e policy Sandbox con emissione/consumo reale delle estensioni richieste da TCC. Non aggirare con un booleano true, falso grant o servizio di sicurezza che dichiara successo senza enforcement. Audit in `private-reference/analysis/ios6-run37-photos-native-auth-20261016/`.

## Consegna e microSD

Richiesta build completa normale, nessun upload. Originali e RUN32/35/36/37 preservati. La copia RUN37 sulla microSD è stata eseguita dall’utente; nessuna scrittura fisica eseguita da questa sessione. Auto-review aveva respinto l’installazione automatica per il precedente divieto di copiare nuove build: non aggirare. Acquisizione log autorizzata e completata; non espellere la scheda. Preparare RUN38 in una nuova cartella locale e consegnare istruzioni essenziali. La nuova build richiede prova sul vero telefono.

## Ulteriore difetto riprodotto: ammissione delle superfici

Durante la prova Home dopo Calcolatrice in QEMU142, una superficie 320x460/588800 byte valida è rifiutata con NoMemory. Con 12346 pagine libere, managed242221056, reserved100 e target576 il guard locale richiede15460 pagine: il driver rifiuta circa575KiB pur avendo48MiB liberi. Segue aborto SpringBoard; eccezione catturata NSInternalInconsistencyException, controllo dello stato di animazione. Non assumere che il solo ordine temporale provi ogni dettaglio dell’eccezione.

Commit funzionale `72ef94fd`: guard locale ora reserved+target (somma64bit); restano heap managed/8, tetto16MiB, uso al massimo della metà del surplus e controllo dopo allocazione/cleanup. Nessuna modifica globale VM. Fixture della funzione reale RED sul caso registrato, GREEN ASan/UBSan incluse soglie esatte/overflow; suite abort-diag56/56; revisione indipendente senza blocchi. `cb71cfa0` cambia solo fine-riga delle cinque righe nuove, contenuto normalizzato identico. Build ARM RELEASE072723 exit0 e MAGLDR60/60, kernel mach `66fe47c29671497a0f6a19c0ab258498d3793ef450ee8ed2cd9fd41a68857ce6`, zImage `d3b7b5b2c6830a3bcaf6c69cad0b241c4ae3e2b46eb7386b0ce2072dd6e35962`. Questi sostituiscono per consegna i kernel precedenti, conservati per confronto.

Wallpaper commit `1e42f3b` nell’altro ramo: selezione PNG originali, preview e Set Both nativi verificati in QEMU90; file cpbitmap/thumbnail realmente cambiati, notify_post wallpaperchanged ritorna0; annullamento conserva gli hash e back/reopen provati. Helper iOS6 ARM ABI1.0, firma ad hoc legacy verificata. Due P3 corretti (cache URL su view reload; limite coppie durante elenco). Nuovo ROOTFS combinato `d0bb8791afccfc7112ef1e7a918909114542c80b56f8e17571b6470b8caa453e`, tutti i cinque membri audio/Preferences/helper verificati per SHA256 e firma. Prova finale combinata QEMU144 in corso; prima preparazione con template privo di XNU6P corretta da VM spenta, hash completi e log fresco prima del riavvio. Non consegnare finché il pairing finale non è verificato.

## Confezionamento finale

La correzione del proprietario del bundle è nel commit4eb443a dell’altro ramo:149 record root:wheel,447 byte dei soli metadati BSD, nessun altro byte del ROOTFS cambia. Il parser è verificato su record thread corti (riproduzione RED, poi test corretto), directory/file e scope esterno;7 test passano. Nuovo ROOTFS9f9a150d33ce9dd824ff5df920d1b4fdad6f2e4a43c81f2df97987b9c58a4e77; roundtrip inverso→f46 e delta→RUN38 PASS.

QEMU144 combinato prima del solo cambio proprietario: nativeSetBoth cambia davvero i due file pubblicati (lettura anticipata con file temporaneo zero non usata come prova); Home/Lock beach visibili, Annulla conserva gli hash, Powernero158ms/wake/touch, tastiera inputHd. Ritorno Calcolatrice→Home ripetuto senza il precedente aborto. QEMU145 kernel definitivo+log fresco rifiuta il byte alterato con SIGBUS10. QEMU146 verifica proprietà root e caricamento finale. Tutte le prove sono emulazione; la nuova fluidità resta da verificare sull’HTC.

Consegna locale verificata: `Build e consegne/HD2 - RUN38 - SFONDI E REATTIVITA/HTC-HD2-iOS6-RUN38-COMPLETA.zip`,791619483byte, SHA256f6ea4130707b5836899c8f6b054dffbb56e24b4305e66b3b9722080832cece11. Ogni payload decompresso controllato per CRC e SHA256. ROOTFS9f9a… finale arriva a Settings, preview e nativeSetBoth in QEMU146; file pubblicati realmente uguali ai risultati144/90, Home mostra beach. Scheda non modificata né espulsa. Build precedente e inverso preservati. Foto e prestazioni effettive HTC restano esplicitamente aperti.

README/BUILD nello ZIP esplicitano il limite reale: overlay RAM volatile, scelta sfondo conservata durante sessione/blocco, non al riavvio. ZIP aggiornato senza cambiare i payload,7 entry uniche, CRC+SHA dei4file avviabili e testoREADME/BUILD verificati. QEMU146 finale735direct/CPU0, un solo SBpid20 e nessuna sua uscita registrata; Powernero167ms, wake/touch visuali PASS. Nessun dato QEMU presentato come FPS hardware.
