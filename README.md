<img src="assets/icon.svg" width="64" height="64" alt="">

# omapod

Put music on a classic iPod (or a shuffle, or both at once) and make
playlists, the Omarchy way.

![omapod: dragging four songs onto a playlist](assets/screenshot.png)

Plug in an iPod and it's there. Drop songs or folders on the window (or press
Space) and they go on; anything the iPod can't play is converted on the way.
Pick songs and drag them onto a playlist, or press N to make a new one from
them. The window follows the Omarchy theme, light or dark, and its corners
follow Hyprland's.

![The albums on an iPod](assets/albums.png)

## What it does

- **Finds the iPod** as soon as it's plugged in, mounting it if nothing else
  has, and says so when something's wrong.
- **Adds music** from files or whole folders. MP3, AAC, ALAC, WAV and AIFF are
  copied as they are. Lossless music (FLAC, high-resolution or 24-bit files,
  APE, WavPack, DSD) becomes Apple Lossless at CD quality, the best an iPod
  plays, with not a bit of a CD-quality FLAC lost; on a shuffle without Apple
  Lossless it becomes 320 kbps AAC. Ogg, Opus and other lossy music become
  256 kbps AAC.
  Album art comes from the file or a `cover.jpg` beside it. Songs already on
  the iPod are skipped, and `.m4b` files go in as audiobooks.
- **Makes playlists** by dragging songs or whole albums onto them, reorders
  them by dragging within one, and undoes any of it.
- **Keeps the iPod safe**: the database is backed up before the first change
  of each session (the last ten, under `~/.local/share/omapod/backups`),
  changes are written as you go, and Eject writes the last of them before
  letting the iPod go.
- **Handles several iPods at once.** With more than one plugged in, the
  sidebar lists them all: click one (or press Ctrl+Tab) to show it, drop
  files on one to add them to it, and drag songs onto another to copy them
  there, tags and artwork included. Right-click songs for **Copy to** as
  well. Each one has its own undo, and each ejects on its own.

It works with the iPods libgpod can write: classic, mini, video, shuffle, and
nano up to the 5th generation (a 5th-generation nano must have been synced by
iTunes once, for the signature its database needs). It shares its lock and
backups with omapod-folio, so the two never write to the same iPod at once.

### iPod shuffle

A shuffle is found by its USB id, since it has no SysInfo to say what it is.
The first time omapod saves to one, it writes a SysInfo with the model
number, so other libgpod tools know it too. Every save rewrites `iTunesSD`,
the list the shuffle actually plays, with the volume left alone and every
song in the shuffle (libgpod gets those two wrong).

The 1st and 2nd generation shuffles can't play ALAC or AIFF, so those become
AAC on the way, and they have no playlists: the shuffle plays every song,
in the order the Songs view lists them (by artist, album and track), so it
plays albums through in order when shuffle is off.

## Keys

| Key | Does |
| --- | --- |
| Space, A | Add songs |
| Shift+A | Add a folder |
| N | New playlist from the picked songs |
| Delete | Take the picked songs out of this playlist; elsewhere, delete them from the iPod (asks first) |
| Shift+Delete | Delete the picked songs from the iPod (asks first) |
| F2 | Rename the playlist |
| Ctrl+Z, Ctrl+Shift+Z | Undo, redo |
| 1, 2 | Songs, Albums |
| V | Show the view as covers or as a list (each view remembers) |
| Backspace | Back to the albums |
| / or Ctrl+F | Search |
| Arrows, with Shift | Move, and pick more |
| Ctrl+A | Pick everything shown |
| Esc | Clear the search, stop adding, or put away what's open |
| E | Eject |
| Ctrl+Tab, Ctrl+Shift+Tab | Show the next or previous iPod |
| ? | Every shortcut |
| Q | Quit (asks first while adding) |

Right-click songs or playlists for the same things in a menu.

## Install

```sh
bin/install
```

This builds the package with `makepkg` and installs it, so omapod shows up
in the app launcher (Super + Space). It needs `libgpod`, `ffmpeg` and
`udisks2`, which the package pulls in.

## Develop

```sh
bin/build            # build/omapod
bin/test             # the tests, offscreen
```

`OMAPOD_EXTRA_MOUNTS=/some/folder` treats a folder holding an `iPod_Control`
tree as a plugged-in iPod, and `OMAPOD_ONLY_EXTRA=1` ignores real ones, for
trying things without a device.
