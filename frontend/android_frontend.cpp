// LSAETHER Android 前端渲染库
// 把 AETHER 菜单 UI（原项目的视觉/设置/主题三页）通过 EGL + OpenGL ES 3
// 渲染到 Java 层提供的 Surface 上，供 APK 直接打开查看与交互。
// 说明：本库只负责界面前端展示，不涉及任何游戏内存读写逻辑。

#include <jni.h>
#include <android/log.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <android/native_activity.h>
#include <android/input.h>
#include <android/keycodes.h>
#include <android/looper.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "embedded_dex.h"

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include "preview_stub.h"
#include "font.h"
#include "menu_backgrounds.h"
#include "menu_aether.h"
#include "menu_fx.h"
#include "imgui.h"
#include "imgui_impl_opengl3.h"

#define LOG_TAG "LSAETHER"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

// ---------------- 前端预览用全局对象 / 钩子桩 ----------------
绘制 绘制;

int native_window_screen_x = 2400;
int native_window_screen_y = 1080;
bool 悬浮窗 = true;

bool BiziMenu_IsConnected() { return true; }
void BiziMenu_Connect() {}
void BiziMenu_SaveAll() {}
void BiziMenu_ReloadAll() {}
void BiziMenu_Exit() {}

// 与 tools/preview/preview.cpp 相同的做法：直接纳入菜单实现（单翻译单元）
#include "menu_aether.cpp"
#include "menu_pages.cpp"

namespace {

struct TouchEvent {
    int action;  // 0=down 1=up 2=move 3=cancel
    float x;
    float y;
};

std::mutex gTouchMutex;
std::vector<TouchEvent> gTouchQueue;

// 手机传感器输入（屏幕坐标系下的重力与线性加速度）
std::atomic<bool> gSensorActive{false};
std::atomic<float> gGravityRight{0.0f};
std::atomic<float> gGravityUp{9.81f};
std::atomic<float> gGravityZ{0.0f};
std::atomic<float> gLinearRight{0.0f};
std::atomic<float> gLinearUp{0.0f};
std::atomic<float> gLinearZ{0.0f};

// NativeActivity 状态
ANativeActivity* gActivity = nullptr;
std::atomic<bool> gHasNativeWindow{false};
std::atomic<int> gRenderWidth{0};
std::atomic<int> gRenderHeight{0};
// 菜单显隐状态：音量+ 打开，音量- 隐藏
std::atomic<bool> gMenuVisible{true};

// 输入事件接收线程
std::atomic<bool> gInputRunning{false};
std::thread gInputThread;

// 动态加载的 Java 类（内嵌 dex）全局引用
jobject gDexLoaderGlobal = nullptr;
jobject gDexBufferGlobal = nullptr;
jclass gBridgeClassGlobal = nullptr;
jmethodID gBridgeStartMethod = nullptr;
jmethodID gBridgeStopMethod = nullptr;

std::mutex gStateMutex;
std::thread gRenderThread;
std::atomic<bool> gRunning{false};
ANativeWindow* gPendingWindow = nullptr;
int gPendingWidth = 0;
int gPendingHeight = 0;

// EGL / GL 资源（只在本渲染线程内使用）
EGLDisplay gEglDisplay = EGL_NO_DISPLAY;
EGLSurface gEglSurface = EGL_NO_SURFACE;
EGLContext gEglContext = EGL_NO_CONTEXT;
EGLConfig gEglConfig = nullptr;

GLuint gBgTex[3] = {0, 0, 0};
int gBgW[3] = {0, 0, 0};
int gBgH[3] = {0, 0, 0};
GLuint gLogoTex = 0;
int gLogoW = 0;
int gLogoH = 0;

bool gImGuiReady = false;

bool createTextureFromMemory(const unsigned char* data, int size, GLuint* outTex, int* outW,
                             int* outH) {
    if (!data || size <= 0) return false;
    int w = 0, h = 0, comp = 0;
    stbi_uc* pixels = stbi_load_from_memory(data, size, &w, &h, &comp, 4);
    if (!pixels) {
        LOGE("decode image failed: %s", stbi_failure_reason());
        return false;
    }
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glBindTexture(GL_TEXTURE_2D, 0);
    stbi_image_free(pixels);
    if (!tex) return false;
    *outTex = tex;
    *outW = w;
    *outH = h;
    return true;
}

bool initEGL(ANativeWindow* window, int& width, int& height) {
    gEglDisplay = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (gEglDisplay == EGL_NO_DISPLAY) {
        LOGE("eglGetDisplay failed");
        return false;
    }
    if (!eglInitialize(gEglDisplay, nullptr, nullptr)) {
        LOGE("eglInitialize failed");
        return false;
    }

    const EGLint configAttribs[] = {
        EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
        EGL_RED_SIZE, 8,
        EGL_GREEN_SIZE, 8,
        EGL_BLUE_SIZE, 8,
        EGL_ALPHA_SIZE, 8,
        EGL_DEPTH_SIZE, 24,
        EGL_STENCIL_SIZE, 8,
        EGL_NONE,
    };
    EGLint numConfigs = 0;
    if (!eglChooseConfig(gEglDisplay, configAttribs, &gEglConfig, 1, &numConfigs) ||
        numConfigs < 1) {
        LOGE("eglChooseConfig failed");
        return false;
    }

    EGLint nativeFormat = 0;
    eglGetConfigAttrib(gEglDisplay, gEglConfig, EGL_NATIVE_VISUAL_ID, &nativeFormat);
    ANativeWindow_setBuffersGeometry(window, 0, 0, nativeFormat);

    gEglSurface = eglCreateWindowSurface(gEglDisplay, gEglConfig, window, nullptr);
    if (gEglSurface == EGL_NO_SURFACE) {
        LOGE("eglCreateWindowSurface failed: 0x%x", eglGetError());
        return false;
    }

    const EGLint contextAttribs[] = {
        EGL_CONTEXT_CLIENT_VERSION, 3,
        EGL_NONE,
    };
    gEglContext = eglCreateContext(gEglDisplay, gEglConfig, EGL_NO_CONTEXT, contextAttribs);
    if (gEglContext == EGL_NO_CONTEXT) {
        LOGE("eglCreateContext failed: 0x%x", eglGetError());
        return false;
    }
    if (!eglMakeCurrent(gEglDisplay, gEglSurface, gEglSurface, gEglContext)) {
        LOGE("eglMakeCurrent failed: 0x%x", eglGetError());
        return false;
    }
    if (width <= 0 || height <= 0) {
        EGLint qw = 0;
        EGLint qh = 0;
        if (eglQuerySurface(gEglDisplay, gEglSurface, EGL_WIDTH, &qw) &&
            eglQuerySurface(gEglDisplay, gEglSurface, EGL_HEIGHT, &qh)) {
            width = qw;
            height = qh;
        }
    }
    glViewport(0, 0, width, height);
    LOGI("EGL ready: %dx%d GL=%s", width, height, glGetString(GL_VERSION));
    return true;
}

void destroyEGL() {
    if (gEglDisplay != EGL_NO_DISPLAY) {
        eglMakeCurrent(gEglDisplay, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (gEglSurface != EGL_NO_SURFACE) {
            eglDestroySurface(gEglDisplay, gEglSurface);
            gEglSurface = EGL_NO_SURFACE;
        }
        if (gEglContext != EGL_NO_CONTEXT) {
            eglDestroyContext(gEglDisplay, gEglContext);
            gEglContext = EGL_NO_CONTEXT;
        }
        eglTerminate(gEglDisplay);
        gEglDisplay = EGL_NO_DISPLAY;
    }
}

bool initImGui(int width, int height) {
    if (gImGuiReady) return true;

    const int longSide = std::max(width, height);
    const int shortSide = std::min(width, height);
    native_window_screen_x = longSide;
    native_window_screen_y = shortSide;

    MenuAether_LoadConfig();

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(static_cast<float>(width), static_cast<float>(height));

    ImFontGlyphRangesBuilder builder;
    builder.AddRanges(io.Fonts->GetGlyphRangesDefault());
    builder.AddText(MenuAether_GlyphText());
    // 必须保证 ranges 在字体图集构建完成前一直有效（字体配置只保存指针）
    static ImVector<ImWchar> ranges;
    ranges.clear();
    builder.BuildRanges(&ranges);

    const float scale = MenuAether_UiScale(longSide, shortSide);
    ImFontConfig fontConfig;
    fontConfig.OversampleH = 2;
    fontConfig.OversampleV = 2;
    fontConfig.PixelSnapH = true;
    // 字体数据是静态常量数组，不能被 ImFontAtlas 析构时 free，否则会 invalid free 崩溃
    fontConfig.FontDataOwnedByAtlas = false;
    ImFont* uiFont = io.Fonts->AddFontFromMemoryTTF(
        (void*)OPPOSans_H, OPPOSans_H_size, 30.0f * scale, &fontConfig, ranges.Data);
    ImFont* displayFont = io.Fonts->AddFontFromMemoryTTF(
        (void*)OPPOSans_H, OPPOSans_H_size, 52.0f * scale, &fontConfig, ranges.Data);
    MenuAether_SetFonts(uiFont, displayFont);
    io.FontDefault = uiFont;

    // 立即构建字体图集，确保 ranges 与字体数据在首次上传纹理前就绪
    if (!io.Fonts->Build()) {
        LOGE("font atlas build failed");
        return false;
    }
    LOGI("font atlas: %dx%d, ranges=%d", io.Fonts->TexWidth, io.Fonts->TexHeight,
         ranges.Size);

    // 背景与 Logo 贴图
    const unsigned char* bgData[3] = {
        menu_backgrounds::kBackground1,
        menu_backgrounds::kBackground2,
        menu_backgrounds::kBackground3,
    };
    const unsigned int bgSize[3] = {
        menu_backgrounds::kBackground1Size,
        menu_backgrounds::kBackground2Size,
        menu_backgrounds::kBackground3Size,
    };
    for (int i = 0; i < 3; ++i) {
        if (createTextureFromMemory(bgData[i], static_cast<int>(bgSize[i]), &gBgTex[i],
                                    &gBgW[i], &gBgH[i])) {
            MenuAether_SetBackgroundTexture(i, reinterpret_cast<ImTextureID>(static_cast<intptr_t>(gBgTex[i])),
                                            gBgW[i], gBgH[i]);
        }
    }
    if (createTextureFromMemory(menu_backgrounds::kLogo,
                                static_cast<int>(menu_backgrounds::kLogoSize), &gLogoTex,
                                &gLogoW, &gLogoH)) {
        MenuAether_SetLogoTexture(reinterpret_cast<ImTextureID>(static_cast<intptr_t>(gLogoTex)),
                                  gLogoW, gLogoH);
    }

    // 前端演示数据：让界面展示完整状态（与 Windows 预览器一致）
    绘制.按钮.方框 = true;
    绘制.按钮.血量 = true;
    绘制.按钮.距离 = true;
    绘制.按钮.名字 = true;
    绘制.按钮.骨骼 = true;
    绘制.按钮.射线 = true;
    绘制.按钮.手持 = true;
    绘制.按钮.人数 = true;
    绘制.按钮.雷达 = true;

    // 初始化为预览器中的立体展示姿态（可点击/拖动交互）
    ma::gView3D.poseLock = true;
    ma::gView3D.userYaw = -0.245f;
    ma::gView3D.userPitch = 0.052f;
    ma::gView3D.yaw = -0.245f;
    ma::gView3D.pitch = 0.052f;
    ma::gTime = 8.567f;
    ma::gMenuTransition = 1.0f;
    ma::gPageReveal = 1.0f;
    ma::gNavPosition = 0.0f;
    ma::gWasVisible = true;
    ma::gAccent = ma::kThemes[ma::gState.accentChoice].accent;
    ma::gAccent2 = ma::kThemes[ma::gState.accentChoice].accent2;

    if (!ImGui_ImplOpenGL3_Init("#version 300 es")) {
        LOGE("ImGui_ImplOpenGL3_Init failed");
        return false;
    }
    gImGuiReady = true;
    return true;
}

void destroyImGui() {
    if (!gImGuiReady) return;
    ImGui_ImplOpenGL3_Shutdown();
    ImGui::DestroyContext();
    gImGuiReady = false;
    for (int i = 0; i < 3; ++i) {
        if (gBgTex[i]) {
            glDeleteTextures(1, &gBgTex[i]);
            gBgTex[i] = 0;
        }
    }
    if (gLogoTex) {
        glDeleteTextures(1, &gLogoTex);
        gLogoTex = 0;
    }
}

void renderLoop(ANativeWindow* window, int width, int height) {
    LOGI("renderLoop start %dx%d", width, height);
    if (!initEGL(window, width, height)) {
        LOGE("initEGL failed");
        ANativeWindow_release(window);
        gRunning.store(false);
        return;
    }
    if (!initImGui(width, height)) {
        LOGE("initImGui failed");
        destroyEGL();
        ANativeWindow_release(window);
        gRunning.store(false);
        return;
    }
    gRenderWidth.store(width);
    gRenderHeight.store(height);

    auto lastTime = std::chrono::steady_clock::now();
    bool fontCpuDataReleased = false;
    float menuFade = 0.0f;  // 0=完全隐藏 1=完全显示，启动时淡入
    while (gRunning.load()) {
        auto frameStart = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(frameStart - lastTime).count();
        lastTime = frameStart;
        dt = std::clamp(dt, 0.001f, 0.05f);

        // 菜单显隐淡入淡出过渡（约 0.3s，smoothstep 缓动）
        const bool wantVisible = gMenuVisible.load();
        const float fadeSpeed = 3.5f;
        if (wantVisible) {
            menuFade = std::min(1.0f, menuFade + dt * fadeSpeed);
        } else {
            menuFade = std::max(0.0f, menuFade - dt * fadeSpeed);
        }
        const float menuAlpha = menuFade * menuFade * (3.0f - 2.0f * menuFade);
        const bool allowInput = wantVisible && menuFade > 0.88f;

        ImGui_ImplOpenGL3_NewFrame();
        if (!fontCpuDataReleased) {
            // 首帧字体纹理已上传 GPU，释放 CPU 侧 Alpha8/RGBA32 图集内存（高分辨率下约几十 MB）
            ImGui::GetIO().Fonts->ClearTexData();
            fontCpuDataReleased = true;
        }
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = ImVec2(static_cast<float>(width), static_cast<float>(height));
        io.DeltaTime = dt;

        // 手机倾斜 / 晃动驱动菜单 3D 姿态
        if (gSensorActive.load()) {
            const float gr = gGravityRight.load();
            const float gu = gGravityUp.load();
            const float gz = gGravityZ.load();
            const float lr = gLinearRight.load();
            const float lu = gLinearUp.load();
            const float mag = std::sqrt(gr * gr + gu * gu + gz * gz);
            float nx = 0.0f;
            float nz = 0.0f;
            if (mag > 0.5f) {
                nx = gr / mag;
                nz = gz / mag;
            }
            // 倾斜（重力）：左右倾斜 -> yaw，前后倾斜 -> pitch
            // 重力倾斜各自限定较小范围，给上下/左右晃动留出充分摆动空间
            const float tiltYaw = std::clamp(-0.08f - nx * 1.15f, -0.55f, 0.55f);
            const float tiltPitch = std::clamp(0.035f + nz * 1.15f, -0.16f, 0.16f);
            // 晃动（线性加速度）：上下晃动 -> pitch 加大灵敏度和幅度
            const float shakeYaw = std::clamp(lr * 0.020f, -0.30f, 0.30f);
            const float shakePitch = std::clamp(lu * 0.050f, -0.34f, 0.34f);
            const float yawTarget = tiltYaw - shakeYaw;
            const float pitchTarget = tiltPitch + shakePitch;
            ma::gView3D.poseLock = true;
            ma::gView3D.userYaw = std::clamp(yawTarget, -ma::kYawLimit, ma::kYawLimit);
            ma::gView3D.userPitch = std::clamp(pitchTarget, -ma::kPitchLimit, ma::kPitchLimit);
        }

        {
            std::lock_guard<std::mutex> lock(gTouchMutex);
            if (allowInput) {
                for (const TouchEvent& ev : gTouchQueue) {
                    io.AddMousePosEvent(ev.x, ev.y);
                    if (ev.action == 0) {
                        io.AddMouseButtonEvent(0, true);
                    } else if (ev.action == 1 || ev.action == 3) {
                        io.AddMouseButtonEvent(0, false);
                    }
                }
            } else {
                // 隐藏/淡入淡出期间屏蔽交互，并释放可能按住的鼠标键
                io.AddMousePosEvent(-100000.0f, -100000.0f);
                io.AddMouseButtonEvent(0, false);
            }
            gTouchQueue.clear();
        }

        ImGui::NewFrame();
        // 始终以 visible=true 让菜单保持完整布局，显隐过渡由外层 alpha 淡入淡出完成
        bool visible = true;
        MenuAether_Render(&visible);
        if (!visible) {
            // 点击菜单右上角 ×：切换为隐藏，触发淡出，可用音量+ 再次淡入
            gMenuVisible.store(false);
        }
        ImGui::Render();

        ImDrawData* drawData = ImGui::GetDrawData();
        // 菜单整体透明度乘到顶点颜色上，实现淡出淡入
        if (drawData && menuAlpha < 0.999f) {
            for (int n = 0; n < drawData->CmdListsCount; ++n) {
                ImDrawList* cmdList = drawData->CmdLists[n];
                for (int i = 0; i < cmdList->VtxBuffer.Size; ++i) {
                    ImDrawVert& v = cmdList->VtxBuffer[i];
                    const ImU32 a = (v.col >> IM_COL32_A_SHIFT) & 0xFFu;
                    const ImU32 scaled = static_cast<ImU32>(a * menuAlpha + 0.5f);
                    v.col = (v.col & ~IM_COL32_A_MASK) | (scaled << IM_COL32_A_SHIFT);
                }
            }
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, width, height);
        glDisable(GL_SCISSOR_TEST);
        glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        if (drawData && menuAlpha > 0.001f) {
            ImGui_ImplOpenGL3_RenderDrawData(drawData);
        }
        eglSwapBuffers(gEglDisplay, gEglSurface);

        // 限制到约 60 FPS
        auto elapsed = std::chrono::steady_clock::now() - frameStart;
        auto target = std::chrono::microseconds(16667);
        if (elapsed < target) {
            std::this_thread::sleep_for(target - elapsed);
        }
    }

    destroyImGui();
    destroyEGL();
    ANativeWindow_release(window);
    LOGI("renderLoop exit");
}

void stopRenderer() {
    gRunning.store(false);
    if (gRenderThread.joinable()) {
        gRenderThread.join();
    }
    std::lock_guard<std::mutex> lock(gTouchMutex);
    gTouchQueue.clear();
}

// ---------------- 触摸输入队列（NativeActivity AInputQueue） ----------------
void pushTouchEvent(int action, float x, float y) {
    std::lock_guard<std::mutex> lock(gTouchMutex);
    gTouchQueue.push_back(TouchEvent{action, x, y});
}

int inputEventCallback(int /*fd*/, int /*events*/, void* data) {
    AInputQueue* queue = static_cast<AInputQueue*>(data);
    if (!queue) return 1;
    AInputEvent* event = nullptr;
    while (AInputQueue_getEvent(queue, &event) >= 0) {
        int handled = 0;
        const int32_t type = event ? AInputEvent_getType(event) : 0;
        if (type == AINPUT_EVENT_TYPE_KEY) {
            const int32_t keyCode = AKeyEvent_getKeyCode(event);
            if (keyCode == AKEYCODE_VOLUME_UP || keyCode == AKEYCODE_VOLUME_DOWN) {
                const int32_t action = AKeyEvent_getAction(event);
                if (action == AKEY_EVENT_ACTION_DOWN && AKeyEvent_getRepeatCount(event) == 0) {
                    if (keyCode == AKEYCODE_VOLUME_UP) {
                        gMenuVisible.store(true);   // 音量+：打开菜单
                        LOGI("volume up: show menu");
                    } else {
                        gMenuVisible.store(false);  // 音量-：隐藏菜单
                        LOGI("volume down: hide menu");
                    }
                }
                handled = 1;  // 消费音量键，避免同时改系统音量
            }
        } else if (type == AINPUT_EVENT_TYPE_MOTION) {
            const int32_t action = AMotionEvent_getAction(event) & AMOTION_EVENT_ACTION_MASK;
            const float x = AMotionEvent_getX(event, 0);
            const float y = AMotionEvent_getY(event, 0);
            int mapped = -1;
            if (action == AMOTION_EVENT_ACTION_DOWN ||
                action == AMOTION_EVENT_ACTION_POINTER_DOWN) {
                mapped = 0;
            } else if (action == AMOTION_EVENT_ACTION_UP ||
                       action == AMOTION_EVENT_ACTION_POINTER_UP ||
                       action == AMOTION_EVENT_ACTION_CANCEL) {
                mapped = 1;
            } else if (action == AMOTION_EVENT_ACTION_MOVE) {
                mapped = 2;
            }
            if (mapped >= 0) {
                pushTouchEvent(mapped, x, y);
            }
            handled = 1;
        }
        if (event) {
            AInputQueue_finishEvent(queue, event, handled);
        }
    }
    return 1;
}

void inputThreadFunc(AInputQueue* queue) {
    ALooper* looper = ALooper_prepare(ALOOPER_PREPARE_ALLOW_NON_CALLBACKS);
    AInputQueue_attachLooper(queue, looper, 1, inputEventCallback, queue);
    while (gInputRunning.load()) {
        ALooper_pollOnce(50, nullptr, nullptr, nullptr);
    }
    AInputQueue_detachLooper(queue);
}

void stopInput() {
    gInputRunning.store(false);
    if (gInputThread.joinable()) {
        gInputThread.join();
    }
}

// ---------------- 内嵌 dex 动态加载 ----------------
void jniNativeSensor(JNIEnv* /*env*/, jclass /*clazz*/, jfloat gRight, jfloat gUp, jfloat gZ,
                     jfloat linRight, jfloat linUp, jfloat linZ) {
    gGravityRight.store(gRight);
    gGravityUp.store(gUp);
    gGravityZ.store(gZ);
    gLinearRight.store(linRight);
    gLinearUp.store(linUp);
    gLinearZ.store(linZ);
    gSensorActive.store(true);
}

bool writeAllBytes(const std::string& path, const unsigned char* data, size_t size) {
    int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return false;
    size_t written = 0;
    while (written < size) {
        ssize_t n = write(fd, data + written, size - written);
        if (n <= 0) {
            close(fd);
            return false;
        }
        written += static_cast<size_t>(n);
    }
    close(fd);
    return true;
}

jobject getAppClassLoader(JNIEnv* env, jobject activityObj) {
    jclass classLoaderCls = env->FindClass("java/lang/ClassLoader");
    if (!classLoaderCls || env->ExceptionCheck()) {
        env->ExceptionClear();
        return nullptr;
    }
    jmethodID getSystem = env->GetStaticMethodID(
        classLoaderCls, "getSystemClassLoader", "()Ljava/lang/ClassLoader;");
    if (!getSystem || env->ExceptionCheck()) {
        env->ExceptionClear();
        return nullptr;
    }
    jobject loader = env->CallObjectMethod(classLoaderCls, getSystem);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        return nullptr;
    }
    (void)activityObj;
    return loader;
}

bool loadEmbeddedSensorBridge(ANativeActivity* activity) {
    JNIEnv* env = activity ? activity->env : nullptr;
    if (!env) return false;

    jobject loader = nullptr;
    jobject bufferGlobal = nullptr;

    if (!loader && activity->sdkVersion >= 26) {
        jclass inMemCls = env->FindClass("dalvik/system/InMemoryDexClassLoader");
        if (!inMemCls || env->ExceptionCheck()) {
            env->ExceptionClear();
            inMemCls = nullptr;
        }
        if (inMemCls) {
            jmethodID ctor = env->GetMethodID(
                inMemCls, "<init>",
                "(Ljava/nio/ByteBuffer;Ljava/lang/ClassLoader;)V");
            if (!ctor || env->ExceptionCheck()) {
                env->ExceptionClear();
                ctor = nullptr;
            }
            jobject parent = getAppClassLoader(env, activity->clazz);
            if (ctor && parent) {
                jobject buffer = env->NewDirectByteBuffer(
                    const_cast<unsigned char*>(kEmbeddedSensorDex),
                    static_cast<jlong>(kEmbeddedSensorDexSize));
                if (buffer) {
                    jobject localGlobal = env->NewGlobalRef(buffer);
                    loader = env->NewObject(inMemCls, ctor, buffer, parent);
                    if (loader && !env->ExceptionCheck()) {
                        bufferGlobal = localGlobal;
                    } else {
                        env->ExceptionClear();
                        if (localGlobal) env->DeleteGlobalRef(localGlobal);
                        loader = nullptr;
                    }
                }
            }
            if (env->ExceptionCheck()) env->ExceptionClear();
        }
    }

    if (!loader && activity->internalDataPath) {
        // 低版本 / InMemory 失败时回退到 DexClassLoader（写内部目录）
        std::string dir = activity->internalDataPath;
        std::string dexPath = dir + "/lsaether_sensor.dex";
        std::string optDir = dir + "/code_cache";
        mkdir(optDir.c_str(), 0700);
        if (writeAllBytes(dexPath, kEmbeddedSensorDex, kEmbeddedSensorDexSize)) {
            jclass dexCls = env->FindClass("dalvik/system/DexClassLoader");
            jmethodID ctor = dexCls
                ? env->GetMethodID(
                      dexCls, "<init>",
                      "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/ClassLoader;)V")
                : nullptr;
            jobject parent = getAppClassLoader(env, activity->clazz);
            if (dexCls && ctor && parent) {
                jstring jdex = env->NewStringUTF(dexPath.c_str());
                jstring jopt = env->NewStringUTF(optDir.c_str());
                loader = env->NewObject(dexCls, ctor, jdex, jopt, nullptr, parent);
                if (env->ExceptionCheck()) {
                    env->ExceptionClear();
                    loader = nullptr;
                }
            }
        }
    }

    if (!loader) {
        LOGE("create embedded dex classloader failed");
        return false;
    }

    jclass classLoaderCls = env->FindClass("java/lang/ClassLoader");
    jmethodID loadClass = classLoaderCls
        ? env->GetMethodID(classLoaderCls, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;")
        : nullptr;
    if (!loadClass) {
        env->ExceptionClear();
        LOGE("ClassLoader.loadClass not found");
        return false;
    }
    jstring className = env->NewStringUTF("com.lsaether.menu.SensorBridge");
    jclass bridge = static_cast<jclass>(env->CallObjectMethod(loader, loadClass, className));
    if (env->ExceptionCheck() || !bridge) {
        env->ExceptionClear();
        LOGE("load SensorBridge class failed");
        return false;
    }

    JNINativeMethod methods[] = {
        {const_cast<char*>("nativeSensor"), const_cast<char*>("(FFFFFF)V"),
         reinterpret_cast<void*>(jniNativeSensor)},
    };
    if (env->RegisterNatives(bridge, methods, 1) != 0) {
        env->ExceptionClear();
        LOGE("RegisterNatives failed");
        return false;
    }

    gBridgeStartMethod = env->GetStaticMethodID(bridge, "start", "(Landroid/app/Activity;)V");
    gBridgeStopMethod = env->GetStaticMethodID(bridge, "stop", "()V");
    if (env->ExceptionCheck() || !gBridgeStartMethod || !gBridgeStopMethod) {
        env->ExceptionClear();
        LOGE("SensorBridge methods not found");
        return false;
    }

    gDexLoaderGlobal = env->NewGlobalRef(loader);
    gDexBufferGlobal = bufferGlobal;
    gBridgeClassGlobal = static_cast<jclass>(env->NewGlobalRef(bridge));
    LOGI("embedded dex loaded, SensorBridge ready");
    return true;
}

void callBridgeStart() {
    if (!gActivity || !gBridgeClassGlobal || !gBridgeStartMethod) return;
    JNIEnv* env = gActivity->env;
    if (!env) return;
    env->CallStaticVoidMethod(gBridgeClassGlobal, gBridgeStartMethod, gActivity->clazz);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        LOGE("SensorBridge.start exception");
    }
}

void callBridgeStop() {
    if (!gActivity || !gBridgeClassGlobal || !gBridgeStopMethod) return;
    JNIEnv* env = gActivity->env;
    if (!env) return;
    env->CallStaticVoidMethod(gBridgeClassGlobal, gBridgeStopMethod);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }
}

void releaseBridgeRefs(ANativeActivity* activity) {
    JNIEnv* env = activity ? activity->env : nullptr;
    if (!env) return;
    if (gBridgeClassGlobal) {
        env->DeleteGlobalRef(gBridgeClassGlobal);
        gBridgeClassGlobal = nullptr;
    }
    if (gDexLoaderGlobal) {
        env->DeleteGlobalRef(gDexLoaderGlobal);
        gDexLoaderGlobal = nullptr;
    }
    if (gDexBufferGlobal) {
        env->DeleteGlobalRef(gDexBufferGlobal);
        gDexBufferGlobal = nullptr;
    }
    gBridgeStartMethod = nullptr;
    gBridgeStopMethod = nullptr;
}

void applyImmersiveUi(ANativeActivity* activity) {
    JNIEnv* env = activity ? activity->env : nullptr;
    if (!env) return;
    jobject host = activity->clazz;
    jclass actCls = env->GetObjectClass(host);
    jmethodID getWindow = env->GetMethodID(actCls, "getWindow", "()Landroid/view/Window;");
    if (!getWindow) {
        env->ExceptionClear();
        return;
    }
    jobject window = env->CallObjectMethod(host, getWindow);
    if (!window || env->ExceptionCheck()) {
        env->ExceptionClear();
        return;
    }
    jclass winCls = env->GetObjectClass(window);
    jmethodID addFlags = env->GetMethodID(winCls, "addFlags", "(I)V");
    if (addFlags) {
        env->CallVoidMethod(window, addFlags, 0x00000080);  // FLAG_KEEP_SCREEN_ON
    }
    jmethodID getDecor = env->GetMethodID(winCls, "getDecorView", "()Landroid/view/View;");
    if (getDecor) {
        jobject decor = env->CallObjectMethod(window, getDecor);
        if (decor && !env->ExceptionCheck()) {
            jclass viewCls = env->GetObjectClass(decor);
            jmethodID setVis =
                env->GetMethodID(viewCls, "setSystemUiVisibility", "(I)V");
            if (setVis) {
                env->CallVoidMethod(decor, setVis, 0x00001716);
            }
        }
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
}

// ---------------- NativeActivity 回调 ----------------
void startWindowRenderer(ANativeWindow* window) {
    if (!window) return;
    int width = ANativeWindow_getWidth(window);
    int height = ANativeWindow_getHeight(window);
    stopRenderer();
    ANativeWindow_acquire(window);
    gRenderWidth.store(width);
    gRenderHeight.store(height);
    gRunning.store(true);
    gRenderThread = std::thread(renderLoop, window, width, height);
    LOGI("startWindowRenderer %dx%d", width, height);
}

void cbOnStart(ANativeActivity* /*activity*/) {}
void cbOnResume(ANativeActivity* /*activity*/) { callBridgeStart(); }
void cbOnPause(ANativeActivity* /*activity*/) { callBridgeStop(); }
void cbOnStop(ANativeActivity* /*activity*/) {}
void cbOnDestroy(ANativeActivity* activity) {
    stopInput();
    stopRenderer();
    callBridgeStop();
    releaseBridgeRefs(activity);
    gActivity = nullptr;
}
void cbOnWindowFocusChanged(ANativeActivity* activity, int hasFocus) {
    if (hasFocus) applyImmersiveUi(activity);
}
void cbOnNativeWindowCreated(ANativeActivity* /*activity*/, ANativeWindow* window) {
    gHasNativeWindow.store(true);
    startWindowRenderer(window);
}
void cbOnNativeWindowResized(ANativeActivity* /*activity*/, ANativeWindow* window) {
    if (!gHasNativeWindow.load() || !window) return;
    const int w = ANativeWindow_getWidth(window);
    const int h = ANativeWindow_getHeight(window);
    // 初始布局会补发一次相同尺寸的 resized，相同尺寸不重启，避免打断初始化
    if (w <= 0 || h <= 0 || (w == gRenderWidth.load() && h == gRenderHeight.load())) {
        return;
    }
    LOGI("window resized to %dx%d, restart renderer", w, h);
    startWindowRenderer(window);
}
void cbOnNativeWindowDestroyed(ANativeActivity* /*activity*/, ANativeWindow* /*window*/) {
    gHasNativeWindow.store(false);
    gRenderWidth.store(0);
    gRenderHeight.store(0);
    stopRenderer();
}
void cbOnInputQueueCreated(ANativeActivity* /*activity*/, AInputQueue* queue) {
    stopInput();
    if (!queue) return;
    gInputRunning.store(true);
    gInputThread = std::thread(inputThreadFunc, queue);
}
void cbOnInputQueueDestroyed(ANativeActivity* /*activity*/, AInputQueue* /*queue*/) {
    stopInput();
}

}  // namespace

extern "C" __attribute__((visibility("default"))) void ANativeActivity_onCreate(
    ANativeActivity* activity, void* savedState, size_t savedStateSize) {
    (void)savedState;
    (void)savedStateSize;
    if (!activity || !activity->callbacks) return;

    gActivity = activity;
    gMenuVisible.store(true);
    activity->callbacks->onStart = cbOnStart;
    activity->callbacks->onResume = cbOnResume;
    activity->callbacks->onSaveInstanceState = nullptr;
    activity->callbacks->onPause = cbOnPause;
    activity->callbacks->onStop = cbOnStop;
    activity->callbacks->onDestroy = cbOnDestroy;
    activity->callbacks->onWindowFocusChanged = cbOnWindowFocusChanged;
    activity->callbacks->onNativeWindowCreated = cbOnNativeWindowCreated;
    activity->callbacks->onNativeWindowResized = cbOnNativeWindowResized;
    activity->callbacks->onNativeWindowRedrawNeeded = nullptr;
    activity->callbacks->onNativeWindowDestroyed = cbOnNativeWindowDestroyed;
    activity->callbacks->onInputQueueCreated = cbOnInputQueueCreated;
    activity->callbacks->onInputQueueDestroyed = cbOnInputQueueDestroyed;
    activity->callbacks->onContentRectChanged = nullptr;
    activity->callbacks->onConfigurationChanged = nullptr;
    activity->callbacks->onLowMemory = nullptr;

    applyImmersiveUi(activity);
    if (!loadEmbeddedSensorBridge(activity)) {
        LOGE("loadEmbeddedSensorBridge failed");
    }
}
