# RUN46 — trasferimento IOSurface originale iOS6

Base RUN45 Wi-Fi, checkpoint7719982c (piano); componente audio osservazionale
72e87001 escluso dal kernel. Conservare tutte le build precedenti e i log fisici.
Nessuna modifica rootfs, firma Apple, entitlement globale o GPU/freedreno.

## Difetto riprodotto

Guest201 con RUN45: lo snapshot Settings esiste, completo320x480/614400byte,
SHA256a23a1b9c533424bf9aa1b8940543d854bac537324b4337f810fa474ccb8716d9.
La sua view locale ha contenuto non nullo, bounds corretti e antenati visibili.
Durante la stessa chiusura IOSurfaceClientCreateMachPort esportaSID31 ma ritorna
port0/e00002c2: il framework originale chiamaIOServiceOpen(IOCoreSurfaceRoot,
task,SID), mentre il kernel ammetteva soltanto type0. Non confondere una porta
nulla con una snapshot vuota. L'assenza in un singolo render-tree non identifica
invece ancora il contestoSBAppWindow e non basta da sola come prova.

## Correzione kernel

- type0 conserva il normale client IOSurface; typeSID crea una capability Mach
  soltanto se il task esportatore possiede già le due mappe della superficie.
- Il port mantiene un riferimento reale al backing. La superficie resta valida
  dopo il rilascio del creatore; il riferimento viene rilasciato al free del port.
- L'import selector0 segue l'ABI originale0x548 e usa il task chiamante corrente,
  delegando al suo ordinario client IOSurface: il successivo release nativo trova
  così la mappa giusta. Cache hit restituisce indirizzi0+ID senza nuovi riferimenti.
- Registry owning massimo64 client, ambiguità per task rifiutata, overflow e
  richieste malformate rifiutati. Unlink e rilascio pin separati dal lock globale.
- La revisione ha trovato un rischio panic nel primo registry non-owning durante
  terminazione IOKit. Test RED poi pin reale, stop/clientClose/clientDied coperti.
- Se la creazione della porta Mach fallisce prima di pubblicare il client, un
  callback SOLO Leo e SOLO per i due client IOSurface chiude il client prima del
  normale rilascio MIG. Nessun riferimento MIG consumato dal callback; nessuna
  modifica di policy o trattamento diverso per altri client IOKit.

## Verifiche prima dell'avvio nativo

Due test surface-memory passati sul Mac, inclusi24 scenari estratti dal driver
reale con ASan/UBSan: autorità, recipient mapping, cache hit, pin dopo rilascio
creatore, errori init/attach/start/lock/map, overflow, richieste malformate,
registry pieno/ambiguo, policy failure, provider stop e morte mittente, fallimento
conversione Mach, foreign client ignorato, successo senza chiusura e64 iterazioni
concorrenti release/lookup. Tre punti RED conservati.63 test abort/scanout passati.
Revisione indipendente finale: P1 risolto, nessun altro difetto concreto trovato.

Kernel nativo compilato due volte:141 binding e474 relocation verificate.
mach_kernel SHA25666ac7aad5cdc59b6d87bc0bbb12db716965b31cc02d6c1814ea3a90e1c8d7c38.
MAGLDR60/60. zImage7648992byte,
SHA25646546788f4ae9101555f527ecb7b647edb46dc21ff500d42d69752300b190806.
Rootfs invariato SHA256617fc1dbb570b5d1f79869f101a40196b882bed40a8e066855cd57d215dbbfe2.

## Prossimo controllo e limiti

Guest203 nuova copia isolata avviata per verificare porta non nulla, import nel
compositor e fotogrammi della stessa chiusura. Questi risultati restano pendenti
in questo checkpoint: non dichiarare ancora animazione o freeze risolti.
La microSD fisica resta RUN44; la RUN45 completa locale è conservata. Nessuna
build diagnostica da distribuire: preparare la completa RUN46 solo dopo verifica.
Audio resta non funzionante e non attivato. Wi-Fi conserva il fix SDIO RUN45,
ma associazione WPA2/RF e traffico sul telefono richiedono nuova prova hardware.

Evidenze: private-reference/analysis/ios6-run46-surface-port-20261020/ e
private-reference/analysis/ios6-run45-scroll-20261019/frame-agent/RUN46-SURFACE-PORT-CONTRACT.md.


## Prova runtime completata guest205

La seconda copia nuova ha completato lockscreen/Home. Dopo apertura verificata
Impostazioni, native IOSurface export SID3 ha restituito port64523, errore0;
il compositor ha realmente importato SID3,320x480,row1280,map0x1949000.
Fra UIView.commit e cleanup della stessa chiusura ci sono21 presentazioni e20
campioni pixel distinti; i PNG06/12/18/24 mostrano Settings prima intera, poi
ridotta, infine circa200x300 sopra la Home. È la prova visiva che il bug di
esportazione impediva questo percorso dell'animazione nel guest precedente.
Non attribuire a questo risultato la risoluzione di tutti i freeze fisici.

Power nero/risveglio lockscreen e touch dopo sblocco osservati; Foto apre Albums
con libreria inizialmente vuota. Controllo screenshot in corso in questo punto.
Il primo guest203 dopo inattività è diventato nero con SwapEnd surface0; il caso
somiglia al197 precedente e non prova da solo una regressione della porta.
Guest205 è stato atteso fino alla UI pronta prima dei gesti. Tutte le sessioni
sono preservate, nessuna modifica RAM funzionale o rootfs usata per il successo.

Consegna completa locale: `Build e consegne/HD2 - RUN46 - ANIMAZIONI E WIFI`.
La microSD resta RUN44. Nessun upload. Audio escluso; Wi-Fi fisico da provare.


## Screenshot: confronto di regressione

Verifica finale: comando nativo raggiunto, ma screenshot non comparso in Foto
nelle due sessioni205/RUN46 e201/RUN45. Entrambe mostrano callback nil/nil e
Albums vuota; non è prova del salvataggio e non dimostra una regressione RUN46.
Conservato il rootfs byte-identico a RUN44 provato dall'utente sul telefono.
La prova hardware deve riconfermare screenshot→Foto. Evidenze e limiti in
SCREENSHOT-COMPARISON.md; nessuna immagine finta inserita nella libreria.

Archivio completo verificato con CRC di tutte le entry e SHA256 dei quattro
file di boot. Audio/Wi-Fi fisico/stutter complessivo restano aperti. La consegna
è una correzione funzionale IOSurface, non una sonda diagnostica.
