# <img src="assets/icon.png" width="40" alt=""> RG DS SSH

Run a remote shell on an Anbernic RG DS or RG DS Plus with BananaOS. The top screen shows an 80 × 25 terminal. The bottom screen is a touch keyboard.

<p align="center">
  <img src="docs/start.png" width="30%" alt="New connection on the upper screen and the touch keyboard below">
  <img src="docs/shell.png" width="30%" alt="A remote shell with a highlighted key">
  <img src="docs/recent.png" width="30%" alt="Quick connect with two example destinations">
</p>

## Install

Once the catalog entry is available, open **Store → Apps → RG DS SSH** and choose **Install**. Launch it from **Apps**.

The [release ZIP](https://github.com/cobanov/rgdsssh/releases/latest) contains the ARM64 app, its own Dropbear SSH client, the terminal font and the launcher. The app uses BananaOS's dual-screen SDL driver and Inter font. The handheld's SSH server can stay off.

## Connect

1. Connect to Wi-Fi. Enter `user@host`, `user@host:2222` or `user@[IPv6]:2222`. The default port is 22.
2. Tap **Connect**. Check the displayed host key fingerprint with the server owner before accepting it.
3. Enter your password when prompted. Type `exit` or choose **Close → Disconnect** to finish.

| Control | Action |
| --- | --- |
| Shift, Ctrl, Alt | Apply to the next key |
| #+= | Show symbols |
| D-pad | Send arrow keys |
| L / R or Older / Newer | Browse 500 lines of history |
| Live | Return to the cursor |
| PgUp / PgDn | Send page keys to the remote program |
| Forget → Remove | Delete a saved destination |

Keys flash on touch. Only the address editor shows enlarged character previews. Anyone watching the keyboard can still see which keys you tap.

## Saved data

Quick connect keeps the last ten successful destinations in `data/ssh-recent` inside the app folder. These are plain text usernames, hosts and ports. Anyone with access to the card or its shared files may be able to read them. The Store keeps that folder across updates and removal. Use **Forget** to clear entries before uninstalling.

The app does not save passwords or terminal output to the card. Dropbear remembers trusted hosts in `/run/banana/rgdsssh/.ssh/known_hosts` until reboot. Check fingerprints again after restarting.

## Build

On Debian 13 ARM64, run the following commands from the repository root.

```sh
sudo apt-get install build-essential pkg-config libsdl2-dev libsdl2-ttf-dev fonts-dejavu-core curl ca-certificates bzip2 zip
./scripts/package.sh
```

The script checks the source archives against pinned SHA-256 hashes, builds libvterm 0.3.3 and Dropbear 2026.91, runs the screen tests and writes the ZIP and checksum to `dist/`. To render with the same UI font as the handheld, set `UI_FONT` to its Inter-SemiBold.ttf path. The font used in desktop tests is not included in the ZIP.

For Linux desktop tests with libvterm 0.3.3 development files installed, run `make check` in a fresh checkout. The tests render both screen sizes to `build/`. They also cover address parsing, keyboard controls, terminal output, history and recent connections.

To check a release against BananaOS, use the Store manager from `/usr/share/banana/apps/store/rocknixds-store` and a BananaLinux checkout containing the RG DS SSH catalog entry.

```sh
python3 scripts/test-store.py /path/to/rocknixds-store /path/to/BananaLinux/store/catalog.json dist/rgdsssh-0.1.1-aarch64.zip
```

The test uses a temporary card directory and local release metadata. It checks installation, images, a damaged download, an upgrade and removal on both device profiles.

## Licenses

RG DS SSH uses the [MIT license](LICENSE). The release includes the notices for Dropbear, LibTomCrypt, LibTomMath, libvterm and [JetBrains Mono](fonts/OFL.txt).
