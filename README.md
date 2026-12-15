# DeltaPet

Kris, Susie and Ralsei walk around your desktop. Pick a companion, drag them somewhere comfortable, or gather the party around a campfire.

**[Install for Windows or Mac](https://rlaope.github.io/deltapet/)** · [Releases and checksums](https://github.com/rlaope/deltapet/releases)

- **Windows 10/11 x64** — Run the installer, then double-click DeltaPet on your desktop. Launching it again brings back a hidden party.
- **Linux** — Build it from [`Linux/`](Linux/README.md) with `Linux/install.sh`. It targets Hyprland, sway, KDE, GNOME and X11.
- **Apple Silicon** — Use the standard Mac download (macOS 13 or later). This universal app also runs on Intel Macs with macOS 13 or later.
- **Intel Mac** — Use the [Intel download](https://github.com/rlaope/deltapet/releases/download/v1.3.1/DeltaPet-Intel-Mac.dmg) for macOS 10.15 Catalina or later.

On either Mac, open the disk image, drag DeltaPet to Applications, then open it. Click the red SOUL in the menu bar to hide, show, restart or quit the app. To launch it after quitting, open DeltaPet in Applications.

The Windows installer is unsigned. The Mac build is ad hoc signed and has no Apple notarization. Your system may warn about an unknown publisher or block launch.

## Controls

Click Kris to swing, Susie to charge and cast Rude Buster toward your pointer, or Ralsei to blush and heal. Hold and drag to move a character. Right-click for portraits and party checkboxes. Click the flame to gather or leave camp, and the speaker to toggle just the fire sound. Drag a seated character to move the group.

## Development

The Linux build lives in `Linux/` and has its own [README](Linux/README.md).

Game assets are distributed inside the application. For local builds, copy the authorized app's Resources folder into this directory (on Mac, use DeltaPet.app/Contents/Resources). The packaging script verifies the sprite and sound hashes before staging them.

- On macOS with the Apple command line tools and Python 3, run `./build.sh` for the universal app or `./packaging/mac.sh` for the universal disk image. Append `--intel` to either command to build the Intel app in `build/intel/` or its disk image in `build/DeltaPet-Intel-Mac.dmg`. Run `./test.sh` in a desktop session. Use `build/PartyTests --export-camp` to capture the campfire frames for the website in `qa/camp-strip.png`. With FFmpeg and screen capture access, `./qa/check-live.sh regression` compares the app's own window captures.
- On Windows with .NET 8 SDK, Python 3 and Inno Setup 6, run `dotnet publish Windows/DesktopParty.csproj -c Release -r win-x64 --self-contained true -o build/win`, then `python packaging/resources.py build/win/Resources`. Compile `packaging/windows.iss`. Run `DeltaPet.exe --self-test --output checks` for the rendering checks.

The site uses the Chapter 5 Garden scenery and in-game bitmap lettering. Its campfire scene comes from the app, using Kris’s couch pose, the Dark World adaptation of Susie’s wind poses and Ralsei’s Dark Sanctuary pose. Both builds verify all camp frames against the approved Dark World set to avoid switching outfits while resting.

Unofficial fan app. DELTARUNE © Toby Fox and respective creators. Game materials remain the property of their respective owners. [Fireplace sound loop by PagDev](https://opengameart.org/content/fireplace-sound-loop) (CC0).
