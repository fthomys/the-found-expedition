# Texturpakete

[English](texture-packs.md)

Ein Texturpaket ist ein Ordner mit Bildern, die das Spiel anstelle seiner eigenen
Texturen zeichnet, in jeder Größe bis 4096 Pixel. The Found Expedition bringt keine
Pakete mit. Du machst dir eigene aus den Texturen des Spiels.

## Wo sie hingehören

Pakete liegen im Benutzerordner:

| System | Benutzerordner |
|---|---|
| Windows | `%LOCALAPPDATA%\The Found Expedition` |
| Linux | `~/.local/share/the-found-expedition` |
| macOS | `~/Library/Application Support/The Found Expedition` |

Jedes Paket ist ein Ordner in `Texture packs`, mit einer PNG-Datei für jede Textur, die
es ändert:

```
Texture packs/
    Mein Paket/
        a_kg_vistaa.png
        jungle/
            a_jj_rock.png
```

Der Dateiname ist der Name der Textur. Das Spiel liest die Pakete beim Start, ein neues
Bild erscheint also nach einem Neustart. "Texturpakete" auf der Seite "Grafik" schaltet
sie aus, ebenso das Bild von 2004 (F10).

## Ein Paket machen

1. Wähle im Launcher unter Werkzeuge "Alle Texturen speichern": Jede Textur der Disc
   landet im Ordner `Textures of the game`, so benannt, wie das Paket sie braucht, und
   mit dem oberen Rand des Bildes oben. Dateien, die schon da sind, bleiben. Oder schalte
   auf der Seite "System" "Texturen speichern" ein und spiele die Orte durch, die du
   ändern willst: Dann landet nur, was das Spiel zeigt.
2. Ändere die Bilder in einem beliebigen Bildprogramm, oder vergrößere sie mit einem
   Upscaler auf deinem Rechner. Behalte den Dateinamen und die Form: Ein Bild von 128 mal
   64 darf 512 mal 256 werden, nicht 512 mal 512.
3. Lege die geänderten Bilder in einen eigenen Ordner in `Texture packs`. Ordner darin
   gehen auch, bis vier Ebenen tief.
4. Starte das Spiel.

Durchsichtige Stellen einer PNG bleiben durchsichtig. Die Namen sind auf der deutschen,
europäischen und amerikanischen Disc gleich, ein Paket passt also zu allen dreien. Auch
die Tasten, die The Found Expedition für neuere Controller macht, lassen sich ersetzen:
`found_button_lb`, `found_button_rb`, `found_button_lt` und `found_button_rt`.

## Wenn zwei Pakete dasselbe Bild haben

Lose Dateien direkt in `Texture packs` kommen zuerst, dann die Pakete in der Reihenfolge
ihrer Ordnernamen. Das erste Bild mit einem Namen wird gezeichnet. Soll ein Paket
vorgehen, gib seinem Ordner einen Namen, der vor den anderen steht, etwa `1 Mein Paket`.

## Grafikspeicher

Die Bilder eines Pakets liegen ungepackt auf der Grafikkarte. Ein Bild von 2048 mal 2048
braucht dort mit seinen kleineren Stufen etwa 22 MB, eins von 4096 mal 4096 etwa 90 MB.
Ein Bild, das das Spiel etwa 20 Sekunden nicht gezeichnet hat, verlässt die Karte wieder.

## Weitergeben

Die Bilder in `Textures of the game` gehören zum Spiel, und ebenso ein Paket, das daraus
gemacht ist, auch vergrößert. Behalte sie auf deinem Rechner und gib sie nicht weiter.
