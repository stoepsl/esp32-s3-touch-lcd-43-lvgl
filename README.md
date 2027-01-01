# ESP32-S3-Touch-LCD-4.3 — LVGL-Projekt mit Arduino Nano BLE 33 als i2c-Slave

PlatformIO-Projekt (Arduino-Framework) für das **Waveshare ESP32-S3-Touch-LCD-4.3 (SKU 25948)**
mit LVGL v9 als GUI-Framework. Das Board hat ein 4.3"-IPS-Display (800×480, RGB-Interface,
Controller ST7262) und kapazitives Touch (GT911, 5-Punkt) — beides wird hier direkt
über die ESP32-S3-eigenen Peripherals (LTDC/esp_lcd + I2C) angesteuert. 
Vom Display werden per i2c alle 50 ms Temperatur und Lage (X-Achse) des
Nano 33 BLE gelesen und auf dem Display angezeigt (Temperatur-Slider,
Tank-Neigung).
Das Projekt ist mit Mistral Vibe gecodet. 


## Was das Projekt macht

`src/main.cpp` initialisiert in `setup()`:

1. **I2C-Bus** (GPIO8 = SDA, GPIO9 = SCL, 400 kHz) — wird von IO-Expander und Touch geteilt
2. **CH422G** (IO-Expander über I2C) — alle IO auf Ausgang, Backlight an
3. **LCD** — RGB-Panel 800×480 über `esp_lcd_new_rgb_panel()` (esp_lcd), 2 Framebuffer
   à 800×480×2 B im PSRAM, 16 MHz PCLK, Timing laut Waveshare-Vorgabe
4. **GT911-Touch** — Reset-Sequenz (TP_RST über CH422G EXIO1, TP_IRQ = GPIO4), I2C-Adresse 0x5D
5. **LVGL v9** — Display-Flush per `esp_lcd_panel_draw_bitmap()`, Touch per Polling im
   Indev-Callback, 2 Partial-Puffer à 800×40 Pixel im PSRAM

Die Demo-UI (in EEZ Studio bearbeitet, generiert nach `src/eez_ui/`, Glue in `src/ui.cpp`)
zeigt: Titel, Temperatur-Karte mit Slider (Wert vom Nano 33 BLE) und das
Tabview mit den Tabs Main, Lage, Tank und Konfig.

## Projektstruktur

```
├── esp32-s3-touch-lcd-43-gui.eez-project   EEZ-Studio-Projekt (LVGL 9, 800x480) — GUI hier bearbeiten
├── platformio.ini        Board: esp32-s3-devkitc-1, 8 MB Flash, OPI-PSRAM, lib_deps: lvgl ^9.2
├── images/               Referenzfoto (jumper.png) + Render (jumper_3d.png)
├── tools/
│   └── render_vehicle.py 3D-Modell des Jumpers + Renderer -> src/vehicle_img.c/h
├── include/
│   ├── board_config.h    Alle Pins & Timings des Boards (aus dem offiziellen Waveshare-Wiki)
│   └── lv_conf.h         LVGL-v9-Konfiguration (aktiviert via -DLV_CONF_INCLUDE_SIMPLE)
└── src/
    ├── main.cpp          setup()/loop()
    ├── ch422g.h/.cpp     Minimaler CH422G-Treiber (I2C-Register 0x24 WR_SET / 0x38 WR_IO)
    ├── display.h/.cpp    RGB-LCD über esp_lcd, Backlight über CH422G
    ├── gt911.h/.cpp      GT911-Touch-Treiber (Reset-Sequenz, Punkt-Register 0x814E/0x814F)
    ├── lvgl_port.h/.cpp  LVGL-Portierung: Flush-Callback, Touch-Indev, Tick/Timer
    ├── storage.h/.cpp    NVS-Persistenz der Nullpunkt-Kalibrierung (Preferences)
    ├── vehicle_img.c/h   VON tools/render_vehicle.py GENERIERT (3D-Bild + Rad-Marker-Positionen)
    ├── ui.h/.cpp         Glue: ruft ui_init() aus src/eez_ui auf und verdrahtet Events
    └── eez_ui/           VON EEZ STUDIO GENERIERT (ui.c/h, screens.c/h, ...) — nicht per Hand editieren
```

## GUI mit EEZ Studio bearbeiten

Die Oberfläche liegt als LVGL-Projekt in **`esp32-s3-touch-lcd-43-gui.eez-project`**
(Projekt-Typ „LVGL", 800×480, LVGL 9.x, Zielfolder `src\eez_ui`).

1. [EEZ Studio](https://github.com/eez-open/studio) installieren und die Datei
   `esp32-s3-touch-lcd-43-gui.eez-project` öffnen ( Doppelklick / File → Open ).
2. GUI im Editor anpassen (Widgets, Styles, Positionen). Projekt speichern.
3. In EEZ Studio **Build** drücken — der generierte C-Code landet im
   Projektordner unter `src/eez_ui/` (überschreibt die Seed-Dateien).
4. Firmware neu bauen/flashen: `pio run -t upload`.

**Achtung:** In `src/eez_ui/` liegen ausschließlich generierte Dateien — EEZ Studio
überschreibt bei jedem Build genau die 11 Dateien aus `.eez-project-build`
(screens.c/h, ui.c/h, images.c/h, fonts.h, styles.c/h, actions.h, vars.h).
Keine eigenen Dateien dort ablegen (z. B. kein `fonts.c` — das `fonts[]`-Array
liegt bei EEZ in `screens.c`; eine zusätzliche Definition führte zu
`multiple definition of 'fonts'` beim Linken). Die Warnungen des generierten
Codes (`lv_obj_remove_flag` deprecated, `getLvglImageByName` ungenutzt) werden
über `-Wno-deprecated-declarations -Wno-unused-function` in `platformio.ini`
abgeschaltet.

**Pitfall `ui.c` / `strcmp`:** Die Datei `ui.c` wird 1:1 aus dem Template erzeugt,
das in der `.eez-project`-Datei unter `settings.build.files` (Eintrag `ui.c`)
steht. Das offizielle EEZ-Template vergisst dort `#include <string.h>` (EEZ fügt
es automatisch nur `screens.c` hinzu) — mit GCC 14 ist die implizite Deklaration
von `strcmp` ein harter Fehler, und EEZ Studio überschreibt das Template beim
Speichern ggf. wieder. Dauerhafte Lösung liegt deshalb in `include/lv_conf.h`:
Dort wird `<string.h>` mit-inkludiert (lv_conf.h wird vor jedem `lvgl.h`-Include
gezogen, und der generierte Code inkludiert `lvgl.h`). Das ui.c-Template im
Projekt ist zusätzlich gepatcht, schadet aber nicht, wenn EEZ es zurücksetzt.

**Seitenaufbau:** Seite „Main" enthält ein **Tabview** (Tabs: `Main`, `Lage`,
`Tank`, `Konfig`, Tab-Leiste oben, 40 px). Der bisherige Inhalt liegt im Tab
`Main`; die übrigen Tabs sind leer zum Weitergestalten. Neue Tabs in EEZ
Studio als Kind des Tabview-Widgets anlegen (Widget „Tab“, `tabName` = Beschriftung).

**Tab „Tank“: Wassertank (code-erzeugt, nicht in EEZ Studio):** Der Tank auf
dem Tab `Tank` wird komplett in `src/ui.cpp` (`tank_ui_create()`) als Kind von
`objects.tab_tank` erzeugt — nicht im EEZ-Projekt. Grund: Wasserstand und
Schwappen müssen pro Frame neu gezeichnet werden (Custom-Draw auf
`LV_EVENT_DRAW_MAIN` mit `lv_draw_rect`/`lv_draw_line`),
das kann EEZ Studio nicht abbilden. Die Darstellung überlebt deshalb auch einen
neu generierten `screens.c`, solange die Object-ID `tab_tank` besteht.

Der Tab `Tank` enthält eine **Unter-Tabview** (ebenfalls code-erzeugt) mit
zwei Seiten:

- **„Tank“** — die Tank-Anzeige: Tank mit runden Außenecken (`TANK_RADIUS`;
  Wasser und Tropfen werden rechnerisch an der inneren Wand-Kurve begrenzt,
  `tank_wall_limits()`) mit Skala (0/50/100 %), Füllstands- und
  Neigungsanzeige, Startwert **50 % Füllstand**. Bis echte Sensordaten
  eintreffen, läuft eine **Demo-Animation**: Eine Feder-Dämpfer-Physik lässt
  die Wasseroberfläche mit Überschwingen zur Seite kippen (simulierte
  Bewegung des Arduino). Die Oberfläche trägt **Wellen**: zwei gegenläufig
  laufende Sinuswellen (λ ≈ 120 px und 67 px), gezeichnet als 3-px-Wassersäulen
  plus glatte Oberflächen-Polylinie. Die Amplitude koppelt an das
  Schwapp-Tempo, und jeder akzeptierte Lage-Impuls regt zusätzlich einen
  **Wellen-Kick** an (`TANK_WAVE_KICK_MIN`/`TANK_WAVE_KICK_GAIN`) — so erzeugen
  schon kleine Bewegungen des Arduino starke Ausschläge.
  **Ohne Lageänderung ruht das Wasser vollständig** — keine Wellen, kein
  Neuzeichnen, allerdings erst nach einer einstellbaren **Nachschwingzeit**
  (`TANK_REST_HOLD_MS`, 10 s): Die Wellen klingen sichtbar aus, bevor die Ruhe
  eintritt; jede neue Bewegung setzt die Zeit zurück. Eine EMA-Glättung plus
  einstellbare Tote Zone (`TANK_MOTION_DEADBAND_DEG`) filtert das Zittern des
  IMU, damit Sensorrauschen nicht als Bewegung gilt.
- **„Tanken“** — **Nachfüll-Animation** (Demo, Endlos-Loop): Tropfen fallen
  von oben in einen eigenen Tank, jeder Aufprall lässt den Wasserspiegel
  steigen (`REFILL_FILL_PER_DROP`) und erzeugt Wellen. Bei 100 % folgt eine
  Pause (`REFILL_FULL_PAUSE_MS`), dann startet die Animation von vorn
  (`REFILL_START_FILL`). Läuft nur, während der Unter-Tab sichtbar ist.
  Alle Konstanten stehen als `REFILL_*`-Defines in `src/ui.cpp`.

Schnittstellen für die realen Daten (werden aus `main.cpp` aufgerufen):

- `ui_set_tank_level(percent)` — Füllstand 0..100 % (weiche Nachführung);
  noch nicht verdrahtet, bis ein Füllstandssensor Daten liefert (Start: 50 %)
- `ui_set_tank_motion(roll_deg, pitch_deg)` — Roll-Winkel steuert das
  Schwappen (+ = rechts tiefer, auf ±15° begrenzt); der erste Aufruf
  deaktiviert die Demo-Animation und blendet den Hinweis „(Demo-Werte)" aus.
  `pitch_deg` ist für den Tank reserviert (die 2D-Seitenansicht zeigt nur
  eine Kippachse).
- `ui_set_attitude(roll_deg, pitch_deg)` — Fahrzeuglage auf dem Tab `Lage`
  (physikalische Grade, unskaliert): steuert die Rad-Marker-Farben des
  3D-Fahrzeugmodells und den Anhebe-Hinweis (siehe unten).

**Tab „Lage“: Fahrzeuglage (code-erzeugt, `lage_ui_create()`):** Halbtransparentes
**3D-Modell des Citroën Jumpers** (Wohnmobil) als Technik-Illustration —
erzeugt von `tools/render_vehicle.py` (Geometrie + kleiner Software-Renderer,
Perspektive Heck-3/4 von oben, daher „VORNE" oben im Bild; Referenzfoto:
`images/jumper.png`, Render: `images/jumper_3d.png`). Das Modell hat gerundete
Heck-Ecken und Dachkanten, Halbkreis-Radhäuser, Dachfenster, dritte Bremsleuchte,
Tankklappe und Schiebetür-Schiene. Export als LVGL-Image (ARGB8888, 300×330,
`src/vehicle_img.c/h` — bei Modelländerungen Skript neu laufen lassen, es
schreibt Bild, C-Array und die projizierten Rad-Marker-Positionen neu).
Die **vier Rad-Marker** (farbige Kreise auf den projizierten Radpositionen)
zeigen live, wie stark die jeweilige Ecke nach unten hängt: **grün bei ~0°,
gelb bei ~3°, rot ab ~6°** (Farbverlauf in `lage_color()`). Daneben ein Status
(„In Waage" / „Nicht in Waage", Schwelle `LAGE_LEVEL_DEG` = 1°) und ein
**Anhebe-Hinweis** („vorne rechts anheben" etc.): Um in Waage zu stehen, muss
die tiefe Seite angehoben werden. Vorzeichen-Konvention: `roll > 0` = +X-Seite
(rechts) unten, `pitch > 0` = +Y-Seite (vorne) unten — bei abweichender
Einbaulage des Nano Vorzeichen in `main.cpp`/`ui.cpp` umdrehen. Bis die ersten
Daten eintreffen, steht „(keine Lagedaten)". Hinweis: Der vorder-rechte Marker
liegt auf der Dachfläche, weil das ferne Rad vom Aufbau verdeckt ist.

**Nullpunkt-Kalibrierung (persistent im NVS):** Neben der Fahrzeuglage liegt
der Button **„Nullpunkt setzen"**. Er speichert die aktuell gemittelte Lage
(EMA über die Rohwerte, ~0,3 s Einschwingzeit) als Offset im **NVS/Flash**
(`src/storage.cpp`, Preferences-Namespace `lage`, Keys `roll_off`/`pitch_off`)
— die Kalibrierung **übersteht Stromausfall** und wird bei jedem Boot geladen
(serielle Meldung „Kalibrierung geladen: ..." bzw. „Keine Kalibrierung
gespeichert"). Die Offsets werden in `main.cpp` von den Rohwerten abgezogen,
bevor sie an Tank (`ui_set_tank_motion`) und Chassis (`ui_set_attitude`) gehen;
Radfarben und Anhebe-Hinweis beziehen sich damit auf die korrigierte Lage.
Geschrieben wird nur bei Button-Druck (Flash-Schonung), ein kurze
Bestätigung („Nullpunkt gespeichert") erscheint 2 s im Display. Der
**Füllstand des Tanks wird bewusst nicht persistiert** — er wird später live
vom Arduino gelesen.

**Display-Deep-Sleep nach Inaktivität:** Nach `DISPLAY_SLEEP_MS` (10 min,
Define in `main.cpp`, per Build-Flag `-DDISPLAY_SLEEP_MS=30000` zum Testen
überschreibbar) ohne Touch schaltet die Firmware das Backlight aus
(CH422G EXIO2 low, ST7262 in Standby) und legt den ESP32 in den **Deep Sleep**.
Aufgeweckt wird durch einen **Touch**: Der GT911 zieht dann INT (GPIO4,
RTC-fähig, active low) auf low — das ist über
`esp_sleep_enable_ext0_wakeup()` als Wake-Quelle konfiguriert. Beim Aufwachen
startet die Firmware neu (Boot dauert wenige Sekunden, serielle Meldung
„Aufgewacht per Touch-INT (EXT0)"). Der letzte Touch-Zeitpunkt wird im
LVGL-Indev-Callback in `g_last_touch_ms` (`lvgl_port.cpp`) erfasst. Vor dem
Schlaf wird der GT911-Status gelöscht und INT auf high geprüft, damit die
Low-Pegel-Wake-Quelle nicht sofort wieder auslöst.

**I2C-Protokoll mit dem Nano 33 BLE (implementiert):** Der Slave in
`nano-i2c-slave/` liest das LSM9DS1-IMU (Beschleunigung X- und Y-Achse) mit
~20 Hz und berechnet die Neigungswinkel als `atan2(-ax, az)` bzw.
`atan2(-ay, az)` (+ = entsprechende Seite des Nano zeigt nach unten;
flach liegend = 0°). Der Master (`main.cpp`) pollt alle 50 ms 7 Bytes:

| Byte | Inhalt |
|---|---|
| 0..1 | Temperatur, int16 little-endian in 0,1 °C |
| 2 | LED-Zustand (0/1) |
| 3..4 | Neigungswinkel X-Achse (Roll), int16 little-endian in 0,1° |
| 5..6 | Neigungswinkel Y-Achse (Pitch), int16 little-endian in 0,1° |

Die Roll-Neigung wird in `main.cpp` über `NANO_ROLL_TO_TANK` (0,5) auf den Tank
abgebildet: 30° physische Neigung = 15° Tank-Maximum (Vorzeichen bei Bedarf
umdrehen); `ui_set_attitude()` bekommt die unskalierten Grade für das Chassis.
Ältere Slave-Firmware (3 oder 5 Bytes) wird erkannt — der Tank läuft dann im
Demo-Modus bzw. das Chassis zeigt nur Links/Rechts. **Beide Firmwares müssen
geflasht sein:** Nano mit `pio run -t upload` im Ordner `nano-i2c-slave/`
(Upload-Port by-id, siehe `nano-i2c-slave/platformio.ini`), ESP32 wie oben
beschrieben.

**Achtung, Stand 30.12.2026:** `esp32-s3-touch-lcd-43-gui.eez-project` und
`src/eez_ui/screens.c` sind auseinander gelaufen (JSON neuer als der letzte
EEZ-Build, u. a. andere Positionen auf dem Tab `Main`). Der nächste
**Build in EEZ Studio** übernimmt das JSON-Layout und überschreibt `screens.c`.

**Wichtig für das Zusammenspiel mit der Firmware:** Jedes Widget, das die
Firmware ansprechen soll, braucht in EEZ Studio eine eindeutige **Object ID**
(Property „identifier", z. B. `temp_slider`). Der generierte Code stellt alle
Widgets als Felder des globalen Structs `objects` bereit (`screens.h`):
`objects.temp_slider`, ... In
`src/ui.cpp` werden darüber die Events verdrahtet (Temperatur-Slider) und
`ui_set_temperature()` befüllt Slider und Label. `main.cpp` ruft `ui_init()`
(über `build_demo_ui()`)
und in `loop()` `ui_task()` (= `ui_tick()`).

 Beim Umbenennen/Löschen von Object-IDs denkt der EEZ-Build die `objects`-Felder
 automatisch mit — `src/ui.cpp` muss dann nur angepasst werden, wenn sich die
 Namen der verwendeten IDs ändern. Feldnamen in EEZ sind lowercase_underscore
 (z. B. `backlight_switch`).

## Bauen & Flashen

Voraussetzung: [PlatformIO](https://platformio.org/) (`pip install platformio` oder `uv tool install platformio`).

```bash
cd esp32-s3-touch-lcd-43-lvgl
pio run -t upload        # baut und flasht (Board per USB-C am PC)
pio device monitor       # Serielle Konsole (115200 Baud)
```

Wichtig: Das Board **vor dem Flashen in den Bootloader-Modus bringen**
(BOOT-Taste halten, RESET drücken, BOOT loslassen) — oder `pio run -t upload` mit
 gedrücktem BOOT verwenden, falls das automatische Reset über die CH343P-USB-UART
nicht durchschaltet.

In der Arduino IDE geht es ebenfalls: Projektordner öffnen, Board
„ESP32S3 Dev Module" wählen, **Flash Size 8MB**, **PSRAM „OPI PSRAM"**,
Partition Scheme „Default 8MB with spiffs" — Library „lvgl" (v9) installieren
und `include/lv_conf.h` als `lv_conf.h` in den Library-Pfad legen
(bzw. `-DLV_CONF_INCLUDE_SIMPLE` mit Include-Pfad auf `include/`).

Erwartete serielle Ausgabe nach dem Boot (115200 Baud, CH343P-Port):
```
PSRAM: 8388608 Bytes, Flash: 8388608 Bytes, ...
CH422G OK (alle IO Ausgänge, Pegel high)
LCD OK: 800x480 RGB565, 2 Framebuffer im PSRAM
GT911 gefunden @ 0x5D, Produkt-ID '911', ...
LVGL 9.6.0 initialisiert (800x480)
Keine Kalibrierung gespeichert (Offset 0/0)   # oder: Kalibrierung geladen: roll=.. pitch=..
Setup fertig.
```

## Pin-Übersicht (aus dem Waveshare-Wiki)

| Funktion | Pin |
|---|---|
| LCD PCLK / HSYNC / VSYNC / DE | GPIO7 / 46 / 3 / 5 |
| LCD Daten D0..D15 | GPIO14,38,18,17,10, 39,0,45,48,47,21, 1,2,42,41,40 |
| Touch IRQ / SDA / SCL | GPIO4 / 8 / 9 |
| CH422G (I2C): TP_RST=EXIO1, Backlight=EXIO2, LCD_RST=EXIO3, SD_CS=EXIO4, USB_SEL=EXIO5 | I2C-Register 0x24/0x38 |

## Hinweise

- **Flash-Größe 8 MB (wichtig!):** Dieses Board hat lt. Flash-Probe **8 MB Flash** (nicht 16 MB,
  wie das Wiki für die SKU angibt). In `platformio.ini` müssen **beide** Optionen auf 8MB stehen —
  `board_build.flash_size = 8MB` (Partitionschema `default_8MB.csv`) **und** `board_upload.flash_size = 8MB`
  (Flash-Size-Feld im Image-Header). Steht dort 16MB, bricht der Boot mit
  `spi_flash: Detected size(8192k) smaller than the size in the binary image header(16384k)`
  und `assert failed: ... init_flash` ab (Reset-Schleife). In der Arduino IDE entsprechend:
  „ESP32S3 Dev Module", Flash Size **8MB**, PSRAM **„OPI PSRAM“**.
- **PSRAM:** 8 MB OPI — `board_build.memory_type = qio_opi` wählt die passende sdkconfig/Bootloader-Variante
  (Flash DIO/QIO 80 MHz + PSRAM OPI). `opi_opi` (Flash DOUT) bootet auf diesem Board nicht zuverlässig.
- **Linux-Portzugriff:** User muss in der Gruppe `dialout` sein
  (`sudo usermod -aG dialout $USER` + neu einloggen), sonst `Permission denied` auf /dev/ttyACM*.
  Kurzfristig reicht `sudo chmod 666 /dev/ttyACM0`. Flashen über den CH343P-UART-Port
  (`/dev/serial/by-id/usb-1a86_*` — die by-id-Adresse bleibt auch nach Re-Enumerierung
  (ttyACM0/ttyACM1-Wechsel) stabil), nicht über den nativen USB-Port.
- **GT911-Touch:** Nach jedem Lesen des Status-Registers (0x814E) **immer** 0x00 schreiben,
  sonst bleibt INT low und der Chip meldet keine neuen Punkte (Ursache für „Touch tot“).
  Punktdaten ab 0x814F: x = Bytes 1..2, y = Bytes 3..4. Debug-Ausgabe im Touch-Treiber
  optional über `-DTOUCH_DEBUG` in `build_flags`.

- **PSRAM:** 8 MB OPI-PSRAM. PlatformIO wählt mit `-DBOARD_HAS_PSRAM` automatisch die
  `opi_opi`-SDK-Config (CONFIG_SPIRAM_USE_MALLOC → `malloc` landet im PSRAM).
  LVGL-Puffer und Framebuffer liegen dadurch im PSRAM.
- **Backlight** hängt nicht an einem GPIO, sondern am CH422G (EXIO2, „DISP", high = an).
- **Touch-Reset** läuft ebenfalls über den CH422G (EXIO1); INT (GPIO4) wird während des
  Reset low gezogen, damit der GT911 mit der I2C-Adresse **0x5D** bootet.
- **Tearing:** 2 Framebuffer + Bounce-Buffer (10 Zeilen) im DRAM — wie im offiziellen Waveshare-Demo.
- **Loop-Task-Stack 16K** (`-DARDUINO_LOOP_STACK_SIZE=16384` in `platformio.ini`):
  Die tiefe Tabview-Verschachtelung plus LVGL-Renderpfade überlud den
  8K-Standard-Stack („Stack canary watchpoint triggered", Guru Meditation mit
  Reset-Schleife). LVGL-`clip_corner` vermeiden — dessen Layer-/Maskenpfad
  vertieft den Render-Stack zusätzlich; runde Ecken werden stattdessen
  rechnerisch in `tank_wall_limits()` begrenzt.
- **Deep Sleep: Flashen im Schlaf geht nicht.** Solange der ESP32 im Deep
  Sleep liegt, erreicht esptool ihn über den CH343P-Port nicht
  („Failed to connect"). Vor dem Flashen zuerst per Touch aufwecken — oder
  die BOOT-Taste beim Einstecken des USB-Kabels gedrückt halten.
- **Deep Sleep: Seriellen Monitor beim Aufweck-Test schließen.** Ein
  geöffneter CDC-ACM-Port (DTR/RTS-Pegel des CH343P) scheint das Aufwecken
  aus dem Deep Sleep zu blockieren (Beobachtung beim Testen: Touch weckte
  nur mit geschlossenem Port). Zum Testen also Monitor/`cat` beenden.
- **CH343P enumeriert beim Flashen neu** (by-id-Zeitstempel ändert sich).
  Serielle Mitschnitte mit `cat` müssen den Port danach **neu öffnen**,
  sonst liest man einen toten Dateideskriptor und sieht fälschlich keine
  Daten.
