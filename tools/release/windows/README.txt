Tonetrace 5.2 (Windows 10/11, 64 Bit, VST3)

Installation
  1. Die ZIP ganz entpacken und im Ordner "Install.cmd" doppelklicken. Windows fragt nach Administratorrechten:
     Tonetrace.vst3 wird nach C:\Program Files\Common Files\VST3 kopiert (der VST3-Standardordner).
  2. Ableton Live: Einstellungen > Plug-Ins > "VST3-Plug-In-Systemordner verwenden" einschalten, neu scannen.
     FL Studio: Options > Manage plugins > Find plugins. Cubase, Reaper, Bitwig, Studio One: finden es von selbst.
  3. Tonetrace auf eine Spur legen, einen Song ins Fenster ziehen (wav, aiff, mp3, m4a, flac; bis 10 min)
     oder Record druecken und die Spur abspielen. Die Noten erscheinen Schritt fuer Schritt, Play geht sofort.
  4. "Drag MIDI out" in die Arrangement-Ansicht ziehen: eine MIDI-Spur pro Instrument, Drums auf Kanal 10.
     Jede Spur traegt GM-Klangname, Bank Select und Program Change: ein GM-Klangerzeuger waehlt das
     Instrument nach dem Import selbst (Ableton Live wertet Program Changes nicht aus).
     Die Datei liegt auch unter Musik\Tonetrace.
  5. Optional: "ALL" neben INSTRUMENTS waehlt die Instrumente (35 einzeln), "MODEL" oben die Modellgroesse
     (Small 209 MB, Medium 618 MB, Large 2,7 GB).

Grafikkarte
  Die Transkription laeuft ueber Vulkan auf der Grafikkarte (NVIDIA, AMD, Intel mit aktuellem Treiber): ein Song
  braucht dann etwa ein Drittel seiner Laenge. Ohne Vulkan-faehige Grafikkarte rechnet die CPU, das dauert ein
  Mehrfaches der Songlaenge (dann besser das Small-Modell waehlen). Welches Geraet arbeitet, zeigt das Log.

Beim ersten Song laedt das Plug-in das gewaehlte Transkriptionsmodell (einmalig, SHA256-geprueft) nach
%LOCALAPPDATA%\Tonetrace\models. Die Modellgewichte (MuScriptor, Kyutai/Mirelo) stehen unter CC BY-NC 4.0: nur
nicht-kommerzielle Nutzung.

Deinstallation: "Uninstall.cmd" doppelklicken. Die Modelle (%LOCALAPPDATA%\Tonetrace\models) und deine MIDI-Dateien
(Musik\Tonetrace) bleiben erhalten; zum Entfernen den Ordner %LOCALAPPDATA%\Tonetrace loeschen.

Fehlerbehebung
  - Plug-in erscheint nicht: Plug-in-Scan in der DAW wiederholen; pruefen, ob
    C:\Program Files\Common Files\VST3\Tonetrace.vst3 existiert.
  - Log: %LOCALAPPDATA%\Tonetrace\Logs\Tonetrace.log, Diagnose in der Oberflaeche ueber den Knopf rechts oben.
  - mp3/m4a/flac laden nicht (Windows "N"-Editionen): das "Media Feature Pack" von Microsoft installieren.
    wav und aiff funktionieren immer.

Vollstaendige Anleitung: https://github.com/taiigris/tonetrace
