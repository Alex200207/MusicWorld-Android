# Code reference

[Back to README](../README.md)

## Architecture

```mermaid
flowchart TD
    A[MainActivity] --> B[NativeGameView]
    B -->|JNI| C[NativeBridge]
    C --> D[native_game.c]
    D -->|ARM / Thumb calls| E[Original executable]
    E -->|Platform services| F[abi_trampoline.S]
    F --> G[pxe_service]
    G --> H[Framebuffer and private files]
    G --> I[Audio command queue]
    H -->|Pixels| B
    I --> J[NativeAudio]
```

The original executable supplies game logic and graphics. Java handles the Android lifecycle, display, input and audio. C loads the executable and implements its platform services. Assembly bridges the original ARM calling convention to C.

## Java components

### MainActivity

Configures portrait orientation, immersive fullscreen and display cutout support. It delegates background, resume, destruction and Back events to `NativeGameView`. Android 11+ uses `WindowInsetsController`; earlier versions use system UI visibility flags.

### NativeGameView

Loads `original/MusicWorld.decoded.pxo`, validates its SHA-256 and starts the native loader. It presents the original `240 × 378` framebuffer without bitmap filtering.

`Choreographer` schedules WISE ticks at 50 ms intervals. The scheduler allows a 2 ms VSYNC tolerance and drops overdue ticks after a stall instead of executing a catch-up burst. Rendering is independent of simulation ticks.

FULL uses separate horizontal and vertical scales. ORIG uses a uniform scale and centers the image. Touch events apply the inverse display transform before entering the original coordinate space. The FULL/ORIG overlay consumes its own events and is shown only in title and main-menu scenes.

Each new view starts in ORIG mode. FULL remains available for the current session.

`background()` removes the frame callback and pauses native time and audio. `resume()` reanchors time and registers one callback chain. `close()` is idempotent: it stops callbacks, releases audio and shuts down the native session. An Exit request closes the session before finishing the activity, so a new activity can boot in the same process. Later lifecycle callbacks on the closed view are ignored.

### NativeBridge

Loads `libmusicworld.so` and exposes these JNI methods:

| Method | Contract |
| :--- | :--- |
| `boot(image, filesFolder)` | Load the exact expanded image for one live session; use the supplied private save directory. |
| `shutdown()` | Close files, release mappings and reset session flags. Safe to repeat; saved files remain on disk. |
| `stepWiseTick()` | Execute one normal WISE tick using monotonic time. |
| `setPaused(paused)` | Freeze time or reanchor it after a pause. |
| `step(ticks)` | Diagnostic stepping, limited to 100 synthetic 50 ms ticks per call. Not used by the view. |
| `touch(action, x, y)` | Original coordinates; actions `0`, `1`, `2` mean down, up and move. |
| `pixels(output)` | Copy `240 × 378` ARGB integers into a preallocated array. |
| `audioCommands()` | Return and drain five-integer command records. |
| `audioData(pointer, length)` | Copy a validated audio range from the RO image. |
| `state()` | Return scene, substate, clock, requested audio state, reserved position and exit flag. |

Native state is global and unsynchronized. Normal calls must remain serialized on the Android UI thread. The audio state field reflects native requests; the reserved audio-position field is not updated from `MediaPlayer`.

### NativeAudio

Consumes sound commands after ticks and input events. Resources are copied from native memory to the private cache as needed.

| Output | Implementation |
| :--- | :--- |
| MIDI | One `MediaPlayer`, released before replacement |
| WAV | `SoundPool`, up to eight streams, cached by original resource address |
| Vibration | `Vibrator`; `VibrationEffect` on API 26+ |
| Volume | Native range 0–7 converted to Android range 0–1 |

WAV playback waits for the asynchronous load callback. Backgrounding pauses playback and cancels vibration. Android's MIDI synthesizer determines the resulting instrument timbre.

## Native loader

### Image

| Property | Value |
| :--- | :--- |
| Asset | `original/MusicWorld.decoded.pxo` |
| Size | 8,456,605 bytes |
| Signature | `PXO4` at the start of the expanded image |
| SHA-256 | `8c197796addd4d73e1f628c4304649f324c604355d5de776784e416a37d39281` |

The asset is already decompressed. The loader is specific to this image and its addresses.

### Memory layout

| Region | Mapping |
| :--- | :--- |
| Descriptor | File offset `0x9F4`, the origin of RO-relative addresses |
| RO | Copy `0x105060` bytes into a `0x106000` allocation |
| RW | Reserve `0x800000` bytes at `0x01000000` |
| Initialized data | Copy `0x70AF04` bytes from file `0x105A54` to `rw + 0x1010` |
| Uninitialized data | Zero-filled anonymous memory |
| Framebuffer | RGB565 storage for `240 × 400`; the first 378 rows are displayed |

The loader requests the fixed RW address without `MAP_FIXED` and rejects another returned address. It does not replace existing process mappings.

Relocation deltas begin at file offset `48`. RO pointers receive the loaded RO base; RW pointers retain their original fixed addresses. After initialization, instruction caches are flushed and executable mappings become read/execute.

### Entry points

These are offsets in the expanded file:

| Offset | Purpose |
| :--- | :--- |
| `0x1A9E8` | Supply platform service tables |
| `0x1582` | Initialize the game |
| `0x15E6` | Process a WISE timer tick |
| `0x165A`, `0x1664`, `0x166E` | Touch down, up and move |
| `0x1562` | Platform clock adapter replaced in memory |

`invoke()` converts a file offset to `ro + offset - descriptor` and sets the Thumb bit before calling it. The on-disk asset is unchanged.

### Timing

`CLOCK_MONOTONIC` supplies elapsed milliseconds. `sync_clock()` updates the shared `[hour, minute, second, millisecond]` structure at `0x0173FDAC`.

The original clock adapter estimates milliseconds from a seconds-only firmware API. The loader redirects that adapter to `game_clock()`. Pausing freezes game time; resuming adjusts the monotonic anchor to exclude time spent in the background.

WISE ticks are scheduled separately, once every 50 ms. The original timer routine decides which work runs during each tick. The firmware date service currently uses a fixed compatibility date with hours, minutes and seconds from the game clock.

### Platform services

The loader creates 128 tables with 128 slots each. Generated ARM stubs identify a group and slot, then enter `pxe_trampoline` and `pxe_service()`.

| Group | Service |
| :--- | :--- |
| `0x01C`, `0x0A8`, `0x1C8` | Framebuffer, screen width and presentation operations |
| `0x014` | Timer configuration compatibility |
| `0x050`, `0x05C` | Date and clock queries |
| `0x044` | Game properties, including English UI selection |
| `0x068` | UTF-16 path copying |
| `0x038` | Private file access |
| `0x158`, `0x15C` | Playback, pause, resume, stop and volume |
| `0x06C` | Normal sound profile query |
| `0x164` | Vibration controls |
| `0x030`, `0x048` | Service lookup and application exit |

Unimplemented requests are logged and return zero. The compatibility layer targets Music World rather than the complete LG WISE SDK.

### ARM trampoline

`abi_trampoline.S` receives original arguments in `r0–r3` and the service index in `r12`. It saves registers and the return address, then passes the service index, arguments, original stack and caller to C.

The result replaces the saved `r0`. Restoring registers and returning through `bx lr` preserves ARM/Thumb interworking. Stack offsets must remain consistent with the register push and temporary allocation.

### Audio queue

Each record is `[operation, a, b, c, d]`. The queue holds 1,024 integers and drops a new record if the complete record will not fit. Reading the queue drains it.

| Operation | Action |
| :--- | :--- |
| `1` | Play the resource at a pointer and length |
| `2` | Stop the current music player |
| `3` / `4` | Pause / resume music |
| `5` | Set volume |
| `6` / `7` | Start / cancel vibration |

`audioData()` validates the RO range and limits a request to 200,000 bytes. Playback currently consumes pointer and length; additional native playback parameters are not all applied.

### Storage

Firmware paths are UTF-16. `filename()` sanitizes the final filename and places it under `files/native-saves/`. Files do not require shared-storage permissions.

A 32-entry table holds file handles, with zero reserved for failure. Writes are flushed before returning. Mappings remain allocated until `shutdown()`. Only a currently live session makes `boot()` return without loading. Failed initialization releases partially allocated resources as well.

## Build tools

| File | Purpose |
| :--- | :--- |
| `tools/verify_assets.py` | Validate the original executable and launcher artwork hashes |
| `tools/check.ps1` | Run resource validation |
| `tools/build.ps1` | Validate, build and copy the APK to `dist/` |
| `CMakeLists.txt` | Build the C/assembly library and link Android logging |
| `app/build.gradle` | Configure application identity, versions, SDK, NDK and ABI |

## Development guidelines

- Keep Java native declarations and JNI signatures synchronized.
- Use `stepWiseTick()` for normal execution; reserve synthetic stepping for diagnostics.
- Keep one Choreographer callback chain and serialize JNI calls on the UI thread.
- Stop callbacks before shutting down native memory. Closed views must not touch a later session.
- Keep touch coordinates consistent with the selected display transform.
- Review addresses and hashes before replacing the executable.
- Validate timing changes on a device at normal speed. Timing counters estimate original frame activity; they are not instruction traces.

## Native lifecycle regression test

```sh
python3 tests/test_native_lifecycle.py
```

The host test compiles the production session destructor into a fixture and checks repeated cleanup, reallocation, saved-file preservation and partial initialization. It requires a C compiler (MSVC Build Tools with a Windows SDK on Windows). GitHub Actions runs it on Ubuntu. It does not execute ARM instructions or replace an Android device test.
