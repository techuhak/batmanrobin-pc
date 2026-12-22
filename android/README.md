# The Android version

The same game code as the PC version, as an app for Android 8.0 and newer (64-bit phones, tablets and TV
boxes). You need your own dump of the USA cartridge, as on PC: none is in the app.

**Status: first version. It starts on a virtual phone, but has not been tried on a real device.** See "What has been checked" below.

## Get the app without installing any tools

GitHub can build it for you:

1. Fork this repository on GitHub (your own copy) with these files on its main branch.
2. Open the fork's **Actions** tab, turn workflows on if it asks, choose **Android app**, then **Run workflow**.
   After that, every change to the main branch builds the app again by itself.
3. When the run has finished, open it and download **batmanrobin-android** under *Artifacts*. Inside the zip is
   `app-debug.apk`.
4. Copy the APK to the phone and open it. Android asks once whether to allow installing from that app.

Each run signs the app with a new test key, so remove the old version before installing a newer one (this
also removes its settings and its copy of the ROM).

## Or build it on your PC

Install Android Studio, then in its SDK Manager: Android 14 (API 34), NDK 27.2.12479018 and CMake 3.22.1.

```
git submodule update --init recomp/engine
git -C recomp/engine submodule update --init -- external
sh android/get-sdl.sh
```

Open the `android` folder in Android Studio and press Run.

## Playing

- The first start shows the launcher. Press **Browse...** and choose your ROM. The app keeps a copy.
- On screen: a D-pad, A, B, C and START; REWIND (hold), SAVE and LOAD at the top. They disappear when a
  controller is used and come back when the screen is touched.
- Controllers work as on PC, with the Controls tab to change buttons.
- **Back**, twice, leaves the game. Quick saves last only until then, as on PC.
- On a TV with no file picker, copy the ROM into the app's folder (the launcher shows where) and restart.

If something goes wrong, `batmanrobin.log` in that same folder says what happened:
`adb pull /sdcard/Android/data/io.github.batmanrobinpc/files/batmanrobin.log`

## Not in this version

- Achievements (their requests use libcurl, which Android does not have) and shader presets (librashader).
- 32-bit devices.
- Online play is in the app but nobody has tried it between a phone and a PC.

## How it fits together

| File | What it does |
|---|---|
| `android/app/src/main/java/.../GameActivity.java` | The app's screen: SDL's own, plus the file picker |
| `recomp/platform/native/android_host.cpp` | The C++ side of it, and where the app starts |
| `recomp/platform/native/touch.cpp` | The on-screen controls |
| `android/get-sdl.sh` | Fetches SDL2, which is built into the app |
| `.github/workflows/android.yml` | The build on GitHub |

Everything else is the PC version's code. The few lines that differ are inside `#ifdef __ANDROID__`, which
the compiler skips on Windows and Linux.

## What has been checked

On a PC, without a phone: the port's C and C++ compiles for 64-bit ARM Android with Android's own C headers and
uses only functions Android 8 has; the Java class and the app's resources compile; the on-screen controls pass
their self-test (`BR_TOUCH_SELFTEST=1`); the Linux version still builds and passes its self-tests. GitHub
builds the app and starts it on a virtual Android 14 phone after each change (`android/start-test.sh`): the launcher
opens, survives leaving and coming back, and opens the file picker. The game itself has not been played in this version.

## License

The engine is PolyForm Noncommercial, so this app may not be sold or used commercially. See `NOTICE.md`.
