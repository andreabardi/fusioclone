# Specifica di Progetto: Clone Software VST di SSL Fusion

**Versione:** 2.0  
**Target:** Plugin VST3 / AU (C++ / JUCE)  
**Riferimento Hardware:** Solid State Logic Fusion (2U SuperAnalogue™ Stereo Audio Processor)  
**Documentazione di base:** SSL Fusion User Guide (v1.4.0, Appendici A–F), specifiche elettriche pubblicate, SSL Music Production Tools (June 2023), note di utilizzo da studio e riferimenti ufficiali SSL (`solidstatelogic.com/products/fusion`)  

---

## 1. Obiettivo e Filosofia di Modellazione

Questo documento definisce i requisiti funzionali, elettrici, architetturali e UI/UX per sviluppare un clone software fedele di **SSL Fusion**.

### 1.1 Nota metodologica su BOM, schemi e chip interni
* **Schemi e BOM non pubblici:** SSL non pubblica gli schemi elettrici completi né una Bill of Materials (BOM) certificata per Fusion.
* **Approccio corretto per il DSP:** La modellazione si basa sulle **funzioni di trasferimento documentate**, sulle **prestazioni elettriche di targa** (Appendice B del manuale v1.4.0), sui **diagrammi a blocchi** (Appendice C) e su **ipotesi architetturali coerenti con l'ecosistema SSL**, da calibrare tramite misure reali (sweep, THD, IMD, risposta di fase, *null test*).

### 1.2 Contesto storico, produttivo e di ecosistema
* **Ricerca e sviluppo:** progetto nato da circa due anni di ricerca SSL su ascolto soggettivo e misure oggettive ("The Analogue Hit List" dei 6 circuiti di colore), validato anche su prototipi con ingegneri esterni.
* **Produzione e QA:** primo prodotto SSL assemblato in Cina dopo l'acquisizione da parte di Audiotonix (2018), con controlli qualitativi e test monitorati da Oxford.
* **Relazione con l'ecosistema SSL (riferimento da catalogo 2023):**
  * **Violet EQ → UV EQ (Serie 500):** evoluzione del shelving minimo-fase di Fusion con aggiunta di bande parametriche medie e *Focus*.
  * **Stereo LMC → LMC+ (Serie 500):** versione estesa del Listen Mic Compressor storico SSL 4000E.
  * **Integrazione ibrida:** nel VST, l'insert hardware è sostituito da un *routing* interno/sidechain o da gestione DAW (senza emulazione di I/O fisico XLR/IEC).

---

## 2. Specifiche Elettriche e di Misura (Appendice B + Studio)

Condizioni di riferimento dell'Appendice B: sorgente 500 Ω, carico 100 kΩ, 1 kHz, 0 dBu nominali, trim al centro, clipping definito a 1% THD.

| Parametro | Valore di riferimento (Hardware) | Condizioni / Note | Implicazione per il modello VST |
| :--- | :--- | :--- | :--- |
| **Architettura** | SuperAnalogue™ (solid-state) | Zero valvole | Headroom elevato, linearità a riposo |
| **Impedenza In / Out** | 10 kΩ / 75 Ω | Bilanciato XLR | Riferimento per eventuali modelli di carico opzionali |
| **Max Input / Output Level** | 27,25 dBu (~27,25–27,5 dBu) | 1% THD | Soglia di riferimento per i LED di Overload (+27 dBu) |
| **Risposta in frequenza** | 20 Hz – 20 kHz (±0,05 dB) | Tutti gli stadi off | Bypass / stadi spenti trasparenti |
| **Estremi -3 dB** | < 5 Hz (LF) / > 180 kHz (HF) | Tutti gli stadi off | Evitare tagli artificiali in banda audio in *Eco* |
| **THD+N (stadi off)** | < 0,005% (0,0025% tipico) | +20 dBu, 1 kHz (22 Hz–22 kHz) | Rumore/distorsione trascurabili a riposo |
| **THD+N (Bypass)** | 0,0005% tipico | +20 dBu, 1 kHz | Riferimento per *Red Bypass* |
| **THD+N (Vintage Drive)** | Off: < 0,2% · Green: 0,2–0,5% · Orange: 0,5–2% · Red: > 2% | Valori tipici | Soglie di calibrazione del LED tri-colore *Drive* |
| **CMRR** | > 78 dB (85–88 dB tipico) | 20 Hz – 1 kHz | Somme/differenze M/S ad alta precisione |
| **Noise (AES17, 22 Hz–20 kHz)** | Off: < -86 dBu (-91 tip.) · Bypass: -94 dBu · Drive mid: -75 dBu | Con *Vintage Drive* attivo a metà | Riferimento per opzione disattivabile `Analog Noise` |
| **Crosstalk (AES17)** | < -110 dB (-115 tip. @ 1 kHz; -110 @ 20 Hz) | +24 dBu su un canale | Isolamento L/R quasi ideale |
| **Stereo Matching** | < 0,01 dB (off/bypass) · < 0,25 dB (Vintage Drive) | L/R | Tolleranza stretta per somme/differenze M/S |
| **Calibrazione nominale** | -18 dBu = 0 dBFS @ 1 kHz (detent) | Riferimento studio | Default del `refLevelDb` interno (configurabile) |
| **Scala Master Meter** | -21 dBu a +24 dBu | Peak-hold 3 s | Mappatura LED/UI coerente con l'hardware |

### 2.1 Convenzioni di livello, gain staging e protezione numerica
* **Formula di conversione:** `dBu = dBFS + refLevelDb` (default `-18 dBFS = 0 dBu`, configurabile es. -12 / -15 / -18 / -20 dBFS).
* **Protezione numerica:** abilitare FTZ/DAZ e *DC-blocking* leggero (es. post-saturazione e su *Transformer*).

---

## 3. Signal Flow, Insert Loop e Varianti di Routing

### 3.1 Catena ufficiale (Appendice C / Manuale v1.4.0)
L'Appendice C chiarisce l'ordine reale dei blocchi rispetto alle prime bozze:

```text
Input Trim (±12 dB) + O/L LED (+27 dBu)
   → HPF (OFF, 30, 40, 50 Hz · 18 dB/oct)
   → Vintage Drive (Drive 1–11, Density MIN–MAX, IN)
   → [Insert / Pre-EQ Switch]
   → Violet EQ (Low 30/50/70/90 Hz, High 8/12/16/20 kHz, ±9 dB, IN)
   → HF Compressor / Stereo LMC (Threshold ±10 dB, X-Over 3–20 kHz / Wet-Dry, IN)
   → [M/S Insert Point - pre/post Stereo Image secondo modalità]
   → Stereo Image (Space ±12 dB @ 180 Hz Side, Width ±6 dB, IN)
   → Transformer (600 Ω 1:1, IN)
   → Output Trim (±12 dB)
   → [Master Bypass: Red = true bypass / White = post Input Trim]
   → Master Meter (-21 to +24 dBu, 3 s peak-hold; input in Bypass)
```

### 3.2 Matrice delle varianti di Insert (Manuale v1.4.0, pag. 4 e 14)
1. **Standard (Stereo Insert, tasto bianco/attivo):** post *HF Comp/LMC*, pre *Stereo Image*.
2. **Standard + Pre-EQ:** sposta l'Insert **prima** del *Violet EQ*.
3. **M/S Mode (pressione prolungata 2 s su `INSERT`, LED blu):** `L/Send = Mid`, `R/Return = Side`; di default **post** *Stereo Image*.
4. **M/S Mode + Pre-EQ (tasto `PRE EQ` attivo in M/S):** sposta l'Insert M/S **prima** dello *Stereo Image*.

### 3.3 Requisiti DSP per il VST
* **Grafo a slot commutabili** con **PDC (Plugin Delay Compensation) centralizzata**.
* **Modalità `Eco` (Zero-Latency):** target `0` campioni (oversampling disattivato o minimo/zero-latency).
* **Modalità `HQ` (Mastering):** oversampling fisso con latenza dichiarata in `prepare()` / `getLatencySamples()`, evitando cambi di latenza dinamici durante l'automazione.
* **Crossfade anti-click:** 5–20 ms su cambi di step (*HPF*, *Violet EQ*) e commutazioni di bypass/insert.
* **Insert software nel plugin:** esporre `Insert Slot` come *bypass/routing* interno (più eventuale opzione *Internal Sidechain/Loopback* opzionale o *M/S Split* per catena DAW), mantenendo esplicita la nota di discrepanza rispetto al *path* fisico XLR.

---

## 4. Specifiche Dettagliate per Stadio

### 4.1 Input / Output Trim, Bypass e Metering
* **Trim:** `±12 dB` con *detent* a `0 dB`.
* **O/L:** LED L/R rossi sopra `+27 dBu` in ingresso.
* **Master Bypass:**
  * **Red Mode (standard):** bypass completo.
  * **White Mode (hold 2 s):** bypass con **Input Trim** attivo.
* **Metering:** scala `-21` / `+24 dBu`, *peak-hold* `3 s`; commuta automaticamente sull'ingresso quando *Bypass* è attivo.

### 4.2 High-Pass Filter (HPF)
* **Topologia:** 3° ordine (`18 dB/oct`), step `OFF`, `30 Hz`, `40 Hz`, `50 Hz`.
* **DSP:** cascata IIR/SVF (2° + 1° ordine) con *crossfade* sui cambi di step.

### 4.3 Vintage Drive
* **Controlli:** `Drive` (`1–11`, compensazione interna del livello a `Density` fissa) e `Density` (`MIN–MAX`).
* **Comportamento armonico:** `Density < 3` (CCW) enfatizza armoniche pari e leggera espansione dinamica su *stem*; valori medi/alti (3–7+ / CW) aumentano armoniche dispari (3ª) e *soft compression* (riduzione RMS a parità di picco).
* **Noise:** *hiss* analogico caratteristico che diminuisce all'aumentare di `Drive`/`Density`; nel VST esposto come `Analog Noise` (default `OFF` per *null test*).
* **LED:** tri-colore (Verde / Arancio / Rosso) allineato alle soglie THD+N dell'Appendice B.
* **DSP:** non-linearità *level-dependent* con *oversampling* 4x–8x in `HQ`.

### 4.4 Violet EQ
* **Topologia:** 2 bande *shelving* discrete a fase minima (`6 dB/oct` nominali / curve Appendice).
* **Step:** Low `30, 50, 70, 90 Hz`; High `8, 12, 16, 20 kHz`; guadagno `±9 dB` con *detent* a `0 dB`.
* **DSP:** *phase-matching* L/R e smussamento coefficienti su cambi di step.

### 4.5 HF Compressor e Modalità Stereo LMC
* **HF Compressor:** `Threshold` (`+10` a `-10 dB`, centro unitario), `X-Over` (`3–20 kHz`), *attack/release/ratio* fissi, nessuna auto-makeup (toggle opzionale in VST), LED tri-colore.
* **Stereo LMC (hold 5 s su `IN`):** full-band parallelo; `X-Over` diventa **Wet/Dry**; indicazione visiva dedicata (es. bianco/blu).
* **DSP:** parametro esplicito `hf_comp_mode` in APVTS; preservare la leggibilità delle automazioni DAW quando cambia il ruolo di `X-Over`.

### 4.6 Stereo Image
* **Topologia:** matrice M/S a guadagno unitario (`M = (L+R)*0.5`, `S = (L-R)*0.5`).
* **Controlli:** `Width` (`-6` / `+6 dB` sul *Side*), `Space` (`-12` / `+12 dB`, centrato a `180 Hz` sul *Side*).

### 4.7 Transformer
* **Hardware:** custom `600 Ω, 1:1`, *under-damped*.
* **Comportamento:** saturazione/armoniche LF, *phase-shift* HF, *roll-off* LF dipendente dal livello (riferimento manuale: ~`0,5 dB` tra 40 e 30 Hz a `+16 dBu`).
* **DSP:** blocco non-lineare con *oversampling* + *DC-blocking* + *bypass* singolo opzionale per A/B.

---

## 5. UI/UX, Workflow e Funzioni di Servizio

* **Layout:** pannello frontale 2U fedele nella disposizione sinistra-destra (catena fisica), con *dot-dash* di riferimento visivo e *tooltip* numerici al passaggio/drag.
* **Stati cromatici dei pulsanti:** attenuato/bianco-giallastro = bypass, arancio = attivo, blu = modalità M/S o LMC, rosso = Master Bypass standard.
* **Controlli di servizio (menu `Settings` / `Preferences`):**
  * `Reference Level` (`-18 dBFS = 0 dBu` default).
  * `Quality Mode` (`Eco` / `HQ`).
  * `Analog Noise` (`OFF` default / `ON`).
  * `Panel Brightness` (5 livelli, come manuale pag. 16).
  * `Relay Click` (feedback audio opzionale, default `OFF` nel VST per evitare fastidi in mix).
  * `Factory Reset` (ripristino parametri e impostazioni).
* **Esclusioni dal perimetro:** *Simon Says*, *Soak Mode*, *UID Display Mode* e *Hardware Revision* restano esclusi dal DSP/UI di produzione (eventuale *debug drawer* solo in build interne).

---

## 6. Contratto APVTS (bozza v1 superata)

La tabella storica è sostituita dall’[Appendice A](#appendice-a). In caso di conflitto sui parametri prevale l’appendice.

| Param ID | Tipo | Range / Valori | Default | Note |
| :--- | :--- | :--- | :--- | :--- |
| `v1_input_trim_db` | Float | -12.0 .. +12.0 dB | 0.0 | Smoothed |
| `v1_hpf_mode` | Choice | OFF, 30, 40, 50 Hz | OFF | Crossfade |
| `v1_drive_in` | Bool | OFF / ON | OFF | Slot IN |
| `v1_drive_amount` | Float | 1.0 .. 11.0 | 5.0 | Smoothed |
| `v1_drive_density` | Float | 0.0 .. 10.0 (MIN–MAX) | 5.0 | Smoothed |
| `v1_eq_in` | Bool | OFF / ON | OFF | Slot IN |
| `v1_eq_low_freq` | Choice | 30, 50, 70, 90 Hz | 50 Hz | Crossfade |
| `v1_eq_low_gain_db` | Float | -9.0 .. +9.0 dB | 0.0 | Smoothed |
| `v1_eq_high_freq` | Choice | 8, 12, 16, 20 kHz | 12 kHz | Crossfade |
| `v1_eq_high_gain_db` | Float | -9.0 .. +9.0 dB | 0.0 | Smoothed |
| `v1_hf_in` | Bool | OFF / ON | OFF | Slot IN |
| `v1_hf_comp_mode` | Choice | HF_COMP, STEREO_LMC | HF_COMP | Esplicito per DAW |
| `v1_hf_threshold_db` | Float | -10.0 .. +10.0 dB | 0.0 | Smoothed |
| `v1_hf_xover_or_mix` | Float | 3–20 kHz (HF) / 0–100% (LMC) | 15 kHz / 50% | Documentare remap |
| `v1_img_in` | Bool | OFF / ON | OFF | Slot IN |
| `v1_img_space_db` | Float | -12.0 .. +12.0 dB | 0.0 | 180 Hz Side |
| `v1_img_width_db` | Float | -6.0 .. +6.0 dB | 0.0 | Side gain |
| `v1_trans_in` | Bool | OFF / ON | OFF | Slot IN |
| `v1_insert_in` | Bool | OFF / ON | OFF | Slot IN |
| `v1_insert_pre_eq` | Bool | OFF / ON | OFF | Secondo routing |
| `v1_insert_ms_mode` | Bool | OFF / ON | OFF | L=Mid, R=Side |
| `v1_output_trim_db` | Float | -12.0 .. +12.0 dB | 0.0 | Smoothed |
| `v1_bypass_mode` | Choice | OFF, RED, WHITE | OFF | Master Bypass |
| `v1_quality_mode` | Choice | ECO, HQ | HQ | PDC fissa in HQ |
| `v1_analog_noise` | Bool | OFF / ON | OFF | Default OFF per test |

---

## 7. Architettura Software, QA e Punti Ancora Aperti

### 7.1 Piano di sviluppo e soglie QA
* **Fase 1–2 (MVP lineare):** scheletro CMake/JUCE, APVTS, Red/White Bypass, *metering*, *HPF*, *Violet EQ*, *Stereo Image*; *null test* in *Red Bypass* entro soglia numerica.
* **Fase 3 (Non-lineari/dinamici):** *Vintage Drive*, *HF Comp/LMC*, *Transformer*, PDC centralizzata.
* **Fase 4–5 (QA & UI):** sweep, multitone, THD/IMD, *aliasing* e budget CPU (target indicativo da congelare su singolo core a 48/96 kHz).

### 7.2 Punti aperti / Da congelare prima della v1.0 DSP
1. **Costanti di tempo e ratio di HF Comp / LMC:** non pubblicate nel manuale; richiedono misure di riferimento o calibrazione empirica.
2. **Curva esatta di compensazione interna del Vintage Drive:** definire la funzione di bilanciamento al variare di `Drive` e `Density`.
3. **Risposta di fase HF e isteresi del Transformer:** calibrare l'ordine del filtro all-pass/shelf e la soglia di *sag* LF.
4. **Automazione HF/LMC (risolta):** `hf_comp_xover_khz` e `lmc_wet_dry_pct` conservano valori indipendenti. La modalità seleziona il parametro attivo.
5. **Budget CPU e latenza PDC per `HQ`:** fissare i limiti massimi per singola istanza a 48/96 kHz.
6. **Marchi e trade dress:** evitare loghi/nomi registrati SSL nei *binary* e nella UI di distribuzione.

## Appendice A

Contratto APVTS fornito dal committente, 22 dicembre 2026. Per revisioni basate su manuali o fonti SSL ufficiali, registrare data, pagina o URL, motivazione e impatto su preset e automazioni. Distinguere le specifiche hardware dalle scelte software.

| Parameter ID (snake_case) | Tipo APVTS | Range / Valori | Default | Step / Skew | Smoothing / Note automazione |
|---|---|---|---|---|---|
| `input_trim_db` | AudioParameterFloat | -12.0 .. +12.0 dB | 0.0 | Step 0.1 (o continuo con detent 0.0) | SmoothedValue (20 ms); attivo anche in White Bypass |
| `output_trim_db` | AudioParameterFloat | -12.0 .. +12.0 dB | 0.0 | Step 0.1 (o continuo con detent 0.0) | SmoothedValue (20 ms) |
| `bypass_mode` | AudioParameterChoice | Off, Red (True), White (Post-Trim) | Off | Discrete | Crossfade breve (10–20 ms) per A/B senza click |
| `meter_source_mode` | AudioParameterChoice | Auto, Input, Output | Auto | Discrete | In Auto, segue il bypass come da manuale |
| `hpf_freq_hz` | AudioParameterChoice | OFF, 30, 40, 50 Hz | OFF | Discrete | Crossfade su cambio step (18 dB/oct, 3° ordine) |
| `drive_enabled` | AudioParameterBool | false, true | false | Discrete | Crossfade su toggle |
| `drive_amount` | AudioParameterFloat | 1.0 .. 11.0 | 1.0 | Step 0.1 | SmoothedValue + oversampling dedicato |
| `drive_density` | AudioParameterFloat | 0.0 .. 1.0 (MIN..MAX) | 0.5 | Linear | Modula bias/pari-dispari e curva di gain coerente |
| `analog_noise_enabled` | AudioParameterBool | false, true | false | Discrete | Off di default per non sporcare null test / THD |
| `violet_eq_enabled` | AudioParameterBool | false, true | false | Discrete | Crossfade su toggle |
| `violet_lf_freq_hz` | AudioParameterChoice | 30, 50, 70, 90 Hz | 50 | Discrete | Ricalcolo coefficienti con smoothing/crossfade |
| `violet_lf_gain_db` | AudioParameterFloat | -9.0 .. +9.0 dB | 0.0 | Step 0.1 | SmoothedValue (20 ms), shelving fase minima |
| `violet_hf_freq_khz` | AudioParameterChoice | 8, 12, 16, 20 kHz | 12 | Discrete | Ricalcolo coefficienti con smoothing/crossfade |
| `violet_hf_gain_db` | AudioParameterFloat | -9.0 .. +9.0 dB | 0.0 | Step 0.1 | SmoothedValue (20 ms), shelving fase minima |
| `hf_comp_enabled` | AudioParameterBool | false, true | false | Discrete | Crossfade su toggle |
| `hf_comp_mode` | AudioParameterChoice | HF Comp, Stereo LMC | HF Comp | Discrete | Esplicito per DAW (evita ambiguità del tasto 5s) |
| `hf_comp_threshold_db` | AudioParameterFloat | -24.0 .. +12.0 dB | 0.0 | Step 0.1 | SmoothedValue |
| `hf_comp_xover_khz` | AudioParameterFloat | 3.0 .. 20.0 kHz | 15.0 | Skew 0.5 | Attivo in modalità HF Comp |
| `lmc_wet_dry_pct` | AudioParameterFloat | 0.0 .. 100.0 % | 50.0 | Step 0.5 | Attivo in modalità Stereo LMC (parallelo) |
| `hf_comp_listen` | AudioParameterBool | false, true | false | Discrete | Solo monitoraggio banda/sidechain (no print se non richiesto) |
| `stereo_img_enabled` | AudioParameterBool | false, true | false | Discrete | Crossfade su toggle |
| `stereo_width` | AudioParameterFloat | 0.0 .. 2.0 (1.0 = unity) | 1.0 | Linear | Matrice M/S con SmoothedValue |
| `stereo_space_db` | AudioParameterFloat | -6.0 .. +6.0 dB | 0.0 | Step 0.1 | Shelf/tilt sul ramo Side |
| `transformer_enabled` | AudioParameterBool | false, true | false | Discrete | Crossfade su toggle + oversampling dedicato |
| `insert_routing` | AudioParameterChoice | Standard, Pre-EQ, M/S, M/S Pre-EQ | Standard | Discrete | Allineato a `docs/ssl_inserts.jpg`; PDC centralizzata |
| `oversampling_mode` | AudioParameterChoice | Eco (2x), HQ (4x), Ultra (8x) | HQ (4x) | Discrete | Aggiorna setLatencySamples in prepareToPlay |
| `ui_panel_brightness` | AudioParameterFloat | 0.2 .. 1.0 | 0.85 | Linear | Solo UI (sfondo grigio leggermente più chiaro del frontale) |

Scelte di sviluppo: trim a passi di 0.1 dB. Nel diagramma `ssl_inserts.jpg`, la quarta posizione denominata `M/S Pre-EQ` nell’APVTS corrisponde all’insert M/S prima di Stereo Image. In M3, secondo §3.3, lo slot interno a latenza zero è vuoto e disattivato di default. Insert IN resta interno per preservare i 27 parametri dell’Appendice A. Definire in M4 l’esposizione del comando.
