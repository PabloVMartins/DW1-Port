Digimon World - native port for Windows (experimental)
(Portuguese version: LEIA-ME.txt)

PLAYING
  Start menu > Digimon World, or the desktop shortcut.
  The first time, the menu opens directly and asks for your game disc (.bin, .cue, .img or .iso):
  paste the path or use Browse, then press Install. The data is copied to DigimonWorld.dat
  in this folder; after that the button becomes Play and the disc is no longer needed.

CONTROLS
  Controller (gamepad): buttons follow the PlayStation controller layout; it can be connected
  while the game is running.
  Keyboard: arrows = d-pad, Z = Cross, X = Circle, A = Square, S = Triangle,
            Q/W = L1/R1, E/R = L2/R2, Enter = START, Backspace = SELECT.
  In the field, hold R1 to run faster (the slow walk, which was on R1, moved to R2).
  In battle, R2 switches the speed between x1 and x2 (the plate in the corner shows which).
  Both can be turned off in the launcher's Mods tab.
  The music keeps playing between screens that use the same music.
  Digimon the game used to draw as flat pictures (like the one on the sofa in Jijimon's house)
  are shown with the game's own 3D models; this can be turned off in the Mods tab.
  Alt+Enter = fullscreen. F12 = saves a PNG screenshot in the Capturas folder. Close the game
  with the window's X.

F10 while playing: shows in the window title how long each frame takes
(average, worst case and how many went over the 16.7 ms limit). Press again to hide.

16:9 aspect ratio (Imagem tab): widescreen that shows more of the scenery on the sides. The
map tiles the original game does not draw are filled in by the port.

Smooth 60 fps (Imagem tab): the original game draws 20 frames per second; with this option
the port shows in-between frames and the picture runs at 60, without speeding the game up.
Turn it off if you notice a model deforming when it changes pose.

Internal resolution 2x or higher: besides being sharper, it removes the 3D model jitter.

SETTINGS
  Internal resolution (launcher: Jogar or Imagem): 1x is the original PS1; 2x, 3x and 4x draw
  the game in higher definition (sharp 3D models and edges). 4x needs a faster computer.
  When the game opens, the launcher appears: Jogar (play), Imagem (picture), Som e videos
  (sound and movies), Controles (controls), Saves, Mods and Sobre (about). In Controles, click
  a field and press the desired key or button (Esc cancels).
  In Saves you can open the folder and back up the memory card.
  Enter or the controller's Start begins the game.
  To go straight into the game, untick "Mostrar este menu ao abrir o jogo"; to see the
  launcher again, hold Shift while opening the game.
  Choices are stored in DigimonWorld.ini (it can be edited in Notepad too).

MEMORY CARD
  The port 1 card is the file Saves\cartao1.mcd in this folder (created the first time;
  .mcd format, which emulators like DuckStation also open).
  128 KB emulator format: a DuckStation .mcd or an ePSXe .mcr can be copied to the Saves
  folder with the name cartao1.mcd (back up first). Keep copies of your saves.
  Start menu shortcut: Digimon World > Pasta do jogo (game folder).

WHEN SOMETHING GOES WRONG
  In the launcher's Saves tab: "Jogar gravando para depuracao" (play while recording), or
  Start menu > Digimon World > Jogar gravando para depuracao. Repeat the problem, close the
  game and send the files from the Depuracao folder inside the game folder:
  controles.txt, log.txt and cartao1_inicio.mcd.

COMMAND LINE OPTIONS
  DigimonWorld.exe [image.bin] [options]   (without an image: uses DigimonWorld.dat)
    --sem-som (no sound)   --sem-videos (no movies)   --cartao file (memory card)
    --gravar file (record controls)   --reproduzir file (replay controls)
    --depuracao (play while recording, files in the Depuracao folder)
    --debug (detailed log)
