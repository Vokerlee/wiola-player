[![coverage](https://img.shields.io/endpoint?url=https%3A%2F%2Fvokerlee.github.io%2Fwiola-player%2Fcoverage%2Fbadge.json)](https://vokerlee.github.io/wiola-player/coverage/)

# Wiola Player

Wiola is a desktop music player with saved playlists, a temporary play queue, folder browsing,
track tags and artwork, and a ten-band equalizer. Make it your own with resizable panels,
customizable layouts, and built-in or custom themes. On Windows, the player is one executable:
no installer and no DLLs to place beside it.

<img src="assets/wiola-player-midnight.png" alt="Wiola in the Midnight theme, with saved playlists, track search, and playback controls" width="1000">

Current development build on Linux, using demo tracks. The latest published release may look
different.

## Run it on Windows

1. Download
   [`wiola-player.exe`](https://github.com/Vokerlee/wiola-player/releases/latest/download/wiola-player.exe)
   from the [latest release](https://github.com/Vokerlee/wiola-player/releases/latest).
2. Double-click it.
3. Press **Open tracks** and choose one or more audio files.

There is no setup. Delete the executable when you are done with it.

## Run it on Linux

There is no package yet, so build it from source. [CONTRIBUTING.md](CONTRIBUTING.md) describes the
required tools, build presets, tests, coverage, and formatting checks for Linux and Windows.

## Audio support

Wiola supports these audio formats:

- MP2 and MP3;
- AAC-LC in MP4/M4A and ADTS;
- FLAC and ALAC;
- Vorbis and Opus in Ogg, Matroska, and WebM;
- WavPack, Monkey's Audio, TTA, and WMAv2;
- PCM in WAV, AIFF/AIFC, AU, CAF, Wave64, and RF64 containers.

Mono, stereo, and 5.1-side channel layouts are supported. Unsupported layouts are not silently
downmixed. A matching filename extension alone does not guarantee that a particular file is
playable.

## Using the player

- **Open tracks** replaces the temporary **Play queue**; **Add** appends tracks to it.
- Use **+ New playlist** in the library sidebar to create a saved playlist. Right-click tracks to
  add or move them to a playlist, or add them to the play queue.
- Open a music folder with **File → Open folder...**. Saved playlists and folders remain available
  in the sidebar between sessions.
- Double-click a track or press **Enter** to play it. Use the centered previous, play/pause, and
  next controls, or click the position bar to seek.
- Search by title, open **More filters** for artist and album, or use **Filter by tags**. Click a
  column heading to sort the track list.
- Select a track and choose **Edit track...** to edit its details and custom tags. Changes can be
  kept in the application; saving metadata into the audio file is an explicit action where the
  format supports it.
- **Repeat**, **Shuffle**, volume, and **EQ** stay beside the playback controls. The ten-band
  equalizer offers up to ±12 dB per band; **+** allows volume amplification up to 140%.
- Choose a preset under **View → Theme**, or use **Customize theme...**, **Import theme...**, and
  **Export theme...** to create and share your own. Layout editing and import/export are under
  **Tools**. Library and track-details panels can be resized and moved.

<img src="assets/wiola-player-light.png" alt="Wiola in the light theme, showing a saved playlist and the track-details editor beside the playback controls" width="1000">

Saved playlists, library edits, appearance, volume, and equalizer settings are restored for the
next run. Track reading and folder scanning run in the background.

## Command-line flags

Normal invocation opens the GUI. Wiola does not provide a separate headless playback mode, but these
flags work without creating the application window:

```sh
wiola-player --help
wiola-player --version
```

The short forms are `-h` and `-v`.

## Contributing

Start with [CONTRIBUTING.md](CONTRIBUTING.md) for build and test instructions. Developers working on
audio formats can continue with the [codec guide](src/media/codecs/README.md).

## License

GPL-3.0. See [LICENSE](LICENSE).
