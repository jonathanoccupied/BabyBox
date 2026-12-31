[English](README.md) · [简体中文](README.zh-CN.md) · [繁體中文](README.zh-TW.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · [Español](README.es.md) · [Français](README.fr.md) · **Deutsch** · [Português (Brasil)](README.pt-BR.md)

![BabyBox für ESP-Mosaico mit dem Bären und der Bildkarte für Fisch](docs/assets/cover-global.png)

[Installation](docs/INSTALL.md) · [Aktivitäten](docs/LEARN.md) · [Stimmen](tools/VOICES.md) · [KI und Sprache](tools/studio/PROVIDERS.md) · [Datenschutz](docs/PRIVACY.md) · [Firmware](docs/BUILD.md)

# BabyBox

**Mit ESP-Mosaico gemeinsam Chinesisch lernen und experimentieren.** Tippt auf das Buch und hört euch das Zeichen 鱼 (*yú*, Fisch) an. Findet ihr einen Fisch in einem Bilderbuch? Wischt nach rechts ins Labor und legt eine Kugel auf die Rampe. Wird sie die Glocke treffen?

Die Box und **BabyBox Studio** zeigen vereinfachtes Chinesisch an. Die Aufnahmen und Sprachbefehle sind auf Mandarin. Für die ersten Übungen und Experimente braucht ihr weder ein Cloud-Konto noch einen kostenpflichtigen Sprachdienst.

## Welche Installation passt zu dir?

[Firmware für den Offlinebetrieb und Prüfsummen herunterladen](https://github.com/jonathanoccupied/BabyBox/releases/latest) · [Studio-Quellcode herunterladen (ZIP)](https://github.com/jonathanoccupied/BabyBox/archive/refs/heads/main.zip)

| Ziel | Erste Schritte |
| --- | --- |
| [Box ohne Studio](docs/DEVICE.md) | Sichere deine Daten, prüfe die Prüfsumme und installiere `BabyBox-2.0.0.irisfw` per USB. Lösche dabei nicht den gesamten Flash-Speicher. |
| Community (nach Freigabe) | Verbinde die Box im Vibe Mode unter **Settings → Wi-Fi** mit dem WLAN. Gib unter **Download** den sechsstelligen Code ein, prüfe den Namen und lade die App herunter. Wähle dann **Run**. |
| [Studio mit Docker](docs/INSTALL.md) | Empfohlen sind Python 3.12 und Docker Compose ab 2.20. Entpacke den Quellcode, starte Docker und führe `python3 babybox.py` aus. Unter Windows geht auch `Start.cmd`, unter macOS `./Start.command`. |
| Studio ohne Docker | Installiere unter macOS oder Linux Python 3.12, OpenSSL und FFmpeg mit ffprobe. Führe die Befehle unten aus. Die Demo läuft nur auf diesem Rechner und erlaubt keine Kopplung. `Ctrl+C` beendet sie. |
| [Studio Lite auf Cloudflare](docs/CLOUDFLARE.md) | Die Schaltfläche unten erstellt eine öffentliche Website. Übungen und Medien bleiben im jeweiligen Browser. Kopplung, Transkodierung und KI sind nicht verfügbar. |
| [Im Heimnetz synchronisieren](docs/BUILD.md) | Ersetze `LAN_IP` durch die lokale IPv4-Adresse des Servers und starte `python3 babybox.py --lan LAN_IP` mit Docker. Erstelle und installiere die Firmware für dein Heimnetz, verbinde die Box mit dem WLAN und kopple sie per USB. |

[![Studio Lite auf Cloudflare bereitstellen](https://deploy.workers.cloudflare.com/button)](https://deploy.workers.cloudflare.com/?url=https://github.com/jonathanoccupied/BabyBox)

**Demo ohne Docker.** Öffne den entpackten Ordner mit `babybox.py` und führe diese Befehle aus.

```bash
python3 -m venv .venv
source .venv/bin/activate
python3 -m pip install -r tools/studio/requirements-local.txt
python3 babybox.py --local
```

Öffne für beide Demos [Studio](https://127.0.0.1:8845) auf demselben Rechner. [Vergleiche den Fingerabdruck des TLS-Zertifikats](docs/INSTALL.md) und melde dich als `parent` mit dem Passwort aus der im Terminal genannten Datei an.

## Was ihr mit der Box machen könnt

<img src="docs/assets/device.png" width="24%" alt="Startbildschirm"> <img src="docs/assets/reading.png" width="24%" alt="Fisch erkennen"> <img src="docs/assets/ramp.png" width="24%" alt="Kugelbahn"> <img src="docs/assets/pond.png" width="24%" alt="Schwimmen oder sinken">

- **Schriftzeichen lernen.** Tippt auf das Buch, hört zu und wählt eines von zwei Zeichen. Nach der richtigen Antwort seht ihr die Strichfolge. Eine Runde hat drei Fragen. Offline startet ihr mit 9 Zeichen. Nach der Kopplung mit Studio stehen 3.000 Zeichen und 635 Wörter und Wendungen zur Verfügung.
- **Experimentieren.** Tippt auf den Kolben oder wischt vom Startbildschirm nach rechts. Alle 135 Aufgaben zu Kugeln, Wasser, Gleichgewicht, Licht und Technik lassen sich offline per Touch lösen. Lesen und Labor öffnet ihr über den Bildschirm.
- **Nachrichten aufnehmen.** Das Mikrofonsymbol öffnet den Rekorder. Erst ein Tipp auf das Mikrofon in der Mitte startet die Aufnahme von bis zu 20 Sekunden. Das gilt auch nach einem Sprachbefehl. Wischt vom Startbildschirm nach links, um die Nachricht offline anzuhören.
- **Videos, Musik und Fotos.** Tippt auf den Fernseher oder den Kopfhörer und wischt seitlich, um die Kategorie zu wechseln. Ein Tipp auf eines der vier Vorschaubilder öffnet das Video im Vollbild. Tippt zum Pausieren oder Fortsetzen in die Mitte. Wischt im Album nach oben oder unten, auch während im Hintergrund Musik läuft. Die Firmware enthält ein Zuggeräusch als Hörprobe. Die Familienmediathek ist anfangs leer. Eure Musik, Fotos und Videos fügt ihr über Studio hinzu. Zwischengespeicherte Medien lassen sich offline abspielen.
- **Feste Sprachbefehle.** Tippt auf dem Startbildschirm auf den Bären Xiaote. Mit der Firmware aus `main` könnt ihr ihn auch auf Mandarin rufen. Sagt „小特小特“ (*Xiǎotè Xiǎotè*) oder „你好小特“ (*Nǐ hǎo Xiǎotè*). Das geht nur auf dem Startbildschirm. Wartet mit eurem Befehl, bis Xiaote euch begrüßt hat. Die Box erkennt offline zum Beispiel „听歌“ (Musik hören), „看视频“ (Video ansehen) und „回家“ (zurück zum Startbildschirm). Für die Wiedergabe muss ein passender Inhalt vorhanden sein.
- **Einstellungen.** Die orangefarbene Taste öffnet die Einstellungen für Lautstärke, Helligkeit, Bildschirmabschaltung und WLAN.

**Energiesparen bei selbst kompilierter Firmware.** Mit der orangefarbenen AI-Taste stellst du ein, wann das Display ausgeht. Die Voreinstellung ist 1 Minute. Tippe zum Aufwecken auf das Display. Im Akkubetrieb schaltet sich die Box nach etwa 10 weiteren Minuten ohne Aktivität aus. Musik läuft bei ausgeschaltetem Display weiter.

## Was Eltern in BabyBox Studio verwalten

Studio läuft auf einem Rechner oder NAS im Heimnetz. Du bedienst es im Browser. Die [Funktionsübersicht](docs/FEATURES.md) und die [Ideen für Familien](docs/LEARN.md) sind auf Englisch verfügbar.

- **Mediathek.** Lade mehrere Dateien gleichzeitig hoch. Studio konvertiert sie für die Box. Suche nach Titel oder Alternativnamen, vergleiche Fotos mit dem quadratischen Bildausschnitt oder speichere Videoclips separat. Das Original bleibt erhalten. Gib einzelne Inhalte frei oder sperre sie. Die Box übernimmt die Auswahl bei der nächsten Synchronisierung.
- **Sprachnachrichten.** Im Browser kannst du bis zu 60 Sekunden aufnehmen. Nach der Kopplung sichert Studio auch die auf der Box aufgenommenen Nachrichten. Die Kopien erscheinen erst nach deiner Freigabe in der Wiedergabeliste.
- **Lernfortschritt.** Unter **识字进度** siehst du die Übungen der letzten sieben Tage, richtige Antworten beim ersten Versuch, genutzte Hinweise und anstehende Wiederholungen. Unter **使用指南** prüfst du Kopplung, Spracherkennung, Dialog und Sprachausgabe getrennt.

### Auf Mandarin fragen und die Box steuern

Die Box spielt aufgezeichnete Hinweise ab. Studio nutzt für neue Antworten standardmäßig **eSpeak NG** mit drei lokalen Einstellungen (sanft, lebhaft und ruhig). Spracherkennung und KI sind anfangs ausgeschaltet. **Vosk** erkennt Sprache lokal, **Piper** liest Antworten lokal vor. Für freie Gespräche braucht die gekoppelte Box die Spracherkennung und ein KI-Modell, das Werkzeuge aufrufen kann. Nutze **Ollama** im Heimnetz, DeepSeek, OpenAI, Qwen oder einen kompatiblen Dienst. Doubao ist für Erkennung und Sprachausgabe optional.

Dann könnt ihr Fragen stellen, die Listen für Videos, Musik, Nachrichten oder Fotos öffnen und zum Startbildschirm zurückkehren. Probiert „打开相册“ (Öffne das Fotoalbum), „听我的第二条留言“ (Spiel meine zweite Nachricht ab) oder „把音量调到30“ (Stell die Lautstärke auf 30). Ihr könnt auch nach freigegebenen Medien suchen und die Wiedergabe steuern.

Bei einer Rückfrage innerhalb von 90 Sekunden kann Studio in derselben Sitzung bis zu drei vorherige Fragen und Antworten berücksichtigen. Daraus ergibt sich keine Löschfrist. Mit „记住我最喜欢蓝色“ (Merk dir, dass Blau meine Lieblingsfarbe ist) speichert es auf ausdrücklichen Wunsch eine Vorliebe für dieses Gerät. Für Farbe, Tier, Essen, Musik und Hobby gibt es je einen Eintrag. Ihr könnt die Einträge abfragen, ändern und einzeln oder alle zusammen löschen. Wer eine Box teilt, teilt auch diese Vorlieben.

Cloud-Dienste können Audio, Text, Medientitel und abgefragte Vorlieben erhalten und Kosten verursachen. Lies vor dem Aktivieren die Hinweise zu [Datenschutz](docs/PRIVACY.md), [Stimmen](tools/VOICES.md) und [Anbietern](tools/studio/PROVIDERS.md).

## Studio mit Docker ausprobieren

Installiere Python 3.10 oder neuer und Docker mit Compose ab Version 2.20. Starte Docker und führe im Ordner mit `babybox.py` den folgenden Befehl aus. Beim ersten Start werden Abhängigkeiten heruntergeladen.

```sh
python3 babybox.py
```

Unter Windows funktioniert `py babybox.py` in PowerShell oder ein Doppelklick auf `Start.cmd`. Unter macOS kannst du auch `./Start.command` ausführen.

1. Öffne auf demselben Rechner [https://127.0.0.1:8845](https://127.0.0.1:8845). Vergleiche den Fingerabdruck des selbst signierten Zertifikats mit der Ausgabe im Terminal. Melde dich als `parent` an. Das Passwort steht in der Datei, deren Pfad beim Start angezeigt wird.
2. Öffne **识字进度** (Lernfortschritt) und suche in **看图启蒙** (Bildkarten) die Zeichen 鱼, 山 und 小. Die Liste lässt sich auch ohne gekoppeltes Gerät ansehen.
3. Wähle in **素材库** (Mediathek) die Schaltfläche **添加素材** (Medien hinzufügen) und lade eine eigene Zeichnung hoch. Die lokale Demo und das Heimnetz verwenden getrennte Mediatheken. Eine neue Mediathek ist leer.

![Beispieldaten in Studio mit Video, Musik, Bild und Sprachnachricht](docs/assets/studio.png)

## Die Box zu Hause verbinden

Ersetze `LAN_IP` durch die lokale IPv4-Adresse des Rechners oder NAS, auf dem Studio läuft. Die Sprachmodelle müssen einmal heruntergeladen werden.

```sh
python3 babybox.py --lan LAN_IP --offline-voice
```

Damit laufen Vosk und Piper lokal. KI-Gespräche werden separat aktiviert. Die öffentliche Firmware funktioniert eigenständig. Für die Synchronisierung musst du eine eigene Firmware für dein Heimnetz erstellen, WLAN einrichten und die Box koppeln. Die [Installation](docs/INSTALL.md) und die [Firmware-Anleitung](docs/BUILD.md) führen durch die Schritte. Nutze nur ein vertrauenswürdiges Netz und gib die Ports nicht im Internet frei.

## Mitmachen

Wir freuen uns über Hinweise zur Aussprache, neue Experimente und einfachere Installationswege. Nenne Version, Schritte, erwartetes und tatsächliches Ergebnis. Verwende erfundene Beispiele und schütze Daten von Kindern, Gerätekennungen, Adressen und Zugangsdaten. Die [Kursdokumentation](tools/studio/LESSONS.md) enthält Quellen und Lizenzen.

[Gerätecode](components/app_hello/) · [Studio](tools/studio/) · [Beiträge](CONTRIBUTING.md) · [Änderungen](CHANGELOG.md) · [Sicherheit](SECURITY.md) · [Lizenzen](THIRD_PARTY.md)
