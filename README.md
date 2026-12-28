# LLG MidiRip

Turns your stems into MIDI, inside your DAW or on its own. Free and open source, made by [DJ LLG](https://www.djllg.com).

![The MidiRip window showing notes it found in a synth stem](docs/screenshot.png)

- **Ten modes:** Synth, Chords, Keys, Piano, Guitar, Strings, Bass, Lead, Vocal and Drums
- **Check it by ear:** play the audio and the MIDI together
- **Tidy it up:** sensitivity, quantise, swing, scale lock, and delete notes on the piano roll
- **Drag the MIDI** straight onto a track, or export it
- **Private:** everything runs on your computer

## Download

Get the zip for your computer from [Releases](../../releases/latest), unzip it and run the installer.

| | Download | You need | Installs |
|---|---|---|---|
| **Windows** | `LLG_MidiRip_Windows.zip` | 64-bit Windows 10 or 11 | VST3, standalone app |
| **Mac** | `LLG_MidiRip_Mac.zip` | macOS 13.3 or later, Apple Silicon or Intel | Audio Unit (Logic Pro, GarageBand), VST3, standalone app |

The Mac installer isn't notarised by Apple, because that costs a yearly fee. The first time you open it your Mac will block it. Go to System Settings, Privacy & Security, and click **Open Anyway**.

The [user guide](docs/LLG%20MidiRip%20User%20Guide.pdf) covers installing, every control and fixing problems. It also explains how to remove MidiRip.

The Mac version is new. It passes Apple's Audio Unit validation and our own tests on Apple Silicon and Intel, but we haven't tried it inside Logic Pro or other Mac DAWs yet. If you do, please [tell us how it went](../../issues).

## Code signing policy

Releases are not signed yet, so Windows may show an "unknown publisher" warning. We plan to apply to the [SignPath Foundation](https://signpath.org) for free open-source signing of the Windows installer. The Mac version has no Apple Developer ID signature.

- Committers and reviewers: [urdeadagain](https://github.com/urdeadagain)
- Approvers: [urdeadagain](https://github.com/urdeadagain)

Each release lists a SHA-256 checksum. To check your download, run `Get-FileHash LLG_MidiRip_Windows.zip` in PowerShell, or `shasum -a 256 LLG_MidiRip_Mac.zip` in Terminal on a Mac, and compare.

## Privacy

This program does not send any information to other computers. Your audio, MIDI and settings stay on your computer.

## Build it

The Windows build is made on Linux. On Ubuntu 24.04:

```bash
sudo apt install cmake ninja-build nsis unzip zip pkg-config libasound2-dev libfreetype-dev libx11-dev libxext-dev libxrandr-dev libxinerama-dev libxcursor-dev libxcomposite-dev
scripts/build.sh
```

The script downloads pinned versions of JUCE, ONNX Runtime and llvm-mingw, and puts the installer in `out/`.

The Mac build needs a Mac with Xcode, CMake and Ninja. Run `scripts/build-mac.sh`. GitHub Actions builds and tests both.

| Folder | What's in it |
|---|---|
| `src` | The transcription engine. It doesn't depend on JUCE. |
| `plugin` | The plugin and standalone interface |
| `models` | The AI models |
| `training` | Scripts that made and tested the two models trained for this project |
| `installer` | The Windows and Mac installers |

## Licence

[GNU GPL version 3](LICENSE). The licence covers the app, not the MIDI you make with it. If you use it on someone else's music, their rights still apply.

It builds on [Basic Pitch](https://github.com/spotify/basic-pitch) (Apache 2.0), SwiftF0 (MIT), Transkun (MIT), ONNX Runtime (MIT), JUCE and the VST3 SDK. Notices are in [LICENCES.txt](docs/LICENCES.txt). VST is a trademark of Steinberg Media Technologies GmbH. Audio Units, Logic Pro, GarageBand and Mac are trademarks of Apple Inc.
