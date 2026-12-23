# iOS 6 HTC HD2 — RUN43, rapporto 19 ottobre 2026

È pronta una **build completa candidata alla prova hardware**, conservata in `Build e consegne/HD2 - RUN43 - BATTERIA E WIFI - CANDIDATA`. RUN42 resta integra. Non è stata copiata sulla microSD e non è stata caricata online.

## Che cosa è stato implementato e verificato

| Componente | Esito concreto | Limite |
|---|---|---|
| Avvio completo | Guest finale: SpringBoard, backboardd, Foto, assetsd, tccd e daemon DHCP attivi insieme; launchctl originale termina0 | Nuovi componenti da provare su HD2 |
| Foto e screenshot | Foto apre; screenshot nativo salvato, rullino e miniatura visibili dopo riapertura | Vista già aperta talvolta non si aggiorna; Foto > Modifica ancora aperto/rimandato |
| Home/Power/touch | In QEMU: Home, blocco con tutti i pixel neri, risveglio su lockscreen e sblocco | Latenza e regressione fisica da verificare |
| Batteria nativa | IOPMPowerSource coerente, controllo letture fresche; percentuale/carica/sconosciuto/recupero verificati in ARM con dati sintetici dichiarati | Profilo BB81100/1230mAh provvisorio; nessuna nuova prova fisica dell’indicatore |
| Wi-Fi software | Firmware/NVRAM verificati, sessione SDIO/CDC/BDC, associazione qualificata, rete BSD IPv4/ARP/BPF e DHCP originale | Firmware e WPA2 sul chip reale ancora da provare |
| Rete QEMU isolata | DHCP DISCOVER/OFFER/REQUEST/ACK con stesso XID/MAC; ACK10.0.2.15, poi ARP del guest con sorgente10.0.2.15 | AP fittizio OPEN, nessuna prova di WPA2/RF/Internet |
| Ricarica | Nessuna modifica alle uscite del caricatore | Non implementati nuovi controlli di corrente, temperatura o stop100% |

## Batteria: che cosa sappiamo davvero

Il log hardware acquisito da RUN42 mostra il passaggio da−249mA a+45mA col cavo e crescita dell’accumulatore: corrente entrante osservata. Non dimostra una ricarica completa o la corretta terminazione/gestione termica.

La nuova percentuale usa la curva del pacco stock BB81100 e la variazione relativa del gauge, con conferma iniziale e scarto delle letture stale/discontinue. Il cavo da solo non equivale a carica. Dati mancanti/incoerenti fanno tornare l’indicatore sconosciuto e nascondono il vecchio valore. Nessun valore di corrente USB/AC o limite termico inventato; GPIO caricatore invariati. Il kernel consegnato non contiene il generatore di letture simulate dei test.

## Wi-Fi: funzionamento previsto e prova mancante

Il controller si attiva solo con un HD2WIFI.CFG valido che seleziona esplicitamente una rete. Senza configurazione la radio rimane spenta. `configura-wifi.py` richiede la password localmente e produce la chiave derivata; il file è una credenziale e non va condiviso con i log. Non avvengono scelta arbitraria di AP o downgrade automatico da WPA2 a OPEN.

Il firmware HTC RUU contiene il componente supplicant; la build richiede risposte effettive, eventi di autenticazione e conferma SSID/BSSID prima di pubblicare link. Calibrazione e valori RF della scheda restano invariati. Il MAC locale è configurazione del port, non un indirizzo di fabbrica misurato.

Il pannello/indicatore Wi-Fi di Impostazioni non è integrato tramite IO80211: questa candidata usa un’interfaccia BSD Ethernet sul trasporto radio. La prova fisica deve verificare autentica associazione, DHCP e traffico, non soltanto un’icona.

## Correzione del bootstrap e integrità

Il nuovo plist da solo non veniva caricato: iOS6 usa una cache da162 job. Il tentativo submit avviava il daemon ma faceva crashare il launchctl originale; è stato rifiutato e conservato soltanto come evidenza. La variante valida aggiunge il solo job owned alla cache, mantenendo identici tutti i162 job e gli altri valori. Parser Apple,17 test di trasformazione/reversibilità e tutti i12 test runtime/VM passano. L’hash locale della cache e i21 digest di pagina interessati sono aggiornati esattamente; nessuna protezione globale è stata disattivata.

Il daemon DHCP è di nostra proprietà: firma ad hoc SHA1 compatibile iOS6, CMS vuoto, zero entitlement e controllo hard delle pagine. Usa il programma ipconfig originale, verificato per hash. Nessuna firma Apple falsificata o consenso TCC artificiale.

## Consegna e problemi ancora aperti

Copiare tutte le cartelle **ios6**, **IOS7**, **XNU6P** da BUILD COMPLETA; mantenere ios6 minuscolo. Avviare **XNU6P** da MAGLDR. Per Wi-Fi preparare HD2WIFI.CFG come descritto nel LEGGIMI. La build completa include kernel e rootfs coerenti: il solo zImage non installa il servizio nuovo.

Restano: conferma hardware batteria/WPA2, controllo ricarica, aggiornamento automatico vista Foto, crash Foto > Modifica, tasti volume e persistenza dopo riavvio fisico (ancora RAM COW). Nessuna modifica a freedreno/GPU.

Kernel bbefda01…9992f; zImage f0a962fa…87e95; rootfs617fc1db…bbfe2. Verificati141 binding/474 relocation e60/60 controlli MAGLDR. Evidenza UI finale in probe185/RUN43-FINAL-UI-ACCEPTANCE.json, rete in probe189/DHCP-PCAP-EVIDENCE.json. Ramo `codex-run43-battery-wifi`; checkpoint integrazione `97773bb6`, documentazione precedente `e06e688`; handoff dettagliato nel file ios6-run43-handoff-2026-10-19.md.
