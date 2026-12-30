# DJ LLG Plugins

Free, open-source music plugins for Windows and Mac, made by [DJ LLG](https://www.djllg.com). They run on your computer and never upload your audio.

| Plugin | What it does | Download |
|---|---|---|
| **[MidiRip](#midirip)** | Turns your stems into MIDI | [Latest release](../../releases/latest) |
| **[BackLine](#backline)** (test version) | Writes chords, bass, melodies and drums, with or without audio | [BackLine 0.1.0](../../releases/tag/backline-v0.1.0) |

Each plugin has one installer for Windows and one for Mac. They work in Ableton Live, FL Studio, Cubase, Studio One, Bitwig, REAPER, Reason and other DAWs that load VST3 plugins, and in Logic Pro and GarageBand on a Mac. Pro Tools can't load VST3 or Audio Unit plugins, so use the standalone app that comes with each one.

| | You need | Installs |
|---|---|---|
| **Windows** | 64-bit Windows 10 or 11 | VST3, standalone app |
| **Mac** | macOS 13.3 or later, Apple Silicon or Intel | Audio Unit, VST3, standalone app |

**First time you open an installer:** on Windows, choose **More info**, then **Run anyway** if it warns about an unknown publisher. On a Mac, go to System Settings, Privacy & Security, and click **Open Anyway**. The installers aren't notarised by Apple, because that costs a yearly fee.

The plugins pass our own tests and plugin validation on Windows and Mac, but the Mac versions haven't been tried inside Logic Pro or other Mac DAWs yet. If you try one, please [tell us how it went](../../issues).

## MidiRip

![The MidiRip window showing notes it found in a synth stem](docs/screenshot.png)

- **Ten modes:** Synth, Chords, Keys, Piano, Guitar, Strings, Bass, Lead, Vocal and Drums
- **Check it by ear:** play the audio and the MIDI together
- **Tidy it up:** sensitivity, quantise, swing, scale lock, and delete notes on the piano roll
- **Drag the MIDI** straight onto a track, or export it

The [MidiRip user guide](docs/LLG%20MidiRip%20User%20Guide.pdf) covers installing, every control and fixing problems.

## BackLine

![The BackLine window showing eight chord ideas and the parts written for one of them](backline/docs/main.png)

- **Listens first:** finds the key and tempo of a loop, stem, vocal or full track
- **Eight chord ideas** at a time, each showing how well it fits
- **Change any chord:** swap, split, remove or add a passing chord
- **Chords page** (coming in 0.4.0): write progressions without any audio, lock the chords you like and reroll the rest
- **Melodies:** seven types, six at a time, written over your chords (coming in 0.4.0)
- **Bass and drums** in several styles, from progressive house to funk, with fresh drum grooves on tap (coming in 0.4.0)
- **Plays along** with your DAW, then drag out MIDI or WAV

This is a first test version and hasn't had much use on real music yet. The [BackLine user guide](backline/docs/LLG%20BackLine%20User%20Guide.pdf) covers installing, every control and fixing problems.

## Code signing policy

Releases are not signed yet, so Windows may show an "unknown publisher" warning. We plan to apply to the [SignPath Foundation](https://signpath.org) for free open-source signing of the Windows installer. The Mac version has no Apple Developer ID signature.

- Committers and reviewers: [urdeadagain](https://github.com/urdeadagain)
- Approvers: [urdeadagain](https://github.com/urdeadagain)

Each release lists a SHA-256 checksum. To check your download, run `Get-FileHash LLG_MidiRip_Windows.zip` in PowerShell, or `shasum -a 256 LLG_MidiRip_Mac.zip` in Terminal on a Mac, and compare.

## Privacy

These programs do not send any information to other computers. Your audio, MIDI and settings stay on your computer.

## Build it

The Windows build is made on Linux. On Ubuntu 24.04:

```bash
sudo apt install cmake ninja-build nsis unzip zip pkg-config libasound2-dev libfreetype-dev libx11-dev libxext-dev libxrandr-dev libxinerama-dev libxcursor-dev libxcomposite-dev
scripts/build.sh
```

The script downloads pinned versions of JUCE, ONNX Runtime and llvm-mingw, and puts the installer in `out/`.

The Mac build needs a Mac with Xcode, CMake and Ninja. Run `scripts/build-mac.sh`. GitHub Actions builds and tests both.

For BackLine, use `backline/build.sh` and `backline/build-mac.sh`. The output goes to `backline/out/`.

| Folder | What's in it |
|---|---|
| `src` | The transcription engine, used by both plugins. It doesn't depend on JUCE. |
| `plugin` | The MidiRip plugin and standalone interface |
| `backline` | Everything else that BackLine needs: songwriting engine, plugin, installers and tests |
| `models` | The AI models |
| `training` | Scripts that made and tested the two models trained for this project |
| `installer` | The Windows and Mac installers |

## Licence

[GNU GPL version 3](LICENSE). The licence covers the apps, not the music you make with them. If you use it on someone else's music, their rights still apply.

They build on [Basic Pitch](https://github.com/spotify/basic-pitch) (Apache 2.0), SwiftF0 (MIT), Transkun (MIT), ONNX Runtime (MIT), JUCE and the VST3 SDK. Notices are in [LICENCES.txt](docs/LICENCES.txt) (MidiRip) and [LICENCES.txt](backline/docs/LICENCES.txt) (BackLine). VST is a trademark of Steinberg Media Technologies GmbH. Audio Units, Logic Pro, GarageBand and Mac are trademarks of Apple Inc.
