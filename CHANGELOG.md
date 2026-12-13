# Changelog

All notable changes to r64u will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added
- **Play games with a joystick** - turn on **Joystick** on the View toolbar, and the cursor keys move the C64's joystick while Space fires; directions and fire can be held and combined, all other keys still type on the C64, and the picture says "JOYSTICK 2" instead of "KEYS TO C64" ([#9](https://github.com/svetzal/r64u/issues/9))
- The arrow next to **Joystick** chooses port 2, which most games use, or port 1; r64u remembers the port, but starts with the joystick off, so that typing works as before
- The joystick needs a Commodore 64 Ultimate or Ultimate 64 with firmware that has the `machine:input` command; with any other device r64u says so, and the keys type again

### Changed
- The full screen button on the View toolbar is now an icon only, to make room for **Joystick**
- On a Mac, the toolbar has a Preferences button too, as on Windows and Linux; **Settings...** in the app menu is still there ([#10](https://github.com/svetzal/r64u/issues/10))
- In a narrow window, a long device name in the toolbar is shortened to keep the connection status in view; point at the name to read all of it ([#10](https://github.com/svetzal/r64u/issues/10))

### Fixed
- The drives on the Explore screen show a disk that was mounted or ejected outside r64u, such as from the Ultimate's own menu, within a few seconds, so it can be ejected from r64u; before, they stayed as they were until you clicked Refresh ([#8](https://github.com/svetzal/r64u/issues/8))
- **A device with a network password works on Windows and Linux** - r64u now saves the password there, in the Windows Credential Manager or your Linux desktop's keyring (GNOME Keyring, KWallet or another Secret Service); before, it lost the password as soon as you closed Preferences and never sent it to the device ([#1](https://github.com/svetzal/r64u/issues/1))
- When the password cannot be saved, on any computer, r64u says so and uses it until you quit, instead of silently going without it ([#1](https://github.com/svetzal/r64u/issues/1))

## [0.14.0] - 2026-12-12

### Added
- **Your keyboard is the C64's keyboard** - in the View screen, keys now go down and up on the C64 as you press and release them, so games that read the keyboard work, keys can be held, and held keys repeat as they do on a C64; this needs a C64 Ultimate or Ultimate 64 with firmware that has the `machine:input` command, while older firmware and cartridges keep working as before, for BASIC and programs like it only
- Keys for what a modern keyboard lacks: Esc is RUN/STOP (in full screen it still leaves full screen), Page Up is RESTORE, Control is CTRL, and Alt or Option is the Commodore key; `£` types a pound sign, as `\` already did
- Held keys are let go on the C64 when the View screen loses the keyboard, streaming stops, the device disconnects or r64u quits
- **Find your device on the network** - Find Devices in Preferences lists the Ultimate devices that answer, with their name, firmware and address, and fills in the address of the one you choose; a device with both a wired and a Wi-Fi address is listed once, and when nothing answers it says what to check ([#5](https://github.com/svetzal/r64u/issues/5))
- When your device cannot be reached because its address has changed, r64u looks for it on the network and offers to connect to it at its new address, keeping its password

### Fixed
- On a Mac, **Settings...** in the app menu opens Preferences; as "Preferences..." it led to the Config screen instead, and Config Mode was missing from the View menu
- Fast typing in the View screen no longer loses keys
- A key press that does not reach the C64 is reported once, instead of again for every key
- A device that cannot be reached is reported in one message instead of two, and no longer again with every attempt to reconnect
- Reconnecting by itself after the connection was lost works when the device comes back; file access used to stay disconnected
- Disconnecting, or connecting to another address, while r64u is still trying to connect no longer makes the next attempt fail
- Preferences shows the saved settings each time it opens, not changes that were cancelled before

## [0.13.0] - 2026-12-12

### Added
- **Low latency** button on the View toolbar - choose between smooth playback, the default, which holds picture and sound back by about a quarter of a second so that short network pauses go unnoticed and the two stay in step, and low latency, which shows every frame as it arrives and keeps the sound close behind it, best for playing games; it can be switched while streaming and is remembered

### Fixed
- **Streams that never start** - when the device cannot start a stream, r64u says why on the View screen and in the status bar instead of leaving the screen black: turn off the device's Wi-Fi when it cannot find this computer from its wired port, connect an Ethernet cable when it has no wired link, or otherwise the device's own explanation ([#6](https://github.com/svetzal/r64u/issues/6))
- When the device starts the stream but no video arrives within five seconds, r64u stops waiting and points to a firewall or the network between the two
- The stream status says "Waiting for video..." instead of showing this computer's own address, which looked like the wrong device
- Streaming now works with a device that has a network password; in 0.12.0 the device silently ignored the stream commands
- A stream that cannot be started is reported once instead of several times
- The status bar no longer announces each stream command as it is sent, which hid more useful messages
- **Crackling stream audio** - sound plays without interruptions when packets arrive unevenly, as they do over Wi-Fi on a Mac, where they pause for up to an eighth of a second about twice a second; r64u keeps about 200 ms of sound in reserve, steers its playback speed imperceptibly to hold that reserve, and fades out and in if it ever runs out, so sound follows the action a little later than before
- Lost audio packets are replaced by a short fade instead of shifting all later sound
- Recordings declare the exact sample rate of the C64, so sound no longer drifts away from the picture in long ones
- The streaming statistics show the audio in reserve in milliseconds, how often the sound was interrupted and how often playback skipped ahead; "Write Jitter" and "Dropped", which never showed anything but zero, are gone
- The picture no longer stutters with the same pauses: frames are shown at the steady rate of the C64 instead of as they come out of the network
- The quality rating in the streaming statistics says what you see and hear: it counts lost packets, interrupted sound and a frozen picture, and no longer calls a perfectly playing stream poor because its packets arrive unevenly

### Changed
- Streams are started and stopped through the device's REST API instead of TCP port 64, so r64u no longer needs that port; the device needs firmware whose REST API has the `/v1/streams` commands

## [0.12.0] - 2026-09-27

### Added
- **Breadbin theme** - a warm beige-plastic look in light mode and a desk-mat look in dark mode across the whole app, with every colour drawn from theme tokens so dark mode works everywhere
- **C64 screen** - file details, text files, disk directories and SID information are shown on a 40x25 VIC-II style screen in C64 Pro Mono, and View mode shows the same screen when no video is streaming
- **Pixel icon set** - every toolbar action, menu entry, file type and playlist control has a hand-drawn 16 px icon in the VIC-II palette, with Retina versions
- **Drag and drop** - drag files from the local pane or Finder onto the remote pane to upload, drag remote rows onto the local pane to download, drag Explore rows onto the playlist to add SID files, and drag playlist rows to reorder them; drops always copy, never move
- **View mode as a monitor** - a "KEYS TO C64" badge and focus frame show when keystrokes go to the C64, streaming statistics float over the video, and a Full Screen action hides everything but the picture
- **Config filter** - a filter box above the category list narrows the categories and settings to those whose name, category or dropdown choices contain the text (for example "NTSC" finds the video mode setting); matches from several categories are grouped under category headers, and clicking a category scrolls its group into view
- Config mode lays out settings in two columns when the pane is wide enough and one column when it is narrow, anchored to the left of each half with controls sized to their content
- Remote files can be renamed from the context menu, right-clicking empty space offers New Folder, and double-clicking a file in Transfer starts its transfer
- Overwrite prompts offer Skip All
- Window splitter positions and column headers in Explore, Transfer and Config are remembered between launches

### Changed
- Explore gives the file list more width, and the playlist collapses to a header row until needed
- The system toolbar groups the machine controls and outlines Reboot and Power Off in red; destructive confirmations default to Cancel, and clearing the playlist asks first
- The connection light sits to the left of its label and shows a Connecting state
- New icons for Connect/Disconnect (a plug in a socket), Run, Shuffle and Repeat One
- Drives are labelled "Drive A (8)" and "Drive B (9)", the window title shows just the app and host, and About shows the real version
- Finished transfer batches stay visible for four seconds with a summary; sizes are formatted the same way everywhere and sort numerically
- On macOS, Preferences lives only in the application menu

### Fixed
- The System toolbar was squeezed to the right of the window, with most buttons in its overflow menu, under Qt 6.11 with a previously saved window layout
- With no device connected (or a folder the device refuses), the remote file browser retried the failed listing on every layout pass, repeating the error in the status bar; it now tries once and retries only on refresh or reconnect
- Closing the View panel while the video had keyboard focus could act on the already-destroyed panel
- The file details screen now clears when the folder changes, and the status bar shows the folder and item count instead of a stale "Loading" message
- Navigating no longer floods the status bar with destination messages

## [0.11.0] - 2026-09-25

### Added
- **Byte-weighted transfer progress** - batch progress follows bytes transferred rather than files completed, moves continuously while a large file (e.g. a 16 MB REU image) transfers, and shows sizes such as "4.0 MB of 16.0 MB"
- **Upload progress** - uploads now report progress as they send, instead of jumping from 0 to done
- **Transfers resume after reconnecting** - pending transfers restart automatically when the connection comes back
- Folder uploads queued behind another folder operation now get the "folder already exists" prompt instead of silently merging

### Changed
- Downloads are written to `<name>.part` and replace the target only once complete, so a failed or cancelled download never destroys an existing local file
- "Overwrite All" now applies only to the batch it was chosen in
- "File exists" and "folder exists" checks ignore case, matching the device's FAT storage
- Recursive deletes are queued like other folder operations instead of interrupting the running one
- Cancelling a file preview no longer aborts a transfer that is in progress
- A failed FTP request is reported once, by the feature that made it; the FTP client itself reports only connection problems
- Architecture: error reporting unified through a single `IErrorEmitter` → `ErrorHandler` chain; classes renamed to consistent `*Service`/`*Manager`/`*Controller`/`*Handler` roles; source reorganised into `core/`, `ftp/`, `services/`, `models/`, `ui/` and `utils/`
- `build_test.sh` caps build parallelism (default 4 jobs, `--jobs N` to override) and runs only CTest-registered tests
- CI builds with Qt 6.11.2, and a newer push cancels superseded Build runs

### Fixed
- Every successful download and directory listing also reported "Connection closed during transfer", marking files failed and breaking folder downloads
- Cancelling a transfer left the device's abort replies unread, so the next transfer or listing hung until reconnecting
- Cancelling a transfer silently discarded queued requests from the remote browser, previews and playlists
- Cancelling while disconnected blocked reconnecting
- A failed transfer could leave its data connection open, breaking the next one, and could report two errors that failed the following file too
- Two in-memory downloads (e.g. playlist lookups) could truncate each other's data
- Errors from previews or the remote browser failed whichever transfer was running
- A finished transfer could be matched to the wrong queue row, leaving a re-download stuck "In Progress"
- Timed-out transfers were never counted against their batch, stalling the queue
- The transfer timeout kept running after Cancel All and later aborted unrelated requests
- After a disconnect, newly queued transfers never started; a clean disconnect left the current file "In Progress" for five minutes; "Not connected" was reported repeatedly
- The next batch never started when a folder batch ended in a failure or skip
- Downloading an empty folder never completed and blocked every folder queued behind it
- A folder that could not be listed during a download silently dropped the rest of the tree
- Cancelling one folder of a multi-folder transfer stalled the others
- Deleting a file and a folder together skipped the file; starting a second folder delete left the first half-deleted
- Cancel in the folder-exists dialog also dropped folders it did not ask about
- The remote view refreshed mid-transfer, and stopped auto-refreshing after a cancel
- Batch progress went backwards after a failed file
- The transfer queue view was not notified when cancelled rows were removed
- Quitting while a video stream or recording was active crashed on exit
- Quitting destroyed the shared services before the panels, toolbar and window code that use them, which could crash on exit
- Quitting while streaming left the device streaming; it is now told to stop before the app exits (waiting at most 1.5 s), without error dialogs if it cannot be reached
- Every failed transfer, preview or remote listing was shown to the user twice
- A failed config file download left the load hanging; a failed song length lookup leaked its pending entry
- Windows CI builds failed to install Qt 6.11

## [0.10.0] - 2026-04-11

### Added
- **HVSC STIL integration** - Display tune commentary, cover information, and history for SID files from the HVSC STIL.txt database
- **HVSC BUGlist integration** - Show warnings for known playback issues from the HVSC BUGlist.txt database
- **GameBase64 integration** - Display game metadata (publisher, year, genre, musician, rating) for disk images and SID files from the GameBase64 database (~29,000 games)
- Download controls in Preferences for STIL, BUGlist, and GameBase64 databases
- HVSC path tracking in Songlengths database for metadata cross-referencing
- Diagnostic messages for GameBase64 service state
- `filetype::` pure core module for C64 file type detection
- `IRestClient` interface and `IFileDownloader` gateway for dependency injection
- KeyboardInputService unit tests via mock injection
- Imperative-shell service tests for transfer and HTTP download
- Doxygen documentation gate across full source tree
- Project charter (CHARTER.md) documenting purpose, goals, and scope

### Changed
- **Architecture: functional core / imperative shell** - Extracted pure functional cores across the codebase for testability:
  - `transfer::` - processNext, FTP error/timeout, confirmation, and directory scanning logic
  - `avi::` - AVI container format logic
  - `audiostream::` - Audio packet parsing
  - `restresponse::` - REST JSON response parsing
  - `streamprotocol::` - Stream control protocol
  - `ftp::` - FTP response parsing
  - `filetype::` - C64 file type detection
- Applied Single Responsibility Principle extractions across ExplorePanel, TransferQueue, and MainWindow
- Migrated all services and tests to use `IRestClient` interface
- Extracted device data types to `devicetypes.h`
- Improved const-correctness and removed redundant casting throughout codebase
- Applied clang-format to entire codebase
- Improved Preferences dialog with two-column layout
- HVSC Databases section in Preferences reorganized with separate download buttons for Songlengths, STIL, and BUGlist
- Upgraded Linux CI runner from Ubuntu 22.04 to 24.04 LTS
- Updated CI dependencies: Qt versions, GitHub Action versions
- Improved quality gate infrastructure: Homebrew LLVM discovery, cppcheck Qt suppressions

### Fixed
- GameBase64 filename matching to use base filename only
- HttpFileDownloader cancel race condition
- Flaky testMessageTimeoutClearsDisplay: use QTRY_VERIFY for timer jitter
- Flaky LocalFileProxyModel tests: replace fixed waits with polling
- diskimagereader constant naming (CamelCase) and struct member initialization
- clang-tidy warnings exposed by Qt 6.10.1 and LLVM 22 upgrade
- Windows Qt install and Linux AppImage build failures
- Removed Oracle SQL plugin from Linux AppImage build

## [0.9.0] - 2026-01-25

### Added
- **SID playlist/jukebox** - Queue and play multiple SID files with multi-selection support
- **HVSC Songlengths database** - Look up SID tune durations from the HVSC database
- Song length column and elapsed time display in playlist
- Auto-streaming when playing SID/MOD or running PRG/disk images
- Audio recording support for AVI video capture
- **Favorites, screenshot, and video recording** (Phase 1 enhancements)

### Changed
- Favorites sorted alphabetically (case-insensitive) with star emoji indicators
- Improved favorites button behavior

### Fixed
- Stop button now resets C64 instead of toggling pause

## [0.8.1] - 2026-01-22

### Fixed
- Crash on launch due to setSectionResizeMode called before model was set

## [0.8.0] - 2026-01-22

### Added
- **Recursive folder delete** - Delete folders with all their contents from the remote filesystem
- **Cancel button** - Abort long-running transfer or delete operations from the progress bar
- Progress bar shows delete operation progress (previously only showed copy progress)
- Status bar displays each filename as it's deleted during bulk operations
- Overwrite confirmation and action-oriented dialogs for file transfers
- Folder exists confirmation dialog for recursive uploads
- Multi-batch progress display for concurrent transfers
- ErrorHandler service for standardized error handling
- TransferService to decouple UI from TransferQueue model
- DeviceConnection state machine with unit tests
- Comprehensive RemoteFileModel unit tests
- C64UFtpClient protocol unit tests
- ConfigurationModel dirty state edge case tests
- FilePreview strategy unit tests
- StatusMessageService for coordinated status bar messages
- Cache TTL and invalidation for RemoteFileModel
- Connection state guards on all UI operations
- Visual design specification document
- build_test.sh script for development workflow

### Changed
- **UI overhaul** - Replaced mode dropdown with tab bar, extracted panels from MainWindow
- Progress bar is now a generic operation progress indicator (uploads, downloads, deletes)
- Redesigned TransferQueue with single state machine for serialized operations
- File listings sort with folders first in both local and remote views
- Local file browser columns aligned with C64-specific types
- Panels manage their own settings persistence and subscribe directly to DeviceConnection
- FilePreviewStrategy pattern for file preview rendering
- Extracted StreamingManager and FileBrowserWidget base class

### Fixed
- UI freeze during rapid file transfers (added debounce)
- Empty folder download hanging forever in queue
- Queued batches not starting after cancelling hung batch
- Overwrite confirmation not appearing for second transfer operation
- Progress count showing N+1 of N when transfer completes
- Progress count accumulation across multiple downloads
- Batches not completing when items processed before batch is active
- Overwrite-all selection preserved across queued batches
- Multi-file selection and status message issues
- Quit segfault and overwrite confirmation bugs
- File browser location sync when switching panels
- Upload regression with improved operation guards
- Folder upload/overwrite refresh storms with operation timeout

## [0.7.1] - 2026-01-10

### Fixed
- macOS permissions issues
- Added unit tests for core components

## [0.7.0] - 2026-01-10

### Added
- **Config mode** - Full device configuration management with category browser and item editor
- Config item metadata with dropdown options for enum types and min/max ranges for numeric values
- **Run disk images** - Run D64/D71/D81 files directly (mounts disk, resets, injects LOAD/RUN commands)
- Eject buttons in status bar for quick disk ejection when mounted
- Context menu in Explore/Run mode with Play, Run, Load Config, and Mount options

### Changed
- Config items sorted alphabetically for easier navigation
- Config category list styled to match tree views (alternating colors, better spacing)
- Text input fields in Config panel limited to reasonable width
- Context menu items enable/disable based on file type (matching toolbar behavior)
- "Set as Destination" only available for directories in Transfer mode

### Fixed
- Config mode now switches correctly (was showing Explore/Run panel)
- Config panel reliably loads items when category is selected
- Keyboard buffer injection properly handles commands longer than 10 characters

## [0.6.1] - 2026-01-10

### Added
- **Video scaling modes** - Three display scaling options for video streaming: Sharp (nearest-neighbor), Smooth (bilinear), and Integer (pixel-perfect with letterboxing)
- Scaling mode preference in Preferences dialog under Video Display
- Radio buttons on View mode toolbar for live scaling mode switching

### Changed
- Default video scaling mode is now Integer (pixel-perfect) for the sharpest retro display

## [0.6.0] - 2026-01-10

### Added
- **SID file viewer** - Display detailed metadata for SID music files including title, author, release info, format version (PSID/RSID v1-v4), song list, SID chip model (6581/8580), video standard (PAL/NTSC), and memory addresses. Supports multi-SID (2SID/3SID) files.
- **System control buttons** - Added Reboot, Pause, Resume, Menu, and Power Off buttons to the main toolbar for device control
- Power Off confirmation dialog with automatic disconnect

### Changed
- System control buttons (Reset, Reboot, Pause, Resume, Menu, Power Off) now enable based on REST API connectivity, not requiring FTP connection

### Fixed
- Connection state machine now properly guards state transitions
- FTP command queue is cleared on disconnect to prevent stale commands
- RemoteFileModel cache is cleared on disconnect
- Connect button now shows "Cancel" during Connecting/Reconnecting states
- Separate data buffers for FTP LIST and RETR operations prevent data corruption
- Added connection timeouts to REST (15s) and FTP (15s) clients

## [0.5.1] - 2026-01-10

### Added
- Intel macOS build support
- ARM builds for Linux and Windows

### Changed
- Linux packages now built on Ubuntu 20.04 for broader compatibility
- Refactored PETSCII conversion to use lookup tables and keep raw data until display

### Fixed
- macOS notarization workflow improvements
- CPack no longer overwrites signed binaries

## [0.5.0] - 2026-01-09

### Added
- **View mode** - Live video and audio streaming from Ultimate 64 devices
  - UDP video receiver with VIC-II color palette
  - UDP audio receiver with Qt Multimedia playback
  - Stream control via TCP port 64
- **Disk image viewer** - Display D64/D71/D81 directory listings with PETSCII graphics using C64 Pro font
- Application icon for all platforms
- Debug logging with `--verbose` flag

### Changed
- Removed Qt WebEngine dependency for lighter builds
- Improved PETSCII to Unicode character mapping

### Fixed
- Local IP detection for streaming
- Stream startup command handling

## [0.4.0] - 2026-01-08

### Added
- Remote file rename functionality
- Remote file delete from toolbar
- Local folder creation
- Local file rename functionality
- Local file delete functionality
- Recursive folder upload and download
- Transfer progress bar (replaced transfer queue widget)
- Quality tooling configuration (clang-tidy, cppcheck, coverage)
- Doxygen documentation
- Unit tests for transfer queue

### Changed
- Reorganized Transfer mode with action toolbars above file panels
- Reset button moved to main toolbar as a machine action
- Consistent toolbar layout across modes
- Improved memory management with smart pointers and RAII patterns

### Fixed
- Recursive download path handling with trailing slashes
- Explore/Run mode navigation now matches Transfer mode behavior

## [0.3.0] - 2026-01-05

### Added
- File details panel with text/HTML preview
- CFG configuration file loading
- MIT license

### Fixed
- CI build issues for Qt WebEngine

## [0.2.0] - 2026-01-01

### Added
- Eject disk functionality for drives A and B
- Transfer queue for managing file operations
- Test connection feature
- Secure credential storage (macOS Keychain)
- README with feature documentation

### Changed
- GitHub releases are now public instead of drafts

## [0.1.0] - 2026-01-01

### Added
- Initial release
- **Explore/Run mode** - Browse remote filesystem, play SID/MOD files, run PRG/CRT programs, mount disk images
- **Transfer mode** - Upload and download files between local and remote filesystems
- REST API client for device control
- FTP client for file transfers
- Auto-reconnect on connection loss
- Preferences dialog for device configuration
- macOS code signing and notarization
- Multi-platform builds (macOS, Linux, Windows)

[Unreleased]: https://github.com/svetzal/r64u/compare/v0.14.0...HEAD
[0.14.0]: https://github.com/svetzal/r64u/compare/v0.13.0...v0.14.0
[0.13.0]: https://github.com/svetzal/r64u/compare/v0.12.0...v0.13.0
[0.12.0]: https://github.com/svetzal/r64u/compare/v0.11.0...v0.12.0
[0.11.0]: https://github.com/svetzal/r64u/compare/v0.10.0...v0.11.0
[0.10.0]: https://github.com/svetzal/r64u/compare/v0.9.1...v0.10.0
[0.9.0]: https://github.com/svetzal/r64u/compare/v0.8.1...v0.9.0
[0.8.1]: https://github.com/svetzal/r64u/compare/v0.8.0...v0.8.1
[0.8.0]: https://github.com/svetzal/r64u/compare/v0.7.1...v0.8.0
[0.7.1]: https://github.com/svetzal/r64u/compare/v0.7.0...v0.7.1
[0.7.0]: https://github.com/svetzal/r64u/compare/v0.6.1...v0.7.0
[0.6.1]: https://github.com/svetzal/r64u/compare/v0.6.0...v0.6.1
[0.6.0]: https://github.com/svetzal/r64u/compare/v0.5.1...v0.6.0
[0.5.1]: https://github.com/svetzal/r64u/compare/v0.5.0...v0.5.1
[0.5.0]: https://github.com/svetzal/r64u/compare/v0.4.0...v0.5.0
[0.4.0]: https://github.com/svetzal/r64u/compare/v0.3.0...v0.4.0
[0.3.0]: https://github.com/svetzal/r64u/compare/v0.2.0...v0.3.0
[0.2.0]: https://github.com/svetzal/r64u/compare/v0.1.0...v0.2.0
[0.1.0]: https://github.com/svetzal/r64u/releases/tag/v0.1.0
