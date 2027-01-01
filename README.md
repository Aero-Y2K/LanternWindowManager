# Lantern

**A keyboard-first desktop for DOS, with a file sorter that works out which papers belong together.** One file, 104 KB, all in text mode.

![Lantern's desktop](images/desktop.png)

Windows never overlap. Each new one splits the space, the way tiling window managers do on Linux, so you can always see everything. Arrow keys and Enter do nearly all of it, and every highlighted button can be clicked too.

## Run it

Lantern runs in [DOSBox](https://www.dosbox.com) or [DOSBox-X](https://dosbox-x.com), and there is nothing to install.

1. Get DOSBox or DOSBox-X.
2. On this page, press **Code > Download ZIP**, and unzip it. The only file you need is `LANTERN.EXE`.
3. Open DOSBox and type these lines, using the path to the folder that holds `LANTERN.EXE`:

   ```
   mount c "C:\path\to\folder"
   c:
   lantern
   ```

**To skip the typing next time,** add those same lines at the very bottom of your DOSBox settings file, under `[autoexec]`.

Lantern can rename, move and delete files in the folder you mount, so pick a specific folder and not your whole drive.

## Start here

1. On the Welcome window, press **P** and make the sample papers: 25 short pages of recipes, letters, logs and lists, all mixed up.
2. Press **S** to watch them get sorted.
3. Press **P** for piles. Lantern reads every page and groups the ones that belong together.
4. Pick a page and press **W** to ask why it landed there.

![The words that put a page in its pile](images/why.png)

## What's inside

Press F2 to open any of these.

- **Files:** browse, open, copy, rename and delete, and run other DOS programs.
- **Sorter:** put a folder in order, or in piles by topic, type or year.
- **Sorting race:** four methods sort the same number of cards, side by side.
- **Nightjar:** the bigger text editor, with menus, undo, find and replace, word wrap and line numbers.
- **Editor:** a small, simple one for quick notes. It's listed as New note.
- **Clock:** the time and a calendar.
- **Fireflies:** a jar of 24 that slowly learn to blink together.
- **Games:** Snake, and Bricks, where a firefly is the ball.
- **DOS prompt:** type DOS commands in a window of their own.

![Four sorting methods racing](images/race.gif)

## Keys

| Key | What it does |
|---|---|
| Arrows | Move through a list |
| Enter | Open or press |
| Tab | Jump to the text buttons |
| A letter | Press the button with that letter lit |
| Esc | Open the menu |
| F1 | Help |
| F2 or Alt+D | Open a program |
| F3 or Alt+F | Fill the screen with this window, and back |
| F4 or Alt+Q | Close |
| F5 or Alt+R | Resize, using arrows |
| F6 | Next window |
| F7 or Alt+M | Move, using arrows |
| F8 | Next color theme, out of five |
| F9 | Screen size. The 100-column sizes suit widescreen monitors |
| F10 | Main menu |
| Alt+Arrows | Go to the window that way. Add Shift to swap places with it |
| Alt+S | Flip side by side and stacked |
| Alt+H, Alt+V | The next window opens beside this one, or below it |
| Alt+1 to 5 | Go to that desktop. Add Shift to send the window there |
| Alt+X | Quit |

**With a mouse,** click any button, desktop number or the bottom row, double-click a file to open it, and drag the line between two windows to resize them.

## Nightjar, the text editor

![A page open in Nightjar beside the sorter](images/nightjar.png)

When you open a text file, Lantern asks whether to use Nightjar or the small Editor, and highlights the one you picked last.

| Key | What it does |
|---|---|
| Ctrl+N, Ctrl+O, Ctrl+S | New, open, save |
| Ctrl+Z, Ctrl+Y | Undo, redo |
| Ctrl+X, Ctrl+C, Ctrl+V | Cut, copy, paste |
| Shift+Arrows | Select. You can also drag the mouse, or double-click a word |
| Ctrl+A | Select everything |
| Ctrl+F, Ctrl+G | Find, find the next one |
| Ctrl+R | Replace |
| Ctrl+L | Go to a line |
| Ctrl+D | Insert the time and date |
| Ctrl+W | Word wrap on or off |
| Tab | Go to the menus |

In DOSBox-X, copy and paste also work with the programs outside DOSBox. A page can hold 60,000 characters. Longer files, and files that aren't plain text, open for reading only.

## The DOS prompt

![Commands and their output in the prompt window](images/prompt.png)

The prompt opens on an empty desktop if there is one. What a command prints appears right in the window, and you can answer its questions there. A program that draws its own screen, such as a game, gets the whole screen, and Lantern comes back when it ends.

| Key or command | What it does |
|---|---|
| Up, Down | Earlier commands |
| Tab | Fill in a file name |
| PgUp, PgDn | Scroll back, through about 16,000 characters |
| `nightjar notes.txt` | Open a file in Nightjar |
| `command` | Switch to a full-screen DOS prompt. Type `exit` to come back |
| `exit` | Close the window |

Each command starts fresh, so changes made with `set` or `path` don't carry over to the next one.

## How the sorter works

**Putting files in order.** You can pick from seven early methods: Bubble, Insertion, Shell, Merge, Quick, Heap, and Cards, which works like the punched-card machines of the early 1900s. Each one shows every comparison and move it makes.

**Piles by topic.** There is no AI in this part, just arithmetic from the early days of text search:

1. Count the words in each file, ignoring common ones like "the".
2. Give rare words more weight, because sharing "sourdough" says more than sharing "today".
3. Compare every file with every other.
4. Join the two most alike, again and again, until nothing left is alike enough.

![The sample papers grouped into piles](images/piles.png)

**Your files are safe.** Making piles doesn't move anything. Files only move when you press **File them** and confirm. Nothing is overwritten, and **Undo** puts everything back.

It sorts the sample papers well, because they were written for it. Real folders are messier, and it tends to put all program code in one pile.

## How it works underneath

- It runs in 16-bit real mode, with no libraries and no DOS extender.
- Up to four sorters run at once by swapping stacks, a simple kind of multitasking that DOS doesn't have.
- The DOS prompt window listens in on the BIOS. That's how it knows when a command is waiting for a key, or is about to draw its own screen.
- The soft notes come from the AdLib sound chip. Without one, it uses quiet ticks on the PC speaker. You can turn sound off in the F10 menu.

## Good to know

- It needs a 386 or better and a VGA display, which DOSBox and DOSBox-X provide. It was tested in DOSBox 0.74-3 and DOSBox-X 2024.03.01 on Linux. It hasn't been tried on a real DOS computer yet, so if you have one, please open an issue and say how it went.
- **If a file doesn't show up** in Files, press **F** for Refresh. DOSBox can miss files that were added while it was open.
- It needs about 200 KB of free memory, and more as you open windows.
- There is room for 10 windows on 5 desktops.
- The sorter takes 200 files at a time, and piles by topic read plain text only, up to the first 16 KB of each file.
- File names follow DOS rules: 8 letters, a dot, 3 letters.

It saves a few small files as you go:

| File | What it holds |
|---|---|
| `LANTERN.DSK` | Your windows and where you put them |
| `LANTERN.CFG` | Theme, screen size, sound and best scores |
| `LANTERN.UND` | What Undo needs, in the folder you sorted |
| `LANTERN.$$$` | Output of a running DOS command, deleted afterwards |
| `SORTED.TXT` | A sorted list, only if you press Save list |

Unsaved text and games in progress aren't kept when you quit.

## Build it yourself

Lantern is written in C and builds with ordinary GCC. See [Building from source](docs/building.md).

## Credits

- **Aero** came up with Lantern, decided what it should do, and tested and steered it along the way.
- **[Claude](https://claude.ai)**, an AI made by Anthropic, designed and wrote the program and these pages.
