Digimon World - native port for Windows (experimental)
(Portuguese version: README.pt-BR.txt)

PLAYING
  Start menu > Digimon World, or the desktop shortcut.
  The first time, open the Files page and give your game disc (.bin, .cue, .img or .iso):
  paste the path or use Browse, then press Install. The data is copied to DigimonWorld.dat
  in this folder; after that the button becomes Play and the disc is no longer needed.

GAME MODES
  Choose on the Home page, which shows what each mode has.
  Original: like the PlayStation game, with the bug fixes.
  Ascension: every improvement and addition, except the mods; also new Digimon, built from your own discs of Digimon Rumble Arena (USA),
  Digimon Digital Card Battle (USA) and Digimon World 2 (USA). The Files page asks for them once.
  This mode has its own memory card, Saves\card1_expanded.mcd, which starts as a copy of
  card1.mcd.
  Custom: appears when you change one of these options in Settings, and is kept for later.

CONTROLS
  Controller (gamepad): buttons follow the PlayStation controller layout; it can be connected
  while the game is running.
  Keyboard: arrows = d-pad, Z = Cross, X = Circle, A = Square, S = Triangle,
            Q/W = L1/R1, E/R = L2/R2, Enter = START, Backspace = SELECT.
  In the field, hold R1 to run faster (the slow walk, which was on R1, moved to R2).
  In battle, R2 switches the speed between x1 and x2 (the plate in the corner shows which).
  Both can be turned off in the launcher (Settings > Game).
  The music keeps playing between screens that use the same music.
  Digimon the game used to draw as flat pictures (like the one on the sofa in Jijimon's house)
  are shown with the game's own 3D models; this can be turned off in Settings > Game.
  Mamemon, MetalMamemon and Piximon show up 10% of the time in their maps, instead of 3%
  (Settings > Game).
  The characters that sold or traded one item at a time (Palmon, Vegiemon, Mojyamon, the clinics...)
  ask how many (Settings > Game).
  F1, or Select on the controller (L3+R3 in battle) = settings while playing.
  Alt+Enter = fullscreen. F12 = saves a PNG screenshot in the Screenshots folder. Close the game
  with the window's X.

Expanded evolutions (Settings > Game): 23 Digimon that were only opponents can be raised,
there is a Mega level, and the chart of the player menu shows every Digimon.

F10 while playing: shows in the window title how long each frame takes
(average, worst case and how many went over the 16.7 ms limit). Press again to hide.

16:9 aspect ratio (Settings > Video): widescreen that shows more of the scenery on the sides. The
map tiles the original game does not draw are filled in by the port.

Smooth 60 fps (Settings > Graphics): the original game draws 20 frames per second; with this option
the port shows in-between frames and the picture runs at 60, without speeding the game up.
Turn it off if you notice a model deforming when it changes pose.

Internal resolution 2x or higher: besides being sharper, it removes the 3D model jitter.

SETTINGS
  Internal resolution (Settings > Graphics): 1x is the original PS1; 2x, 3x and 4x draw
  the game in higher definition (sharp 3D models and edges). 4x needs a faster computer.
  When the game opens, the launcher appears: Home, Settings, Files, Saves
  and About. Q and W change the tab of Settings. In Settings > Controls, click
  a field and press the desired key or button (Esc cancels).
  In Saves you can open the folder and back up the memory card.
  Enter or the controller's Start begins the game.
  To go straight into the game, turn off "Show this menu when the game starts" (Settings > Interface); to see the
  launcher again, hold Shift while opening the game.
  Choices are stored in DigimonWorld.ini (it can be edited in Notepad too).

UPDATES
  When the launcher opens, it looks on the project's GitHub page for a newer version. If there is
  one, press Update in the corner: it downloads, checks and installs it, and opens again. Saves,
  settings and the game data are kept. Nothing about you or the game is sent.
  To turn this off or look by hand, use Settings > Interface.

MEMORY CARD
  The port 1 card is the file Saves\card1.mcd in this folder (created the first time;
  .mcd format, which emulators like DuckStation also open).
  128 KB emulator format: a DuckStation .mcd or an ePSXe .mcr can be copied to the Saves
  folder with the name card1.mcd (back up first). Keep copies of your saves.
  Start menu shortcut: Digimon World > Game folder (saves and recordings).

WHEN SOMETHING GOES WRONG
  In the launcher, the arrow beside Play (or the Saves tab): "Play while recording", or
  Start menu > Digimon World > Play while recording for debugging. Repeat the problem, close the
  game and send the files from the Debug folder inside the game folder:
  inputs.txt, log.txt and card1_start.mcd.

COMMAND LINE OPTIONS
  DigimonWorld.exe [image.bin] [options]   (without an image: uses DigimonWorld.dat)
    --no-sound (no sound)   --no-videos (no movies)   --card file (memory card)
    --record file (record controls)   --replay file (replay controls)
    --record-debug (play while recording, files in the Debug folder)
    --debug (detailed log)
