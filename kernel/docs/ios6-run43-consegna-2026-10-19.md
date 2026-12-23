# RUN43 — consegna candidata verificata

Archivio completo locale: Build e consegne/HD2 - RUN43 - BATTERIA E WIFI - CANDIDATA/HTC-HD2-iOS6-RUN43-COMPLETA-CANDIDATA.zip

Dimensione: 792886026 byte. SHA256: d5cd0c57bb3ac2dbf20d62d2ebd3ec129ad5f4bc7790e3c0c07ac34478510093.

Tutti26CRC verificati e hash dei4file di boot confrontati con la coppia kernel/rootfs realmente testata.141binding/474relocation/MAGLDR60of60. Codice bootstrap:97773bb6; rapporto finale7766c053. Le rimozioni Git dei due Info.plist dSYM nel checkpoint97773 sono soltanto untrack di metadati generati: i file sono conservati sul disco; nessun originale o build è stato eliminato.

Il contenuto dello ZIP comprende BUILD COMPLETA/{ios6,IOS7,XNU6P}, LEGGIMI, REPORT, STATUS-EN, configura-wifi.py, manifest/checksum ed evidenze. Non contiene una configurazione rete fittizia né credenziali. Nessun upload o scrittura sulla microSD. RUN42 kernel/rootfs ricalcolati e identici agli hash originali: vedere ORIGINALI-PRESERVATI.json accanto allo ZIP.

Avvio: copiare tutte3cartelle di BUILD COMPLETA nella radice microSD preservando prima la propria build/log; avviare XNU6P in MAGLDR, mantenendo ios6 minuscolo. Wi-Fi si attiva solo con HD2WIFI.CFG creato localmente secondo LEGGIMI. La build non integra ancora il pannello IO80211.

Prova nativa QEMU: bootstrap normale+DHCPdaemon,24sigilliintegritàready/nonrevocati, Foto apre, screenshot completo nel database e rullino/miniatura visibili dopo riapertura, Home/blackPower/wakelockscreen. AP fittizioOPEN/reteisolatarestrict:on: veri pacchettiDHCP D/O/R/A stessoXID/MAC e successiviARP10.0.2.15. Non attribuire questi risultati a RF/WPA2/silicioHTC.

Batteria: implementata stima BB81100/1230mAh e indicatore coerente/fresco con stato sconosciuto. Dieci scenari ARM usano esplicitamente dati sintetici; nessun generatore è presente nel kernel consegnato. Controllo caricatore invariato: nessuna nuova abilitazione/corrente/stop100/temperatura inventata. Necessaria conferma hardware del nuovo indicatore e di WPA2.

Restano aperti aggiornamento automatico della vista Foto (chiusura e riapertura è solo workaround), crash Foto>Modifica rimandato, volume, persistenza RAM COW. Nessun lavoro GPU/freedreno. Guest179/180/181/183/185/187/189 sono conservati e sospesi;183 e cachecandidate1 sono rifiutati e non consegnati. Handoff cronologico dettagliato in ios6-run43-handoff-2026-10-19.md; report leggibile in ios6-run43-report-2026-10-19.md.
