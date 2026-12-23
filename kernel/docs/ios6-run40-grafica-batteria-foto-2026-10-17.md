# RUN40 — regressione grafica dopo alcuni minuti

## Stato consegnabile

Correzione funzionale del percorso PPP, con build completa separata da RUN38. Non è una build soltanto diagnostica. Il comportamento sul telefono deve ancora essere provato; la prova QEMU non dimostra che lo specifico evento hardware originario sia stato riprodotto o eliminato. Foto, percentuale nativa e controllo della ricarica non sono dichiarati risolti.

## Prova hardware acquisita prima delle modifiche

Log della microSD conservato in `private-reference/analysis/ios6-run38-regression-20261017T120611Z`, SHA256 BOOTLOG8.BIN `af56b20176c100163a084bd7bb4579422e83dd60d99b584be08661bc1f230c75`. Il kernel sulla scheda corrisponde esattamente a RUN38 (`d3b7b5b2c6830a3bcaf6c69cad0b241c4ae3e2b46eb7386b0ce2072dd6e35962`): non era una copia di un'altra build.

All'inizio 424 frame DIRECT e0 CPU; al campione di dieci minuti2087 frame,1819 DIRECT e268 CPU. Ultimo copy CPU152.77ms, totale154.66ms, contro un precedente percorso diretto di circa14.8ms. Questo conferma il fallback, non una disattivazione dinamica delle opzioni del compilatore. Il massimo PPP366.49ms include eventuale descheduling e non misura necessariamente il solo tempo hardware. Il log ordinario termina a346.4955s, quindi non conserva il messaggio esatto che ha preceduto la degradazione né i collegamenti del cavo successivi riferiti dall'utente. Un campione successivo legge realmente status MDP0x1c001, con DONE del PPP presente.

## Correzione

Il codice precedente poteva leggere nessun DONE, essere deschedulato, ritornare dopo il deadline e mettere permanentemente il PPP in quarantena senza rileggere il completamento. Anche un vero timeout seguito da un DONE tardivo lasciava per sempre i frame sul percorso CPU. La CPU usa inoltre un diverso filtro di scaling: il passaggio può spiegare la resa pixelata.

Ora il limite esistente viene preceduto da un'ultima lettura reale del DONE. Un timeout reale conserva staging e destinazione pendenti e resta un fallimento della richiesta. Soltanto un'istanza già validata, con proprietario grafico vivo, DONE effettivo e acknowledgement W1C riuscito può ritirare la vecchia operazione e avviare un nuovo frame indipendente. Il vecchio frame fallito non viene contato come completato. Nessun reset MDP, completamento sintetico o aumento del timeout. Errori di registro, acknowledgement bloccato, self-test fallito o proprietario perso rimangono in quarantena.

BGRA8888, doppia destinazione, buffer trattenuti per il boot e spegnimento/risveglio Power rimangono attivi. Nessuna modifica GPU/freedreno. Otto snapshot RAM limitati affiancano i campioni temporali già presenti per distinguere timeout, quarantena e ritiro tardivo nel prossimo log.

## Batteria

Il contatore ACR DS2746 è unsigned; la correzione già committata entra in questo kernel. Il nuovo log permette una stima software stock BB81100/1230mAh basata sulla curva Linux verificata, non una capacità calibrata né un'origine assoluta dell'ACR: il modello isolato è in `tools/leo-battery-runtime` e non è pubblicato a UIKit.

Integrata una FIFO finita di16 eventi reali già letti, più un solo avviso del primo overflow. Conserva i cambi di cavo/direzione/validità e campioni temporali anche oltre la quota della console; nessun nuovo accesso I2C, nessun writer aggiuntivo, nessuna scrittura al gauge o caricatore. Il produttore copia solo RAM con IRQ ripristinati; il worker conferma la sequenza soltanto dopo append riuscito. Un errore di scrittura non consuma né viene ritentato alla cieca. L'avviso drop è un limite inferiore, non il totale definitivo.

Non abilitare ricarica senza classificazione USB/AC, limiti e sensore termico verificati e andamento fisico sotto cavo. I campioni completi del nuovo log hanno corrente negativa e cavo assente; non confutano le prove di collegamento dell'utente perché la console si esaurisce prima. Il consumatore originale SpringBoard divide CurrentCapacity/MaxCapacity e ignora ReadingValid/ErrorCondition: pubblicare campi mancanti non fornisce automaticamente un indicatore sconosciuto corretto.

## Foto e persistenza

La prova precedente controllata con32GiB SD virtuale/3GiB HFS e oltre1.5GiB liberi non cambia la prima eccezione: `This application is not allowed to access Photo data`. Il primo blocco è autorizzazione nativa AMFI/Sandbox/TCC, non spazio insufficiente. Non sono stati modificati TCC, entitlements o firme per forzare un consenso.

Il verificatore isolato autentica esattamente gli originali MobileSlideShow/assetsd/tccd e tutte le137 pagine di codice, preservando tipi e assenza di entitlements. Il port C++ ARM e il ciclo di vita delle credenziali sono sviluppo preparatorio separato: non un provider caricato, non una Foto funzionante. Servono ancora il collegamento alle credenziali reali, protezione delle mappature, interfaccia SecTask e vere estensioni Sandbox. I file runtime rimangono RAM-COW volatili: nessuna nuova promessa di persistenza.

## Verifica e ripresa

- Riproduzione RED/GREEN del race temporale nel codice C reale; test C++ del wrapper con tre timeout/recuperi, staging immutabile prima del DONE, nessuna nuova allocazione, errori permanenti non recuperabili.
-61 test driver passati, incluso nuovo produttore/worker batteria con ASan/UBSan;17 test FIFO e13 modello runtime passati; verifica indipendente PPP e integrazione FIFO senza rilievi bloccanti.
- ARM RELEASE compilata, log `build-logs/build-release-20261017-142358.log`, exit0.
- MAGLDR60/60, kernel incorporato byte-equal; artefatti finali `private-reference/analysis/ios6-run40-ppp-20261017/kernel-integrated`.
- Kernel finale SHA256 `505720c17ded1c3bdc39393905c77d097a580091350b0d510bbb0c6bbfb43529`; zImage `7fcd4c183050b52e080b2c0d1da40c58301040bcb4a97cbd8af31e71b29a2c07`.
- QEMU149 sullo stesso codice grafico: a603.1s11815 frame DIRECT,0 CPU,0 timeout/quarantene; Home e interfaccia nativa visibili. Power emulato nero al primo campione positivo0.176s dopo il rilascio, comando microP0x26 data00, successivo risveglio. Non è una misura di latenza o FPS HTC.
- QEMU150 usa il kernel finale integrato e ROOTFS interamente riletto/hash `9f9a150d33ce9dd824ff5df920d1b4fdad6f2e4a43c81f2df97987b9c58a4e77`; esito finale da registrare prima della consegna.

Originali RUN38 e backup microSD precedenti conservati. Nessuna espulsione della scheda, cancellazione di originali o pubblicazione online. La prova HTC richiesta è: almeno10–15minuti con scorrimento/Home/Spotlight/Power e due collegamenti del cavo, poi lettura del log. L'assenza di un timeout QEMU non dimostra il recupero hardware: quest'ultimo è verificato nei fixture del codice e attende il telefono.
