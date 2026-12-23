# RUN55: icona Wi-Fi, Centro notifiche e multitouch

## Nuova segnalazione

Dopo la consegna della RUN55, l'utente chiede del segnale Wi-Fi in statusbar e segnala Centro notifiche che non scende e multitouch ancora assente, già nella build precedente. Nessuna nuova prova fisica o acquisizione microSD in questo controllo; non attribuire questi sintomi alla nuova UI Settings senza confronto. RUN55 consegnata e ZIP restano intatti.

## Stato verificato

1. **Icona Wi-Fi:** la RUN55 aggiunge un PreferenceBundle che legge il controller e getifaddrs. Non alimenta MobileWiFi/IO80211 né il modello statusbar di SpringBoard. Nessun cambiamento del binario SpringBoard. Il driver contiene RSSI delle scan entry, ma non esiste nel pannello un contratto per pubblicare potenza del segnale in statusbar. Non inventare tacche dal solo firmware, IP o successo DHCP. L'assenza dell'icona non dimostra da sola assenza o presenza del collegamento.

2. **Centro notifiche:** la stessa candidata RUN55 è stata ripresa nella VM273, già conservata in pausa. Home reale raggiunta con Home. Gesti QMP dal bordo superiore y1, y0 e y8 al fondo non aprono il Centro notifiche. Controllo sullo stesso percorso: swipe orizzontale cambia davvero alla pagina Stocks/Utilities, ritorno alla prima pagina funziona, poi pull dal bordo y0 lascia la Home. Quindi il sintomo è riproducibile anche nel modello, non spiegabile semplicemente con un controller fisico che non raggiunge il bordo. Non è ancora identificata la causa tra riconoscimento/dispatch del gesto e stato/configurazione di SpringBoard. Non dichiarare che dipende dal multitouch: il gesto usa un solo dito. Nessun fix applicato.

3. **Multitouch:** limite concreto del driver corrente, non una funzionalità risolta nella RUN55. IOS7LeoTouchTransport.h dichiara esplicitamente count0..2 ma solo primo contatto usato; leo_touch_transport.c decodifica esclusivamente b1/b2/b3. IOS7LeoTouchWire.h costruisce una hand e una sola finger, index/identity1; il servizio conserva previousDown scalare. Il riferimento Linux locale board-htcleo-ts.c legge invece due coppie in b1..b6 e ha CONFIG_HTCLEO_ENABLE_MULTI_TOUCH. La correzione deve attraversare decoder, stato delle dita, serializzazione HID, code/pending e rilascio per contatto. Non basta cambiare eventCount o duplicare il primo dito. Occorre verificare transizioni 0-1-2-1-0, identità al rilascio/inversione di ordine, geometria e mantenimento dei pending in coda. Nessuna modifica del driver è stata fatta in questo controllo.

## Evidenze e limiti

Immagini nuove in private-reference/analysis/qemu-hd2-ls-20261013/probe273: nc-home1, nc-pull-y1, nc-pull-y0, nc-pull-y8, nc-control-page2 e nc-control-pull. Le schermate del pannello Wi-Fi e le prove DHCP precedenti restano conservate e non riscritte. VM273 riportata in pausa. Gli screenshot nuovi provano comportamento UI nel modello, non l'esito dei gesti sull'hardware o una diagnosi completa di SpringBoard.

I controlli sono stati di sorgente e runtime nativo. REA/Hopper non è stato riavviato: il precedente problema di readiness/cleanup resta; non attribuire a REA il nuovo risultato. Nessun firmware, GPU, ricarica, immagine di consegna, rootfs o microSD modificato. Niente nuova build sonda. Per proseguire dare priorità al Centro notifiche riproducibile e al vero supporto a due contatti; la statusbar richiede stato reale e non deve far apparire risolto il Wi-Fi RF ancora non provato.
