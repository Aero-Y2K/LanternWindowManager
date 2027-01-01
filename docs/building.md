# Building from source

You don't need to build anything to use Lantern, because [`LANTERN.EXE`](../LANTERN.EXE) is ready to run. These steps are for changing it.

You need Linux (or WSL on Windows) with a 64-bit Intel or AMD processor. On Ubuntu:

```sh
sudo apt install gcc binutils python3
sh source/build.sh
```

This makes `source/LANTERN.EXE`. With GCC 13.3.0 it matches the ready-made file byte for byte. Other versions may give a slightly different file.

## What's where

| File | What's in it |
|---|---|
| `lantern.c` | The desktop itself: menus, keys, mouse, saving the layout |
| `base.h` | Start-up, interrupts, memory |
| `ui.h` | Screen, themes, sound, tiling, pop-ups |
| `sorter.h` | The seven sorting methods and the piles |
| `apps.h` | Files, the small editor, clock, fireflies, games, help |
| `night.c` | Nightjar, the bigger editor |
| `term.h` | The DOS prompt window |
| `share.h` | What the two halves of the program share |
| `papers.txt` | The sample papers. `docs.py` turns them into `docs.h` on every build |

## How a modern compiler makes a DOS program

Lantern is compiled with ordinary GCC, using `-m16` to get code for a processor in 16-bit mode. No C library is linked in, so it talks to DOS, the BIOS and the hardware itself.

A block of memory in this mode can hold at most 64 KB, and Lantern outgrew one. So it has one block for the desktop's code, a second for Nightjar and the DOS prompt, and a third for data. `share.h` holds the bridges between the two code blocks, and `mkexe.py` writes the DOS program header by hand.

Space is the main limit when adding features, and the build stops with an error if a block is too full. The desktop's block has less than 2 KB left. The second one is about two thirds empty, so new features belong there.

## Running a test build

`t.sh` starts Lantern in DOSBox on a hidden screen, presses keys and takes screenshots. It needs `dosbox`, `xvfb`, `xdotool` and `imagemagick`.

```sh
bash source/t.sh start
bash source/t.sh k F2
bash source/t.sh shot menu     # saved as /tmp/w1/menu.png
bash source/t.sh stop
```

Put `DB="dosbox-x -fastlaunch" WAIT=9` in front of `bash source/t.sh start` to use DOSBox-X instead. Please try changes in both, because they differ in small ways.
