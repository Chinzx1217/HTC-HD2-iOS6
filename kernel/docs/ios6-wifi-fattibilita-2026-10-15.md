# iOS6 su HD2: studio Wi-Fi — 15 ottobre 2026

## Esito

Il Wi-Fi è un obiettivo tecnicamente plausibile e adatto a un progetto per tappe. Non è un’interfaccia da accendere con una preferenza: run22 non ha un driver per il BCM4329. L’emulatore offre già un banco SDIO/BCM4329 utile, ma non prova il funzionamento radio reale o WPA2. Studio completato nei limiti qui espliciti; nessuna nuova build Wi-Fi, nessuna connessione iOS riuscita dichiarata.

Questa attività modifica soltanto documentazione. Baseline `aa5583a`, implementazione run22 `5630d2b0`. Run22, archivi, ROOTFS e microSD restano intatti. Nessun lavoro su freedreno, audio o batteria, nessun upload. L’utente preferisce build intere: un futuro esperimento andrà consegnato separatamente con tutte e tre le cartelle e fallback run22 conservato.

## Prove consultate

- Linux HTC Leo già acquisito, commit `52a4109e13f877d4bf97cbf03d3b640fa9cd98ce`: `board-htcleo-wifi.c`, `board-htcleo-mmc.c`, `board-htcleo-wifi-nvs.c`, `board-htcleo.h`, `htcleo_defconfig` e `htcleo_nand.c`. Provenienza in `private-reference/analysis/ios6-run20-hardware-20261014/linux-reference/PROVENANCE.json`.
- QEMU locale commit `df5eb219e6b57c1f21abd65268085ac6a0387180`: `src/qemu/hw/arm/htcleo/{bcm4329.c,msm_sdcc.c,htcleo.c,htcleo.h}`. Il binario usato per run22 elenca davvero `bcm4329` con `-device help`.
- Kernel run22: sorgenti e configurazione, makefile generato, ricerca simboli sul `mach_kernel.sys` non stripped.
- Catalogo HFSX letto direttamente da ROOTFS run22, senza montarla, e plist interpretati con plistlib. Inventario completo e plist decodificati in `private-reference/analysis/ios6-wifi-study-20261015`. Nessuna decompilazione di wifid/IO80211: il loro ABI resta da studiare.
- Fonti primarie online: [emulatore HD2](https://github.com/HTC-Leo-Revival-Project/qemu-hd2#what-works), [kernel HTC Linux](https://github.com/tytung/android_kernel_htcleo-2.6.32), [DHD SDIO Broadcom in AOSP](https://android.googlesource.com/platform/hardware/broadcom/wlan/+/72b2ea1a8fc51ee61e49d2c889f23a8243d953e0/bcm4329/src/dhd/sys/dhd_sdio.c).

Le conclusioni sui sorgenti sono osservazioni statiche; nessun comando SDIO, GPIO o PMIC è stato inviato al telefono.

## Hardware e trasporto

| Elemento | Evidenza e implicazione |
|---|---|
| Radio | Broadcom BCM4329, driver Linux BCM4329/DHD. Identità del singolo chip ancora da leggere sul telefono. |
| Bus | SDCC1/SDIO; la microSD è SDCC2. Il modello QEMU colloca SDC1 a `0xA0300000`, SDCC2 a `0xA0400000`. |
| Pin SDIO | GPIO51–54 dati,55 CMD,56 CLK nella tabella Linux. |
| Accensione | GPIO129 `WIFI_SHUTDOWN_N`, pinmux e regolatore RFTX. Linux configura pin, attende50ms, commuta RFTX, attende100ms, commuta shutdown e attende100ms; spegnimento usa tabella off con prima attesa100ms. |
| Evento radio | GPIO152, IRQ high-level nel driver board. Da gestire e riconoscere senza tempeste IRQ. |
| Identità attesa | Board Linux per BCMDHD dichiara vendor SDIO0x02d0/device0x4329; verificare CIS/chipcommon effettivi prima di scegliere firmware e quirks. |
| Quirk | Board documenta CCCR sdio_vsn riportato1 e override2. Non generalizzare prima di verificare revisione e risposta. |
| Configurazione | Il Linux pinned usa `fw_bcm4329.bin` e NVRAM da `/proc/calibration`; la tabella NVS è specifica Leo. MAC recuperato da NAND, non da un valore condiviso inventato. |

I trasferimenti SD della microSD esistenti non sono SDIO. Mancano CMD5, CMD52 e CMD53 con semantica SDIO/R4/R5, CCCR/FBR/CIS, funzioni1/2, modalità byte/blocchi, indirizzo fisso/incrementale e timeout corretti. Non si può riutilizzare alla cieca l’inizializzazione SD con ACMD41 né il percorso blocchi della ROOTFS.

Il percorso attuale `IOS7LeoSDCC2.cpp:102` mappa soltanto SDCC2 più SMEM/clock. `leo_sdcc.c:36` usa proc_comm e controlla ownership della mailbox, ma il mutex del controller è locale. Introducendo SDCC1 servirà un **arbitro proc_comm comune**: due mutex separati non rendono atomico check-IDLE/invio. Va verificato anche il comportamento dopo timeout incerto, evitando di rubare una mailbox a un’operazione precedente. Questa è una dipendenza reale per non compromettere avvio e log microSD.

## Cosa esiste nel kernel e in iOS

| Livello | Stato osservato | Lavoro mancante |
|---|---|---|
| BSD/IP | Simboli reali `_ifnet_allocate`, `_ifnet_allocate_extended`, `_ip_input`, `_tcp_input` nel kernel run22 | Collegare una vera interfaccia e verificarne traffico, configurazione IP/DNS e routing. |
| IONetworkingFamily | Sorgenti della versione85 presenti; voci `IONetworkStack` nel catalogo | Ricerca nel kernel non stripped non trova classi IONetworkStack/IOEthernetController. La semplice presenza dei sorgenti non equivale a un driver compilato. Integrazione/ABI da verificare, oppure iniziale glue BSD ifnet. |
| Trasporto Wi-Fi | Nessun servizio SDCC1/BCM4329 individuato nei sorgenti board o nella lista compilata | Driver dedicato, alimentazione, IRQ e SDIO. |
| FullMAC | Protocollo documentato nel DHD/AOSP e nel modello QEMU | Download firmware/NVRAM, core ARM/SOCRAM, SDPCM crediti/sequence/channels, CDC comandi/eventi, BDC pacchetti; non si carica un modulo Linux .ko in XNU. |
| Userland originale | `/usr/sbin/wifid` presente645248byte, risorse MobileWiFi/AirPortSettings/WiFiPicker presenti | Contratto reale di servizio/userclient/eventi con iOS6 ancora non verificato. |
| Avvio servizi | wifid, wifiFirmwareLoader e wapic sono in `LaunchDaemons.disabled` | Riattivarli solo su una copia quando esiste un backend controllato; i loro plist hanno Disabled=false ma la posizione fuori da LaunchDaemons conta. Evitare cicli di riavvio e consumi senza driver. |
| Firmware nella ROOTFS | Solo ramo Wi-Fi `4325b0`: default.bin e bcm94325sdgmdl3.txt | Non approvato come firmware BCM4329. Serve candidato specifico Leo/chip revision, con hash/provenienza e NVRAM adeguata. I RUU locali sono candidati da ispezionare, non firmware già estratto e validato. |

L’assenza di classi nei simboli del nostro kernel non dice cosa sia contenuto nel kernelcache Apple originale: quell’ABI non è stato analizzato in questo studio. Non basta chiamare un’interfaccia en0 per ottenere un Wi-Fi controllabile da Impostazioni.

## Quanto aiuta l’emulatore

BCM4329 emulato gestisce CMD5/52/53, CCCR/FBR/CIS, backplane, SOCRAM, FIFO funzione2 e IRQ out-of-band. Modella SDPCM versione4, CDC e BDC; espone SSID aperto **HD2-QEMU** e può inoltrare pacchetti al backend rete QEMU. È quindi utile per provare enumerazione, framing, crediti, scan/join e, in seguito, vero traffico IP del sistema ospite.

Il firmware scaricato non viene eseguito come firmware BCM4329: viene sostituito da un modello del protocollo host. Alcuni comandi generici sono soltanto memorizzati/riletti. Un download accettato o un comando WPA accettato qui non dimostrano compatibilità firmware, autenticazione WPA2 o radio sul telefono. L’AP del modello è aperto: non certifica il funzionamento su un router domestico protetto. Nessuna rete iOS è stata provata adesso.

## Strade confrontate

1. **Driver XNU per SDIO/FullMAC, poi integrazione iOS — consigliata.** Separare il trasporto e il protocollo dalla colla del sistema operativo. Usare il driver Leo e DHD come riferimenti, conservando licenze e provenienza. Prima verificare il chip; poi firmware, scan e pacchetti. Per una prova IP iniziale è possibile valutare BSD ifnet senza portare subito tutta IONetworkingFamily85. Questo percorso diagnostico non sostituisce il contratto IO80211/MobileWiFi richiesto dall’interfaccia originale.
2. **Riusare direttamente il driver Apple.** Da rivalutare solo dopo analisi del driver appropriato, del suo provider SDIO e dell’ABI. La ROOTFS iPhone3GS porta firmware4325, l’hardware Leo è4329 e il controller host è Qualcomm. Cambiare ID o nomi di servizio non risolve queste differenze. Non è attualmente la scorciatoia dimostrata.
3. **Rete solo per il modello QEMU.** Utile come test automatico dello stack, ma insufficiente come obiettivo finale. Non dichiarare Wi-Fi HD2 sulla base di una rete sintetica o di una scansione inventata. Il backend deve essere lo stesso che poi parla con la radio reale, distinguendo esplicitamente i limiti del modello.

## Sequenza proposta, senza avviare l’implementazione

| Tappa | Prova minima per dichiararla riuscita |
|---|---|
|0: isolare e proteggere | Checkpoint e ramo sperimentale, run22 intera conservata; proc_comm condiviso e test contesa/timeout; opzione Wi-Fi disabilitata di default e rollback. |
|1: rilevare il chip | Nuova build completa diagnostica con bootarg esplicito, alimentazione documentata; CMD5/R4, CCCR/CIS e ID chip letti davvero, con timeout limitati. Prima QEMU, poi HTC. Nessuna rete o firmware ancora dichiarati. |
|2: avviare FullMAC | Firmware4329 e NVRAM identificati, SHA/provenienza; readback RAM dove possibile, FWREADY e versione ioctl/SDPCM verificati; test entrambi gli ambienti. |
|3: scan/associazione | SSID/RSSI/eventi dalla risposta del dispositivo, join dell’AP aperto emulato. Telefono: scansione reale e associazione a un AP di test; niente SSID fittizi nell’interfaccia. |
|4: traffico IP | RX/TX attraverso lo stack del guest, ARP, configurazione IP statica di laboratorio e ping locale; poi DHCP/DNS tramite componenti iOS, HTTP locale. Vecchio TLS/Internet moderno sono problemi distinti dal driver Wi-Fi. |
|5: WPA2 e UI originale | Verificare supplicant/firmware/EAPOL e gestione credenziali senza loggarle; scan/password/join/disconnessione dal menu nativo. Un’interfaccia BSD da sola non basta. ABI da determinare prima di pianificare questa tappa nel dettaglio. |
|6: usabilità | Spegnimento/riaccensione Wi-Fi, perdita AP e riconnessione, consumi/Power, stress RX/TX assieme a SD e UI; completo rollback. |

Gli IRQ e le attese dovranno avere budget e cedere CPU; niente polling continuo che annulli la reattività guadagnata. DMA/4bit/high-speed vengono dopo un percorso PIO corretto e misurato, senza numeri di clock/regolatori inventati. Dettagli minori e scelta finale della colla ifnet/IONetworking spettano all’implementazione in base ai primi risultati.

## Rischi e incognite che decidono la fattibilità reale

- Stato del regolatore e del firmware modem dopo MAGLDR: sequenza Linux documentata, ma risposta sul nostro boot non letta.
- Disponibilità di firmware BCM4329 della revisione corretta e NVRAM/MAC del telefono; nessun blob validato acquisito in questa fase. NAND e RUU restano in sola lettura.
- ABI originale wifid/MobileWiFi e collegamento del supplicant: inventario presente, compatibilità non stabilita.
- IRQ out-of-band e proc_comm concorrente con la SD; possibili freeze/consumi se progettati male.
- Emulazione permissiva, non prova di RF/WPA o firmware reale.

Non c’è una percentuale di successo o una durata attendibile prima almeno della tappa1 sul telefono e della verifica firmware. Giudizio: buon candidato per un esperimento circoscritto; scansione/Internet completo e menu nativo sono traguardi successivi distinti. Prossimo passo tecnico consigliato: **build completa diagnostica SDCC1/BCM4329**, senza toccare la run22 stabile.

## Chiusura dello studio

Revisione indipendente `wifi_study_check`: nessuna lacuna importante per la prima tappa diagnostica; incognite firmware/ABI esplicitamente successive. Riletti gli hash di ROOTFS run22, zImage e archivio completo: tutti invariati. Prove private in `RUN22-PRESERVED.json`. Non sono state eseguite nuove prove di boot o test del driver Wi-Fi, perché non è stato scritto un driver.

Per riprodurre il controllo kernel: `xcrun nm xnu/BUILD/obj/RELEASE_ARM_QSD8250_LEO/mach_kernel.sys`, cercando separatamente ifnet/IP e le classi IONetwork/IO80211; leggere `xnu/iokit/conf/files.arm` e la lista oggetti generata. L’inventario ROOTFS usa il parser HFSX già esistente in tools/leo-rootfs/configd-state/read_hfs_member.py, senza montaggio o scritture.
