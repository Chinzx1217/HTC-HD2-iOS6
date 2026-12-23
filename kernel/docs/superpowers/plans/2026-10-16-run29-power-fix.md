# RUN29 — spegnimento effettivo sul tasto Power

> Esecuzione inline con executing-plans, testRED/GREEN e revisione finale. Nessuna consegna di sola diagnostica.

**Goal:** il rilascio breve di Power deve inviare subito il comando reale microP BL_EN=0, senza aspettare la lenta richiesta di luminosità di iOS. Il risveglio e il blocco restano gestiti dagli eventi HID originali e dalle richieste native.
**Architecture:** baseP47493dc, branchios6-run29-power. Stato di blanking e pressa breve nel controller backlight, protetti dal suo hardwareLock. Il servizio GPIO segnala i due fronti fuori dal proprio lock; nessun accesso I2C nel lock GPIO. Il controller applica microPoff sul rilascio se la pressione iniziava con luce accesa; ignora ripetizioni/pressioni lunghe. Il latch sopprime le vecchie richieste nonzero fino all’ack nativo off (brightness0 o power0); un’esplicita richiesta nativa power1 lo supera. Nessuna accensione anticipata di un’immagine potenzialmente ancora sbloccata. Retry finito solo del comando off, nel timer20ms esistente; annullato al legittimo risveglio. Richiesta e applicazione hardware restano distinte anche dopo errori.
**Tech Stack:** XNU ARM, IOKit, protocollo microP htcleo originale, C++ test con ASan/UBSan, MAGLDR e QEMU.
**Spec:** utente16ottobre: niente altra build diagnostica; Power singolo deve rendere nero lo schermo subito. LogW fisico acquisito071921 mostra i fronti HID, ma brightness0 arriva dopo; erroreI2C iniziale conserva requestedKnownfalse. SorgenteBacklight conserva displayOn vecchio se hardwarefallisce. Fonte Linux board-htcleo-bl-led.c BL_EN0x26/data0.

## Vincoli
Nessun upload, nessuna cancellazione o espulsione. PreserveP/W28 e log. Wi-Fi scannerfix9ac4fd0f conservato separatamente e non consegnato come soluzione. ROOTFS f46, firme, sicurezza, GPU e caricatore invariati. Nessun reset/spegnimento touch. HID56B/224B, debounce e Home intatti. La soglia1s è scelta conservativa per sole pressioni brevi: la pressione lunga resta tutta a iOS. Massimo3 tentativi off con comando Linux originale, non nuovo timer. SuccessoI2C non è prova della retroilluminazione fisica; serve prova finale sul telefono con build funzionale completa.

## Task1
- [x] RED vero metodo: singola pressione breve su luce accesa invia0 prima di qualsiasi callbackiOS; nessun I2CsuDown/hold lungo/ripetizioni/Home/wakepressa luce spenta.
- [x] GREEN latch contro callback vecchi; ackzero/nativepower0 libera, nativewake1 cancella retry; fallimenti non riportati applicati e richiestaoffpersistita;3retrymax.
- [x] Collegamento nel GPIOpoll fuori lock, eventi nativi non modificati; test reale metodo e backpressure regressioni.
- [x] Test completi, revisione e commit.

## Task2
- [x] RELEASE/MAGLDR60, QEMU lock/Home/Power con verifica delle transazioni microP e touch.
- [x] Build completa funzionaleP, precedenti/log salvati, hashSD; W non sovrascritta.
- [x] Rendiconto chiaro su modifica reale e limiti della prova hardware; nessuna dichiarazione di tutti i difetti risolti.
