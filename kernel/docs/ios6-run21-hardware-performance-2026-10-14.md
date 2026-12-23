# Run21: conferma hardware e analisi prestazioni

Checkpoint richiesto prima di ulteriori modifiche: `9de2276`. Conferma dell’utente su HTC HD2: Info funziona e si considera risolto; Home e input Power funzionano. Spegnimento e riaccensione fisica dello schermo ancora da correggere. Freedreno è escluso da questo lavoro su richiesta dell’utente.

## Provenienza

MicroSD montata come `/Volumes/SENZA NOME`. Nessuna scrittura o espulsione eseguita dai nostri strumenti. Log e file di avvio copiati nella cartella superiore al repository: `private-reference/analysis/ios6-run21-hardware-20261014-2121`. Manifesto delle copie, log decodificato e analisi JSON conservati. Il kernel della scheda coincide con run21: SHA256 `57274af6806725ec852b6fcc341818988be4decf2e27bf438bdfe43a0764d696`. startup.txt usa `-v`, quindi PPP abilitato. Il BOOTLOG nella radice è vuoto; quello utile è IOS7/BOOTLOG8.BIN.

## Evidenza

- PPP supera realmente il test colori BGRA/RGBA sul telefono e registra completamenti sul bit 0. In questa sessione non è semplicemente il fallback CPU. Non abbiamo un log comparabile della sessione CPU, quindi nessuna accelerazione relativa è dimostrata.
- In 11 righe swapmeta complete, il percorso backend impiega 135,864–185,699 ms, mediana 142,334 ms. Si misura end meno backend-begin; ARM rtclock conferma numeratore e denominatore uguali a 1. Il tempo include tutta la presentazione, eventuale lock, preparazione/copie, PPP, invio e attesa del display. Non è il tempo del solo PPP né un benchmark degli FPS dell’interfaccia. Le righe intercalate o tronche sono escluse.
- L’osservatore conta 610 presentazioni completate e zero fallimenti. Il conteggio include periodi inattivi: non va diviso per la durata della sessione per ricavarne FPS di animazione.
- SDCC richiede già 25 MHz. L’osservatore riporta 38.621 richieste, 254.850 settori e 97.122 ms cumulativi di attività SD. È un candidato importante per avvio e apertura app, ma questi contatori non provano da soli che lo scrolling sia limitato dalla SD.
- Nel log leggibile compaiono richieste display-on e luminosità 512. Il budget console ordinario si esaurisce: l’assenza di un evento off non dimostra che il servizio non lo abbia mai ricevuto. Nessuna causa esatta del bug Power ancora provata.

## Ordine tecnico proposto

1. Misurare separatamente copia della sorgente, pulizia cache, durata PPP, copia RGB565 al pannello e attesa DMA_P. Usare contatori e pochi campioni riservati, leggibili anche dopo l’esaurimento del log ordinario.
2. In parallelo nello stesso percorso diagnostico, contare pressioni/rilasci Power, richieste display-on/off, livello desiderato/applicato e risultato reale microP. Mantenere il comportamento del tasto nel servizio nativo di iOS.
3. In base alle misure, ridurre le copie del frame completo: valutare buffer RGB565 direttamente leggibili dal display, con proprietà dei buffer e completamenti espliciti, mantenendo isolamento del fatal painter. Il PPP attuale richiede ancora una copia dell’uscita verso il framebuffer.
4. Valutare un’attesa DMA che ceda CPU, conservando timeout e vero completamento hardware. Non attribuire a priori il costo al polling: serve la misura del punto 1.
5. Per apertura app, valutare cache/read-ahead limitati e raggruppamento delle letture della microSD. Ridurre log ripetitivi. Non cambiare clock o bus senza confrontare la configurazione Linux e verificare la stabilità.

Nessun sorgente del driver, binario, build conservata o contenuto della microSD è stato modificato in questa analisi. Non è stata prodotta una nuova build e non si dichiara risolto il bug dello schermo.
