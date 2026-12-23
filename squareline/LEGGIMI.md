# Grafica del CrowPanel in SquareLine Studio 1.6.3

- Progetto: `squareline\CrowPanel_SDR\CrowPanel_SDR.spj` (360x360, LVGL 9.1.0, 8 schermate, 112 widget)
- Firmware che lo usa: `sdr_controller_lvgl\sdr_controller_lvgl.ino` (versione 2.0.0)
- Firmware precedente, senza SquareLine: `sdr_controller` (versione 1.0.5), sempre utilizzabile

## Cambiare la grafica
1. Aprire il progetto in SquareLine e modificarlo.
2. Salvare (File > Save), poi Export > Export UI Files: scrive da solo in `sdr_controller_lvgl\src\ui`.
3. Aprire `sdr_controller_lvgl.ino` in Arduino IDE, compilare e caricare (SDR Console chiuso),
   con le stesse impostazioni della scheda descritte nel manuale di programmazione.
   La prima compilazione dura alcuni minuti: compila tutta LVGL.

## Regole
- Si possono cambiare posizione, misura, colori e caratteri. **Non cambiare i nomi** degli oggetti e non
  cancellarli: il programma li cerca per nome.
- Colori dei tasti per stato: DEFAULT normale, CHECKED scelto, FOCUSED evidenziato dalla manopola, DISABLED spento.
- I testi che cambiano (frequenza, passo, volume...) li scrive il programma: in SquareLine sono esempi.
- Il programma decide anche il carattere di frequenza e preset del filtro, e i colori di S-meter/BLOCCATO,
  scritte AGC e avviso di attesa: vedi "aggiornamento delle pagine" nello sketch.
- Usando un'altra misura del carattere Montserrat, accenderla in `sdr_controller_lvgl\src\lv_conf.h`.
- I file in `src\ui` non si modificano a mano: SquareLine svuota e riscrive la cartella a ogni esportazione. Non metterci file propri.
- `lvgl.h` accanto allo sketch e' un ponte verso `src\lvgl`: non cancellarlo.
- Gli eventi aggiunti in SquareLine (es. CLICKED) non scattano: tocchi, swipe e manopola li gestisce lo sketch.
- Nell'Inspector il primo clic a volte attiva solo il pannello: ripetere il clic. I colori CHECKED si vedono solo sul pannello, non nell'anteprima.
- Guida passo per passo con figure: `manuale\Manuale_Programmazione_Arduino_IDE.pdf`, capitoli 9-14.
