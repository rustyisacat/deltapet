# DeltaPet for Linux

A Qt 6 build of DeltaPet for Linux desktops. It follows the Windows build's behavior: walking, Kris's swing, Susie's Rude Buster, Ralsei's heal, the campfire, the portrait picker and the saved party.

The app draws one transparent overlay over a single monitor (the focused one under Hyprland, otherwise the primary one). Only the characters take mouse input. Everything else clicks through.

## Install

```sh
./install.sh
```

The script installs the build dependencies for Arch, Debian and Ubuntu, Fedora, openSUSE, Void and Alpine (set `SKIP_DEPS=1` to handle them yourself), downloads the Mac release, verifies every sprite and sound against its `provenance.json`, builds the app, installs it to `~/.local/bin` and adds an autostart entry. Game assets are not part of this repository.

Requirements: Qt 6 (Widgets, Multimedia, Network, DBus), CMake, a C++20 compiler, 7-Zip, Python 3. LayerShellQt is optional.

## Use

Run `deltapet`. Controls match the other builds: click a character to act, drag to move, right-click for the picker. The picker also has buttons for the campfire, campfire sound, the whole party, on-top or behind windows, and hiding.

A running copy takes commands from a second invocation:

| Command | Effect |
| --- | --- |
| `deltapet --toggle` | Hide or show the party |
| `deltapet --gather` | Move the party to the pointer |
| `deltapet --campfire` | Start or leave camp |
| `deltapet --all` | Bring back every character |
| `deltapet --layer` | Switch between on top of and behind windows |
| `deltapet --top`, `--bottom` | Set the layer explicitly |
| `deltapet --buster` | Make Susie fire Rude Buster |
| `deltapet --quit` | Quit |

While the party is hidden a small SOUL stays in the bottom-right corner. Click it to bring them back. The same toggle is in the tray menu and, where the desktop supports global shortcuts, on Super+Alt+D.

Susie's Rude Buster steers toward the pointer until it hits it, leaves the screen or times out after eight seconds.

## Noelle

Noelle joins the party when her sprites are installed. Download the "Noelle (Chapter 1-4)" sheet from [The Spriters Resource](https://www.spriters-resource.com/pc_computer/deltarune/asset/110612/), save it as `~/.local/share/deltapet/noelle-sheet.png` and run `./install.sh` again. You can also run `tools/noelle.py SHEET.png` on its own. Without the sheet the app runs with the original three.

Clicking Noelle casts Snowgrave: she raises her arms, ice pillars rise around the pointer and snow falls. `deltapet --snowgrave` triggers it from a script.

## Compositors

- **Hyprland, sway, KDE:** a layer-shell overlay. Switching between on top and behind is immediate.
- **GNOME and X11:** a frameless window with stay-on-top or stay-on-bottom hints, started through XWayland on GNOME.
- Pointer tracking for Susie works on Hyprland and X11. On other Wayland compositors she aims at the last position the app saw.

## Settings

| Variable | Effect |
| --- | --- |
| `DELTAPET_SCREEN` | Monitor name to use |
| `DELTAPET_RESOURCES` | Resource directory, if not `~/.local/share/deltapet/Resources` |
| `DELTAPET_NO_LAYER` | Skip layer-shell and use a regular window |

Preferences are saved in `~/.config/deltapet/preferences.json`.
