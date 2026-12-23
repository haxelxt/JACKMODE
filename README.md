# MonoSpace · JACKMODE

Prototipo nativo Windows 11 x64 per ascoltare una sorgente stereo da un solo lato. La versione 0.3 aggiunge **4 · Stanza** per audio dal vivo, demo e WAV. L'eseguibile funziona offline da solo, senza installare librerie, programmi audio o driver.

## Confronto tra Reference Mono e Stanza

Stanza simula le prime riflessioni di due diffusori in una stanza. Il suono diretto e le riflessioni escono dall'unico lato scelto. L'impressione che il suono provenga da fuori della testa è da verificare.

1. Avvia la riproduzione a volume basso seguendo le istruzioni qui sotto. Scegli un passaggio breve con una voce in primo piano e poco riverbero.
2. Ripeti lo stesso passaggio con **1 · Reference Mono** e **4 · Stanza** a volume percepito simile. Puoi cambiare modalità durante l'ascolto. Dal vivo il pareggio RMS è disattivato. Per regolare il volume di MonoSpace premi prima **Ferma**.
3. Se possibile fai cambiare modalità a un'altra persona senza conoscere l'ordine. Dopo ogni ascolto indica dove sembra trovarsi la voce (all'orecchio, dentro la testa o fuori dalla testa) e a quale distanza. Annota a parte eventuali cambiamenti di timbro, eco o volume. Se senti solo più eco e la voce resta all'orecchio, l'esito per la percezione di spazio resta negativo.

## Spotify e altre app in modalità dal vivo

Servono due uscite distinte. La prima è un'uscita stereo a 44,1 o 48 kHz **fisicamente silenziosa**, ad esempio un monitor senza altoparlanti con la presa cuffie libera. La seconda è la cuffia predefinita di Windows. Se la prima uscita produce suono, non attivare questa modalità perché sentiresti anche l'originale. Non mettere Spotify in muto nel mixer.

1. Apri **out\\MonoSpace.exe**. Nella finestra **Audio dal vivo e WAV** controlla che in alto appaiano le cuffie. Su questo PC sono le PRO X 2 LIGHTSPEED. Se hai attivato Audio mono nelle impostazioni di accessibilità di Windows, disattivalo per conservare i due canali e il silenzio sul lato escluso. Inizia a volume basso.
2. Riproduci un brano su questo PC. Premi **Apri mixer Windows**, espandi Spotify in App e cambia il **dispositivo di output della sola app** in LC34G55T (NVIDIA High Definition Audio). Lascia le cuffie come uscita di sistema. Se necessario, riavvia Spotify. Per il lettore web va scelta l'app del browser, con effetto anche sulle altre schede.
3. Lascia il monitor come sorgente nel menu di MonoSpace. Scegli l'orecchio e la modalità, premi **Attiva elaborazione** e conferma solo se dal monitor non esce audio. La musica può essere silenziosa prima dell'attivazione.
4. **Elaborazione attiva** indica che il motore sta inviando campioni non silenziosi. **In attesa di audio** indica che non arriva segnale utile. Controlla che il brano sia in riproduzione, l'uscita nel mixer e la sorgente. Contenuti protetti o percorsi esclusivi possono non essere disponibili. L'app non aggira le protezioni.
5. Per tornare alla situazione precedente premi **Ferma** e rimetti l'uscita di Spotify su **Predefinito** o sul dispositivo usato in precedenza. Windows conserva la scelta per app anche dopo la chiusura di MonoSpace. Se il monitor si scollega, Windows può riprodurre nuovamente l'originale. Controlla il mixer e premi **Aggiorna** a riproduzione ferma.

La modalità elabora in memoria tutto il mix dell'uscita scelta, comprese eventuali altre app assegnate alla stessa uscita. Non scrive audio su disco. La latenza può risultare percepibile. Non esiste ancora un driver virtuale per l'uso con una sola uscita. [Guida Microsoft al mixer](https://support.microsoft.com/en-us/windows/hardware/audio/fix-app-audio-not-working-while-system-sounds-work-in-windows).

## Prima prova

1. Controlla in Windows che l'uscita multimediale predefinita siano le cuffie desiderate. Parti a volume basso. Le impostazioni mono di Windows, i miglioramenti audio o il dispositivo possono rimiscelare il segnale dopo MonoSpace.
2. Avvia **MonoSpace.exe** con un doppio clic. La finestra parte con l'orecchio sinistro, Reference Mono e volume al 25%. Premi **Riproduci prova** per la demo locale.
3. La demo ripete per tre volte una sequenza di nove secondi complessivi. Ogni terna presenta lo stesso suono a sinistra, al centro e a destra nel mix di ingresso. Tutti gli eventi sono inviati al solo canale scelto. L'ordine è noto, quindi questa prova non misura la localizzazione.
4. Cambia modalità durante la riproduzione. **Reference Mono** miscela i canali con protezione dalle cancellazioni. **Spectral Encoding** attenua una banda attorno a 3,2 kHz sul lato opposto. **Head Shadow** ne attenua soprattutto le alte frequenze. **Stanza** aggiunge riflessioni anche ai suoni centrali. Prova anche **Pareggia RMS** prima di avviare. Può rallentare la preparazione e non garantisce la stessa sonorità percepita.
5. Con **Apri WAV** scegli un brano locale. Usa **Ferma** per cambiare file, orecchio o volume. Con Tab e frecce puoi muoverti fra i comandi. Chiudendo la finestra termini il programma. Nessuna impostazione di sistema viene modificata.

Il limitatore digitale non garantisce un livello acustico sicuro. La percezione spaziale è sperimentale. MonoSpace non è un dispositivo medico e non ricostruisce l'udito binaurale. L'app non usa il microfono e non salva il contenuto ascoltato. Soltanto i comandi espliciti di esportazione scrivono WAV.

## Uso da PowerShell

Dalla cartella dell'eseguibile, per creare un esempio stereo o elaborare un WAV senza riprodurlo, usa questi comandi.

```powershell
.\MonoSpace.exe example esempio.wav
.\MonoSpace.exe render esempio.wav riferimento.wav --ear left --mode reference --match
.\MonoSpace.exe render esempio.wav spettro.wav --ear left --mode spectral --match
.\MonoSpace.exe render esempio.wav ombra.wav --ear left --mode shadow --match
.\MonoSpace.exe render esempio.wav stanza.wav --ear left --mode room --match
```

Per riprodurre da terminale, i tasti da 1 a 4 cambiano algoritmo. Esc ferma l'ascolto. Il volume iniziale da riga di comando è 0,5 e si può ridurre con --volume. Il comando check invia solo silenzio per 250 ms a ciascuna frequenza di campionamento.

```powershell
.\MonoSpace.exe --help
.\MonoSpace.exe check-live
.\MonoSpace.exe check
.\MonoSpace.exe demo --ear left --volume 0.25
.\MonoSpace.exe play esempio.wav --mode spectral --intensity 0.8 --ear right --volume 0.25
```

Sono supportati WAV RIFF mono o stereo PCM 16, 24 e 32 bit oppure IEEE float32, a 44,1 o 48 kHz. Un file mono viene duplicato in ingresso. Il limite è 33.554.432 frame in memoria, circa 11 minuti e 39 secondi a 48 kHz. L'esportazione produce WAV stereo PCM16 e rifiuta nomi già esistenti. Non usare il file stereo creato da **example** come uscita monaurale, contiene entrambi i canali di prova.

## Compilazione facoltativa su Windows 11 x64

Solo per chi modifica i sorgenti servono Visual Studio 2022 o Build Tools con C++ x64, Windows SDK e CMake 3.21 o successivo. Nella cartella di lavoro attuale è presente CMake portabile sotto .tools. Non serve il WDK. Esegui dalla radice del progetto.

```powershell
.\scripts\build.cmd
```

In alternativa puoi eseguire i singoli comandi seguenti.

```powershell
$local = ".\.tools\cmake-3.31.6-windows-x86_64\bin"
if (Test-Path $local) { $env:Path = "$(Resolve-Path $local);$env:Path" }
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DBUILD_TESTING=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
.\build\Release\mono_bench.exe
cmake --install build --config Release --prefix .\out
```

L'ultimo comando copia l'eseguibile in **out** senza installazione nel sistema. Per rimuovere la copia portabile basta eliminare l'eseguibile. Se Git segnala un proprietario diverso per la cartella creata dalla sandbox, per questa copia verificata puoi usare `git -c safe.directory=E:/anity/JACKMODE status` senza modificare la configurazione globale.

## Documentazione tecnica

[Ricerca e fonti](docs/RESEARCH.md) · [Architettura](docs/ARCHITECTURE.md) · [Motore DSP](docs/DSP_DESIGN.md) · [Test e risultati](docs/TEST_PLAN.md) · [Roadmap](docs/ROADMAP.md) · [Licenze](docs/THIRD_PARTY_LICENSES.md)
