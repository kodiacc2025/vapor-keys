# VAPOR KEYS – Modelled Piano + Chord Wheel

![Vapor Keys](screenshot.png)

Klavier-Instrument (AU / VST3 / Standalone) mit eigenem, physikalisch modelliertem Klang
(keine Samples) und einem Akkordrad im Quintenzirkel zum Ausprobieren von Akkorden und Progressionen.

## Akkordrad
- **Außen:** Dur-Akkorde im Quintenzirkel, **innen:** die parallelen Moll-Akkorde.
- Das Rad dreht sich zur eingestellten **Tonart** (Key). Die leitereigenen Akkorde (IV–I–V / ii–vi–iii) sind hervorgehoben.
- **Klick auf einen Akkord** = spielen (solange die Maus gedrückt ist) und in den gewählten Slot schreiben.
- **Klick auf die Mitte** = aktuellen Akkord nochmal anhören.
- **Options** hängen als Bögen direkt rechts am Rad und sind Erweiterungen des gewählten Akkords, keine eigenen Akkorde.
  Innerer Bogen: Dur/Moll, 7, Maj7, Add9, Sus4, Dim, Aug. Äußerer Bogen („More“): 6, 9, 11, 13, 7#9, Sus2
  (bei Moll automatisch m7, mMaj7, madd9, m9 …). Nochmal klicken = zurück zum Dreiklang.
- **Links am Rad:** Key, Inversion, Octave und Bass. Linke Hälfte eines Felds = zurück, rechte Hälfte = weiter.
- **Inversion:** Auto (Voice-Leading: Stimmen springen so wenig wie möglich), Grundstellung, 1./2./3. Umkehrung.
- **Octave:** −1 … +2. **Bass:** Off, Root oder ein beliebiger Slash-Bass (z. B. C#m/D#).

## Akkord-Leiste & MIDI-Trigger
8 Slots für eine Progression. Slot anklicken = auswählen, abspielen und mit dem Rad bearbeiten.
Mit **MIDI TRIGGER ON** spielen die weißen Tasten **C1–C2** (MIDI-Noten 36–48, Zählweise C3 = Note 60 wie in Logic)
die Slots 1–8, also ganze Progressionen mit einem Finger. Alle anderen Tasten spielen ganz normal Klavier.
Die erzeugten Akkordnoten werden zusätzlich als MIDI ausgegeben (VST3 in DAWs mit MIDI-Out, z. B. Cubase, Bitwig, Reaper).

## Auto-Play (Player)
Der **Play-Button** spielt die Akkorde der Leiste automatisch im Loop.
| Einstellung | Funktion |
|---|---|
| Pattern | Hold (gehalten), Pulse (Viertel), 8ths (Achtel), Arp Up, Arp Up/Down, Ballad |
| Tempo | 50–180 BPM (ziehen, klicken oder Mausrad). Mit DAW-Sync übernimmt er das Songtempo |
| Chord Length | 2 Beats, 1 Takt oder 2 Takte pro Akkord |
| Loop | Slots 1–4 oder 1–8 |
| DAW Sync | ON: läuft nur, wenn die DAW abspielt, taktgenau zum Song. OFF: läuft frei mit eigenem Tempo |

Die gespielten Noten gehen auch an den MIDI-Ausgang. In DAWs, die MIDI-Out von Plugins aufnehmen, kannst du den Player also als MIDI aufnehmen.

## Als eigene App (ohne DAW)
`Vapor Keys.app` läuft ohne DAW. Über **Options** oben links wählst du Audio-Ausgang und MIDI-Keyboard.
Ohne Keyboard kannst du auch direkt auf die Tasten der Klaviatur oben klicken.

## Klang
| Regler | Funktion |
|---|---|
| Tone | Helligkeit der Saiten |
| Hammer | Härte der Hämmer (weich/warm ↔ hart/perkussiv) |
| Decay | Ausklingzeit der Saiten |
| Release | wie schnell die Dämpfer beim Loslassen greifen |
| Unison | Verstimmung der 2–3 Saiten pro Taste (mehr = „Honky“/Lo-Fi) |
| Width | Stereobreite (tief links, hoch rechts) |
| Room | Raumhall |
| Strum | Akkordnoten leicht nacheinander anschlagen (wie gebrochen) |
| Volume | Ausgangspegel |

Sustainpedal (CC64) wird unterstützt.

## Mac (Apple Silicon) bauen
**Ohne eigenen Compiler:** Ordner in ein GitHub-Repo hochladen → *Actions* → Lauf öffnen → Artifact **VaporKeys-macOS** laden.

**Mit Xcode:**
```bash
cmake -B build -G Xcode -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build --config Release --target VaporKeys_AU VaporKeys_VST3
```

## Installieren (Mac)
- `Vapor Keys.component` → `~/Library/Audio/Plug-Ins/Components/` (Logic, GarageBand)
- `Vapor Keys.vst3` → `~/Library/Audio/Plug-Ins/VST3/` (Ableton, FL Studio, Cubase …)
- `Vapor Keys.app` → in den Ordner **Programme** (läuft ohne DAW)

Das Plugin ist nicht bei Apple notarisiert. Falls macOS es blockiert, einmal im Terminal ausführen:
```bash
xattr -cr ~/Library/Audio/Plug-Ins/Components/"Vapor Keys.component" ~/Library/Audio/Plug-Ins/VST3/"Vapor Keys.vst3" /Applications/"Vapor Keys.app"
```
Danach die DAW neu starten (Logic: ggf. im Plug-in-Manager neu scannen).
