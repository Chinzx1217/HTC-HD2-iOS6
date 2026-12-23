# RUN51: autenticazione Wi-Fi verificata dal firmware

Checkpoint prima delle modifiche: 3823934c. Originali copiati in private-reference/analysis/ios6-run51-wifi-auth-20261021/originals. Piano: docs/superpowers/plans/2026-10-21-wifi-firmware-auth.md.

## Modifica funzionale

PSK_SUP non sostituisce più il peer di LINK/SET_SSID. La qualifica WPA2 richiede un evento KEYED fresco e tre letture reali, in chiamate worker distinte: SSID richiesto, BSSID coerente con entrambi gli eventi, sup_auth_status=6. Un errore, una risposta corta, un timeout o un evento che cambia l’epoch impediscono di pubblicare il link. OPEN conserva due fasi e non dipende dal supplicant WPA.

L’indirizzo PSK non è usato come prova di una nuova identità. La stessa verifica non viene semplicemente rimossa: è sostituita dalla lettura dello stato WPA corrente nel firmware, mantenendo tutti i controlli di identità AP. Le variazioni reali LINK/SET_SSID e le disconnessioni invalidano ancora i candidati. Nessun downgrade di sicurezza, credenziale nel repository o rete inventata.

## Evidenze e limiti

FIRMWARE-AUTH-EVIDENCE.json conserva digest, byte e istruzioni del firmware stock effettivamente incluso nella RUN50, 251976B SHA e872f540138887d690b368b8931495cfb5684a395950753d5f889b917b38862f. L’emettitore a0x24140 passa indirizzoNULL; la ROM1e004fd5 non è nel file e il MAC di fallback resta sconosciuto. La tabella e il dispatcher confermano sup_auth_status id7 GET14, lettura dello stato corrente; KEYED=6. È analisi statica Capstone, non REA e non prova di esecuzione. Fonti Linux originali già conservate classificano PSK_SUP come stato del supplicant, distinto da LINK.

Il test riproduce la cancellazione di LINK al KEYED con indirizzo diverso e fallisce nel codice precedente (RED.log). Non si afferma di aver catturato il MAC del telefono: l’analisi corregge un’assunzione del protocollo ed è compatibile con FLAGS5->9->b nel log fisico. Sarà il test HTC a stabilirne l’efficacia fisica.

## Verifica

135 test Wi-Fi ASan/UBSan passati, inclusi8 metodi nuovi con sottocasi: evento non-peer, stato firmware non autenticato, risposta corta o con capacità completa, errore CDC, scadenza e disconnessione/cambio peer durante la risposta. Controller:28 casi e6 mutazioni rilevate. Bridge BSD:37 casi, nessun leak contato. Harness C SDIO/proc_comm passato. Revisione indipendente run51_auth_review: nessun rilievo bloccante o minore.

Kernel ARM RELEASE locale compilato in2passaggi:141binding e474rilocazioni verificati. mach_kernel SHA0c795a3c29dd40c908a30e60e71cbda48872b7f5041d8fd9ecb3a95c2456eafe; simboli8c3a9295bd2d7f5a22f62f5fdbd97300cbf56d60105202b09ce822dfea7bb9f7. Nessuna prova hardware ancora e nessuna scrittura SD in questa fase.

## Ancora aperto

Il crash del DHCP e quelli di backboardd osservati nella RUN50 non sono risolti da questa patch. Non promettere Safari funzionante o stutter assenti. Il renderDIRECT era attivo sul telefono; non introdotte modifiche GPU/CPU, batteria, carica, Foto o firme. La build completa deve preservare il rootfs precedente e dichiarare questi limiti.

## Pacchetto e collaudo nativo

Build completa locale: `Build e consegne/HD2 - RUN51 - WIFI AUTH FIRMWARE/BUILD COMPLETA`, cartelle ios6/IOS7/XNU6P. Rootfs byteidentico alla RUN50:617fc1dbb570b5d1f79869f101a40196b882bed40a8e066855cd57d215dbbfe2; zImage9a06f8034e3a6e8ef60d83561ba711544ed5298efd72fa74c35cd2fa6c629c15. Nessuna copia fisica SD. Nessun file CFG letto o incluso.

Confezionamento locale in magldr-local-v3,61controlli passati. Due tentativi preliminari preservati: v1 rileva la differenza del campo dimensione fra BIOS QEMU e zImage; v2 rileva sezioni debug introdotte dall’oggetto assembly. Nessuno consegnato/eseguito. Il finale conserva il wrapper ELF minimale originale, payload/DT concatenati esattamente, e applica il campo dimensione solo nel BIOS QEMU. Tutti gli input originali preservati. Build ARM con warning preesistenti del toolchain/header, non dichiarata warning-free.

QEMU243/245: entrambe lockscreen al wake, ROOTFS di consegna verificato.243Home, seconda pagina, tastieraSpotlight, cicloPower con1152000byte RGB tutti0 da spento e lockscreen al wake. Primo tentativo scorrimento intercettato dal dialogo contatti Phone e non contato; immagini finali dopo chiusura. Tastiera visibile; transizione Spotlight completa/assenza stutter non provate. Snapshot pausati:243DIRECT2369/CPU0,245DIRECT1926/CPU0. Non sono misureFPS.245reteOPEN restrict=on:pcap contieneDiscover/Offer/Request/ACK con lo stessoXID e IP10.0.2.15. Nessuna provaWPA2/RF/Internet. VM preservate e sospese.

DHCP dal rootfs di consegna estratto in sola lettura:52304B SHAa2e19691fdd0c9a3f1c9098d279c674a5f360b2ee51318048d0da30b1e0b7d92, identico all’artefatto analizzato. Il possibile LR dopo divisione non dimostra corruzione dello stub o causa kernel: non applicata una patch speculativa al servizio. Restano aperti crashDHCP/backboardd/stutter hardware.
