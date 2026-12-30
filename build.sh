#!/usr/bin/env bash
# 一键构建 LSAETHER.apk（纯 JNI / NativeActivity，无 classes.dex）
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"

if [ -z "${ANDROID_NDK_HOME:-}" ]; then
    for d in "$HOME/android-ndk-r26b" "/root/ndk/android-ndk-r26b" "$HOME/Android/Sdk/ndk/"*; do
        if [ -d "$d" ]; then ANDROID_NDK_HOME="$d"; break; fi
    done
fi
if [ -z "${ANDROID_SDK_ROOT:-}" ]; then
    for d in "$HOME/Android/Sdk" "/root/android-sdk"; do
        if [ -d "$d" ]; then ANDROID_SDK_ROOT="$d"; break; fi
    done
fi
if [ -z "${ANDROID_NDK_HOME:-}" ] || [ ! -d "$ANDROID_NDK_HOME" ]; then
    echo "未找到 Android NDK，请设置 ANDROID_NDK_HOME" >&2; exit 1
fi
if [ -z "${ANDROID_SDK_ROOT:-}" ] || [ ! -d "$ANDROID_SDK_ROOT" ]; then
    echo "未找到 Android SDK，请设置 ANDROID_SDK_ROOT" >&2; exit 1
fi

BT="$ANDROID_SDK_ROOT/build-tools/34.0.0"
[ -d "$BT" ] || BT="$(ls -d "$ANDROID_SDK_ROOT"/build-tools/* | sort -V | tail -1)"
PLATFORM_DIR="$ANDROID_SDK_ROOT/platforms/android-33"
[ -d "$PLATFORM_DIR" ] || PLATFORM_DIR="$(ls -d "$ANDROID_SDK_ROOT"/platforms/android-* | sort -V | tail -1)"
AJ="$PLATFORM_DIR/android.jar"

echo "==> NDK: $ANDROID_NDK_HOME"
echo "==> SDK: $ANDROID_SDK_ROOT"

echo "==> [1/4] 编译 liblsaether.so（内嵌 dex 数组）"
(
    cd "$ROOT/frontend"
    "$ANDROID_NDK_HOME/ndk-build" NDK_PROJECT_PATH=. APP_BUILD_SCRIPT=./Android.mk \
        NDK_APPLICATION_MK=../jni/Application.mk -j"$(nproc)"
)

echo "==> [2/4] 链接 Manifest（不生成 classes.dex）"
cd "$ROOT/apk"
rm -rf build
mkdir -p build/stage/lib/arm64-v8a
"$BT/aapt2" link -o build/app-unaligned.apk --manifest AndroidManifest.xml -I "$AJ" \
    --min-sdk-version 21 --target-sdk-version 33 --version-code 12 --version-name 2.1
cp "$ROOT/frontend/libs/arm64-v8a/liblsaether.so" build/stage/lib/arm64-v8a/liblsaether.so

echo "==> [3/4] 打包并对齐"
(cd build/stage && zip -q -r ../app-unaligned.apk lib/arm64-v8a/liblsaether.so)
"$BT/zipalign" -f -p 4 build/app-unaligned.apk build/app-aligned.apk

echo "==> [4/4] 签名"
if [ ! -f debug.keystore ]; then
    keytool -genkeypair -keystore debug.keystore -alias lsaether \
        -storepass android -keypass android -keyalg RSA -keysize 2048 \
        -validity 10000 -dname "CN=LSAETHER, OU=Menu, O=LSAETHER, L=CN, S=CN, C=CN" >/dev/null 2>&1
fi
"$BT/apksigner" sign --ks debug.keystore --ks-pass pass:android --key-pass pass:android \
    --v1-signing-enabled true --v2-signing-enabled true \
    --out "$ROOT/LSAETHER.apk" build/app-aligned.apk
"$BT/apksigner" verify "$ROOT/LSAETHER.apk"
echo "构建完成: $ROOT/LSAETHER.apk"
