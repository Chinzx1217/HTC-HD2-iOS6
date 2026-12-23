# RUN56: Centro notifiche, due dita, statusbar Wi-Fi

Richiesta umana: correggere i tre limiti della RUN55, mantenendo le build precedenti. Nessuna domanda di approvazione aggiuntiva, nessuna installazione o upload impliciti.

Obiettivi verificabili: pull dal bordo superiore apre il Centro notifiche originale; il driver Type2A consegna due contatti reali con identità e rilasci coerenti; la statusbar riflette associazione e potenza Wi-Fi reali, non la sola presenza del firmware o di un IP. Una nuova build completa deve contenere solo modifiche causali e superare prove native. Non dichiarare RF/WPA2/Internet o multitouch fisico risolti da QEMU.

Base RUN55 conservata: rootfs714a5179ce8f8ac35ff95062df82a3c8925f4b5ea083c6bc5b45ff7853cfbefa; kernel861b0dddb4d1f49ff4d542c54b7d1179af13127e560516bb88df94a951527634. Il gesto verticale fallisce nella VM273 mentre lo swipe orizzontale cambia pagina; causa ancora da trovare. Il decoder corrente legge un solo punto e il serializer emette una sola finger anche quando count2. Il pannello Settings non aggiorna MobileWiFi/IO80211 o statusbar.

Vincoli: lavoro nel worktree isolato già esistente; checkpoint prima modifiche; originali e prove mai cancellati; delta/inverso e firma ad hoc legacy onesta per eventuali immagini; nessuna falsa firma Apple, privilegio globale disabilitato o stato inventato. GPU/freedreno, audio e ricarica fuori ambito. Nessuna lettura credenziali o scrittura/espulsione microSD.
