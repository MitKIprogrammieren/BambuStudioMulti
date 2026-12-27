# Bambu Studio Multi – Drucker pro Platte

Dieser Fork von Bambu Studio ergänzt eine Druckerzuteilung pro Platte. Jede Platte im Projekt kann einen eigenen Drucker bekommen. Danach slicet ein einziger Knopf alle Platten mit dem Profil ihres Druckers und schickt jede Platte an den zugeteilten Drucker.

## Bedienung

1. **Drucker zuteilen:** Klick im Tab „Vorbereiten“ auf das Zahnrad über einer Platte. Ganz oben im Dialog steht jetzt **Drucker**. Dort wählst du einen deiner Drucker (gebunden oder im LAN) oder „Kein Drucker zugeteilt“.
2. Der zugeteilte Drucker steht danach direkt über der Platte neben dem Plattennamen, mit der Größe seines Druckbetts (z. B. `→ P2S Büro · 256×256`).
   Ist das Druckbett kleiner als das des Projekt-Druckers, wird der Rest der Platte grau als Sperrbereich dargestellt. Objekte, die hineinragen, gelten sofort als „außerhalb“.
   Alle Platten bekommen automatisch so viel Platz wie das größte Druckbett im Projekt.
   Die Einstellungen in der Seitenleiste gehören immer zur gewählten Platte: Profil, Düse und Prozess wechseln mit. Geänderte Prozess-Einstellungen merkt sich die App pro Druckerprofil, bis sie beendet wird.
3. **Senden:** Öffne oben rechts das Menü am Druckknopf und wähle **An zugewiesene Drucker senden**. Klick dann auf den Knopf.

Ablauf pro Platte:

- Hat die Platte ein anderes Druckermodell als das aktuell gewählte Profil, schaltet Bambu Studio auf das passende Druckerprofil um. Die Objekte bleiben dabei auf ihren Platten liegen und werden nicht neu verteilt.
- Die Platte wird gesliced.
- Der normale Druckdialog öffnet sich, mit dem zugeteilten Drucker vorausgewählt. AMS-Zuordnung, Kalibrierung und Zeitraffer funktionieren wie gewohnt. Mit **Senden** geht die Platte an den Drucker, danach folgt automatisch die nächste.
- Zum Schluss zeigt eine Übersicht, welche Platten gesendet wurden und welche nicht (z. B. Drucker offline).

Unten rechts im 3D-Fenster zeigt ein Hinweis den Fortschritt pro Platte („wartet“, „wird gesliced“, „wartet auf ‚Senden‘“, „gesendet“) und hat einen Knopf zum Abbrechen. Nach dem Ablauf wechselt das Projekt zurück auf das Druckerprofil, das vorher gewählt war.

Platten werden nach Druckerprofil gruppiert. So wird das Profil so selten wie möglich gewechselt, und die Platten des aktuell gewählten Druckers kommen zuerst dran.

## App auf dem Mac bauen

Voraussetzungen: Xcode-Kommandozeilenwerkzeuge, [Homebrew](https://brew.sh) und etwa 25 GB freier Speicher.

```bash
git clone https://github.com/MitKIprogrammieren/BambuStudioMulti.git
cd BambuStudioMulti
./scripts/mac-installieren.sh
```

- Der **erste Lauf** baut alle Abhängigkeiten und dauert etwa 1–2 Stunden. Jeder weitere Lauf holt den neuesten Stand und baut nur die App neu, das dauert etwa 10–30 Minuten.
- Die fertige App liegt in **~/Applications/Bambu Studio Multi.app**. Das offizielle Bambu Studio bleibt unverändert daneben.
- CMake 3.31 und Ninja installiert das Skript in den Ordner `.build-werkzeuge` im Repo. Deine Homebrew-Installation wird nicht umgestellt.
- Jeder Lauf schreibt ein Protokoll `build-DATUM.log` in den Repo-Ordner.

**Einfacher:** Doppelklick im Finder auf **„Bambu Studio Multi aktualisieren.command“** im Repo-Ordner. Das öffnet das Terminal, holt den neuesten Stand, baut die App und startet sie danach.

Optionen: `--ohne-update` (kein git pull), `--sauber` (App-Build neu von vorn), `--abhaengigkeiten-neu` (Abhängigkeiten komplett neu bauen).

Bambu Studio Multi nutzt dieselben Einstellungen, Druckerprofile und dieselbe Anmeldung wie das offizielle Bambu Studio. Öffne nicht beide Apps gleichzeitig.

## App unter Windows bauen

Voraussetzungen: Windows 10/11 (64 Bit), [winget](https://aka.ms/getwinget) (in Windows 11 schon enthalten) und etwa 30 GB freier Speicher. Das Skript installiert fehlende Werkzeuge selbst: Git, Visual Studio Build Tools mit C++, Strawberry Perl und pkg-config. CMake 3.31 lädt es in den Ordner `.build-werkzeuge` im Repo.

Wichtig: Klone das Repo in einen **kurzen Pfad**. Windows bekommt sonst beim Bauen der Abhängigkeiten Probleme mit zu langen Dateipfaden.

```bat
git clone https://github.com/MitKIprogrammieren/BambuStudioMulti.git C:\BSM
```

Danach im Ordner `C:\BSM` doppelt auf **„Bambu Studio Multi aktualisieren (Windows).bat“** klicken.

- Der erste Lauf dauert etwa 1–2 Stunden, jeder weitere etwa 10–30 Minuten.
- Die App landet in `%LOCALAPPDATA%\Programs\Bambu Studio Multi`, dazu kommen Verknüpfungen im Startmenü und auf dem Desktop.
- Falls Windows beim ersten Mal die Visual Studio Build Tools installiert, kann ein Neustart nötig sein. Danach die Datei einfach erneut starten.
- Das Protokoll liegt als `build-DATUM.log` im Repo-Ordner.

## Zusammen daran arbeiten

1. Auf GitHub im Repo unter **Settings → Collaborators → Add people** den GitHub-Namen des Mitstreiters eintragen. Er bekommt eine Einladung per Mail.
2. Am besten arbeitet jeder in einem eigenen Branch und führt die Änderungen per Pull Request in `master` zusammen. Dann kommt sich niemand in die Quere.
3. Das Mac-Skript und das Windows-Skript bauen denselben Code. Änderungen an der Funktion gelten also für beide Systeme.

## Gespeichert in der 3MF

Die Zuteilung wird pro Platte in `Metadata/model_settings.config` gespeichert:

```xml
<metadata key="assigned_dev_id" value="..."/>
<metadata key="assigned_dev_name" value="P2S Büro"/>
<metadata key="assigned_printer_preset" value="Bambu Lab P2S 0.4 nozzle"/>
```

Das offizielle Bambu Studio ignoriert diese Schlüssel, die Dateien bleiben also kompatibel.

## Hinweise

- Mischst du verschiedene Druckermodelle in einem Projekt, zeigt die Druckplatte im 3D-Fenster immer die Größe des aktuell gewählten Profils. Was nicht auf das kleinere Druckbett passt, meldet Bambu Studio beim Slicen als „außerhalb“.
- Die Prozess- und Filamentprofile folgen beim Profilwechsel den üblichen Regeln von Bambu Studio (passende Variante zum Drucker).

## Geänderte Dateien

| Datei | Änderung |
| --- | --- |
| `src/slic3r/GUI/PartPlate.*` | Zuteilung pro Platte, Anzeige neben dem Plattennamen, Undo/Redo |
| `src/libslic3r/Format/bbs_3mf.*` | Speichern und Laden in der 3MF |
| `src/slic3r/GUI/PlateSettingsDialog.*` | Auswahlfeld „Drucker“ |
| `src/slic3r/GUI/Plater.*` | Druckerprofil zum Gerät, Ablauf Slicen und Senden, Objekte bleiben beim Profilwechsel auf ihren Platten |
| `src/slic3r/GUI/MainFrame.*` | Menüpunkt „An zugewiesene Drucker senden“ |
| `src/slic3r/GUI/SelectMachine.hpp` | Vorauswahl des Druckers im Druckdialog |
| `bbl/i18n/de/BambuStudio_de.po` | Deutsche Texte |

## Neue Oberfläche (Zweig `moderne-oberflaeche`)

- Basis: Bambu Studio 2.9.2 (02.09.02.65)
- Einstellungen mit Bildern: `src/slic3r/GUI/PictureSettingsPanel.*`, Bilder in `resources/images/bilder`. Ein Klick setzt das Originalfeld darunter, es gibt also keine zweite Logik.
- Umschalter Einfach / Experte statt „Erweitert“
- Schalter „Drucker pro Platte“ neben „Drucker“: ausgeschaltet verhalten sich die Platten wie im Original, aber die Zuteilung bleibt im Projekt. Beim Speichern fragt die App nach: Projekt normal speichern (Zuteilung bleibt) oder eine Kopie ohne Zuteilung anlegen, zum Beispiel für MakerWorld. Die Projektdatei selbst lässt sich nicht mit der Kopie überschreiben.
- Nach einem Update von Bambu Lab `python3 scripts/moderne-farben.py` ausführen, damit neue Stellen die Akzentfarbe bekommen.

## Modelle reparieren

Teil auswählen und in der Werkzeugleiste auf **Reparieren** klicken, oder Rechtsklick auf das Teil → **Modell reparieren**. Das Programm MeshFixer schließt Löcher, entfernt kaputte und doppelte Dreiecke und dreht Flächen nach außen. `scripts/mac-installieren.sh` baut es aus dem eigenen Repo und legt es nach `Contents/Resources/bin/`; ohne Zugriff darauf fehlt nur diese Funktion. Unter Windows arbeitet weiter der Reparaturdienst von Microsoft, wenn die App damit gebaut wurde.

## Als STEP speichern

Rechtsklick auf ein Teil → **Als STEP speichern**, oder **Datei → Exportieren → Alle Objekte als STEP speichern**. Ebenen, Zylinder, Kegel, Kugeln und Tori werden als echte CAD-Flächen erkannt. Hat das Modell Löcher, wird für die STEP-Datei eine reparierte Kopie benutzt.

Die Umwandlung macht das Programm `mesh2step` aus dem eigenen Repo Mesh2STEP. `scripts/mac-installieren.sh` baut es bei jedem Lauf aus dem neuesten Stand und legt es nach `Contents/Resources/bin/`. Ohne Zugriff auf dieses Repo läuft die App normal, nur diese Funktion fehlt dann.
