# RUN50 Wi-Fi e pacing video

**Obiettivo:** candidata funzionale con compatibilità NDIS_LINK già corretta e notifiche di pacing senza backlog oltre il limite del destinatario. Edit sospeso su richiesta dell’utente.

**Vincoli:** commit checkpoint7be51573, originali conservati, nessun upload/cancellazione/GPU/freedreno/ricarica. Scheda RUN48 invariata fino a candidata completa verificata. Non attribuire tutti gli stutter a questo difetto senza prova fisica.

- [x] Confronto sorgenti: sendAsyncResult64 usa ipc_kmsg_send_always, che supera imq_qlimit. La coda può conservare notifiche di pacing vecchie mentre il destinatario rallenta.
- [x] RED con le vere funzioni IPC/driver e consumo rallentato: la coda non deve superare il proprio limite, il timer deve continuare dopo backpressure e il percorso generico deve mantenere la consegna precedente.
- [x] Aggiungere un invio proper non bloccante (MACH_SEND_TIMEOUT,0) per la sola nuova API IOKit Leo; riusare identico wire serializer. Il solo pacing usa questa API; coda piena salta il tick e riabilita il timer. Errori reali mantengono la gestione precedente. Nessun fence DMA falsificato.
- [x] Suite pacing/display/power/IPC, build ARM e revisione. Candidata Wi-Fi con NDIS_LINK e invarianti WPA2/SSID/BSSID conservate.
- [x] Confezionamento MAGLDR corretto, boot UI/wake e rete ristretta nella VM locale; build completa e hash verificati prima di qualsiasi copia SD. RF e miglioramento fisico richiedono test HTC.

Risultati: RED valido sul conteggio coda >5; due tentativi iniziali del fixture avevano tipi host/porta non coerenti e non sono evidenza comportamentale. GREEN verificato con vere ipc_mqueue_send, proper send, serializer IOKit e callback display, compreso wire32/64, recupero, errori e cleanup. Suite display67/67. Compilazione ARMv1 fallisce per ordine delle definizioni, corretto prima di qualunque confezionamento. ARMv2 passa141binding/474relocazioni; kernel784d625a953234083a1784406a906a4e58f02400f5395529c6cf645d481a0013. Revisione indipendente senza rilievi bloccanti, suggerimento copertura64bit integrato e test passati.

Precisazione: SEND_ALWAYS supera il limite normale della coda ma conserva un limite kernel superiore; non è matematicamente illimitato. La prova sintetica dimostra il difetto e il limite della correzione, non una misura del telefono.
