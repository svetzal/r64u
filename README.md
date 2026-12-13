# r64u - Remote 64 Ultimate

A cross-platform desktop application for remotely controlling Commodore 64 Ultimate devices (Ultimate 64 / 1541 Ultimate II+) over your local network.

> **Early Development Warning**
> This project is in a very early stage. Expect bugs, missing features, and breaking changes. Use at your own risk!

## Download

**[Download Latest Release](https://github.com/svetzal/r64u/releases/latest)**

Available for:
- macOS (signed and notarized)
- Windows
- Linux (AppImage)

## What Works Right Now

- **Browse files** on your Ultimate device (Flash, USB drives)
- **Play SID music** directly on the C64 hardware
- **Play MOD files** using the Ultimate's built-in player
- **Run PRG files** (load and execute programs)
- **Run CRT files** (cartridge images)
- **Mount disk images** (D64/D71/D81/G64) to Drive A or B
- **Eject mounted disks** from Drive A or B
- **Upload/download files** between your computer and the device
- **Transfer queue** with progress tracking for multiple file transfers
- **Create folders** on the device
- **Reset** the C64 machine
- **Type and play from your own keyboard** while watching the C64 in the View screen ([see below](#using-your-keyboard-as-the-c64s)), with the cursor keys [as a joystick](#playing-with-a-joystick) if you like
- **Find devices** on your network, so you need not know their address, and follow your device when its address changes
- **Test connection** to verify device connectivity before saving preferences
- **Secure password storage** in the macOS Keychain, the Windows Credential Manager, or your Linux desktop's keyring (GNOME Keyring, KWallet or another Secret Service)

## Screenshots

*Coming soon*

## Requirements

- A Commodore 64 Ultimate device (Ultimate 64, 1541 Ultimate II, or 1541 Ultimate II+)
- Device must be on the same local network as your computer
- Network/FTP access enabled on the device

## Quick Start

1. Download and run r64u
2. Open Preferences with the toolbar button, or from the menu: **r64u > Settings...** on a Mac, **File > Preferences...** on Windows and Linux
3. Click **Find Devices...** and double-click your device, or type its IP address or hostname yourself
4. Click **Test Connection** to verify connectivity
5. Click **OK** to save (password is stored securely in your system keychain)
6. Click **Connect** and enjoy!

If r64u says that the password was not saved, it uses the password until you quit, and you need to enter it again the next time. On Linux this happens when no keyring is running or it stays locked.

If **Find Devices...** does not list your device:

- Check that it is switched on and connected, wired or by Wi-Fi, to the same network as your computer.
- An Ultimate 64 or 1541 Ultimate II needs firmware 3.11 or newer to be found.
- Look in the device's Network Settings whether the **Ultimate Ident Service** is enabled.
- Your computer's firewall may block the answers. On a Mac, allow r64u under **System Settings > Privacy & Security > Local Network**.
- You can always type the address instead.

A device with both a wired and a Wi-Fi connection is listed once, and you choose which address to use. Streaming video needs the wired one.

## Using Your Keyboard as the C64's

In the **View** screen, click the picture. "KEYS TO C64" appears, and from then on your keyboard is the C64's: keys stay down for as long as you hold them, so games work as well as BASIC. Click elsewhere, or press Tab, to stop.

Type characters as usual; you get the character you typed, wherever it sits on a C64 keyboard. These keys stand for the ones your keyboard does not have:

| Your keyboard | C64 |
|---------------|-----|
| Esc | RUN/STOP (in full screen, Esc leaves full screen instead) |
| Page Up | RESTORE |
| Control | CTRL |
| Alt, or Option on a Mac | Commodore key |
| Backspace or Delete | INST/DEL |
| Insert | SHIFT + INST/DEL (insert) |
| Home | CLR/HOME; with Shift it clears the screen |
| F1 to F8 | F1 to F8 |
| `\` or `£` | £ |
| `^` | ↑ (up arrow) |
| `_` | ← (left arrow) |

On a Mac, Command shortcuts stay with your Mac, and so do those with the Windows key on other computers. r64u's own shortcuts also come first.

This needs a Commodore 64 Ultimate or Ultimate 64 with firmware that has the `machine:input` command (seen working on 1.2.1). With older firmware, and with the 1541 Ultimate cartridges, r64u falls back to typing characters one after another. That works in BASIC and programs like it, but not in most games, and without RESTORE, CTRL and the Commodore key.

### Playing with a Joystick

Turn on **Joystick** on the View toolbar to play games that want one. The badge on the picture then says "JOYSTICK 2" instead of "KEYS TO C64", and these keys work the stick:

| Your keyboard | Joystick |
|---------------|----------|
| Cursor keys | Up, down, left and right; hold two for a diagonal |
| Space | Fire |

All other keys still type on the C64, for games that also want to know the number of players. Turn **Joystick** off to get the cursor keys and Space back.

Most games use port 2. The arrow next to **Joystick** switches to port 1, and r64u remembers your choice. Turn on **Low latency** as well, or you will see what you do about a quarter of a second late.

The joystick needs the same firmware as described above, and there is no substitute for it: if your device cannot do it, r64u says so and turns **Joystick** off again.

## Building from Source

### Requirements
- Qt 6.5+
- CMake 3.21+
- C++17 compiler
- zlib
- On Linux, libsecret and pkg-config (on Debian and Ubuntu: `sudo apt install libsecret-1-dev pkg-config`). Without them r64u still builds, with a warning, but does not save the device password; add `-DREQUIRE_LIBSECRET=ON` to make that an error instead

### Build
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

## Roadmap

Features planned for future releases:
- Disk image content browsing (view D64 contents without mounting)
- SID metadata display (title, author from HVSC)
- Drag and drop support

## License

MIT License - see [LICENSE](LICENSE) for details.

## Acknowledgments

- [Gideon's Logic](https://ultimate64.com/) for creating the Ultimate series of hardware
- The C64 community for keeping the platform alive
