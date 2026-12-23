# RUN50: compatibilità eventi BCM4329, solo locale

Base prima delle modifiche:6ea6426b, ramo codex-run50-hardware-regression. La priorità di recupero è già coperta dal rollback verificato RUN48; la regressione RUN49 resta aperta e nessuna candidata deve sostituire la scheda senza accettazione.

1. Conservare esito recupero QEMU e confronto byte dyld nel rendiconto, commit checkpoint.
2. Riprodurre con fixture MMIO/SDPCM reale un'associazione che usa NDIS_LINK18 invece di LINK16; il decoder attuale deve fallire. Includere disconnessione e maschera eventi. Nessuna simulazione di Internet.
3. Abilitare e gestire NDIS_LINK come LINK, come Linux htcleo pinned52a4109e. Non cambiare semantica KEYED né richiedere meno verifiche di identità. Nessun parametro RF/ricarica/display.
4. Eseguire suite Wi-Fi ASan/UBSan e regressioni collegate, compilare oggetto ARM se disponibile localmente. Rivedere diff, conservare log e commit. Nessuna build rilasciata o copiata sulla microSD: il nero hardware RUN49 non è corretto da questo passo.
