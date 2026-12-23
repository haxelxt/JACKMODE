# MonoSpace · JACKMODE

MonoSpace è un prototipo per Windows 11 x64. Combina i due canali di una sorgente stereo e invia il mix all'orecchio scelto. Hybrid Stereo mantiene anche il canale originale sull’altro lato. Puoi confrontare sette modalità con una demo, un WAV o il mix di una seconda uscita audio. L'eseguibile funziona offline senza driver aggiuntivi o programmi audio esterni.

## Prima prova

1. Scegli le cuffie come uscita multimediale predefinita di Windows. Inizia a volume basso. Audio mono di Windows, miglioramenti audio e dispositivi esterni possono rimiscelare il segnale.
2. Avvia **MonoSpace.exe**. La finestra parte con l'orecchio sinistro, Reference Mono e volume al 25%. Scegli l'orecchio con cui ascolti e premi **Riproduci prova**.
3. Nei nove secondi della demo sentirai tre sequenze con lo stesso suono a sinistra, al centro e a destra nel mix originale. Le modalità da 1 a 6 inviano ogni evento al solo lato scelto. L'ordine noto permette di confrontare i timbri. Per misurare la capacità di riconoscere il lato d'origine servirebbe una prova alla cieca.
4. Cambia modalità e volume durante l'ascolto. Usa Tab e le frecce per spostarti tra i comandi. Premi **Ferma** per cambiare orecchio o scegliere un file con **Apri WAV**.
5. Per confrontare demo o WAV puoi selezionare **Pareggia RMS** prima dell'avvio. MonoSpace analizza l'intera traccia e attenua le modalità con più energia. La preparazione può richiedere tempo e la sonorità percepita può comunque variare. Dal vivo il pareggio è disattivato.

| Tasto | Modalità | Effetto sul mix |
|---|---|---|
| 1 | Reference Mono | Media dei due canali con protezione dalle cancellazioni in controfase. |
| 2 | Spectral Encoding | Attenua la banda attorno a 3200 Hz sul lato opposto quando quel lato prevale nella banda. |
| 3 | Head Shadow | Attenua soprattutto le alte frequenze sul lato opposto in base alla prevalenza sopra circa 1800 Hz. |
| 4 | Stanza | Aggiunge prime riflessioni da due diffusori virtuali, anche per i suoni centrali. |
| 5 | Static | Applica sempre al lato opposto un EQ peaking a 3200 Hz, −10 dB, Q 1,15 a intensità piena. Può cambiare anche il timbro dei suoni centrali. |
| 6 | CROS | Porta il suono del lato opposto all’orecchio scelto e gli dà più peso quando prevale nel mix. |
| 7 | Hybrid Stereo | Invia il mix CROS all’orecchio scelto e il solo canale originale all’altro. |

### Hybrid Stereo

In **Controlli** scegli l’**Orecchio del mix**, seleziona **7 · Hybrid Stereo** e premi **Riproduci prova**. Con **Sinistro** il mix CROS va a sinistra. A destra il primo evento di ogni terna è muto, il secondo contiene la parte destra del suono centrale e il terzo contiene il suono destro. Con **Destro** il canale diretto è a sinistra e rimane muto sul terzo evento.

Apri **Hybrid** (Alt+H) per regolare i due segnali anche durante l’ascolto. La scheda indica il lato di ciascuna uscita. Se cambi orecchio a riproduzione ferma, i valori seguono il mix e il canale diretto. Aprire la scheda lascia invariata la modalità. Puoi premere **Usa Hybrid Stereo** per selezionarla.

- **Volume del mix** e **Volume diretto** partono dal 100% e dal 50% del volume generale. Ciascun controllo va da 0% (muto) a 100% in passi del 5%. Per dare più peso al diretto puoi abbassare il mix. Il volume generale agisce su entrambi.
- **Riduzione acuti** regola separatamente la percentuale di segnale filtrato per ciascun lato. A 0% l’EQ è neutra, a 100% si ascolta il solo segnale passa-basso a 1,8 kHz.
- **Ripristina** riporta i quattro valori alle impostazioni iniziali. Le regolazioni restano in memoria fino alla chiusura del programma e non modificano le altre modalità.
- Entrambe le uscite hanno filtro DC e limitatore di picco. **Pareggia RMS** considera l’energia dei due canali all’avvio e può solo attenuare. Per ricalcolarlo dopo una modifica, ferma e riavvia la prova.

### Confronto tra modalità

Per provare **CROS**, seleziona l’orecchio di ascolto e premi **Riproduci prova**. Con **Sinistro** il terzo suono di ogni terna arriva dal canale destro e risulta più forte. Con **Destro** è il primo. Passa a **Reference Mono** per confrontare i tre suoni a volume invariato e senza pareggio RMS.

Il mix CROS parte da 50/50. Quando il lato opposto prevale, il suo peso sale gradualmente fino al 75% e quello del lato di ascolto scende fino al 25%. Un suono presente solo sul lato opposto guadagna circa 3,5 dB rispetto a Reference Mono a intensità piena. Anche il rumore può diventare più evidente. Con un ingresso mono duplicato le due modalità coincidono.

La modalità riprende il principio di [trasferimento del suono di un sistema CROS](https://www.cuh.nhs.uk/clinics/single-sided-deafness-ssd/) usando i canali stereo della sorgente. Il bilanciamento è sperimentale. Il programma non rileva i suoni dell’ambiente e non produce vibrazioni per conduzione ossea.

Per confrontare **Reference Mono** e **Stanza**, ripeti un breve passaggio di voce con poco riverbero a volume percepito simile. Se possibile fai scegliere l'ordine a un'altra persona senza conoscerlo. Annota dove sembra trovarsi la voce e a quale distanza. Registra separatamente cambiamenti di timbro, eco e volume.

Il limitatore digitale non garantisce un livello acustico sicuro. La percezione spaziale e il riconoscimento del lato d'origine restano da verificare. MonoSpace non è un dispositivo medico e non ricostruisce l'udito binaurale. Le cancellazioni parziali restano possibili.

## Stato, debug e registro eventi

L’uscita, lo stato della sessione e il pulsante **Ferma** rimangono visibili mentre cambi scheda. Puoi usare Alt+C per **Controlli**, Alt+T per **Stato**, Alt+B per **Debug** e Alt+L per **Log**.

- **Stato** mostra la sorgente, l’uscita, l’orecchio, la modalità, il volume, il pareggio RMS e le protezioni del motore. A riproduzione ferma mostra le impostazioni selezionate. Durante l’ascolto mostra i valori ricevuti dal motore, che può applicarli con una breve transizione. In attesa di audio il flusso dal vivo è aperto, ma non è stato rilevato segnale recente in uscita.
- **Debug** si aggiorna ogni 200 ms e conserva le ultime misure fino al successivo avvio. Mostra il formato del flusso WASAPI, la capacità del buffer, la priorità audio MMCSS e gli eventi in cui il buffer di uscita era vuoto. La durata del buffer non rappresenta la latenza totale. Il conteggio dei frame inviati comprende anche il silenzio. Gli indicatori DSP mostrano la correlazione stereo da −1 a +1, la prevalenza del lato opposto e l’intervento della protezione anticancellazione nell’ultimo blocco.
- **Log** conserva in memoria gli ultimi 200 eventi con orario, compresi cambi di modalità, avvii, arresti ed errori. **Copia tutto** trasferisce il testo negli appunti di Windows. Prima di condividerlo verifica i nomi dei file e dei dispositivi. **Svuota** cancella il registro nell’app. Alla chiusura il registro viene perso.

## Spotify e altre app in modalità dal vivo

Servono due uscite distinte. Lascia le cuffie come uscita predefinita. Per la sorgente scegli un'uscita stereo a 44,1 o 48 kHz **fisicamente silenziosa**, ad esempio un monitor senza altoparlanti con la presa cuffie libera. Se la sorgente produce suono, sentirai anche l'originale. In quel caso evita di attivare l'elaborazione.

1. Apri **MonoSpace.exe** e verifica le cuffie indicate in alto. Disattiva Audio mono di Windows per conservare i due canali d'ingresso. Inizia a volume basso.
2. Avvia un brano. Premi **Apri mixer Windows**, espandi Spotify nella sezione App e assegna alla sola app l'uscita silenziosa. Lascia attivo il volume di Spotify. Se necessario, riavvia l'app. Per il lettore web seleziona il browser, tenendo conto che la scelta coinvolge anche le altre schede.
3. In MonoSpace seleziona la stessa sorgente, l'orecchio e la modalità. Premi **Attiva elaborazione** e conferma solo se la sorgente è fisicamente silenziosa. Puoi regolare il volume mentre ascolti.
4. **Elaborazione attiva** indica che il motore ha prodotto campioni non silenziosi. Se leggi **In attesa di audio**, controlla il brano, il mixer e la sorgente. Contenuti protetti e percorsi esclusivi possono essere indisponibili.
5. Quando hai finito premi **Ferma** e ripristina nel mixer l'uscita precedente dell'app. Windows conserva la scelta anche dopo la chiusura di MonoSpace. Se la sorgente si scollega, Windows può riprodurre nuovamente l'originale. Controlla il mixer e premi **Aggiorna** a riproduzione ferma.

MonoSpace elabora in memoria tutto il mix dell'uscita scelta, comprese le altre app assegnate alla stessa uscita. Non usa il microfono e non registra l'ascolto. La latenza può risultare percepibile. Le brevi dissolvenze in caso di interruzione non recuperano i campioni persi. [Guida Microsoft al mixer](https://support.microsoft.com/en-us/windows/hardware/audio/fix-app-audio-not-working-while-system-sounds-work-in-windows).

## Uso da PowerShell

Dalla cartella dell'eseguibile puoi creare una sorgente stereo di esempio e produrre WAV senza riprodurli.

```powershell
.\MonoSpace.exe example esempio.wav
.\MonoSpace.exe render esempio.wav riferimento.wav --ear left --mode reference --match
.\MonoSpace.exe render esempio.wav spettro.wav --ear left --mode spectral --match
.\MonoSpace.exe render esempio.wav ombra.wav --ear left --mode shadow --match
.\MonoSpace.exe render esempio.wav stanza.wav --ear left --mode room --match
.\MonoSpace.exe render esempio.wav static.wav --ear left --mode static --match
.\MonoSpace.exe render esempio.wav cros.wav --ear left --mode cros --volume 0.25
.\MonoSpace.exe render esempio.wav hybrid.wav --ear left --mode hybrid --volume 0.25 --mix-level 1 --direct-level 0.5 --mix-cut 0 --direct-cut 0
```

Durante `demo` e `play` i tasti da **1** a **7** cambiano modalità, **+** e **−** regolano il volume di cinque punti percentuali ed **Esc** ferma l'ascolto. Il volume iniziale da terminale è 0,5. Con `--mode cros` e `--mode hybrid`, `--intensity 0` mantiene il mix 50/50 e `1` consente di arrivare al 75% sul lato opposto. Il canale diretto di Hybrid resta indipendente dall’intensità. Con `--mode static`, `--intensity 0` lascia il canale opposto originale, `1` applica l'intero filtro e i valori intermedi miscelano i due segnali. Il comando `check` invia silenzio per 250 ms a ciascuna frequenza supportata. `check-live` verifica l'apertura dei dispositivi senza avviare i flussi.

```powershell
.\MonoSpace.exe --help
.\MonoSpace.exe check-live
.\MonoSpace.exe check
.\MonoSpace.exe demo --ear left --volume 0.25
.\MonoSpace.exe play esempio.wav --mode static --intensity 0.8 --ear right --volume 0.25
```

Sono supportati WAV RIFF mono o stereo PCM 16, 24 e 32 bit oppure IEEE float32, a 44,1 o 48 kHz. Un file mono viene duplicato in ingresso. Il limite è 33.554.432 frame in memoria, circa 11 minuti e 39 secondi a 48 kHz. L'esportazione produce WAV stereo PCM16 e rifiuta nomi già esistenti. Il file di prova creato da `example` contiene entrambi i canali.

## Preset facoltativo per Equalizer APO

```powershell
.\MonoSpace.exe export-apo sinistro.txt --ear left
.\MonoSpace.exe export-apo destro.txt --ear right
```

Indica con `--ear` l'orecchio attivo. Il comando crea un nuovo file di testo e rifiuta di sovrascrivere file esistenti. Non cerca né modifica la configurazione di Equalizer APO o di Windows. Non serve installare Equalizer APO per usare MonoSpace o esportare il file.

Il preset contiene solo l'EQ di Static a intensità piena sul lato opposto e la media stereo 50/50 sul canale attivo, con l'altro canale a zero. Restano esclusi la protezione dalla controfase, il filtro DC, il margine di livello, il volume, il pareggio RMS, le dissolvenze e il limitatore. Il livello può differire da quello dell'app e due segnali possono cancellarsi.

## Compilazione su Windows 11 x64

Servono Visual Studio 2022 o Build Tools con C++ x64, Windows SDK e CMake 3.21 o successivo. Chiudi la copia portabile se è in esecuzione. Dalla radice del progetto esegui

```powershell
.\scripts\build.cmd
```

Lo script compila in Release, esegue CTest e copia l'eseguibile nella cartella `out` del progetto senza installarlo nel sistema. Per misurare il solo motore DSP puoi eseguire `mono_bench.exe` dalla cartella Release della build.

## Documentazione tecnica

[Ricerca e fonti](docs/RESEARCH.md) · [Architettura](docs/ARCHITECTURE.md) · [Motore DSP](docs/DSP_DESIGN.md) · [Test e risultati](docs/TEST_PLAN.md) · [Roadmap](docs/ROADMAP.md) · [Licenze](docs/THIRD_PARTY_LICENSES.md)
