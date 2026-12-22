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

Der Dateiname ist der Name der Textur.

## Eins auswählen

F9 schaltet beim Spielen um: jedes Paket einzeln, bei mehreren auch alle zusammen, und
aus. Oben erscheint der Name des Pakets. Dieselbe Auswahl steht im Notizbuch bei
"Texturpakete" auf der Seite "Grafik" und im Launcher auf der Seite "Bild". Bei "Alle"
zählt das nach dem Namen erste Paket, wenn mehrere dieselbe Textur ändern. Das Bild von
2004 (F10) hat keine Pakete.

Beim Umschalten auf ein Paket werden seine Bilder neu gelesen, ein geändertes Bild siehst
du also ohne Neustart. Ein neuer Paketordner steht erst nach einem Neustart in der Liste.

## Eins vom Launcher machen lassen

"Texturen remastern" im Launcher, unter Werkzeuge und dann Texturen, macht ein Paket mit
allen Texturen deiner Disc in vierfacher Größe. Das übernimmt eine KI auf deiner Grafikkarte.

1. Wähle ein Modell. Mit mehreren Paketen zeigt F9 beim Spielen den Unterschied.

   | Modell | Wie es ist |
   |---|---|
   | UltraSharp | scharf und klar, erfindet wenig |
   | HDCube 3 | für Texturen von GameCube-Spielen gemacht, nimmt das Muster der Kompression heraus |
   | Remacri | am schärfsten, erfindet am meisten |
   | Nomos8kSC | weich und sauber, am nächsten am Original |

2. "Herunterladen und testen" holt das Modell und das Programm Real-ESRGAN, 76 bis 108 MB,
   und probiert beide auf deiner Grafikkarte aus. Danach steht da, ob sie funktionieren und
   wie lange es dauern wird.
3. "Starten". Du kannst jederzeit abbrechen, beim nächsten Mal geht es dort weiter.

Ein Update des Programms ändert deine Pakete nie. Lässt sich ein Paket aus einer älteren
Version verbessern, steht das im Launcher unter Spielen und auf der Seite des Pakets:
"Auffrischen" macht nur die Texturen neu, die jetzt anders entstehen. Bilder, die du selbst
geändert hast, gehören in ein eigenes Paket, sonst können sie dabei ersetzt werden.

Du brauchst eine Grafikkarte mit Vulkan und 2 GB freien Platz. Auf einer RTX 4080 dauert ein
Paket etwa fünf Minuten, auf kleinen Karten kann es eine Stunde und mehr sein. UltraSharp,
HDCube 3 und Remacri sind nicht für kommerzielle Zwecke (CC BY-NC-SA 4.0), Nomos8kSC darf man
für alles nutzen (CC BY 4.0).

## Pakete verwalten

"Texturpakete verwalten", unter Werkzeuge und dann Texturen, zeigt deine Pakete mit ihrer
Größe. Wähle eins, um es ein- oder auszuschalten, ein unfertiges weiterzumachen, seinen Ordner
zu öffnen oder es zu löschen. Ein gelöschtes Paket ist endgültig weg, die Texturen des Spiels
bleiben.

## Selbst ein Paket machen

1. Wähle im Launcher unter Werkzeuge und dann Texturen "Alle Texturen speichern": Jede Textur der Disc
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
