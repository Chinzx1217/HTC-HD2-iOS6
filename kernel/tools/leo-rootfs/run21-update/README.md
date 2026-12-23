# Aggiornamento leggero run21 dalla run20

Si prepara sul computer: non si avvia direttamente in MAGLDR.

Con Python3, dalla cartella estratta:

    python3 apply_update.py "/percorso/run20/ios6/ROOTFS.HFS" "/percorso/NUOVA-RUN21"

La destinazione deve essere nuova. L'installer controlla l'intera ROOTFS run20 e tutti i file di avvio, copia la ROOTFS, applica24byte e verifica il risultato. Rifiuta versioni diverse e destinazioni esistenti. L'originale resta intatto. Servono circa1,9GB liberi.

Copia le tre cartelle generate ios6, IOS7 e XNU6 nella radice della microSD, conservando una copia dei file precedenti sul computer. ios6 va scritto minuscolo. MAGLDR: Services > BootSettings > AD SD Dir = XNU6, poi Boot AD SD. Non usare una ROOTFS run19 o run20 insieme al solo nuovo kernel: mancherebbe la correzione di Info.

Modalità normale: XNU6/startup.txt attiva il PPP dopo il suo test colori. In caso di errore il driver torna automaticamente alla CPU. Per confrontare manualmente la CPU, conserva startup.txt e usa al suo posto una copia di startup_CPU.txt rinominata startup.txt. Per tornare al PPP ripristina startup.txt originale.

Prova sul telefono: Info deve aprirsi e scorrere; Home deve tornare alla schermata principale, doppio Home aprire il multitasking, Power spegnere e riaccendere lo schermo. Confronta le stesse animazioni con PPP e CPU. Il guadagno di FPS sul telefono non è ancora misurato. Nessun caricamento online.
