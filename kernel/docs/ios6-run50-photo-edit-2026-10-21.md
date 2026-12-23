# RUN50: Foto Edit, causa FaceCoreLight e prova hardware RUN48

Base sorgenti6f66aa7c, prima di modificare codice. L'utente conferma che la RUN48 di recupero avvia il telefono, con i bug noti ancora presenti; la prova non certificava correzioni nuove. Nuovo log conservato in hardware-20261021T051444Z (SHA256007464fc4c79a437715087ef291d0f0cd1d2d950428d3caa508c851c6542acd5),1801record CRCvalidi,un boot. Kernel7a67ccc0=RUN48. Ci sono crash backboardd13/30/38 e altri processi: non attribuire genericamente tutte le anomalie a RUN49. Wi-Fi firmware parte,KEYED6,FLAGSb,nessun link qualificato; RX19 non prova Internet.

## Riproduzione Edit

La prima prova del percorso CPU incontra strcmp in dyld; le acquisizioni successive iniziali non intercettano Edit perché il visualizzatore nasconde automaticamente le barre. Non sono test superati. Foto restava nel runloop e l'immagine mostrata era lo screenshot della home, non la home reale: non dedurne un crash. Copie225/229 e JSON dei tentativi mantenuti. VM229 nuova, nessun file/firma/microSD alterato; il solo flag CI_NO_ACCEL è posto1 in RAM dopo la dispatch_once originale. Nessuna accelerazione GPU implementata.

Acquisizione riuscita PHOTO-LOADER229-BEFORE-STRCMP.json: oggetto ImageLoader path /System/Library/PrivateFrameworks/FaceCoreLight.framework/fcl-fc-3.dat. Il puntatore segname1 a02ce00e4 deriva dal suo header02ce0000, non residente. Questo da solo non prova una mappa mancante: può essere un normale demand fault.

Prova decisiva PHOTO-FACECORE229-PAGE-GATE.json: stesso percorso, altro tentativo header03cc0000. Dopo strcmp si intercetta il ritorno del vero leo_photos_vm_page_gate a8007637e. pmapc09c6930 coincide con il nuovo Foto; prot5=READ|EXECUTE;kind0=nessuna dipendenza verificata; fatti [1,1,0,0,1,1,1,0,0,0,0] significano protected1,execute1,write0,cache0,cache_hash1,native_signed1,native_validated1,tainted0,wpmapped0,internal0,approvedCD0. Risultato50=KERN_CODESIGN_ERROR,offsetpagina0. Nessun valore di ritorno/protezione è modificato. Questo conferma che il secondo crash deriva dalla dipendenza originale assente dal manifest locale, non da file mancante o memoria finita.

File originale estratto dal rootfs consegnato:4869680byte,SHA256edacaa0db991dc090d0953f9ca0e35bfcf16d30f5e872ce4415c5159c32d1d34,CDHasheb8149b3b056389d4f7f7be9ebdee7eb336a74b6. Verificati tutti1184slot SHA1 del CodeDirectory,codeLimit4845744. Firma originale invariata; nessuna CMS Apple inventata.

## Piano circoscritto

1. Test RED del controllo CD originale e della dipendenza sigillata esatta, compresi CD mutato e file non riconosciuto.
2. Aggiungere soltanto la coppia path/hash/dimensione/CodeDirectory originale ai manifest dipendenze e sigilli pre-init già esistenti. Non cambiare la policy di autorizzazione o gli scope.
3. Suite runtime/provider/protezioni, build ARM e ripetizione VM del percorso CPU. Non dichiarare Edit risolto prima di aprire l'editor e salvare un risultato reale.
4. Se il percorso CPU funziona, configurarlo in modo riproducibile e limitato a Foto senza patch Apple fittizie. Verificare persistenza,stabilità,boot,e poi confezionare una build completa. La scheda resta con RUN48 fino a candidata verificata.

## Verifica candidata e correzione dell'attribuzione

Le suite con gli originali correnti passano: runtime 23/23, provider 55/55 (400.743s), nessun test saltato. Una prima esecuzione con fixture SpringBoard vecchia non era valida e il relativo log è mantenuto, non conteggiato come successo. I controlli mirati del CD originale, dei CD mutati e delle identità ignote passano dopo il primo inserimento.

Kernel candidato d84c5c98da122002f17ed3d62ce837bc09230aa5288ef657196f38ef256926d9: include davvero il nuovo sigillo, tutti i25 vnode sono sealed=verified=1 e leo_ready=1, revoked=0. La VM231 avvia la lockscreen. NON è una nuova build rilasciata né una prova hardware; la microSD resta invariata.

Edit con il solo selettore CPU temporaneo continua a fallire. L'acquisizione completa PHOTO-FACECORE231-PAGE-GATE.json aggiunge i byte del pager e del vnode. Il primo rifiuto è sul vnode c0bb41d0; la sua catena v_name/v_parent (offset ARM0x74/0x78) identifica esattamente `/System/Library/PrivateFrameworks/FaceCoreLight.framework/fcl-fc-1.dat`, non fcl-fc-3.dat. Il vnode sigillato di modello3 è invece c0a5e560, verificato. La precedente attribuzione del rifiuto al modello3 era troppo forte: osservare prima il loader sul modello3 non esclude che un altro thread carichi il modello1. Conservare questa distinzione nelle conclusioni.

Il pager respinto è un vero vnode pager (ops80693504), prot5, signed/validated=1, tainted/write/internal=0, risultato50. Il modello1 originale ha3984720byte,SHA256b5f7b18306ff91939d4b38c4d2d727be0a3369055c4cfbd6e24a9519602e4917,CDHash019a9517da64d45004eb81228620e2adc0bb7780,codeLimit3965088: verificati tutti969slot. Aggiunto prima il test RED specifico FACECORE1-RED.log; poi un secondo sigillo esatto e il CD originale. Nessuna modifica alle decisioni generiche, alle firme o alla microSD. L'editor deve ancora essere provato fino al salvataggio.

Esito dopo modello1: test CD mirato GREEN, runtime23/23 in6.719s, revisione indipendente senza rilievi su ordine e conteggi17dipendenze/26sigilli. Kernel5ee74cc83be14716dcac1ee3bbc4c720d9ac7bfc34cb4bec84922ddcaa1c0b60,141binding/474relocazioni verificati. Per la sola VM233 il contenitore Img3 cresce16byte e il terminatorezero si sposta: `LOCAL-VM-PACKAGE.json` lo marca test-only e richiede relink del booter per un rilascio telefono. Non consegnare questo contenitore come build hardware.

## Prove del renderer (VM233/235, non rilascio)

VM233 con17dipendenze supera64controlli VM del loader senza rifiuti; l'editor si presenta con anteprima nera. Rotazione e Save normali producono un'immagine vuota nella sola fixture volatile. Nessuna correzione completa di Edit certificata.

VM235 fresca: PHOTO-RENDER235.json prova input UIImage e CIImage non nulli, contesto e IOSurface320x480/row1280 non nulli, UIImage finale non nulla. I getter originali IOSurface mostrano client=CFobject+8, base=client[8]+client[0x2c], width[0x20],height[0x24],row[0x28]. Lettura GDB successiva incontra una PTE non residente: questo da solo NON dimostra una mappa assente.

PHOTO-CG-FALLBACK235.json: impostare a nil il parametro IOSurface non fa fallire l'init UIImage; restituisce un oggetto vuoto e il processo termina successivamente conSIGABRT6. Prova scartata, nessuna patch prodotta.

PHOTO-CG-RESULT235.json: dopo l'init UIImage, solo nella VM si forza r0=0 per esercitare il ramo createCGImage originale. La manipolazione lascia un oggetto UIImage non rilasciato ed è espressamente test-only, non implementazione. Il CGImage e l'UIImage risultanti sono non nulli e lo screenshot cg-fallback-editor.png mostra finalmente l'immagine corretta nell'editor. Il salvataggio/rotazione successivo usa un altro percorso: PHOTO-CG-SAVE235.json non attraversa _newImageFromImage e l'immagine salvata torna vuota. Quindi forzare solo quel ramo non basta e non va rilasciato.

Il codice originale render:toIOSurface:bounds:colorSpace: sceglie due percorsi a31515d8a/31515d96 secondo rowBytes&7. È in preparazione VM237, originale intatto, per verificare il ramo bitmap CPU già esistente mantenendo l'effettivo stride1280 e modificando soltanto il registro usato dal test di allineamento. Nessuna modifica a codice o firma della cache durante queste prove.

Automazione VM: dopo QMP cont servono circa1.2s prima di inviare tocchi; altrimenti possono perdersi. Le barre di Foto si nascondono e AssistiveTouch copre Cancel: usare Cancel90,70, non50,70. Un tocco Edit può solo far riapparire le barre; un secondo può essere necessario. I tentativi senza breakpoint non sono test riusciti. Dopo il reset caldo della VM233 i tocchi non hanno aperto Foto: causa non verificata, nessuna conclusione sul telefono. Le istanze237/235 sono locali e la microSD è ancora invariata.


## Checkpoint: Edit sospeso su richiesta utente

Il ramo bitmap CPU è stato effettivamente provato in VM237: PHOTO-CPU-BITMAP237.json verifica il contesto software originale (tipo39, vtable39436398) e modifica soltanto il registro del test di allineamento. Anteprima e salvataggio restano vuoti. Nessuna patch al renderer prodotta. La lettura successiva dei buffer non è conclusiva: la superficie di output era già liberata. Il driver HD2 è IOS7LeoDisplay.cpp (struttura60byte), non il driver ARMPBA8 IOS7LabDisplay.cpp escluso dalla configurazione Leo.

Il revisore non ha dimostrato che LSEnvironment in Info.plist venga propagato al lancio iOS6; inoltre Info.plist è vincolato allo slot speciale1 della firma originale. Non modificato.

L'utente ha chiesto di sospendere Edit e dare priorità esclusiva a Wi-Fi e stutter. Le prove Foto si fermano qui, originali e acquisizioni conservati. MicroSD invariata con RUN48 di recupero; nessuna nuova build dichiarata pronta.
