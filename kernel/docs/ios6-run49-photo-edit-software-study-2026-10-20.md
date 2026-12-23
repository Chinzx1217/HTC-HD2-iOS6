# Foto Edit — confronto software RUN49 (non consegnato)

Il crash Edit è riprodotto in QEMU223 senza alterare la cache o la RAM: Foto apre Album, CameraRoll(1), miniatura e screenshot nativo salvato. Un tocco su Edit termina MobileSlideShow29 con SIGBUS10/EXC_BAD_ACCESS0. PC3348250e meno cache slide01f5d000 =3152550e: CoreImage `ldr r0,[r4]`,r4=0, dopo il caricamento del contesto grafico. L'ipotesi statica CFRelease(NULL) non corrisponde a questo crash.

## Esperimento CPU isolato

QEMU225 riparte dalla stessa fixture in una copia distinta. Il primo tentativo di leggere la funzione CoreImage prima di Edit fallisce perché la pagina non è ancora demand-paged: nessuna scrittura viene eseguita. I tentativi iniziali su QEMU223 dopo il crash non trovano più un processo Foto e non eseguono scritture.

Prova effettiva QEMU225: breakpoint hardware all'uscita di `CI_NO_ACCEL`, static3156afb4 +slide017ef000 =32d59fb4. Target MobileSlideShow26,task3231338752 (valore esatto nel JSON). Dopo la dispatch_once originale, il flag è0 e il token giàffffffff. Soltanto nella RAM di questa VM: flag a3ac283dc diventa1,token a3ac283e0 restaffffffff. Nessun binario, rootfs, firma o microSD modificati; possibile alias della pagina dati condivisa dichiarato nel JSON. Breakpoint rimosso e debugger staccato prima di osservare il risultato.

Risultato: il primo crash del contesto OpenGL cambia, ma l'editor NON funziona. Nuovo SIGBUS10: PC2fe2d258,DFAR02ccb0e4,r0=02ccb0e4,LR2fe22aad. ASLR dyld ricavato dal suo simbolo `_dyld_all_image_infos`: runtime2fe38bf0 -static2fe21bf0 =17000. Quindi PCstatic2fe16258 è strcmp, chiamato da ImageLoaderMachO::parseLoadCmds (LRstatic2fe0baad). La funzione originale legge un byte dall'argomento non valido. Non è provata la provenienza del puntatore o il componente in caricamento: servirà acquisire Mach-O/loadcommands prima di quel confronto. Non patchare strcmp, non saltare il loader, non nascondere il fallimento.

## Conseguenza per la build

Nessuna modifica CPU/CoreImage viene inclusa in RUN49. La build completa contiene soltanto le due correzioni sorgente confermate (attesa SDCC e offset copia memoria). Nessun cambiamento GPU/freedreno, protezione globale o identità di firma Apple. Non dichiarare Foto Edit corretto. QEMU225 è una VM di esperimento, non una prova di accettazione della build invariata.

## Evidenze

Sotto `private-reference/analysis/ios6-run49-functional-20261020`:

- `GUEST223-edit-triggered.txt/json`, `photo-study/EDIT-FAULT-MAPPED.json`.
- `CPU-SELECTOR-225-TEST-ONLY.json`: indirizzi, valori prima/dopo e task numerico esatti.
- `GUEST225-cpu-edit-result.txt/json`: secondo crash completo.
- `threads-223-viewer/capture.json`: immagini caricate e task prima del primo crash.
- Screenshot sotto `qemu-hd2-ls-20261013/probe223` e `probe225`.

La fixture con la foto deriva da una copia del runtime RAM-COW QEMU185; l'HFS è stato controllato/riparato esclusivamente sulla copia virtuale, mai sulla microSD. Non includerla nelle consegne: il rootfs telefono resta617fc1dbb570b5d1f79869f101a40196b882bed40a8e066855cd57d215dbbfe2.
