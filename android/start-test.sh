#!/usr/bin/env bash
# Starts the app on a virtual Android phone (GitHub runs this after each build) and fails if it closes by
# itself. With no ROM here it only gets as far as the launcher and the file picker.
#   android/start-test.sh path/to/app-debug.apk
set -u
APK=$1
APP=io.github.batmanrobinpc
SDK=$ANDROID_HOME
IMAGE="system-images;android-34;default;x86_64"
OUT=${OUT:-start-test}
mkdir -p "$OUT"
export ANDROID_AVD_HOME=$HOME/.android/avd   # else the two tools below look in different places
mkdir -p "$ANDROID_AVD_HOME"

echo "== what is in the app"
unzip -l "$APK" | grep "lib/"
for lib in arm64-v8a/libmain.so arm64-v8a/libSDL2.so x86_64/libmain.so x86_64/libSDL2.so; do
    unzip -l "$APK" | grep -q "lib/$lib" || { echo "MISSING: $lib"; exit 1; }
done

echo "== starting a virtual phone"
yes | "$SDK/cmdline-tools/latest/bin/sdkmanager" "$IMAGE" emulator platform-tools > /dev/null
echo no | "$SDK/cmdline-tools/latest/bin/avdmanager" create avd -f -n test -k "$IMAGE" -d pixel_5 > /dev/null
"$SDK/emulator/emulator" -avd test -no-window -no-audio -no-boot-anim -no-snapshot -gpu swiftshader_indirect > "$OUT/emulator.txt" 2>&1 &
EMULATOR=$!
sleep 5
kill -0 $EMULATOR 2>/dev/null || { echo "the virtual phone did not start"; cat "$OUT/emulator.txt"; exit 1; }
adb=$SDK/platform-tools/adb
timeout 300 "$adb" wait-for-device
for _ in $(seq 1 100); do [ "$("$adb" shell getprop sys.boot_completed 2>/dev/null | tr -d '\r')" = 1 ] && break; sleep 3; done
[ "$("$adb" shell getprop sys.boot_completed | tr -d '\r')" = 1 ] || { echo "the virtual phone did not start"; tail -20 "$OUT/emulator.txt"; exit 1; }
sleep 15

fail=0
running() {   # is the same process still there?
    local now; now=$("$adb" shell pidof $APP | tr -d '\r')
    if [ -n "$now" ] && [ "$now" = "$PID" ]; then echo "ok: running $1"; else echo "FAILED: not running $1"; fail=1; fi
}

echo "== starting the app"
"$adb" install -r "$APK"
"$adb" logcat -c
"$adb" shell am start -W -n $APP/.GameActivity
sleep 12
PID=$("$adb" shell pidof $APP | tr -d '\r')
running "after starting"
"$adb" exec-out screencap -p > "$OUT/launcher.png"

echo "== leaving it and coming back"
"$adb" shell input keyevent KEYCODE_HOME; sleep 4
"$adb" shell am start -n $APP/.GameActivity > /dev/null; sleep 6
running "after coming back"

echo "== the file picker"
read -r A B < <("$adb" shell wm size | tr -d '\r' | sed -n 's/.*: \([0-9]*\)x\([0-9]*\)/\1 \2/p' | tail -1)
W=$((A > B ? A : B)); H=$((A > B ? B : A))
"$adb" shell input tap $((W * 95 / 100)) $((H * 255 / 1000)); sleep 6
"$adb" shell dumpsys activity activities | grep -E "ResumedActivity" | head -2
"$adb" exec-out screencap -p > "$OUT/picker.png"
"$adb" shell input keyevent KEYCODE_BACK; sleep 5
running "after the picker"
"$adb" exec-out screencap -p > "$OUT/after.png"

echo "== the app's own log"
"$adb" shell cat /sdcard/Android/data/$APP/files/batmanrobin.log
echo "== Android's log about it"
"$adb" logcat -d > "$OUT/logcat.txt"
grep -E "SDL|FATAL|AndroidRuntime|DEBUG   |libc    |batmanrobin" "$OUT/logcat.txt" | tail -80
"$adb" emu kill > /dev/null 2>&1
exit $fail
