# VanaSound

VanaSound gives Final Fantasy XI players on Ashita v4 separate volume controls for sound effects and menu sounds. It also fixes a game audio bug that can cause background ambience to fade when another sound starts.

## Installation

1. Download the plugin ZIP from the [latest release](https://github.com/By-T0r/VanaSound/releases/latest).
2. Extract it into your Ashita directory so that `VanaSound.dll` is in `plugins`.
3. Run `/load vanasound`, then `/vsound` to open the mixer. To load the plugin at startup, add `/load vanasound` to your startup script.

## Volume controls

Both sliders range from 0% to 100% and start at 50%. Drag a slider to hear the change. Releasing it saves the setting for your next session. **Restore Defaults** returns both sliders to 50%.

| Command | Action |
| --- | --- |
| `/vsound` | Open or close the mixer |
| `/vsound sfx 50` | Set sound effects to 50% |
| `/vsound ui 50` | Set interface sounds to 50% |
| `/vsound status` | Show both volume settings |

You can also use `/vanasound` for any of these commands. The Sound Effects slider covers positional sounds, including many combat effects. The slider also controls the end of casting sounds such as Cure and Protect. Some sounds already playing keep their previous volume until the game updates them or they finish. Music uses the game's own volume control.

**Mixer demo** — Listen to the two channels as their sliders move.

https://github.com/user-attachments/assets/97dad92d-e125-48c0-af52-993ed95d8abe

## Ambient sound fix

https://github.com/user-attachments/assets/9a78b54c-17e4-4421-92cd-cbaa4e18e5f3

Listen to the background ambience on the two approaches. On the first, VanaSound is loaded. The bees start buzzing and the ambience continues underneath. The player then walks away and unloads the plugin. On the second approach, the buzzing triggers a fade in the ambience. The ambient loop is long, so it takes a while to return.

The fix is active whenever VanaSound is loaded. In one game audio routine, a failed playback request can return `-1`, which the game then stores as a sound handle. VanaSound converts that specific result to the empty handle (`0`) before it is stored. The game retains its original limit on simultaneous sounds.

## Compatibility

Requires Ashita v4 with the x86 plugin interface 4.30. Starting with 0.63, VanaSound recognizes more client builds and automatically locates the audio routines it needs. The mixer starts only when those checks pass. If loading fails, check `VanaSound.log` beside the plugin DLL.

## Building

Use the Visual Studio C++ x86 tools and an Ashita v4 SDK. The build also runs the regression tests.

```powershell
powershell -ExecutionPolicy Bypass -File ./build.ps1 -Sdk <SDK-directory>
```

## License

MIT — Copyright © 2026 By-T0r. See [third-party notices](THIRD_PARTY_NOTICES.md) for bundled components.
