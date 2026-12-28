# Changelog

Für jede Version gibt es einen Abschnitt `## <version>`. `scripts/prepare-release.js` übernimmt ihn in die
GitHub-Release-Notes und bricht ab, wenn der Abschnitt fehlt oder leer ist.

## 1.6.9

### Home Assistant
- Zwei neue Sensoren: „Reicht noch“ (Tage) und „Nachfüllen am“ (Zeitstempel), Topic `level-control/forecast/state`. Das Gerät rechnet dafür dieselbe Prognose wie das Dashboard; ohne ausreichenden Verlauf steht in HA „unbekannt“.
- `GET /api/config` enthält die Prognose als `reachDays` und `refillAt` (Unix-Zeit).

## 1.6.8

### Prognose „Reicht noch“
- Die Prognose rechnet jetzt mit dem Verbrauch je Regeneration: Sie erkennt die Stufen im Verlauf und bestimmt daraus, bei welcher Regeneration die Nachfüll-Schwelle erreicht wird. Zuvor rechnete sie gleichmäßig pro Tag und lag je nach Zahl der Regenerationen im Zeitraum daneben.
- Mit weniger als zwei erkannten Stufen (etwa kurz nach dem Nachfüllen oder bei gleichmäßigem Verbrauch) wird wie bisher linear gerechnet.

## 1.6.7

### Speicher
- Speicherleck behoben: Jede Abfrage nach einem neuen Release (im Hintergrund alle 6 Stunden, nach einem Fehlschlag alle 15 Minuten) ließ ein paar hundert Byte belegt. Bei langer Laufzeit sank der freie Speicher stetig.

## 1.6.6

### Home Assistant
- Update-Entität: „in_progress“ wird immer gesendet. Zuvor blieb in Home Assistant „Wird installiert (0 %)“ hängen, weil der Wert nach dem Neustart oder einem abgebrochenen Update fehlte und HA den alten Stand behielt. Es gibt keine Prozentanzeige mehr.
- Die Entität für die Distanz heißt jetzt „Distanz“ statt „Level-Control“.

## 1.6.5

### Bausteine
- Firmware: AsyncTCP (Netzwerk der Web-UI) von 3.5.0 auf 3.6.1 aktualisiert.
- Web-UI: Svelte, Vite und das Vite-Plugin auf die neuesten Versionen der jeweiligen Hauptversion gehoben, keine bekannten Sicherheitslücken.
- Entwicklung: Testwerkzeug puppeteer-core 26, GitHub-Actions (checkout, setup-node, setup-python v7, cache v6) und Node 24 in der automatischen Prüfung.

## 1.6.4

### Update
- Neuer Knopf „Nach Updates suchen“ in der Update-Seite (Repo-Update): Das Gerät fragt GitHub sofort nach der neuesten Version, ohne auf den Zyklus zu warten (im Hintergrund alle 6 Stunden, in der Web-UI höchstens alle 5 Minuten). Eine manuelle Abfrage ist höchstens alle 20 Sekunden möglich.

## 1.6.3

### Offset und Füllstand
- Der Offset ist jetzt ein oberer Offset: So viele cm unter der Oberkante des Behälters gelten als voll. Der Füllstand in cm ist die Salzhöhe ab Boden (Behälterhöhe minus gemessener Abstand), die Prozentanzeige bezieht sich auf die nutzbare Höhe (Behälterhöhe minus Offset). Beispiel: 82 cm Behälter, Offset 20 cm, Wasserebene 21 cm ergibt 33,9 % am Wasser, voll sind 62 cm.
- Die Nachfüll-Schwelle liegt mindestens 1 cm über der Wasserebene, bezogen auf die nutzbare Höhe: (Wasserebene + 1 cm) / (Behälterhöhe minus Offset). Im Beispiel 35,5 %.
- Der Offset dient nicht mehr als Korrektur der Sensorposition. Wer bisher einen Offset ungleich 0 für die Sensorposition genutzt hat, sollte ihn auf 0 stellen.
- Die Behälteranzeige im Dashboard zeigt oben eine schraffierte Offset-Zone, darunter den Messbereich 0 bis 100 %. Die Zusammenfassung nennt die nutzbare Höhe.
- Die Wasserebene gilt wieder immer in cm ab Boden, unabhängig vom Offset. Der Hinweis aus 1.6.2, sie bei Offset ungleich 0 neu einzutragen, entfällt.
- Die Warnung zur Sensorreichweite rechnet nur noch mit der Behälterhöhe.

## 1.6.2

### Verlauf
- Das Gerät speichert den Füllstand jetzt alle 15 Minuten statt alle 6 Stunden. Ältere Punkte werden zu Mittelwerten zusammengefasst: bis 7 Tage alle 15 Minuten, bis 30 Tage stündlich, danach alle 6 Stunden, insgesamt 12 Monate (rund 2560 Punkte). Der bisherige Verlauf wird beim ersten Start automatisch übernommen.
- Das Diagramm hat zusätzlich die Zeitfenster 1 Tag und 1 Woche für aktuelle Messdaten.
- Einzelne Fehlmessungen lassen sich löschen: Punkt im Diagramm antippen, „Messpunkt löschen“ und bestätigen (Admin-Login nötig).
- Eine Nachfüllung erkennt das Diagramm jetzt ab einem Sprung von 12 Prozentpunkten (bisher 40). Das gilt auch für die Prognose „Reicht noch“.
- Der Verlauf wird in Stücken ausgeliefert und exportiert, Sicherungen mit vollem Verlauf (rund 70 KB) lassen sich wieder einspielen (Grenze 96 KB). Der freie Arbeitsspeicher liegt dafür dauerhaft etwa 10 KB tiefer.

### Wasserebene und Offset
- Die Wasserebene gilt unabhängig vom Offset (in cm ab Behälterboden). Die Anzeige am Wasser ist Wasserebene plus Offset, die Push-Schwelle (Wasserebene + Offset + 1 cm) / Behälterhöhe. Wer die Wasserebene unter 1.6.1 mit einem Offset ungleich 0 eingestellt hat, muss sie neu eintragen (Boden bis Wasser, ohne Offset).

## 1.6.1

### Fehlerbehebung
- Absturz behoben: Das Gerät startete etwa alle 5 bis 7 Stunden neu. Ursache war der Abruf der Release-Informationen von GitHub (alle 5 Minuten): Die rund 14 KB große Antwort wurde im Speicher doppelt angelegt, dafür fehlte nach einigen Stunden ein zusammenhängender Speicherblock. Die Antwort wird jetzt direkt beim Empfang ausgewertet.
- Im Hintergrund (MQTT-Status) fragt das Gerät nur noch alle 6 Stunden nach einer neuen Version, nach einem Fehlschlag nach 15 Minuten. Eine neue Version erscheint dort dadurch bis zu 6 Stunden später. Die Update-Seite der Web-UI fragt weiterhin bei Bedarf (höchstens alle 5 Minuten).

### Sensor (VL53L1X)
- Neu: Wasserebene (Admin → Sensor, in cm ab Behälterboden oder per Knopf „Aktuellen Messwert übernehmen“). Ist das Salz bis zum Wasser verbraucht, misst der Laser nur noch schwach (Status 2). Solche Werte an der Wasserebene gelten jetzt als „Wasserstand erreicht“ statt als Sensorfehler, auch direkt nach einem Neustart. Das Dashboard zeigt dann einen Hinweis zum Nachfüllen, MQTT meldet den Status `water_level`.
- Die Nachfüllschwelle der Push-Nachricht liegt nie unterhalb der Wasserebene (mindestens 1 cm darüber).
- Ersatzwert bei schwachem Signal: Hat ein Messzyklus keine gültige Einzelmessung, aber mindestens drei Werte mit Status 2 im Bereich ±25 mm um den letzten gültigen Messwert, wird deren Median verwendet.
- Neue Test-Optionen in der Sensor-Konfiguration: Sichtfeld verschieben (Mitte oder vier Seiten), Distanzmodus (kurz, mittel, lang) und Messdauer je Einzelmessung (100 oder 200 ms, Standard bleibt 100 ms). Gedacht für die Suche nach der besten Einstellung bei schwachem Signal.

### Aufzeichnung
- Das Gerät zeichnet die Lasermessung alle 5 Minuten als CSV auf (`/sensorlog.csv`, ältere Daten in `/sensorlog-alt.csv`): Zeitraum, Messwerte, Signalstärke, Fremdlicht, Ersatzwerte, Wasserebene und freier Speicher. Firmware-Updates erhalten die Dateien, ein Web-UI-Upload löscht sie.
- Nach einem Absturz steht in der Zeile „Neustart“ zusätzlich die Absturzstelle (Task, Register, Fehlermeldung, Code-Adressen vom Stack). Sie lässt sich mit `addr2line` und der `firmware.elf` desselben Builds auflösen.

### Web-UI
- Ist die Seite im Hintergrund, erscheint beim Zurückkehren „Rufe aktuellen Wert ab …“ statt kurz „Sensorfehler“ oder „Veraltet“.
- Die Fehler- und Hinweistexte sind auf Deutsch und Englisch ergänzt.

## 1.6.0

### Hardware
- Neue Laser-Trägerplatine (Stand Y3): VL53L1X an SDA GPIO 3, SCL GPIO 4, INT GPIO 2, XSHUT GPIO 1. Alte Verdrahtung (SDA 6, SCL 7, INT 3, XSHUT 2) funktioniert mit dieser Firmware nicht mehr.
- Laser und Ultraschall sind feste Hardware-Varianten, die beim Build gewählt werden: Standard ist Laser (`esp32-c3-devkitm-1`), Ultraschall gibt es als Umgebung `esp32-c3-ultrasonic`.
- Die Sensorauswahl in der Web-UI ist schreibgeschützt. Ein gespeicherter oder importierter Sensortyp wird ignoriert.
- Doku zu Trägerplatine, Gehäuse und Dichtung unter `docs/`.

## 1.5.9

### Web-UI
- Neue Behältergrafik: ruhiger und flacher, ohne Salzpunktmuster, mit klarer Oberkante.
- Dashboard: Statt „–“ erklärt „Noch zu wenig Daten“ die fehlende Prognose. Neu sind die Zeile „Letzte Messung vor …“ und Markierungen für Nachfüllungen im Verlauf.
- Admin-Login: Der Cursor steht sofort im Passwortfeld. Ungespeicherte Änderungen werden auch beim Neuladen oder Schließen des Tabs gemeldet.
- WLAN: Mit „NTP testen“ lassen sich beide NTP-Server prüfen. Datum und Uhrzeit können manuell gesetzt werden (z. B. ohne Internet); ohne Batterie-Uhr geht die Zeit beim Neustart verloren.
- MQTT: Neuer Button „Verbindung testen“.
- Sensor: Live-Messwert in der Konfiguration.
- Push-Nachricht: Die Einstellung zur Zertifikatsprüfung entfällt, die Verbindung wird immer ohne Zertifikatsprüfung aufgebaut (bisheriger Standard).
- Neuer Admin-Reiter „System“ mit Firmware, Laufzeit, WLAN-Signal, Speicher, NTP-Status sowie Datum und Uhrzeit.
- Alle Buttons sind einheitlich gestaltet.

### Firmware
- Fix: Die Routen `/api/mqtt/status` und `/api/mqtt/reconnect` wurden von `/api/mqtt` überdeckt und antworteten falsch.
- MQTT trennt bei geänderten Zugangsdaten die bestehende Verbindung, bevor neu verbunden wird.
- VL53L1X: Der Sensor erholt sich selbst, wenn er nach einem Reset hängt (I²C-Bus wird freigegeben, mehrere Initialisierungsversuche, automatische Wiederholung alle 10 s, Neuinitialisierung nach wiederholten Fehlmessungen). Bisher half nur ein Neustart mit Strom aus und ein.
- Neue Admin-Routen `/api/ntp/test`, `/api/time` und `/api/system`.

## 1.5.8

### VL53L1X-Sensor
- Das Timing Budget beträgt jetzt 100 ms statt 50 ms. Das verbessert laut Datenblatt die Wiederholgenauigkeit; eine Messung dauert dadurch etwa 0,5 s.
- Der I²C-Bus läuft mit 400 kHz (Fast-Mode).
- Neue Option „Sichtfeld (ROI)“ in der Sensor-Konfiguration: voll (16×16), mittel (8×8) oder eng (4×4). Ein engeres Sichtfeld vermeidet Reflexe von Behälterwand und Salzkegel, verringert aber Signal und Reichweite. Standard bleibt das volle Sichtfeld. Die Einstellung ist Teil von Konfiguration und Sicherung.

### Web-UI
- Beim VL53L1X erscheint eine Warnung, wenn Behälterhöhe plus Offset über 125 cm liegen. Der Short-Mode reicht nur bis etwa 135 cm; bei leerem Behälter käme sonst kein gültiger Messwert.

## 1.5.7

### Web-UI
- Fix: Im Verlaufsdiagramm waren die Achsenbeschriftungen verschmiert und die Zeichenfläche hatte einen dunklen Rahmen, weil eine Icon-Regel versehentlich auch das Diagramm traf.

## 1.5.6

### Web-UI
- Neues Erscheinungsbild: Der Behälter wird als Zeichnung gezeigt, mit Messstrahl vom Sensor und Markierung bei 20 %. Daneben stehen die Füllstandsprozente groß, die geschätzte Restdauer und das Nachfülldatum.
- Die Restdauer rechnet die Web-UI aus dem Verbrauch der letzten 21 Tage seit der letzten Nachfüllung. Die Firmware ist unverändert.
- Der Verlauf hat eine feste Skala von 0 bis 100 %, die Nachfüllschwelle als gestrichelte Linie und zeigt beim Überfahren (oder Antippen) Datum und Wert.
- Die Seitenleiste entfällt: Die Reiter stehen oben, auf dem Handy in einer Leiste unten. Das leere „Mehr"-Menü ist entfernt.
- Tag/Nacht, Neustart und Sprache sind kompakte Knöpfe in der Kopfzeile; ein verfügbares Update erscheint dort als Hinweis mit Versionsnummer.
- Neue Farbpalette für Tag und Nacht; Admin-Module übernehmen sie über die gemeinsamen Farbvariablen.

## 1.5.5

### Zuverlässigkeit
- E-Mail (SMTP) und MQTT laufen in einem eigenen Task. Die Messung und der Webserver werden dadurch nicht mehr von langsamen Mailservern oder einem nicht erreichbaren MQTT-Broker aufgehalten.
- Test-E-Mail und SMTP-Diagnose laufen im Hintergrund; die Web-UI zeigt das Ergebnis, sobald es vorliegt.
- OTA-Rollback ist jetzt wirksam: Eine neu installierte Version gilt erst nach 20 Sekunden stabiler Laufzeit als gut. Stürzt sie vorher ab, startet das Gerät wieder die vorherige Version. Bisher wurde jede Version sofort als gut markiert.
- Die Speichern-Leiste im Admin-Bereich wurde nach einer Änderung nie aktiv (nur der Speichern-Button im Abschnitt funktionierte). Das ist behoben.

### Update
- Der Update-Code ist neu strukturiert (`UpdateService`, `FlashSession`): Repo-Update und lokaler Upload nutzen dieselbe Prüfung und räumen bei Fehlern automatisch auf.
- Es bleibt bei zwei signierten Dateien pro Release (App und Web-UI, Signatur steckt in der Datei). Die doppelten Release-Dateien und die Sonderbehandlung nach Dateinamen entfallen; das Release enthält genau die Dateien, die in den Release-Notes stehen (App, Web-UI, Dateien für Recovery per Kabel, Prüfsummen).
- Das Erkennen der Signatur am Dateiende ist am PC getestet (beliebige Stückelung, fehlender oder defekter Trailer).

### Web-UI
- Alle Texte sind jetzt in Deutsch und Englisch verfügbar, auch Update, Sicherung, Anmeldung und Dialoge. Meldungen, die das Gerät selbst liefert, bleiben deutsch.
- Die Konfigurationsmodule (Sensor, WLAN, MQTT, Push) sind eigenständige Komponenten in Svelte 5.
- Der Hinweis zur Push-Uhrzeit nennt jetzt ausdrücklich, dass sie in UTC gilt.

### Entwicklung
- Die reine Logik (Konfigurationsregeln, Versionsvergleich, Erinnerungszeiten, Mail-Kodierung) liegt in `lib/LevelCore` und wird mit 28 Tests am PC geprüft (`pio test -e native`).
- Browser-Smoke-Test der Web-UI gegen ein simuliertes Gerät (`scripts/ui-smoke.mjs`), GitHub-Actions-Workflow für Tests und Build.
- `WebServerDashboard` ist in Dashboard, `UpdateService`, `FlashSession`, `AdminSession` und `WebSupport` aufgeteilt (von rund 2600 auf rund 900 Zeilen im Dashboard).
- Das Release-Skript lädt alle Dateien aus dem Release-Ordner hoch; der Hardware-OTA-Test ist nur noch mit `-WithHardwareTest` aktiv.
- Dev-Stände tragen in `version.json` ein `label` (z. B. `1.5.A`) und lassen sich nicht als Release verpacken.

## 1.5.1

### Sicherheit
- Die Konfigurations-Abfragen für WLAN, MQTT und Push (`GET /api/wifi`, `/api/mqtt`, `/api/push`) sind jetzt nur noch mit Admin-Anmeldung abrufbar. Vorher waren SSID, MQTT-Benutzer, SMTP-Benutzer und E-Mail-Adressen für jeden im Netzwerk lesbar.
- Login-Sperre: nach 5 falschen Passwörtern in Folge ist die Anmeldung 60 Sekunden gesperrt.
- E-Mail-Versand gehärtet: Zeilenumbrüche in Absender-, Empfänger- und Betreff-Feldern können keine SMTP-Befehle oder Header mehr einschleusen.

### Verbesserungen
- E-Mails werden standardkonform kodiert: Umlaute im Betreff und Absendernamen (RFC 2047), Text als Base64 (UTF-8). Das verhindert Darstellungsfehler und abgelehnte Mails bei strengen Mailservern.
- Ein Repo-Update blockiert den Webserver nicht mehr: das Release-Manifest wird im Update-Task geladen, nicht mehr im Web-Handler.
- Das Release-Manifest wird thread-sicher gelesen und geschrieben (vorher konnten Hintergrund-Task und Web-Anfragen gleichzeitig darauf zugreifen).
- Anfragen mit leerem oder ungültigem Body bekommen eine Fehlerantwort statt eines Timeouts.
- Anmeldefehler werden in der Web-UI verständlich angezeigt (falsches Passwort, Sperre mit Restzeit).

### Entwicklung
- Release-Notes werden aus dieser Datei erzeugt statt aus Commit-Titeln.

## 1.5.0

### Sicherheit
- Behoben: Mehrteilige POST-Anfragen konnten die Anmeldeprüfung umgehen (`/api/config`, `/api/wifi`, `/api/mqtt`, `/api/import`, `/api/update/repo`, Signatur-Upload). Wer im selben Netzwerk war, konnte so Einstellungen ohne Passwort ändern. Folge-Teile eines abgelehnten Requests werden jetzt verworfen.

### Fehlerbehebungen
- Der Setup-Access-Point („Level-Control-Setup“) blieb nach fehlgeschlagener WLAN-Verbindung nur etwa 2 Sekunden aktiv. Er bleibt jetzt erhalten; sobald das gespeicherte WLAN wieder erreichbar ist, startet das Gerät automatisch neu.
- Die eingestellten NTP-Server wurden beim Start durch feste Werte überschrieben.
- Eine statische IP ohne Gateway ging beim Neustart verloren.
- Das Update-Manifest wurde über MQTT in der Hauptschleife geladen und hielt dabei die Messung an.
- Höhe, Offset und Abtastrate werden überall gleich geprüft (Web-UI, MQTT, Backup-Import): Höhe 10–500 cm, Offset ±200 cm, Abtastrate 5 s bis 30 Tage. Bei ungültigen Werten zeigt die Web-UI eine verständliche Meldung.
- Nach einem Backup-Import mit anderem Sensortyp wird der Sensor neu initialisiert.
- Importierte Verlaufsdaten werden nach Zeit sortiert.
- Werksreset und Neustart blockieren den Webserver nicht mehr.

### Änderungen
- Nicht gesendete Felder in Einstellungs-Anfragen behalten ihren bisherigen Wert statt auf Standardwerte zurückzufallen.
- Plattform und Bibliotheken aktualisiert: espressif32 7.1.3, ArduinoJson 7.4.3, ESPAsyncWebServer 3.12.1, Svelte 5.57.3, Vite 8.3.6.
- Aufgeräumt: der Firmware-Speicherbedarf sank von 89,8 % auf 78,0 % des OTA-Slots. Entfernt wurden u. a. der interne EventBus, die Log-Übertragung per WebSocket und `GET /api/nvs`.
