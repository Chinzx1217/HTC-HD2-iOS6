# RUN44: riscontro hardware RUN43 e correzioni

Baseline commit c67f5120; RUN43 completa installata e verificata il 19 ottobre. MicroSD UUID 00000000-0000-0000-0000-000000000000. Acquisizione in private-reference/analysis/ios6-run43-phone-20261019T130128Z; configurazione privata copiata senza pubblicarne SSID/PMK. Nessuna scrittura sulla microSD in questa fase.

Utente: batteria e carica funzionano; Wi-Fi senza traffico; blocchi intermittenti scorrendo Home; volume inattivo.

CFG presente: 129 byte, WPA2_PSK, SSID 14 byte e PMK 32 byte, sintassi coerente. Controller raggiunge identificazione BCM4329 chip09934329 e inventario riuscito. Preparazione RAM riuscita294912 byte; download fallisce -9 allo step6, offset0x40, CMD53 status0x540 dopo64 byte verificati. Nessun tentativo di associazione: non diagnosticare password errata.

Batteria: cavo1,3982mV,+271mA,ACR65291 poi dopo162s4001mV,+215mA,ACR65308. Questi campioni confermano corrente entrante e accumulatore crescente; non provano terminazione100% o limiti termici. Gestione caricatore invariata. Log contiene piu avvii e quota piena: gli ultimi record batteria invalidi appartengono all avvio successivo e non vanno confusi con i campioni validi di carica.

Grafica: campione7,5269 frame,direct5269,cpu0,PPP5271 completati,timeout0. Totale medio15.85ms del solo percorso finale; massimo267.67ms di cui DMAwait256.87ms. Non sono FPS dell interfaccia o prova della causa di ogni freeze. Percorso BGRA/PPP attivo; nessuna giustificazione per riattivare conversione CPU.

Volume: mappatura Linux33/32/31 x42/41/40 corretta e wire0xE9/EA gia presente. Log non contiene pressione volume acquisita; mancanza di HUD non prova mancata scansioneGPIO. Audio reale non implementato; non riattivare mediaserverd o simulare audio riuscito.

## SDIO correction

Pinned Linux msm_sdcc.c985-1013 completes PIO on DATAEND after errors/draining; TXFIFOEMPTY is a refill hint, not mandatory on completion. New actual C fixture omits that flag at RAM offset0x40, supplies exact0x540 after all bytes and count0: baseline fails -9 at0x40 after64 verified bytes. Correction removes only mandatoryEMPTY; still rejects residualTXDATA, short submitted count, nonzeroDATACNT, hardware/R5 errors, bad readback and badtoken. Test now completes and compares whole firmware+NVRAM+token. All87 Wi-Fi unittest cases pass, ASan/UBSan. This reproduces and fixes a software rejection compatible with physical failure; phone may expose additional causes after this point.

## Background priorities

Captured native fixed priorities: backboardd63/54, SpringBoard47, kernel81. Real XNU run_queue harness fails with inherited logger81 selected over ready rendering63; passes after only logger worker uses kernel_thread_start_priority BASEPRI_DEFAULT31. Native SD IOLock is lck_mtx with waiter priority donation. A ready logger batch therefore no longer has a higher base priority than the foreground. This corrects observer interference, not proof every phone freeze is gone. The Wi-Fi controller worker receives the same explicit31 to prevent now-complete long firmware PIO/polling from outranking UI; session_open precedes native adapter publication, runtime callbacks keep IOLock inheritance and TXTryLock. New real-controller test fails before change and passes afterwards;28controller cases+6deliberate mutations PASS.63abort-diag tests PASS, including actual XNU run queues and all existing PPP/power/touch/battery contracts. Fixed a pre-existing test-only function-extraction marker to keep graphics rejection test from including unrelated observeBootArgs. Independent review found no Important/Critical issue; final native guest must verify actual worker priorities, active logs/root reads and UI together.

Volume remains uncorrected: no evidence justifies GPIO remapping or an invented HUD. See ios6-run44-volume-2026-10-19.md for exact delivered native path and backend limit.
