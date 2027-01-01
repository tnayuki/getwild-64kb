# GET WILD 64KB

## Requirements

- **Playback** — [Download GETWILD.exe](https://github.com/tnayuki/getwild-64kb/releases/latest/download/GETWILD.exe) for Windows x64. Requires Direct3D 11 (feature level 11_0), `D3DCompiler_47.dll`, a Japanese font, and stereo audio output.
- **Build** — macOS with Apple Clang, Python 3, and MinGW-w64 GCC and GNU binutils for x86_64. Apple Silicon also requires Rosetta for the x86_64 tests.

## Build

Run this command from the project directory to create `GETWILD.exe`.

```sh
./build.sh
```

## Credits

“Get Wild” by TM NETWORK. Lyrics by Mitsuko Komuro and music by Tetsuya Komuro.

Thanks to みおせ (miosesarma) for sharing the [MIDI arrangement](https://piapro.jp/t/M1H9) used for the accompaniment.

## License

The source code in this repository is under the [MIT License](LICENSE). This is an unofficial fan work: the license covers only the code written for it. It does not cover the data that reproduces the song, its lyrics, the MIDI arrangement or the drawings, in `artwork.inc` and elsewhere in the source, and grants no rights to the song, the original animation or its characters, which belong to their respective owners.
