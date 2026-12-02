<img src="assets/icon.svg" width="64" height="64" alt="">

# omapod

Put music on a classic iPod and make playlists, the Omarchy way.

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
  copied as they are; FLAC, Ogg, Opus and the rest become 256 kbps AAC.
  Album art comes from the file or a `cover.jpg` beside it. Songs already on
  the iPod are skipped, and `.m4b` files go in as audiobooks.
- **Makes playlists** by dragging songs or whole albums onto them, reorders
  them by dragging within one, and undoes any of it.
- **Keeps the iPod safe**: the database is backed up before the first change
  of each session (the last ten, under `~/.local/share/omapod/backups`),
  changes are written as you go, and Eject writes the last of them before
  letting the iPod go.

It works with the iPods libgpod can write: classic, mini, video, and nano up
to the 5th generation (a 5th-generation nano must have been synced by iTunes
once, for the signature its database needs). It shares its lock and backups
with omapod-folio, so the two never write to the same iPod at once.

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
| Backspace | Back to the albums |
| / or Ctrl+F | Search |
| ↑ ↓, with Shift | Move, and pick more |
| Ctrl+A | Pick everything shown |
| Esc | Clear the search, stop adding, or put away what's open |
| E | Eject |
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
