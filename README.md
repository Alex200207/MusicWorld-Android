<p align="center">
  <img src="app/src/main/res/drawable-nodpi/music_world_logo.png" width="144" alt="Music World logo">
</p>

# Music World for Android

An Android adaptation of Com2uS **Music World** from the LG Cookie Fresh GS290. It runs the original ARM executable with Android services for graphics, touch input, audio and storage.

[Download APK](https://github.com/Alex200207/MusicWorld-Android/releases/download/v1.0.1/MusicWorld-debug.apk) · [Releases](https://github.com/Alex200207/MusicWorld-Android/releases) · [Technical guide](docs/CODE.md)

## Compatibility

| Requirement | Details |
| :--- | :--- |
| Android | 6.0 or later, API 23+ |
| CPU support | 32-bit ARM applications (`armeabi-v7a`) |
| Game language | English |
| Reference device | Samsung Galaxy S21 Ultra, SM-G998U |
| Current version | 1.0.1 |

Devices that only support 64-bit applications are not compatible. The downloadable APK is debug-signed and supports direct installation.

## Installation

### Download the APK

1. Download **[MusicWorld-debug.apk](https://github.com/Alex200207/MusicWorld-Android/releases/download/v1.0.1/MusicWorld-debug.apk)** from the release.
2. Open the file on your phone.
3. Allow installation from your file manager when prompted, then install and launch **Music World**.

All game resources are included in the APK.

### Install over USB

Enable **USB debugging**, connect the phone and accept the debugging authorization. With Android Platform-Tools installed, run:

```powershell
adb devices -l
$deviceSerial = 'DEVICE_SERIAL'
adb -s $deviceSerial install -r .\dist\MusicWorld-debug.apk
adb -s $deviceSerial shell am start -n world.music.recreation/.MainActivity
```

Replace `DEVICE_SERIAL` with the identifier shown by ADB. Updates installed with the same signing key preserve application data. Uninstalling the app removes local progress and settings.

## Playing

Tap the title screen to open the original menu.

| Menu | Function |
| :--- | :--- |
| **Play** | Game modes and progression |
| **JukeBox** | Music playback |
| **Instruction** | Gesture and gameplay tutorials |
| **Settings** | Sound, vibration and synchronization settings |
| **High Score** | Saved scores |

The title screen and main menu include a display selector:

- **FULL** fills the screen, scaling width and height independently.
- **ORIG** preserves the original `240 × 378` aspect ratio.

The app always starts in **ORIG** mode. Selecting FULL affects the current session only. Moving the app to the background pauses its clock and audio.

## Build from source

### Requirements

| Tool | Version |
| :--- | :--- |
| JDK | 17 |
| Android SDK | Platform 35 |
| Android NDK | `27.1.12297006` |
| CMake | `3.22.1` |
| Python | 3, standard library only |
| Gradle | `9.7.1`, included wrapper |
| Android Gradle Plugin | `8.8.2` |

Install the Android components through Android Studio's **SDK Manager**, or use the SDK command-line tools:

```powershell
sdkmanager "platform-tools" "platforms;android-35" "build-tools;35.0.0" "ndk;27.1.12297006" "cmake;3.22.1"
sdkmanager --licenses
```

Set `ANDROID_HOME` or create a local `local.properties` file containing your SDK location:

```properties
sdk.dir=/path/to/Android/Sdk
```

From the project root, run:

```powershell
.\tools\build.ps1
```

The script validates resources, builds the app and copies the APK to `dist/MusicWorld-debug.apk`. The first build downloads Gradle and build dependencies.

To validate resources without building:

```powershell
.\tools\check.ps1
```

To invoke Gradle directly:

```powershell
.\gradlew.bat :app:assembleDebug --no-daemon
```

The direct Gradle output is `app/build/outputs/apk/debug/app-debug.apk`.

## Project structure

```text
app/src/main/
├── AndroidManifest.xml
├── assets/original/MusicWorld.decoded.pxo
├── java/world/music/recreation/
│   ├── MainActivity.java      # Android window and lifecycle
│   ├── NativeGameView.java    # Frame scheduling, display and touch input
│   ├── NativeBridge.java      # JNI interface
│   └── NativeAudio.java       # Music, effects and vibration
├── cpp/
│   ├── native_game.c          # PXO loader and platform services
│   ├── abi_trampoline.S       # ARM service-call bridge
│   └── CMakeLists.txt
└── res/                      # Launcher artwork

docs/CODE.md                  # Architecture and native interfaces
tools/                        # Build and resource verification
```

See the [technical guide](docs/CODE.md) for the execution flow, memory layout and JNI contracts.

## Troubleshooting

| Problem | Resolution |
| :--- | :--- |
| ADB shows `unauthorized` | Unlock the phone and accept the USB debugging request. |
| Multiple ADB devices | Select the phone with `adb -s DEVICE_SERIAL`. |
| `SDK location not found` | Set `ANDROID_HOME` or check `local.properties`. |
| Missing NDK or CMake | Install the versions listed above. |
| `INSTALL_FAILED_NO_MATCHING_ABIS` | Use a device with 32-bit ARM application support. |
| `INSTALL_FAILED_UPDATE_INCOMPATIBLE` | Build with the same signing key as the installed app. |
| `Original resource hash mismatch` | Restore the original asset from the repository. |

Application logs are available through ADB:

```powershell
$deviceSerial = 'DEVICE_SERIAL'
$gameProcess = (adb -s $deviceSerial shell pidof world.music.recreation).Trim()
adb -s $deviceSerial logcat --pid=$gameProcess -s PXE MusicWorldTiming MusicWorldAudio AndroidRuntime
```
