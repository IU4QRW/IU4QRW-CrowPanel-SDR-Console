# CrowPanel 1.46" → SDR Console: risultati della prova CAT (15/12/2026)

SDR Console v3.4, radio Airspy, CAT su COM25 (pannello, USB TinyUSB) a 57600.
Configurazione in SDR Console: Tools → Options → Controllers → CAT (Serial Port) → Port Selection.

## Comandi TS-2000 (sonda, solo letture)

| Comando | Risposta | Esito |
|---|---|---|
| FA; | FA00404605057; | OK, anche in scrittura (sintonia dalla manopola) |
| FB; FC; | FB00000000000; | risponde, valore 0 |
| IF; | IF004045650540000+0000000000040000000; | OK |
| MD; | MD4; | OK (4 = FM) |
| SM0; | SM00010; | OK (valore grezzo, fondo scala da verificare) |
| AG0; | AG0026; | OK (volume) |
| GT; | GT003; | OK (AGC) |
| SH; / SL; | SH04000; / SL00000; | OK (bordi filtro) |
| MU; | (nessuna risposta) | non risponde in lettura |
| AI; PS; FR; FT; | AI0; PS1; FR0; FT0; | fissi |
| NA; | NAAirspy; | nome radio |
| SA; | SA0000000        ; | |
| ID; | ID019; | |
| RG0; SQ0; RT; XT; RA0; PA0; NB; NR; BC; FW; VX; | ?; | NON supportati |

Scritture FA: accettate, nessuna risposta (come da TS-2000). Un passo per scatto.

## Scritture (test automatico dal pannello, 15/12/2026)

Ogni comando: lettura, scrittura di prova, rilettura, ripristino, rilettura.

| Comando | Prova | Riletto | Esito |
|---|---|---|---|
| AG (volume) | 26 → 36 | AG0036 | OK, ripristinato |
| GT (AGC) | 3 → 1 | GT001 | OK, ripristinato |
| SH (filtro alto) | 4000 → 3000 Hz | SH03000 | OK, ripristinato |
| SL (filtro basso) | 0 → 300 Hz | SL00300 | OK, ripristinato |
| MD (modo) | FM (4) → LSB (1) | MD1 | OK, ripristinato |
| MU (mute) | MU1 poi MU0 | (MU non risponde in lettura) | accettato senza errori, effetto da verificare a orecchio |

Le scritture non hanno risposta (come nel TS-2000); conviene lasciare ~150 ms fra un comando e l'altro.

## Problemi trovati e risolti nel firmware

- `Serial.setTxTimeoutMs(0)` nel core esp32 3.3.8 = non trasmette mai: usare 20 ms.
- USBCDC scarta i dati se il PC non alza DTR, e SDR Console apre la porta senza DTR:
  si scrive direttamente con `tud_cdc_n_write()`.
- La sequenza DTR/RTS di Windows rimandava il chip nel bootloader: `Serial.enableReboot(false)`;
  resta solo il "tocco" a 1200 baud (gestito nello sketch) per riprogrammare.
- arduino-cli non fa il tocco a 1200 baud su esp32s3: aprire COM25 a 1200 baud, poi programmare sulla porta del bootloader (COM24).

- Il pulsante si preme spingendo tutto il display, e la spinta viene letta anche come tocco:
  il cambio schermata avviene al sollevamento del dito e si annulla se nel frattempo il pulsante e' stato premuto.

## Da gestire / da sapere

- Se il pannello si resetta, SDR Console non riapre la porta da solo (bisogna togliere e rimettere la spunta).
- NON mettere/togliere la spunta alle porte com0com (es. COM20) con la radio accesa: SDR Console 3.4 si chiude
  (errore 0xc0000409 in ucrtbase.dll) e dopo non ritrova l'Airspy finche' non lo si stacca e riattacca.
  Il 16/12/2026 si e' chiuso anche togliendo la spunta a COM25 (il pannello) con la radio accesa:
  per riprogrammare conviene fermare la radio o chiudere SDR Console prima di liberare la porta.
- Modi (MD) = codici Kenwood TS-2000: 1 LSB, 2 USB, 3 CW, 4 FM, 5 AM, 7 CW-R (6/9 FSK).
  SDR Console traduce AM e FM secondo Options > Controllers > CAT > Frequency, Mode
  (qui: AM -> SAM, FM -> Narrow FM). La broadcast FM (BC-FM) non ha codice: non si puo' scegliere
  via CAT e in lettura risponde MD4. SH/SL funzionano anche in BC-FM (SH = meta' larghezza).
  In BC-FM i tasti AGC di SDR Console sono disattivati.
- MIDI (Options > Controllers > MIDI): funzioni disponibili = RX1-6 Select, Audio Mute / Mute all,
  Audio Level, Tune Fine/Norm/x10/x100, Step size, MHz su/giu', Filter low/high, TX e voice keyer.
  Niente squelch, RF gain, NB, NR, AGC; nessun ritorno di stato al controller.
  Decisione 16/12/2026: MIDI non implementato.
- Non comandabili via CAT: squelch, RF gain, NB, NR, notch, RIT/XIT -> eventualmente via MIDI.
