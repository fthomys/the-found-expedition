#ifndef FOUND_EXPEDITION_LAUNCHER_TEXTS_H
#define FOUND_EXPEDITION_LAUNCHER_TEXTS_H

/* One row a text, English and German side by side. Both take the same arguments. */
#define LAUNCHER_TEXTS(X) \
    X(T_LANGUAGE, "Language: English", "Sprache: Deutsch") \
    X(T_WELCOME, "Before we set off", "Bevor es losgeht") \
    X(T_RECOMPILATION, "Static recompilation of", "Statische Rekompilierung von") \
    X(T_WELCOME_TEXT, \
      "The Found Expedition plays Pitfall: The Lost Expedition from your own Xbox disc. " \
      "Choose the image of your disc, an .iso file. The German, French, European and US versions work.", \
      "The Found Expedition spielt Pitfall: The Lost Expedition von deiner eigenen Xbox-Disc. " \
      "Wähle das Abbild deiner Disc, eine .iso-Datei. Es gehen die deutsche, die französische, " \
      "die europäische und die US-Version.") \
    X(T_WELCOME_TIME, \
      "The game is then prepared for this computer. That takes some minutes, once for each disc, " \
      "and about 1.5 GB of space.", \
      "Danach wird das Spiel für diesen Computer vorbereitet. Das dauert einige Minuten, einmal pro " \
      "Disc, und braucht etwa 1,5 GB Platz.") \
    X(T_CHOOSE, "Choose disc image", "Disc-Abbild wählen") \
    X(T_IMAGES, "Disc images", "Disc-Abbilder") \
    X(T_ALL_FILES, "All files", "Alle Dateien") \
    X(T_QUIT, "Quit", "Beenden") \
    X(T_DISCS, "Your discs", "Deine Discs") \
    X(T_GERMANY, "Germany", "Deutschland") \
    X(T_EUROPE, "Europe", "Europa") \
    X(T_USA, "USA", "USA") \
    X(T_FRANCE, "France", "Frankreich") \
    X(T_IN_GERMAN, "German", "Deutsch") \
    X(T_IN_ENGLISH, "English", "Englisch") \
    X(T_IN_FRENCH, "French", "Französisch") \
    X(T_ADD, "Add a disc", "Disc hinzufügen") \
    X(T_PLAY, "Play", "Spielen") \
    X(T_SETTINGS, "Settings", "Einstellungen") \
    X(T_CONTROLS, "Controls", "Steuerung") \
    X(T_SYSTEM, "System", "System") \
    X(T_SOUND, "Sound", "Ton") \
    X(T_SOUND_MODE, "Sound mode", "Tonmodus") \
    X(T_SOUND_MODE_HINT, "Automatic gives surround 5.1 to a device with six channels or more and to headphones "\
      "with spatial sound on in Windows, stereo to the rest. A change counts at once.", \
      "Automatisch gibt Geräten mit sechs oder mehr Kanälen und Kopfhörern mit Raumklang in Windows "\
      "Surround 5.1, allen anderen Stereo. Ein Wechsel gilt sofort.") \
    X(T_STEREO, "Stereo", "Stereo") \
    X(T_SURROUND, "Surround 5.1", "Surround 5.1") \
    X(T_PRO_LOGIC, "Pro Logic II", "Pro Logic II") \
    X(T_MONO, "Mono", "Mono") \
    X(T_PICTURE, "Picture", "Bild") \
    X(T_PICTURE_HINT, "How much better than on the Xbox it looks.", "Wie viel schöner als auf der Xbox es aussieht.") \
    X(T_ORIGINAL, "Original", "Original") \
    X(T_FULL, "Full", "Komplett") \
    X(T_GOOD, "Good", "Schön") \
    X(T_BEST, "Best", "Maximal") \
    X(T_OWN, "Custom", "Eigenes") \
    X(T_RESOLUTION, "Resolution", "Auflösung") \
    X(T_RESOLUTION_HINT, "Lines of the picture. Screen follows the size of the window.", \
      "Zeilen des Bildes. Bildschirm richtet sich nach dem Fenster.") \
    X(T_SCREEN, "Screen", "Bildschirm") \
    X(T_EDGES, "Smooth edges", "Glatte Kanten") \
    X(T_EDGES_HINT, "Takes the steps out of edges, leaves and grass included.", \
      "Nimmt Kanten die Treppen, auch bei Blättern und Gras.") \
    X(T_TEXTURES, "Sharp textures", "Scharfe Texturen") \
    X(T_TEXTURES_HINT, "Keeps floors and walls sharp in the distance.", \
      "Hält Böden und Wände auch in der Ferne scharf.") \
    X(T_WIDESCREEN, "Widescreen", "Breitbild") \
    X(T_WIDESCREEN_HINT, "Shows more to the left and right instead of stretching.", \
      "Zeigt links und rechts mehr, statt zu verzerren.") \
    X(T_DISPLAY, "Display mode", "Anzeigemodus") \
    X(T_DISPLAY_HINT, "Borderless is a window as large as the screen. F11 switches while playing.", \
      "Randlos ist ein Fenster, so groß wie der Bildschirm. Im Spiel schaltet F11 um.") \
    X(T_IN_WINDOW, "Window", "Fenster") \
    X(T_BORDERLESS, "Borderless", "Randlos") \
    X(T_WHOLE_SCREEN, "Full screen", "Vollbild") \
    X(T_WINDOW_SIZE, "Window size", "Fenstergröße") \
    X(T_WINDOW_SIZE_HINT, "The window opens at this size.", "So groß geht das Fenster auf.") \
    X(T_GRAPHICS, "Graphics API", "Grafik-API") \
    X(T_GRAPHICS_HINT, "Automatic takes Vulkan first. Change it if the picture has faults.", \
      "Automatisch nimmt zuerst Vulkan. Wechsle, wenn das Bild Fehler hat.") \
    X(T_AUTOMATIC, "Automatic", "Automatisch") \
    X(T_START, "Start", "Start") \
    X(T_START_HINT, "Quick goes straight to the title, without logos and film.", \
      "Schnell geht direkt zum Titel, ohne Logos und Film.") \
    X(T_QUICK, "Quick", "Schnell") \
    X(T_TURNING, "Turning round", "Umdrehen") \
    X(T_TURNING_HINT, "How fast Harry changes direction while running.", "Wie schnell Harry beim Laufen die Richtung wechselt.") \
    X(T_AT_ONCE, "At once", "Sofort") \
    X(T_FRAMES, "Frame rate", "Bildrate") \
    X(T_FRAMES_HINT, "Frames a second in place of the 50 or 60 of 2004. Unlimited is as many as the computer " \
      "manages, up to 1000.", \
      "Bilder pro Sekunde statt der 50 oder 60 von 2004. Unbegrenzt sind so viele, wie der Rechner schafft, " \
      "bis 1000.") \
    X(T_UNLIMITED, "Unlimited", "Unbegrenzt") \
    X(T_VSYNC, "VSync", "VSync") \
    X(T_VSYNC_HINT, "On waits for the screen, so the picture never tears. Off shows each one at once.", \
      "An wartet auf den Bildschirm, damit das Bild nie reißt. Aus zeigt jedes sofort.") \
    X(T_DISCORD_PROFILE, "Discord Presence", "Discord Presence") \
    X(T_DISCORD_HINT, "Your Discord profile shows the level and how much you have done.", \
      "Dein Discord-Profil zeigt das Level und wie viel du geschafft hast.") \
    X(T_FRAME_RATE, "Show frame rate", "Bildrate zeigen") \
    X(T_FRAME_RATE_HINT, "Frames a second and the renderer's work at the top left of the game. F3 switches it while playing.", \
      "Bilder pro Sekunde und die Arbeit des Renderers oben links im Spiel. F3 schaltet beim Spielen um.") \
    X(T_UPDATES, "Updates", "Updates") \
    X(T_UPDATES_HINT, \
      "Checks GitHub at every start. Nightly gets every change right away.", \
      "Sucht bei jedem Start auf GitHub. Nightly bekommt jede Änderung sofort.") \
    X(T_STABLE, "Stable", "Stabil") \
    X(T_NIGHTLY, "Nightly", "Nightly") \
    X(T_LOG_LEVEL, "Log level", "Loglevel") \
    X(T_LOG_LEVEL_HINT, \
      "How much goes into the log. Trace writes everything, Error only crashes and faults.", \
      "Wie viel ins Log kommt. Trace schreibt alles, Error nur Abstürze und Fehler.") \
    X(T_NEW_VERSION, "New version", "Neue Version") \
    X(T_INSTALL, "Install", "Installieren") \
    X(T_LOADING, "Downloading", "Wird heruntergeladen") \
    X(T_INSTALLING, "Installing", "Wird installiert") \
    X(T_MEGABYTES, "%d of %d MB", "%d von %d MB") \
    X(T_STARTS_AGAIN, \
      "The Found Expedition restarts afterwards. Discs and saved games are kept.", \
      "Danach startet The Found Expedition neu. Discs und Spielstände bleiben erhalten.") \
    X(T_NOT_UPDATED, \
      "The update failed. Your current version is unchanged.", \
      "Das Update ist fehlgeschlagen. Deine jetzige Version ist unverändert.") \
    X(T_OFF, "Off", "Aus") \
    X(T_ON, "On", "An") \
    X(T_LANGUAGE_CAPTION, "Language", "Sprache") \
    X(T_LANGUAGE_NAME, "English", "Deutsch") \
    X(T_LANGUAGE_HINT, "The language of the launcher. The game speaks the one of its disc.", \
      "Die Sprache des Launchers. Das Spiel spricht die seiner Disc.") \
    X(T_SAVES, "Saved games", "Spielstände") \
    X(T_SAVES_FILES, "Saved games", "Spielstände") \
    X(T_EMPTY, "empty", "leer") \
    X(T_UNKNOWN_LEVEL, "Unknown level", "Unbekanntes Level") \
    X(T_SAVE_DETAILS, "%u %%, %u:%02u h", "%u %%, %u:%02u h") \
    X(T_IMPORT, "Import a saved game", "Spielstand importieren") \
    X(T_IMPORT_HINT, \
      "To import: save.dat of an Xbox, or a memory card (.ps2, .psu) or PitfallSave1 of a PlayStation 2.", \
      "Zum Importieren: save.dat der Xbox, Speicherkarte (.ps2, .psu) oder PitfallSave1 der PlayStation 2.") \
    X(T_BACKUPS, "Backups", "Sicherungen") \
    X(T_BACKUPS_HINT, "Choose one to put it back into a place.", \
      "Wähle eine aus, um sie auf einen Platz zurückzuholen.") \
    X(T_NO_BACKUPS, \
      "There are none yet. Each time a place is saved over, what was there is kept here.", \
      "Es gibt noch keine. Immer wenn ein Platz überschrieben wird, kommt der alte Stand hierher.") \
    X(T_OLDER, "Older ones", "Ältere") \
    X(T_FOLDER, "Open the folder", "Ordner öffnen") \
    X(T_WHICH_SAVE, "Which one?", "Welcher Stand?") \
    X(T_WHICH_PLACE, "Into which place?", "Auf welchen Platz?") \
    X(T_PLACE_KEPT, "What is in that place now goes to the backups.", \
      "Was jetzt auf dem Platz liegt, kommt zu den Sicherungen.") \
    X(T_NO_SAVES, \
      "There is no saved game of Pitfall: The Lost Expedition in this file, or it is damaged.", \
      "In dieser Datei ist kein Spielstand von Pitfall: The Lost Expedition, oder sie ist beschädigt.") \
    X(T_SAVE_FAILED, \
      "The saved game could not be written. The place is unchanged.", \
      "Der Spielstand ließ sich nicht schreiben. Der Platz ist unverändert.") \
    X(T_DISCORD, "Join Discord", "Zum Discord") \
    X(T_PREPARING, "Preparing", "Vorbereitung") \
    X(T_READ, "Reading the disc", "Disc lesen") \
    X(T_UNPACK, "Copying the disc", "Disc kopieren") \
    X(T_ANALYSE, "Finding the game's code", "Code des Spiels finden") \
    X(T_TRANSLATE, "Translating it", "Code übersetzen") \
    X(T_COMPILE, "Building it for this computer", "Für diesen Computer bauen") \
    X(T_MINUTES, "about %d minutes left", "noch etwa %d Minuten") \
    X(T_MINUTE, "about a minute left", "noch etwa eine Minute") \
    X(T_SECONDS, "less than a minute left", "noch weniger als eine Minute") \
    X(T_ONCE, \
      "Needed once for each disc. A quarter of the processor stays free for other programs.", \
      "Nur einmal pro Disc nötig. Ein Viertel des Prozessors bleibt für andere Programme frei.") \
    X(T_AFTER_UPDATE, \
      "The program is newer than the prepared disc, so the disc has to be prepared again. Saved games " \
      "and settings are kept.", \
      "Das Programm ist neuer als die vorbereitete Disc, deshalb muss sie neu vorbereitet werden. " \
      "Spielstände und Einstellungen bleiben erhalten.") \
    X(T_CANCEL, "Cancel", "Abbrechen") \
    X(T_FAILED, "That did not work", "Das hat nicht geklappt") \
    X(T_NO_FILE, \
      "This file cannot be read. If it is on a network drive or an external disk, check that the drive is " \
      "connected, then choose the file again.", \
      "Diese Datei lässt sich nicht lesen. Liegt sie auf einem Netzlaufwerk oder einer externen Festplatte, " \
      "prüfe, ob das Laufwerk verbunden ist, und wähle die Datei noch einmal aus.") \
    X(T_NOT_A_DISC, \
      "This file is not the image of an Xbox disc. Images of a PC or PlayStation version do not work either.", \
      "Diese Datei ist kein Abbild einer Xbox-Disc. Auch Abbilder der PC- oder PlayStation-Version gehen nicht.") \
    X(T_UNKNOWN_DISC, \
      "This is an Xbox disc, but not one of the four versions this program knows: Germany, France, Europe " \
      "and USA. Most changed copies do not work either.", \
      "Das ist eine Xbox-Disc, aber keine der vier Versionen, die dieses Programm kennt: Deutschland, " \
      "Frankreich, Europa und USA. Auch die meisten veränderten Kopien gehen nicht.") \
    X(T_NO_SPACE, "There is not enough free space. 2 GB are needed.", \
      "Es ist nicht genug Platz frei. Gebraucht werden 2 GB.") \
    X(T_PREPARE_FAILED, "Preparing the disc stopped with an error. The log says more.", \
      "Das Vorbereiten der Disc ist mit einem Fehler abgebrochen. Mehr steht im Protokoll.") \
    X(T_NO_TOOLS, "A part of the program is missing. Install it again.", \
      "Ein Teil des Programms fehlt. Installiere es neu.") \
    X(T_GAME_FAILED, "The game ended with an error (%d). The log says more.", \
      "Das Spiel ist mit einem Fehler beendet worden (%d). Mehr steht im Protokoll.") \
    X(T_MISSING, "Missing: %s", "Es fehlt: %s") \
    X(T_OPEN_LOG, "Open the log", "Protokoll öffnen") \
    X(T_TOOLS, "Tools", "Werkzeuge") \
    X(T_TOOLS_TEXT, "Prepare a disc again, make and open textures, open the user folder and the log, look for " \
      "a new version.", \
      "Eine Disc neu vorbereiten, Texturen machen und öffnen, den Benutzerordner und das Protokoll öffnen, " \
      "nach einer neuen Version suchen.") \
    X(T_PREPARE_AGAIN, "Prepare the disc again", "Disc neu vorbereiten") \
    X(T_OPEN_USER_FOLDER, "Open the user folder", "Benutzerordner öffnen") \
    X(T_MANAGE_PACKS, "Manage texture packs", "Texturpakete verwalten") \
    X(T_MANAGE_TEXT, "Choose a pack to switch it on or off, bring it up to date or delete it.", \
      "Wähle ein Paket, um es ein- oder auszuschalten, aufzufrischen oder zu löschen.") \
    X(T_NO_PACKS_YET, "There is no texture pack yet. \"Remaster the textures\" makes one, and a folder with " \
      "pictures of your own is one as well.", \
      "Es gibt noch kein Texturpaket. \"Texturen remastern\" macht eins, und auch ein Ordner mit eigenen " \
      "Bildern ist eins.") \
    X(T_PACK, "Texture pack", "Texturpaket") \
    X(T_COUNTING, "Being counted", "Wird gezählt") \
    X(T_PICTURES, "%d pictures", "%d Bilder") \
    X(T_ONE_PICTURE, "1 picture", "1 Bild") \
    X(T_IS_ON, "on", "an") \
    X(T_OLDER_VERSION, "older version", "ältere Version") \
    X(T_NOT_FINISHED, "not finished", "nicht fertig") \
    X(T_OLDER_TEXT, "%d textures are from an older version and look better when they are made again. The others " \
      "stay as they are.", \
      "%d Texturen sind aus einer älteren Version und sehen neu gemacht besser aus. Die anderen bleiben, wie sie " \
      "sind.") \
    X(T_MISSING_TEXT, "%d textures of the disc are not in it yet.", "%d Texturen der Disc fehlen noch darin.") \
    X(T_BRING_UP_TO_DATE, "Bring it up to date", "Auffrischen") \
    X(T_GO_ON, "Go on with it", "Weitermachen") \
    X(T_SWITCH_ON, "Switch it on", "Einschalten") \
    X(T_ONLY_THIS, "Switch on only this one", "Nur dieses einschalten") \
    X(T_SWITCH_OFF, "Switch it off", "Ausschalten") \
    X(T_DELETE, "Delete", "Löschen") \
    X(T_DELETE_PACK, "Delete this pack?", "Paket löschen?") \
    X(T_DELETE_TEXT, "It goes for good, with all pictures in its folder. The game's own textures stay.", \
      "Es wird endgültig gelöscht, mit allen Bildern in seinem Ordner. Die Texturen des Spiels bleiben.") \
    X(T_KEEP, "Keep it", "Behalten") \
    X(T_DELETING, "Being deleted", "Wird gelöscht") \
    X(T_NOT_DELETED, "A part of the pack is still there. Close programs that have a picture of it open and try again.", \
      "Ein Teil des Pakets ist noch da. Schließe Programme, in denen ein Bild daraus offen ist, und versuche es " \
      "noch einmal.") \
    X(T_MORE, "More", "Weitere") \
    X(T_OK, "OK", "OK") \
    X(T_OLDER_PACK, "Bring your texture pack up to date", "Texturpaket auffrischen") \
    X(T_TEXTURES_PAGE, "Textures", "Texturen") \
    X(T_TEXTURES_TEXT, "Make a sharper texture pack from your disc, or save its textures and change them yourself.", \
      "Aus deiner Disc ein schärferes Texturpaket machen, oder ihre Texturen speichern und selbst ändern.") \
    X(T_REMASTER, "Remaster the textures", "Texturen remastern") \
    X(T_REMASTER_TEXT, "Makes a texture pack from your disc, four times as large, with an AI on your graphics card.", \
      "Macht aus deiner Disc ein Texturpaket, viermal so groß, mit einer KI auf deiner Grafikkarte.") \
    X(T_MODEL, "Model", "Modell") \
    X(T_MODEL_FROM, "%s by %s, %s.", "%s von %s, %s.") \
    X(T_MODEL_NOT_SOLD, "%s by %s, %s: not for commercial use.", "%s von %s, %s: nicht für kommerzielle Zwecke.") \
    X(T_ABOUT_ULTRASHARP, "Sharp and clear, invents little.", "Scharf und klar, erfindet wenig.") \
    X(T_ABOUT_HDCUBE, "Made for the textures of GameCube games. Takes the pattern of the compression out.", \
      "Für Texturen von GameCube-Spielen gemacht. Nimmt das Muster der Kompression heraus.") \
    X(T_ABOUT_REMACRI, "The sharpest, invents the most.", "Am schärfsten, erfindet am meisten.") \
    X(T_ABOUT_NOMOS, "Soft and clean, closest to the original.", "Weich und sauber, am nächsten am Original.") \
    X(T_WILL_LOAD, "Downloads %d MB: the model, and Real-ESRGAN, which runs it.", \
      "Lädt %d MB herunter: das Modell und Real-ESRGAN, das es ausführt.") \
    X(T_ALL_LOADED, "Everything for it is downloaded.", "Alles dafür ist schon heruntergeladen.") \
    X(T_LOAD_AND_TEST, "Download and test", "Herunterladen und testen") \
    X(T_TEST, "Test", "Testen") \
    X(T_UNPACKING, "Unpacking", "Wird entpackt") \
    X(T_TESTING, "Testing card and model", "Karte und Modell im Test") \
    X(T_CARD, "Graphics card", "Grafikkarte") \
    X(T_WORKS, "works", "funktioniert") \
    X(T_WORK_AHEAD, "%d textures, %s. Up to 2 GB of space are needed.", \
      "%d Texturen, %s. Bis zu 2 GB Platz werden gebraucht.") \
    X(T_ABOUT_MINUTES, "about %d minutes", "etwa %d Minuten") \
    X(T_ABOUT_A_MINUTE, "about a minute", "etwa eine Minute") \
    X(T_LONG, "This card is slow for it. You can stop at any time and go on later.", \
      "Die Karte ist dafür langsam. Du kannst jederzeit abbrechen und später weitermachen.") \
    X(T_START_IT, "Start", "Starten") \
    X(T_REMASTERING, "Remastering", "Texturen werden remastert") \
    X(T_TEXTURES_DONE, "%d of %d textures", "%d von %d Texturen") \
    X(T_GOES_ON, "When you cancel, what is done stays, and the next time goes on from there.", \
      "Wenn du abbrichst, bleibt das Fertige, und beim nächsten Mal geht es dort weiter.") \
    X(T_PACK_READY, "The pack \"%s\" is ready and switched on. F9 switches packs while playing.", \
      "Das Paket \"%s\" ist fertig und eingeschaltet. F9 schaltet Pakete beim Spielen um.") \
    X(T_AGAIN, "Try again", "Noch einmal") \
    X(T_NO_UPSCALER, "Real-ESRGAN has no program for this system.", \
      "Real-ESRGAN hat kein Programm für dieses System.") \
    X(T_NO_NET, "The download did not work.", "Das Herunterladen hat nicht geklappt.") \
    X(T_BAD_FILE, "What was downloaded is not the file it should be. It was thrown away.", \
      "Heruntergeladen wurde nicht die richtige Datei. Sie ist wieder gelöscht.") \
    X(T_NOT_UNPACKED, "Real-ESRGAN could not be unpacked. On Linux, install unzip.", \
      "Real-ESRGAN ließ sich nicht entpacken. Unter Linux hilft es, unzip zu installieren.") \
    X(T_NO_CARD, "No graphics card with Vulkan was found. A new driver may help.", \
      "Keine Grafikkarte mit Vulkan gefunden. Ein neuer Treiber kann helfen.") \
    X(T_SOFTWARE_CARD, "Only the processor could do it here, and that would take days. A driver for the graphics " \
      "card may be missing.", \
      "Hier könnte es nur der Prozessor, und das würde Tage dauern. Vielleicht fehlt der Treiber der " \
      "Grafikkarte.") \
    X(T_TOO_SLOW, "The graphics card was not through with the test after three minutes. It is too slow for this.", \
      "Die Grafikkarte war nach drei Minuten nicht mit dem Test fertig. Sie ist dafür zu langsam.") \
    X(T_WRONG_PICTURE, "The graphics card runs the model, but its pictures come out wrong. A new driver or the " \
      "other model may help.", \
      "Die Grafikkarte führt das Modell aus, aber die Bilder kommen falsch heraus. Ein neuer Treiber oder das " \
      "andere Modell kann helfen.") \
    X(T_UPSCALER_ENDED, "Real-ESRGAN stopped before it was through.", \
      "Real-ESRGAN hat aufgehört, bevor es fertig war.") \
    X(T_DISC_UNREADABLE, "The textures of the disc cannot be read.", \
      "Die Texturen der Disc lassen sich nicht lesen.") \
    X(T_CANNOT_WRITE, "A file could not be written.", "Eine Datei ließ sich nicht schreiben.") \
    X(T_PACKS, "Texture packs", "Texturpakete") \
    X(T_PACKS_HINT, "Which folder in Texture packs replaces the game's textures. F9 switches while playing.", \
      "Welcher Ordner in Texture packs die Texturen des Spiels ersetzt. F9 schaltet beim Spielen um.") \
    X(T_ALL_PACKS, "All", "Alle") \
    X(T_NO_PACKS, "None there", "Keine da") \
    X(T_WRITE_ALL, "Save all textures", "Alle Texturen speichern") \
    X(T_WRITING_ALL, "Saving textures: %d of %d", "Speichere Texturen: %d von %d") \
    X(T_WRITTEN_ALL, "%d new textures", "%d neue Texturen") \
    X(T_WRITE_ALL_FAILED, "The disc could not be read. The log says more.", \
      "Die Disc ließ sich nicht lesen. Mehr im Protokoll.") \
    X(T_OPEN_WRITTEN, "Open the game's textures", "Texturen des Spiels öffnen") \
    X(T_LOOK_FOR_UPDATE, "Look for a new version", "Nach neuer Version suchen") \
    X(T_LOOKING, "Looking on GitHub", "Suche auf GitHub") \
    X(T_NEWEST, "This is the newest version.", "Das ist die neueste Version.") \
    X(T_KEPT_UP_TO_DATE, "RecompLauncher keeps this up to date.", "RecompLauncher hält das aktuell.") \
    X(T_UPDATES_ARE_OFF, "Updates are off on the page System.", "Updates sind auf der Seite System aus.") \
    X(T_BACK, "Back", "Zurück")

#define LAUNCHER_TEXT_ID(id, english, german) id,
typedef enum { LAUNCHER_TEXTS(LAUNCHER_TEXT_ID) T_COUNT } LauncherText;
#undef LAUNCHER_TEXT_ID

#endif
