# Wi-Fi dopo RUN54: drain RX persistente

## Richiesta e stato
L'utente ha annullato la GPU e chiesto di proseguire sul Wi-Fi, audio se possibile, fino alla sua prova RUN54. Nuovo ramo codex-run54-wifi-cdc da c2cb6bfa. RUN54 e copia conservata non si modificano. MicroSD tuttora assente: FAT32/installazione non dichiarate completate. Nessuna lettura credenziali, scrittura scheda o nuova build sonda.

## Ipotesi nuova e prove sorgente
Il log fisico RUN53 già preservato (SHAf8a91f3a6e18020fc230c241fcfc81ec6ac9dce9c17a7718e425d8584f2b6977) termina il Wi-Fi con SUPP6/CONTROL25, timeout ricezione CDC2s. È distinto dal blocco Accounts della UI. Non è una nuova acquisizione.

leo_wifi_sdio.c boot_frame legge intstatus, conferma il bit frame0x40 con W1C, consuma UN frame e alla chiamata seguente pretende un nuovo0x40. Non conserva il lavoro RX pendente. Il driver Linux pinned52a4109 dhd_sdio.c3400..3948 legge invece fino al vero header zero;4154..4170 conserva I_HMB_FRAME_IND se il budget frame termina prima di rxdone. Dunque i due contratti differiscono dopo ACK con più frame già in FIFO.

Il fixture corrente restituisce0x40 finché bf_rx_offset<bf_rx_length. QEMU bb53b5b bcm4329.c1079..1083 riasserisce0x40 su W1C finché rxq non è vuota. Questi due endpoint possono mascherare la perdita del pending software. Non è provato che il registro fisico non riasserisca il bit: nessun nuovo dato hardware lo misura. Una prova riproducibile con latch W1C e burst di frame permette di verificare il difetto del protocollo, non di dichiararlo causa certa del telefono.

## Correzione candidata, subordinata a RED valido
Conservare un solo bit rx_pending nell'owner di trasporto: impostato da indicazione frame, resta attraverso frame validi e slice; cancellato soltanto dall'header zero documentato. Nessuna lettura F2 senza indicazione corrente o drain già pendente, nessuna attesa illimitata, nessuna rimozione dei controlli di identità/autenticazione/deadline. Timeout/fault restano fail-closed e richiedono cleanup. Limite8frame/poll invariato. La query CDC deve ritrovare la risposta dopo un frame interposto, senza richiedere un IRQ nuovo per ogni frame.

## Verifica richiesta
Fixture sotto il vero C di produzione: latch W1C, due frame già accodati, nessuna riasserzione implicita. RED su risposta CDC dopo frame interposto e su drain proseguito in una nuova slice. Header zero deve fermare il drain ed evitare letture speculative successive. I test preesistenti devono supportare la vera risposta no-data zero del protocollo, mantenendo contatori solo per frame reali. Tutta la suite Wi-Fi, ASan/UBSan e compilazione ARM; revisione prima di una candidata. Nessun successo WPA/DHCP/Internet fisico inferibile dai test.

## Audio, priorità secondaria
Le primitive SMEM/DAL/SMD e observer RUN45 sono già presenti,67test completati; non ripeterli senza cambiamento. Mancano owner nativo/IRQ/reset epoch, QDSP6/DMA, ADIE/PMIC e HAL iOS. Il fail-fast attuale e mediaserverd disabilitato restano. Una nuova indagine deve partire da prove disponibili, non riattivare i servizi come scorciatoia.

Originali e hash in private-reference/analysis/ios6-run54-wifi-cdc-20261022/CHECKPOINT.json. Nessuna modifica di produzione a questo checkpoint.

## Difetto riprodotto e correzione verificata sul codice reale
Il test nuovo con latch W1C e burst DATA+CDC fallisce prima della modifica: rc=-16,64byte CDC ancora in FIFO, latch0. Il secondo poll limitato a1frame restituisce0 con altri64byte in coda. Il caso idle passa già prima. Dopo il bit rx_pending entrambi completano e l'headerzero termina il drain; poll idle successivi non leggono F2. Le prove iniziali sono in RX-PENDING-RED.log e RX-PENDING-GREEN.log.

Revisione indipendente: nessun blocco di produzione trovato nei limiti, durata del pending, poison o cleanup; rilevata una lacuna nel fixture vuoto che mascherava una continuazione troncata proprio a fine FIFO. Riprodotto il falso successo (frame dichiarato100B,accodato64B) in REVIEW-TRUNCATED-RED.log; il fixture ora traccia separatamente i byte residui del frame e rifiuta la continuazione mancante. REVIEW-TRUNCATED-GREEN.log4/4. Nessuna patch ulteriore al driver per questo rilievo.

Suite finale dopo il fix del fixture:139/139 test Wi-Fi ASan/UBSan, WIFI-SUITE-FINAL.log. Harness C proc_comm/SDIO separato completato in C-HARNESS.log. Nessun cambiamento di timeout, W1Cmask, credenziali/autenticazione/epoch, rootfs, UI, audio o microSD. La correzione elimina un difetto di drain verificato e coerente con il driver Linux; il registro fisico e la causalità del timeout HTC non sono ancora misurati. Non dichiarare Internet o Wi-Fi risolto. Compilazione completa ARM e regressione nativa ancora da concludere a questo checkpoint.

## Compilazione ARM e regressione nativa concluse
Commit funzionale e01ff005. Kernel RELEASE compilato in2passaggi con rigenerazione privata del payload Sandbox/AppleMatch e verifica finale di tutti141binding/474relocazioni. mach_kernel finale SHA861b0dddb4d1f49ff4d542c54b7d1179af13127e560516bb88df94a951527634; simboli e3d2605ff5fd0f6a8dc6297d7686e28c4817faedc00aeff6b98eeea2cc561a4e. Originali di build/payload conservati in before-build; log e manifest in KERNEL-BUILD.json/FINAL-BINDINGS.json. Warning preesistenti di toolchain/header presenti, non build warning-free.

Confezionamento SOLO PRIVATO magldr-rx-pending-v1:61controlli boot passati. Non è una nuova consegna RUN55 e non va installato al posto della RUN54. VM269 usa il rootfs RUN54 esatto0244...d031, nessun helper sostituito, rete OPEN sintetica restrict=on e GPU modello soft invariata. Prima acquisizione anticipata durante runtime_download (zero frame) non è un esito negativo CDC: la VM è stata ripresa senza modifiche.

Esito finale NATIVE-VERIFICATION.json: LINK1 dopo GETSSID25/GETBSSID23, DHCP Discover/Offer/Request/ACK con un solo XIDb50d976d e IP10.0.2.15; SpringBoard21/backboardd13 vivi,975frame completati/0fallimenti/0fault grafici/0latepending,932recordCRCvalidi, nessun abort catturato. VM269 conservata in pausa. Non eseguito un benchmark FPS né test WPA2/RF/Internet; il modello continua a riasserire il bitRX, quindi la nuova proprietà latch è provata dal fixture C, non da questo modello. Wi-Fi fisico ancora da verificare.

## Riesame audio disponibile ora
Il percorso già documentato non offre una scorciatoia implementabile con un GPIO: playback richiede SMD/DAL verso AudioQdsp, ACDB e ADIE, completamenti BUF_DONE con ownershipDMA, quindi speaker PMIC via ONCRPC e backend.pdev/IOAudio2. La snapshotSMEM1MiB/AMSS15.42.50.11U citata in HARDWARE-PATH.md è storica, non dello stato attuale RUN54. Il broker ProcComm mappa solo4KiB e non costituisce owner dei canaliSMD. Nessun mapping completo/IRQ/reset epoch/audioHAL è attivo. Le primitive/observer67test sono precedenti, non un nuovo audio funzionante; non rieseguiti invariati. In questo incremento audio resta aperto: nessuna nuova modifica di servizio, firmware, PMIC o analogica, fail-fast conservato.

## Prossima decisione
Attendere la prova fisica RUN54 per separare il blocco Accounts dai problemi rimanenti. Tenere la candidataRX separata; non sostituire la build che l'utente deve ancora provare. Una prossima build funzionale completa potrà includere questa correzione e il rootfsRUN54, dichiarando esattamente il limite della prova RF. MicroSD assente, nessuna installazione/format conclusa da questa sessione. GPU annullata: non riprenderla.
