#ifndef FOUND_EXPEDITION_LAUNCHER_TEXTS_H
#define FOUND_EXPEDITION_LAUNCHER_TEXTS_H

/* One row a text, English and German side by side. Both take the same arguments. */
#define LAUNCHER_TEXTS(X) \
    X(T_LANGUAGE, "Language: English", "Sprache: Deutsch") \
    X(T_WELCOME, "Before we set off", "Bevor es losgeht") \
    X(T_RECOMPILATION, "Static recompilation of", "Statische Rekompilierung von") \
    X(T_WELCOME_TEXT, \
      "The Found Expedition plays Pitfall: The Lost Expedition from your own Xbox disc. " \
      "Choose the image of your disc, an .iso file. The German, the European and the US version work.", \
      "The Found Expedition spielt Pitfall: The Lost Expedition von deiner eigenen Xbox-Disc. " \
      "Wähle das Abbild deiner Disc, eine .iso-Datei. Es gehen die deutsche, die europäische " \
      "und die US-Version.") \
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
    X(T_IN_GERMAN, "German", "Deutsch") \
    X(T_IN_ENGLISH, "English", "Englisch") \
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
      "This is an Xbox disc, but not one of the three versions this program knows: Germany, Europe " \
      "and USA. A changed copy does not work either.", \
      "Das ist eine Xbox-Disc, aber keine der drei Versionen, die dieses Programm kennt: Deutschland, " \
      "Europa und USA. Auch eine veränderte Kopie geht nicht.") \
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
    X(T_TOOLS_TEXT, "Prepare a disc again, save all textures of the disc, open the folders of The Found " \
      "Expedition, look for a new version.", \
      "Eine Disc neu vorbereiten, alle Texturen der Disc speichern, die Ordner von The Found Expedition " \
      "öffnen, nach einer neuen Version suchen.") \
    X(T_PREPARE_AGAIN, "Prepare the disc again", "Disc neu vorbereiten") \
    X(T_OPEN_USER_FOLDER, "Open the user folder", "Benutzerordner öffnen") \
    X(T_OPEN_PACKS, "Open the texture packs", "Texturpakete öffnen") \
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
    X(T_UPDATES_ARE_OFF, "Updates are off on the page System.", "Updates sind auf der Seite System aus.") \
    X(T_BACK, "Back", "Zurück")

#define LAUNCHER_TEXT_ID(id, english, german) id,
typedef enum { LAUNCHER_TEXTS(LAUNCHER_TEXT_ID) T_COUNT } LauncherText;
#undef LAUNCHER_TEXT_ID

#endif
