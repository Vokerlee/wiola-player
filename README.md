[![coverage](https://img.shields.io/endpoint?url=https%3A%2F%2Fvokerlee.github.io%2Fwiola-player%2Fcoverage%2Fbadge.json)](https://vokerlee.github.io/wiola-player/coverage/)

# Wiola Player

Wiola is a desktop music player with saved playlists, a temporary play queue, folder browsing,
track artwork, metadata editing, and a ten-band equalizer. Customize its appearance with
resizable panels, editable layouts, and built-in or custom themes. On Windows, the player is one
executable: no installer and no DLLs to place beside it.

[**Download for Windows (64-bit)**](https://github.com/Vokerlee/wiola-player/releases/latest/download/wiola-player.exe)
· [Latest release](https://github.com/Vokerlee/wiola-player/releases/latest)
· [Build from source](CONTRIBUTING.md)

<img src="assets/wiola-demo.png" alt="Wiola Player on Windows, showing a saved playlist, artwork, editable track details, and playback controls in the dark theme" width="1000">

_Current development build on Windows, dark theme._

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

## Make it your own

Choose **Light theme**, **Dark theme**, **Midnight**, or **Studio** under **View → Theme**. Use
**Customize theme...** to change colors and control styling, and **Import theme...** /
**Export theme...** to share themes.

<img src="assets/wiola-themes.png" alt="Wiola Player on Windows in the Midnight theme, with the theme menu showing presets, customization, import, and export" width="1000">

_Midnight theme and the theme menu on Windows._

Resize or move the library and track-details panels, or show and hide them through **View**. Use
**Tools → Edit button layout...** to arrange your controls; layout import/export is also under
**Tools**.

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
