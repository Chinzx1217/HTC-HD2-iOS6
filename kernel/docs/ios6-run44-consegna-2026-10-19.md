# RUN44 — Wi-Fi e priorità interfaccia

Build completa: copiare le cartelle ios6, IOS7 e XNU6P nella radice della microSD FAT32. Avviare MAGLDR → AD SD → XNU6P. Conservare ios6 minuscolo. Conservare prima i log e la build precedente.

## Modifiche
- SDIO: non rifiuta piu un trasferimento completo solo per assenza del flag TXFIFOEMPTY; conserva conteggi, errori, dati residui e verifica integrale firmware/NVRAM. Riprodotto in test lo stesso errore -9/0x540/offset0x40/dopo64 byte della RUN43. Il log fisico non contiene il conteggio locale di quel trasferimento: la correzione va provata sul chip reale.
- Logger e worker Wi-Fi avviati a priorità31, sotto l interfaccia: evitata la priorità ereditata81 che superava il rendering. Verificato nel kernel nativo. Nessuna modifica a timeout, recinzioni DONE, conversione BGRA/PPP o frequenze CPU/GPU.
- Rootfs identico alla RUN43: Foto/screenshot/batteria e gestione Power conservati.

## Wi-Fi
Conservare il proprio HD2WIFI.CFG nella radice della scheda. Il configuratore locale incluso genera WPA2-PSK/AES e non sovrascrive file esistenti. Non inviare il CFG nei pacchetti da condividere: contiene una chiave equivalente alla password. La connessione automatica non passa ancora dal pannello Wi-Fi/IO80211, quindi toggle/icona non sono prova di collegamento. QEMU OPEN completa DHCP e usa l IP assegnato, ma il collegamento WPA2 sul telefono resta da verificare.

## Prova sul telefono
1. Avviare XNU6P con il CFG già presente; provare una pagina HTTP semplice o il router locale, se disponibile.
2. Scorrere Home/Spotlight, aprire alcune app e riprovare dopo alcuni minuti; i freeze non sono dichiarati tutti risolti.
3. Verificare Power nero immediato/risveglio/touch e Foto. Conservare IOS7/BOOTLOG8.BIN per il riscontro.

## Limiti rimasti
Tasti volume/HUD non risolti: mappatura e pacchetti nativi già corretti nei test, ma manca il backend audio reale e il log non cattura una pressione volume fisica. Nessun HUD o audio simulato. Foto > Modifica e persistenza dei dati al riavvio restano aperti. La gestione hardware del caricatore non cambia; i log RUN43 confermano corrente entrante e accumulatore crescente, non una nuova verifica di fine carica/temperatura. Nessun upload eseguito.

## Evidence

{
  "run": "RUN44",
  "scope": "native QEMU integration, not physical performance or WPA2 proof",
  "normal_and_open_model": [
    {
      "guest": 191,
      "frames_before": 855,
      "frames_after": 2152,
      "direct_after": 2152,
      "cpu_after": 0,
      "failed_presents": 0,
      "sd_reads_before": 25294,
      "sd_reads_after": 25779,
      "sd_multi_failures": 0,
      "log": {
        "guest": 191,
        "valid_crc_records": 1308,
        "invalid_records": [],
        "last_sequence": 1308,
        "sha256": "9847426497fe6a9c9ddbe030cf2da63a0202f10babde9680b7d26f4578d48e18"
      }
    },
    {
      "guest": 193,
      "frames_before": 857,
      "frames_after": 2164,
      "direct_after": 2164,
      "cpu_after": 0,
      "failed_presents": 0,
      "sd_reads_before": 25092,
      "sd_reads_after": 25944,
      "sd_multi_failures": 0,
      "log": {
        "guest": 193,
        "valid_crc_records": 1311,
        "invalid_records": [],
        "last_sequence": 1311,
        "sha256": "e07c35e23a7041fea1ab1a0deb45e57b1977e6ebdca1843b3c817a3b928ed26c"
      }
    }
  ],
  "priority31_verified_in_native_logger_and_wifi": true,
  "native_photos_open": true,
  "native_runtime_seals_verified": 24,
  "power": {
    "guest": 191,
    "power_black_all_pixels": true,
    "wake_visible": true,
    "post_wake_touch_exercised": true,
    "physical_hardware_test": false
  },
  "hardware_wifi_verified": false,
  "hardware_stutter_improvement_verified": false,
  "volume_hud_fixed": false,
  "guests_preserved_paused": [
    191,
    193
  ]
}

## Installazione fisica verificata

RUN44 installata il19ottobre2026, verifica completa dei quattro file superata. Rootfs mantenuto solo dopo confronto integrale byte/hash perché identico alla consegna; CFG personale preservato. MicroSD UUID00000000-0000-0000-0000-000000000000 ancora montata/non espulsa. Backup completo prima della modifica: /workspace/HD2/Build e consegne/Backup microSD/PRIMA-RUN44-20261019T133124Z. Ricevuta locale MICROSD-RUN44-VERIFICATA.json nella consegna. ZIP771320070byte SHA54a9f10cd5a55e0cff4b2650d6dd7261569ec10d47c5bd3af73fe18dd3e519f6, tuttiCRC e hashboot verificati, nessunCFG reale incluso. BoottelefonoRUN44ancoradafare.
