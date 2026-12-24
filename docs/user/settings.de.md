# Einstellungen

[English](settings.md)

Die Einstellungen findest du an zwei Stellen. Der Launcher hat sie, bevor das Spiel
startet. Im Spiel stehen sie in Harrys Notizbuch: Hauptmenü oder Pausenmenü, dann
"Optionen", dann ganz oben "Found Expedition". Eine Änderung gilt sofort und bleibt
für den nächsten Start.

Beide haben dieselben Seiten. Im Notizbuch liegen Anzeige, Grafik und Effekte hinter
"Bild", im Launcher sind alle Schilder an einem Pfosten.

Die Tasten zum Spielen haben [eine eigene Seite](controls.de.md). Vier weitere wirken beim Spielen:

| Taste | Was sie tut |
|---|---|
| F9 | schaltet zum nächsten [Texturpaket](texture-packs.de.md#eins-auswählen), nach dem letzten aus |
| F10 | schaltet zwischen dem Bild von 2004 und deinem um |
| F11 oder Alt+Enter | schaltet zwischen Fenster und Vollbild um |
| F3 | zeigt oben links die Bildrate, unter Windows auch, wie viel Speicher der Grafikkarte das Spiel belegt |

## Bildstufen

"Bild" auf der Seite Grafik setzt mehrere Einstellungen auf einmal. Änderst du eine
davon selbst, steht dort "Eigenes".

| Stufe | Auflösung | Glatte Kanten | Scharfe Texturen | Schärfe | Bloom | Ferne Details |
|---|---|---|---|---|---|---|
| Original | wie auf der Xbox | aus | aus | aus | aus | wie auf der Xbox |
| Schön | so groß wie das Fenster | 4x | 16x | leicht | aus | mehr |
| Maximal | so groß wie das Fenster | 8x | 16x | leicht | sanft | maximal |

Auf Android hat "Schön" 1440 Zeilen und 2x glatte Kanten, das schont den Akku. Eine neue
Installation beginnt damit; was du schon eingestellt hast, bleibt.

"Original" ist das Bild der Xbox: Die Einstellungen von Grafik und Effekte und das
Breitbild ändern es nicht. Auch Texturpakete bleiben dann weg.

## Anzeige

| Einstellung | Auswahl | Was sie tut |
|---|---|---|
| Anzeigemodus | Fenster, randlos, Vollbild | randlos ist ein Fenster, so groß wie der Bildschirm |
| Bildrate | original, 60, 120, 144, 240, unbegrenzt | Bilder pro Sekunde statt der 50 oder 60 von 2004. Unbegrenzt sind so viele, wie dein Rechner schafft, bis 1000. Harry läuft und springt so schnell wie vorher, und die Uhr des Spiels geht richtig. Mit VSync zeigt der Bildschirm nicht mehr Bilder als seine eigene Rate |
| VSync | an, aus | an wartet bei jedem Bild auf den Bildschirm, damit es nie reißt. Aus zeigt jedes Bild sofort: weniger Verzögerung, aber es kann reißen |
| Breitbild | an, aus | zeigt links und rechts mehr, statt zu verzerren. Die Lebensanzeige rückt in die Ecken, Filme bleiben 4:3 |
| Bildrate zeigen | aus, an | Bilder pro Sekunde und die Arbeit des Renderers oben links im Spiel |
| Fenstergröße | Größen deines Bildschirms | so groß geht das Fenster auf. Nur im Launcher |
| Grafik-API | automatisch, Vulkan, DirectX 12 | automatisch nimmt zuerst Vulkan. Wechsle, wenn das Bild Fehler hat. Nur im Launcher, und nur wo beides läuft, also unter Windows |

## Grafik

| Einstellung | Auswahl | Was sie tut |
|---|---|---|
| Bild | original, schön, maximal, eigenes | die [Stufen](#bildstufen) oben |
| Auflösung | Bildschirm, 480 bis 3840 Zeilen | wie viele Zeilen das Bild hat. Bildschirm richtet sich nach dem Fenster |
| Glatte Kanten | aus, 2x, 4x, 8x | nimmt Kanten die Treppen, auch bei Blättern und Gras. Mehr kostet mehr von der Grafikkarte |
| Scharfe Texturen | aus, 2x bis 16x | hält Böden und Wände auch in der Ferne scharf |
| Ferne Details | normal, mehr, maximal | das Spiel tauscht Figuren, Pflanzen und Plattformen in der Ferne gegen einfachere Modelle. Mehr und maximal halten die genauen länger. Auf maximal zeichnet das Level Mama-Oullo-Turm ein Drittel mehr pro Bild |
| Texturpakete | aus, alle, jedes einzeln | welches deiner [Texturpakete](texture-packs.de.md) seine Bilder anstelle der Texturen des Spiels zeichnet |

## Effekte

Sie wirken auf das Bild der Welt, bevor die Lebensanzeige darüber gezeichnet wird. Die
Anzeige, Menüs und Texte bleiben, wie sie sind.

| Einstellung | Auswahl | Was sie tut |
|---|---|---|
| Schärfe | aus, leicht, stark | holt die feinen Einzelheiten der Texturen heraus. Kein Pixel wird heller oder dunkler als seine Nachbarn, so bekommen Kanten keinen hellen oder dunklen Saum |
| Bloom | aus, sanft, stark | helle Stellen wie Himmel, Feuer und Licht strahlen etwas in ihre Umgebung |
| Farben | normal, kräftiger, lebhaft | mehr Farbe und Kontrast. Das ändert den Look des Spiels, deshalb setzt keine Stufe es |

## Ton

| Einstellung | Auswahl | Was sie tut |
|---|---|---|
| Tonmodus | automatisch, Stereo, Surround 5.1, Pro Logic II, Mono | automatisch gibt Geräten mit sechs oder mehr Kanälen und Kopfhörern mit Raumklang in Windows Surround 5.1, allen anderen Stereo. Pro Logic II packt Surround in zwei Kanäle, die ein Receiver wieder auspackt |
| Hall | aus, wie der Ort, stark | Geräusche bekommen den Hall des Ortes, an dem Harry ist: kurz im offenen Dschungel und in Dörfern, länger in Tempeln, am längsten in Höhlen, und in den offenen Schneetälern ein Echo, das später kommt. Die Musik bleibt, wie sie ist. Auf der Xbox hatte das Spiel keinen Hall |

## Steuerung

| Einstellung | Auswahl | Was sie tut |
|---|---|---|
| Tastatur | Found Expedition, PC 2004, eigenes | die [Tasten](controls.de.md). Found Expedition hat die der PC-Version und neue daneben, PC 2004 nur die alten, ohne Maus. Eigenes ist, was du daraus gemacht hast |
| Tasten belegen | | jede Taste und jede Taste eines Controllers einzeln. Nur im Launcher |
| Maus dreht die Kamera | an, aus | aus überlässt die Kamera dem Spiel, und die Maus bleibt frei |
| Mausgeschwindigkeit | 25 bis 300 Prozent | wie weit sich Kamera und Schleuder mit der Maus drehen |
| Hoch und runter | normal, umgekehrt | umgekehrt schaut nach unten, wenn du die Maus von dir weg bewegst |
| Kamera kehrt zurück | nie, nach 1 bis 10 Sekunden | wann das Spiel die Kamera wieder dreht, nachdem du die Maus bewegt hast. Im Notizbuch steht es unter "Spiel" |
| Tastenbilder | Controller, original, Xbox, PlayStation, Switch, GameCube | die Tasten, die die Hinweise zeigen. Controller richtet sich nach dem, mit dem du spielst: Ein PlayStation-Controller bekommt seine eigenen Zeichen, ein Xbox-Controller LB, RB, LT und RT statt Schwarz, Weiß, L und R von 2004, ein Switch-Controller A, B, X und Y, wo sie dort liegen, mit L, R, ZL, ZR, Plus und Minus, ein GameCube-Controller die Zeichen der GameCube-Version, die auch auf deiner Disc sind. Spielst du mit Tastatur und Maus, zeigen die Hinweise diese |
| Touch-Knöpfe, Deckkraft, Wischen, Knöpfe | 70 bis 140, 20 bis 100, 25 bis 300 Prozent; rechts, links | auf Android: wie groß und wie kräftig die [Knöpfe auf dem Bildschirm](controls.de.md#touch) sind, wie weit ein Wischen die Kamera dreht, und ihre Seite |
| Umdrehen | original, sofort | Harry dreht sich sofort um, wenn du den Stick zurückziehst, ohne den Bogen des Originals |

## Spiel

| Einstellung | Auswahl | Was sie tut |
|---|---|---|
| Laufen | normal, schneller, viel schneller | Harry läuft, schleicht, rollt und bewegt sich in der Luft 15 oder 30 Prozent schneller |
| Springen | normal, höher, viel höher | Harry springt 15 oder 30 Prozent höher |
| Fallschaden | normal, weniger, keiner | der Wert des Spiels, wie lange Harry fallen darf, bevor es wehtut: doppelt so lange oder ohne Grenze |
| Kamera | normal, weiter weg, viel weiter weg | die Kamera folgt 20 oder 40 Prozent weiter hinter Harry |

## Cheats

Das Spiel hat eigene Cheats, die eine Tastenfolge auf dem Titelbild einschaltet. Hier
sind sie Einstellungen. "Aus" überlässt einen Cheat dem Spiel, die Codes auf dem
Titelbild funktionieren also weiter.

| Einstellung | Auswahl | Was sie tut |
|---|---|---|
| Kleidung | aus, Nicole, Ureinwohner, Retro-Harry | Harry sieht aus wie Nicole, wie ein Ureinwohner oder wie der Harry von 1982. Gilt ab dem nächsten Level, das lädt |
| Spieltempo | aus, langsam, sehr langsam, schnell | das ganze Spiel läuft langsamer oder schneller |
| Feldflasche | aus, unerschöpflich | die Feldflasche wird nie leer |
| Hyperschlag | aus, an | schaltet den Hyperschlag-Cheat des Spiels ein |
| Stinkbomben | aus, an | Harry bekommt Stinkbomben |
| Atari-Spiele | aus, freigeschaltet | Pitfall! und Pitfall II erscheinen im Hauptmenü |

## System

| Einstellung | Auswahl | Was sie tut |
|---|---|---|
| Start | komplett, schnell | schnell geht direkt zum Titel, ohne Rechtshinweis, Logos und Film |
| Texturen speichern | aus, an | schreibt jede Textur, die das Spiel zeigt, einmal in den Ordner "Textures of the game", um daraus [ein Paket zu machen](texture-packs.de.md) |
| Loglevel | Trace bis Error | wie viel ins Log kommt. Trace schreibt alles, Error nur Abstürze und Fehler |
| Discord Presence | aus, an | dein Discord-Profil zeigt das Level und wie viel du geschafft hast. Nur im Launcher |
| Updates | aus, stabil, Nightly | sucht bei jedem Start auf GitHub. Nightly bekommt jede Änderung sofort. Nur im Launcher |
| Sprache | English, Deutsch | die Sprache des Launchers. Das Spiel spricht die Sprache seiner Disc. Nur im Launcher |
