# RUN50: nuovi avvii acquisiti nella notte del 21 ottobre

Richiesta attiva: leggere anche i nuovi log RUN50 e continuare sulle cause di stutter, crash e Wi-Fi. Nessuna nuova build sonda. Non chiedere un ulteriore test soltanto per sostituire il numero della build. Checkpoint sorgenti precedente a ogni ulteriore modifica: a6d574d2.

## Identità e conservazione

Acquisizione sul Mac: private-reference/analysis/ios6-run51-wifi-auth-20261021/hardware-20261021T214349Z. Kernel, startup, log e ricevuta copiati con SHA256 e stat prima/dopo; INPUTS.json conserva i riscontri. Nessuna scrittura/espulsione sulla microSD, nessuna lettura del CFG. ROOTFS soltanto stat, non nuovamente verificato integralmente.

Il kernel attualmente in XNU6P ha SHA256 59e5c131b6d3dea2db80a9eb12e7a549ea4de7606edd4b022d32742ee0cf01fb: RUN50. La RUN51 locale ha SHA256 9a06f8034e3a6e8ef60d83561ba711544ed5298efd72fa74c35cd2fa6c629c15. Questo identifica la scheda acquisita, non dimostra quale file sia stato usato in ogni prova precedente dell'utente. Il suo rapporto di crash Safari/ritorno alla lockscreen resta valido; la versione di quella prova non è dimostrata da questi file.

## Separazione obbligatoria degli avvii

BOOTLOG8.BIN SHA256 677ab2d8549fb77ec748841cf1a77bf8252a91a87de4c617d18a52bc525962aa: 2047 record validi CRC, nessun record corrotto, tutti gli slot occupati. Il logger è append-only: quando pieno esce, non sovrascrive e non rimane in busy-loop.

- Avvio1, seq1–1818: byte per byte identico ai record dell'acquisizione precedente hardware-run50-20261021T120237Z. I quattro fault backboardd13, notifyd19, leo-wifi-dhcp15, backboardd24 già studiati appartengono a questo avvio: non contarli come nuove ricorrenze.
- Avvio2, seq1819–1996: 178 record nuovi. Arriva a frame completati, interazioni Power/touch, campione first-present+60 e circa361secondi dall'avvio del logger. Non contiene il messaggio di eccezione del crash; il passaggio client grafico PID13→PID30 entro M102 è un cambiamento reale d'identità, non la prova della causa di un riavvio.
- Avvio3, seq1997–2047: 51 record nuovi fino al riempimento. Non registra la fase finale della prova. Mancanza di un fault nel tail non significa assenza di crash.

SEPARATED-BOOTS.json e i tre boot-N-console.txt consentono la rilettura senza confondere sessioni diverse. L'identità source/package del record è costante fra build e non identifica da sola un avvio.

## Nuova pista concreta: letture durante UI attiva

NEW-BOOT-IO-ANALYSIS.json deriva direttamente i seguenti intervalli dal secondo avvio:

| Intervallo | Tempo trascorso | Tempo accumulato nelle letture SD | Richieste SD | Settori SD | Page-in |
| --- | ---: | ---: | ---: | ---: | ---: |
| M100→M101 | 10.049s | 5.771s | 3316 | 15755 | 1252 |
| M101→M102 | 50.133s | 20.450s | 7895 | 39326 | 3040 |

SD_BUSY_MS comprende il tempo della chiamata sincrona, incluso eventuale descheduling: non è una misura isolata della CPU o della latenza della flash. Non c'è una marcatura del singolo gesto di scrolling. Questa è una pista per il costo di paging/lettura, non una causa di tutti gli stutter già provata.

CMD18 è attivo: OK=1, MULTI cresce, FAIL=0, RESTARTS=0. FAST=0 è il bitmask fast_result senza rifiuti: NON significa fast-path spento. Anche la cache domanda da33832byte risulta allocata nel primo avvio, ma i soli tre hit su739274miss cumulativi non sostengono che aumentarla arbitrariamente risolva gli stutter. Il primo avvio è solo un confronto storico, non la misura cache del secondo.

## Audit sorgenti e ipotesi scartate

Il wrapper SDCC2 usa IOLock, non disabilita le IRQ per tutto il trasferimento. Il raw PIO polla FIFO; ogni accesso nativo MMIO esegue DSB prima/dopo. Il driver Linux pinned usa IRQ/DMA o PIO; questo evidenzia una differenza d'implementazione, non autorizza a rimuovere barriere o introdurre DMA senza contratto hardware. Non modificati clock, bus width, timeout, media o caricatore.

L'ASID activate valida una pending flush senza istruzione TLB locale, ma il pmap_switch seguente chiama arm_context_switch che invalida l'intero TLB. Non attribuire i fault a quella sola funzione isolata.

L'audit generico pmap individua ulteriori parti incomplete/precedenze sospette (pmap_cache_attributes, pmap_sync_page_attributes_phys, manutenzione cache globale). Nessuna prova li collega ancora al contesto fisico dei fault. Non applicare un pacchetto di patch preventive alla memoria, non disabilitare NX, non mascherare callback errate. Il test precedente della copia parziale resta valido e già incluso: non riproporlo come nuova correzione.

## Nuova verifica ARM locale

native-copyio-audit.py nella directory di analisi RUN51 estrae2656byte del vero kernel con simboli RUN51: copyin, copyout e relativo codice interno, senza riscriverne le istruzioni. Il runner bare-metal locale esegue4690casi: tutti gli allineamenti0–7, dimensioni0–4096, estremi e attraversamenti pagina; confronta integralmente sorgente/destinazione con sentinelle e controlla r4–r11 e il campo recover del thread.

Risultato: ARM_REAL_COPYIO_PASS cases_hex=00001252, exit0. INPUTS.json e VERDICT.json fissano hash e limiti. La prima costruzione dello script host aveva un errore di quoting Python e non ha creato l'artefatto; corretta la generazione prima della sola esecuzione riuscita. Questo non è un RED di produzione. Il test non usa MMU, IRQ/scheduler, cache fisiche o fault di accesso: non esclude difetti nel recupero EFAULT o nella coerenza, non prova una correzione dei crash. Nessun file bootabile o microSD modificato per il test.

## Continuazione concreta

1. Stabilità: seguire il callback CoreFoundation/backboardd e il servizio DHCP sulla cache e sui binari esatti. Il possibile LR dopo ___udivdi3 non dimostra che il divisore o lo stub siano difettosi. Una sostituzione della divisione solo per spostare il sintomo non è una soluzione.
2. Stutter: distinguere pagina/lettura, attività utente e backend prima di cambiare il rendering; DIRECT attivo non elimina il costo UIKit precedente al submit. Cercare un difetto raggiungibile e riproducibile nel percorso, con prova prima/dopo sul codice reale.
3. Wi-Fi: RUN51 contiene già la qualifica WPA tramite SSID/BSSID/sup_auth_status=6; qui non c'è nuova telemetria fisica dopo quella modifica. Non dichiarare rete o Internet funzionanti. Conservare autenticazione, identità AP, freshness e generazioni. Crash DHCP resta separato.
4. Solo dopo una correzione motivata: nuova build completa, verifiche native e input originali conservati; distinguere esito VM da esito HTC. Non copiare RUN51 sulla scheda soltanto per chiedere subito un'altra prova. Nessun upload.

Stato a questo checkpoint: acquisizione e analisi aggiornate; nessuna nuova correzione di produzione o build consegnata. Wi-Fi fisico, crash e stutter ancora aperti. GPU/freedreno, batteria e ricarica non toccati.
