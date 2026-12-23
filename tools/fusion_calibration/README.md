# Banco Fusioclone

## Replay con loopdry.wav

Da PowerShell, dopo la build Release, con i WAV in `references`:

```powershell
build/calenv/Scripts/python tools/fusion_calibration/replay.py
build/calenv/Scripts/python tools/fusion_calibration/replay.py --report
```

Il primo comando rigenera `build/fusion/replay` (132 secondi a 44,1 kHz). Il secondo usa le misure salvate. `input`, `initial`, `fit`, `adaptive` e `reference` sono WAV float allineati: usare solo le finestre in `windows.csv`, perché mancano 4,271 secondi di dry per ciclo. Le colonne per banda sono residui di livello assoluto. `automation.json` usa secondi video. La variante `adaptive` aggiunge gli eventi ipotetici di `inferred.json`. `Drive Makeup (dB)` è accessibile via automazione host, da −6 a +6, default zero. Nessun nuovo controllo sul pannello. Non caricare preset modello 3 nelle vecchie build. La copia locale `build/fusion/demo/original.vst3` consente di ripetere il confronto con la build precedente.

PowerShell dalla radice. Python 3.15.2, `ffmpeg` e `ffprobe` nel PATH, build Release presente in `build/*artefacts/Release/VST3`. Servono `references/videoreference.mp4` e `references/SSL Fusion front.jpg`. Sessione corrente creata con `--system-site-packages`; per un ambiente nuovo:

```powershell
python -m venv build/calenv
build/calenv/Scripts/python -m pip install -r tools/fusion_calibration/requirements.txt
```

```powershell
build/calenv/Scripts/python tools/fusion_calibration/run.py
build/calenv/Scripts/python tools/fusion_calibration/run.py --audio
build/calenv/Scripts/python tools/fusion_calibration/run.py --report
$id = (Import-Csv build/fusion/demo/pairs.csv | Select-Object -First 1).id
build/calenv/Scripts/python tools/fusion_calibration/run.py --pair $id
```

Output locale `build/fusion/demo`. Ripresa automatica per fase, per campione visivo e per coppia. Usare `--run nuovo_nome` per ricalcolare dopo modifiche a codice, fotografia o input. La modalità `--pair` riesegue solo l'evento indicato e aggiorna il rapporto. `--report` usa dati salvati. Test aggiuntivi: `ctest --test-dir build -C Release` e `build/calenv/Scripts/python tests/VstAudio.py`.

## Interpretazione

Con `references/soundReference.wav` (PCM16 stereo 48 kHz) lo stesso comando esegue anche `drive.py` e `check48.py`. Risultati in `build/fusion/demo/drive48/`. Per ripetere una posa usare `build/calenv/Scripts/python tools/fusion_calibration/run.py --pair V` (anche `inizio`, `quarto`). Eseguire prima la sessione completa. `--report` ricostruisce le tabelle; le interpretazioni testuali sono specifiche della demo. `*_fit.wav` è l'ottimo numerico della griglia, `*_output.wav` è la prova con solo offset stimato sulle altre due pose.

`spread` riporta il minimo e massimo ottico di almeno due letture su un massimo di cinque immagini, con escursione ≤18°. Non comprende l'errore sistematico del centro o della prospettiva. Si scartano le sezioni con possibile mano, mantenendo le altre. `changes` e `zone` confrontano ogni zona con il suo ultimo fotogramma visibile. `parameter` confronta invece direttamente A e B (>18°). Gli intervalli adiacenti per l'audio sono quelli che superano il requisito temporale di 1,7 s; possono esserci stati intermedi. Le colonne vuote di `calibration.csv` indicano risultati indeterminati.

- Sessione specifica per stream con origine zero, stereo 44100 Hz. `session.json` registra metadati, dipendenze, Git e SHA256. Estrazione float senza resampling; campione i a i/44100 s. PyAV usa PTS reali. Scansione a 2 Hz: gesti rapidi possono sfuggire. SIFT e omografia sulla foto frontale; regioni centrali, differenze di luminanza e filtro colore pelle euristico. Le immagini `.npz` sono intermedi di tracking. I provini PNG hanno il tempo in secondi. `interpretations.json` indicizzato per SHA256 del pannello decodificato. Lettura sperimentale di linee radiali chiare, gradi orari da ore 12; `?` indica valore ignoto. LF1/HF2 inferiori, LF2/HF1 superiori. Nessuna conversione angolo-parametro. Annotare una copia di `timeline.csv` dopo verifica visiva.
- `loops.csv`: ricerca fino a 22 s, ogni 2 s, correlazione normalizzata su forma d'onda stereo decimata di 8 e affinamento a campione intero. `cycle_min` verifica l'intero ritardo. `envelope.json`: autocorrelazione del log dell'energia delle differenze a 10 ms. `period_check.csv`: verifica indipendente su ritardi prefissati. Nessun ricampionamento per compensare deriva.
- `pairs.csv` rimanda agli stati in timeline. Miglior evento di 1 s fra intervalli adiacenti entro 45 s, margine 350 ms, correlazione >0,92 su entrambi, A sopra −45 dBFS RMS e picchi sotto 1. Selezione esplorativa che favorisce variazioni piccole. I WAV sono estratti PCM float del filmato; `matched` compensa solo RMS in uscita.
- Welch Hann 4096, overlap 50%, senza smoothing aggiuntivo; bande Hz 30/100/300/1000/3000/6000/10000/16000/20000. Prefisso LR: potenza media; M=(L+R)/2, S=(L−R)/2. Bande sotto −90 dBFS omesse. Picco campionato, RMS dBFS, crest dB, `rho` correlazione non centrata, LUFS integrati pyloudnorm su 1 s, indicativi. Nessuna misura true peak. `synthetic.json` controlla segni, ritardo e Side. `stimuli.json` riguarda esclusivamente il VST: sweep log, seno a tre livelli, multitone, burst e M/S. THD armoniche 2–10 riferite alla fondamentale su 1 s coerente. `plugin_parameters.csv` associa ID JUCE per ordine di dichiarazione; i numeri ID interni Steinberg e gli eventuali parametri nascosti non sono esposti. `qa.json` riporta errori assoluti lineari.
