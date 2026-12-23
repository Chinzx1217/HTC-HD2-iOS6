# RUN43 — batteria e WiFi dopo conferma hardware RUN42

## Checkpoint e requisiti

Base576f841, build funzionante RUN42 preservata. L’utente conferma sul telefono Foto e salvataggio degli screenshot; crash Edit registrato e rimandato. Priorità attuale: percentuale/capacità e carica, WiFi realmente utilizzabile; volume facoltativo. Nessuna autorizzazione a inventare valori o dichiarare una rete simulata come prova HTC. Build completa normale a fine integrazione, originali/rollback conservati, niente upload o espulsione scheda.

Acquisizione readonly della microSD UUID00000000-0000-0000-0000-000000000000 in `private-reference/analysis/ios6-run42-phone-20261018T213822Z`; kernel identico RUN42, BOOTLOG8 SHA7857dbc75f2d39e9d13f697a0f1834e53de515ad2c2f467b3888b6439a8853bd.

Il nuovo log contiene CR1 e corrente+45mA; ACR cresce nel segmento comprendente il collegamento del cavo. La carica risulta già attiva sotto lo stato hardware preesistente, senza i nostri comandi al caricatore. Non dimostra stop100%, correnti sicure, termica calibrata o USB/AC classificati. Il controllore Linux contiene anche impostazioni che non vanno importate ciecamente; conservare le uscite fino a validazione completa.

## Sequenza esecutiva

1. Acquisire log e conferma hardware, registrare baseline e commit prima delle modifiche.
2. Batteria: provider IOPMPowerSource con stima esplicitamente provvisoria, copie atomiche e controllo freshness al momento della lettura; usare normale errore MIG per stato indisponibile. Prima di attivarlo verificare nei consumer originali il percorso unknown, inclusi status bar e lockscreen. Patch consumer minima, reversibile e firma ad hoc trasparente se indispensabile. Nessuna firma Apple falsificata; nessun consenso TCC artificiale.
3. Verificare valid→invalid/stale→recovery, corrente negativa con cavo, corrente positiva, nessun falso Full e dati coerenti usando il vero codice C++ sanitizzato. Per UI usare replay esplicitamente separato dal normale kernel; non consegnare fixture o campioni sintetici come hardware.
4. WiFi: ramo separatoios6-run33-wifi. Implementare prepare core/RAM, trasferimento reale bounded e readback mantenendo ARM in reset, poi release/HT/F2/SDPCM/CDC e interfaccia nativa quando precondizioni misurate e board/MAC validi. Nessun successo fittizio né politica RF inventata.
5. Integrare soltanto codice verificato, rieseguire build ARM/binding/MAGLDR e prove Foto/Power/grafica sull’emulatore aggiornato. Preparare build completa con manifest e rollback. Le prove fisiche mancanti vanno dichiarate.

## Questioni da verificare

La cattura del log è sparsa: un gap tra record non prova un gap del polling e non autorizza a rilassare la policy di continuità dell’estimatore. La presenza SMEM del cavo non classifica l’alimentatore. L’icona carica di UIKit dipende da ExternalConnected anche quando IsCharging è falso; occorre preservare il significato dei due campi e verificare il comportamento UI. La tabella termica Linux600K resta un’ipotesi finché non validata sul pacco.

Volume ed Edit Foto restano fuori dalle prime modifiche. RUN42 sulla microSD e ogni prova precedente restano conservate.

## Integrazione batteria in corso (19 ottobre)

Acquisizione completa e reassembly confermano il gap reale di emissione dei record, senza record persi/CRC errati. Corrente positiva osservata +45mA; delta27ACR nel segmento335.44s comprendente collegamento/scollegamento, circa10.68mAh. Non dimostra carica continua né sicurezza/terminazione.

Nuovo provider nativo read-only con snapshot immutabile coerente, freshness alla serializzazione MIG e watchdog indipendente1s. Tre poll coerenti prima dell’ancora provvisoria BB81100; dopo discontinuità si scarta la vecchia sessione e si riconferma, senza interpolare letture. Cavo presente con corrente negativa/non classificabile rende l’intera presentazione nativa unknown. Temperatura di sicurezza e Full restano non implementati. GPIO22/16 invariati.

Patch locale SpringBoard317byte +due hook4byte, tre pagine codice aggiornate, stessi entitlement/CMS vuoto. Input92a545e0…5368; output33f201d1…7e6, CD107e67c0e2e81f6d5b65665172d5733b9570656c. Conservata la patch audio preesistente. Tool riproducibile battery_unavailable.py; copia rootfs distinta e delta/inverso in analysis/ios6-run43-native-battery-20261018/rootfs-native. Provider attivabile solo con questo CD esatto e la protezione completa Foto già pronta.

55 test provider/verifica metadati passati con i cinque artefatti effettivi, test guardia firma/delta passato, test snapshot/osservazione ASan+UBSan passati. Kernel ARM compilato con141binding/474relocation verificati; pacchetto MAGLDR60/60. Test framework simulato del vero header:25scenari, callback durante notifica, scadenza/sostituzione durante serializzazione, failure allocazioni, recupero e cleanup passati senza leak. Questo non sostituisce l’UI ARM né l’hardware. Guest179 normale raggiunge lockscreen; batteria emulata indisponibile per limite del modello I2C RX_STATE, nessuna modifica kernel per falsare tale misura. Occorre replay UI separato dal kernel normale.

Correzioni revisione: writer lock copre iteratori base e callback, reader usa solo snapshot lock; watchdog misura il tempo dopo il lock; classe completa IOService::free che la base locale omette. MicroSD reale non modificata.

## Prove ARM effettive dell’indicatore

Commit055ab0d7 preserva la batteria prima dell’integrazione radio. Acceptance completa in analysis/ios6-run43-native-battery-20261018/ARM-ACCEPTANCE.json. Guest180 usa una copia sorgenti isolata (gitarchive del checkpoint), kernel replay7d8270b9…9433, rootfsabbbe66c…20e. Poll sintetico e deadline8s solo nel replay; kernel normale8abe3215…7318 non contiene tale controllo e usa60s. Nessun replay nella microSD.

Osservazione del vero singleton UIDevice tramite gli indirizzi dei getter originali, non un modello UI: scarica state1/level0.6; carica state2 con flag SBIsOnAC/IsCharging veri e immagine verde lockscreen; cavo+netdischarge state0/level−1, flag AC/carica falsi, statusbaritems6/7/8 tutti0 e immagine carica realmente rimossa. Recupero state1 senza nuovo PID. Stallo del produttore: watchdog separato rende state0 anche senza nuovi poll. Errore trasporto: state0; nuova lettura valida ripristina state1. SpringBoardpid20 resta invariato in tutti gli otto scenari. Questi sono campioni sintetici dichiarati per testare il percorso software, non calibrazione della batteria HTC. Power nero e ritorno alla home/touch provati nel guest.

## Integrazione WiFi in corso

Port selettivo del commit026f4a0 (ramoios6-run33-wifi),57test trasporto passati nel ramo corrente. Broker modem e maschere clock condivise integrate con SDCC2; logger aggiunge BOOTARGS/WIFI senza rimuovere BAT/TOUCH/GFX recenti. Adattatore BSD nativo in lavorazione: IONetworkingFamily85 era solo presente nei sorgenti, non esportata/compilata, quindi non si assume una ABI IOKit fittizia. Sessione live, associazione e IPConfiguration ancora da completare/verificare.

Payload privato: fw CyanogenMod Leo esattode2aab52…52b1 e board Linux633byte3c182447…0dbd, nessun parametroRF cambiato; prepend del solo MAC locale di configurazionexx:xx:xx:xx:xx:xx, generato una volta e conservato in analysis/ios6-run43-wifi-payload-20261019/PORT-IDENTITY.json. Non è il MAC factory letto dal telefono. Header generato375a24b5…609d; NVRAM660B eb97c642…a6be. Niente upload. Tooltools/leo-wifi-payload:5testpin/identità e4testconfigurazione locale WPA2/Open. Non viene scelta né associata automaticamente alcuna rete sconosciuta. L’indirizzoIP dovrà derivare da DHCP reale tramite /usr/sbin/ipconfig presente nel rootfs, non da indirizzi inventati.
