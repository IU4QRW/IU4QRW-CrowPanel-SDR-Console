# Controller CrowPanel 1.46" per SDR Console

Trasforma il pannello rotondo **Elecrow CrowPanel 1.46"** (ESP32-S3, display 360×360 touch, manopola, anello LED) in un telecomando USB per **SDR Console v3.4**. Il pannello si presenta al PC come porta seriale e parla il protocollo CAT Kenwood TS-2000: non servono driver.

*USB knob/touch controller for SDR Console v3.4, based on the Elecrow CrowPanel 1.46" (ESP32-S3), using Kenwood TS-2000 CAT. User interface made with SquareLine Studio and LVGL. Documentation is in Italian.*

![Le schermate del pannello](squareline/schermate_dal_pannello.png)

## Cosa fa

- Sintonia con la manopola, passi da 1 Hz a 1 MHz, blocco della sintonia
- Modi USB, LSB, CW, CW-R, AM, FM
- Larghezza del filtro (preset e regolazione continua) e spostamento in SSB e CW
- Volume, muto, AGC
- Bande radioamatoriali da 160 m a 13 cm, con memoria dell'ultima frequenza e dell'ultimo modo
- S-meter sul display e sull'anello LED
- Schermata di attesa quando SDR Console non risponde

Squelch, RF gain, noise blanker e noise reduction non sono comandabili: il CAT di SDR Console non li prevede. Dettagli in [NOTE_CAT.md](NOTE_CAT.md).

## Manuali (PDF, in italiano)

- [Manuale d'uso](manuale/Manuale_CrowPanel_SDR_Console.pdf): configurazione di SDR Console e uso del pannello
- [Manuale di programmazione](manuale/Manuale_Programmazione_Arduino_IDE.pdf): Arduino IDE, SquareLine Studio, esempi con figure

## Installazione in breve

1. Arduino IDE 2 con **esp32 di Espressif 3.3.8** e la libreria **LovyanGFX 1.3.1**. LVGL 9.1.0 è già inclusa.
2. Apri `sdr_controller_lvgl/sdr_controller_lvgl.ino`.
3. Scheda **ESP32S3 Dev Module**, poi nel menu Tools:

   | Opzione | Valore |
   |---|---|
   | USB CDC On Boot | Enabled |
   | Flash Size | 16MB (128Mb) |
   | PSRAM | OPI PSRAM |
   | Upload Mode | USB-OTG CDC (TinyUSB) |
   | USB Mode | USB-OTG (TinyUSB) |

4. Chiudi SDR Console e premi **Upload**. La prima compilazione dura circa 10-15 minuti.
5. In SDR Console: *Program Options → Controllers → CAT (Serial Port) → Port Selection*, spunta la porta del pannello.

## Cambiare la grafica

Le schermate sono un progetto di **SquareLine Studio 1.6.3**, utilizzabile gratis con limitazioni, previa registrazione (licenza Personal). Il progetto rientra nei limiti gratuiti: 8 schermate su 10 e 112 oggetti su 150. Regole ed esempi sono in [squareline/LEGGIMI.md](squareline/LEGGIMI.md) e nel manuale di programmazione.

La cartella di esportazione salvata nel progetto è quella del PC dell'autore: prima di esportare impostala su `sdr_controller_lvgl/src/ui` in *File → Project Settings*.

## Cartelle

| Cartella | Contenuto |
|---|---|
| `sdr_controller_lvgl` | Firmware attuale, versione 2.0.0 (LVGL + SquareLine) |
| `squareline` | Progetto della grafica |
| `sdr_controller` | Firmware precedente, versione 1.0.5 (solo LovyanGFX) |
| `cat_test` | Programma di prova dei comandi CAT |
| `manuale` | Manuali in PDF e sorgenti HTML |

## Licenza

Copyright (C) 2026 IU4QRW

Questo progetto è software libero, distribuito con licenza **GNU General Public License v3.0**: puoi usarlo, modificarlo e ridistribuirlo alle condizioni indicate nel file [LICENSE](LICENSE). È fornito senza alcuna garanzia.

### Componenti di terze parti

`sdr_controller_lvgl/src/lvgl` contiene [LVGL](https://github.com/lvgl/lvgl) 9.1.0, che mantiene la propria licenza MIT ([testo](sdr_controller_lvgl/src/lvgl/LICENCE.txt)).

SDR Console, Elecrow, CrowPanel, SquareLine Studio e Arduino sono marchi dei rispettivi proprietari. Questo progetto non è affiliato a loro.
