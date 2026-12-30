# ImGui 3D Floating Window / LSAETHER

一个面向 Android 的原生 3D 风格悬浮界面项目，使用 NativeActivity、Dear ImGui、EGL 和 OpenGL ES 3 绘制菜单。菜单 UI 源自 [ligsaz/lshpimgui-](https://github.com/ligsaz/lshpimgui-)，并在此基础上调整了玻璃效果、控件和配色。

## 下载 APK

[下载 LSAETHER.apk](https://github.com/yunbian123dgg/imgui-3d-floating-window/raw/refs/heads/main/LSAETHER.apk)

- Android `arm64-v8a`；最低 SDK 21，目标 SDK 33；版本 `2.1`（versionCode `12`）。
- 此 APK 使用调试签名，仅用于测试和体验，不是正式发布签名。后续若使用不同密钥重签，新 APK 通常不能直接覆盖安装此版本；可能需要先卸载旧版，卸载会清除应用数据。
- SHA-256：`30337cd9577e021ed250a3857428ad95b92d960e8d2aefc29a7bbc525beb35da`

## OPPO Sans 字体及授权

项目在 `jni/src/font.h` 中以字节数组嵌入 **OPPO Sans**；公开 APK 中也包含该嵌入字体。字体版权归 **OPPO 广东移动通信有限公司** 所有。OPPO 官方说明允许个人或企业免费使用，包括商业用途，但要求：不对字体改编或二次开发，不对外售卖字体，不向他方提供其他下载渠道，不用于违法用途。请参阅 [OPPO Sans 官方说明](https://www.coloros.com/article/A00000050/)及 [OPPO Sans 4.0 官方说明](https://www.coloros.com/article/A00000074/)。

字体未作为独立字体包提供；但公开源码中的字节数组可以还原成字体文件，APK 也包含嵌入字体。OPPO 官方页面未明确解释源码公开或随 APK 发布是否属于“其他下载渠道”，请以权利人确认及其适用条款为准。字体不受本项目 Unlicense 授权，使用和分发均须遵循 OPPO 的条款。详见 [第三方许可与声明](THIRD_PARTY_NOTICES.md)。

## 平台与操作

- Android `arm64-v8a`，最低 SDK 21，目标 SDK 33。
- 入口为 `android.app.NativeActivity`；通过 EGL 和 OpenGL ES 3 渲染，用原生 `AInputQueue` 和 `ALooper` 处理输入。
- 音量加键打开菜单，音量减键隐藏菜单。
- APK 不包含独立的 `classes.dex` 文件或 Java 源码；`frontend/embedded_dex.h` 已包含 SensorBridge DEX 字节数组，运行时通过 `InMemoryDexClassLoader` 加载，在 API 26 以下回退到内部目录中的 `DexClassLoader`。该源码包不含用于重新生成此 DEX 的 `SensorBridge.java`。

## 目录

```text
apk/AndroidManifest.xml         NativeActivity 清单
build.sh                        APK 构建脚本
frontend/                       原生前端、构建配置与内嵌 SensorBridge DEX
jni/include/                    ImGui、图像解码及界面头文件
jni/src/                        菜单、特效、字体数据与 ImGui 源码
tools/preview/stub/             预览辅助头文件
third_party/licenses/           第三方许可证
```

主要菜单 UI 代码位于 `jni/src/menu_aether.cpp`、`jni/src/menu_pages.cpp` 和 `jni/src/menu_fx.cpp`。

## 构建

需要 Android NDK r26b、Android SDK Platform 33、Build Tools 34.0.0、JDK（含 `keytool`）、`zip` 等构建工具。脚本在指定的 SDK 版本不可用时会尝试选择已安装的最新版本。

```bash
export ANDROID_NDK_HOME=/path/to/android-ndk-r26b
export ANDROID_SDK_ROOT=/path/to/android-sdk
bash build.sh
```

本仓库提供的 APK 已通过 NDK r26b、SDK Platform 33 和 Build Tools 34.0.0 构建，并验证 APK ZIP 完整性及 v1、v2、v3 签名。脚本的预期产物为根目录下的 `LSAETHER.apk`。脚本会在 `apk/debug.keystore` 不存在时以默认口令生成调试签名密钥；**不要将这个调试密钥用于正式发布**。仓库不包含该构建密钥。

## 界面实现说明

- 面板采用暗色玻璃边框与 3D 立体效果，内部控件使用分层半透明玻璃卡片、胶囊按钮、开关、滑杆等样式。
- `frontend/Android.mk` 中的 `-DLSAETHER_WHITE_BG` 与 `android_frontend.cpp` 的清屏颜色控制白底效果。
- `jni/include/ImGui/imconfig.h` 将 `ImDrawIdx` 设为 32 位，以支持单帧较大的网格。

## 许可与来源

项目原有的 [Unlicense](LICENSE) 仅适用于作者有权按该许可发布的自有代码；菜单 UI 的上游 [ligsaz/lshpimgui-](https://github.com/ligsaz/lshpimgui-) 也提供 Unlicense。**Unlicense 不覆盖 OPPO Sans、Dear ImGui、stb_image 或其他第三方内容。**项目包含 Dear ImGui 1.90.1 WIP（MIT）与 stb_image 2.30（MIT 或公共领域双许可）；具体许可和来源请查看 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) 与 `third_party/licenses/`。
