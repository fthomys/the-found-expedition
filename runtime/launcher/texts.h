#ifndef FOUND_EXPEDITION_LAUNCHER_TEXTS_H
#define FOUND_EXPEDITION_LAUNCHER_TEXTS_H

/* One row a text, English and German side by side. Both take the same arguments. */
#define LAUNCHER_TEXTS(X) \
    X(T_LANGUAGE, "Language: English", "Sprache: Deutsch") \
    X(T_WELCOME, "Before we set off", "Bevor es losgeht") \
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
    X(T_ADD, "Add a disc", "Disc hinzufügen") \
    X(T_PLAY, "Play", "Spielen") \
    X(T_WINDOW, "Picture: in a window", "Bild: im Fenster") \
    X(T_FULLSCREEN, "Picture: whole screen", "Bild: ganzer Bildschirm") \
    X(T_SAVES, "Open saved games", "Spielstände öffnen") \
    X(T_DISCORD, "Join Discord", "Zum Discord") \
    X(T_PREPARING, "Preparing", "Vorbereitung") \
    X(T_READ, "Looking at the disc", "Disc ansehen") \
    X(T_UNPACK, "Copying the disc", "Disc kopieren") \
    X(T_ANALYSE, "Finding the game's code", "Code des Spiels finden") \
    X(T_TRANSLATE, "Translating it", "Code übersetzen") \
    X(T_COMPILE, "Building it for this computer", "Für diesen Computer bauen") \
    X(T_MINUTES, "about %d minutes left", "noch etwa %d Minuten") \
    X(T_MINUTE, "about a minute left", "noch etwa eine Minute") \
    X(T_SECONDS, "less than a minute left", "noch weniger als eine Minute") \
    X(T_ONCE, \
      "This happens once for each disc. You can go on using the computer: a quarter of its " \
      "processor stays free.", \
      "Das passiert nur einmal pro Disc. Du kannst den Computer weiter benutzen: Ein Viertel " \
      "des Prozessors bleibt frei.") \
    X(T_CANCEL, "Cancel", "Abbrechen") \
    X(T_FAILED, "That did not work", "Das hat nicht geklappt") \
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
    X(T_OPEN_LOG, "Open the log", "Protokoll öffnen") \
    X(T_BACK, "Back", "Zurück")

#define LAUNCHER_TEXT_ID(id, english, german) id,
typedef enum { LAUNCHER_TEXTS(LAUNCHER_TEXT_ID) T_COUNT } LauncherText;
#undef LAUNCHER_TEXT_ID

#endif
