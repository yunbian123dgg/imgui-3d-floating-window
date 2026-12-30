LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)

LOCAL_MODULE := lsaether
LOCAL_SRC_FILES := android_frontend.cpp \
                   ../jni/src/menu_fx.cpp \
                   ../jni/src/ImGui/imgui.cpp \
                   ../jni/src/ImGui/imgui_draw.cpp \
                   ../jni/src/ImGui/imgui_tables.cpp \
                   ../jni/src/ImGui/imgui_widgets.cpp \
                   ../jni/src/ImGui/imgui_impl_opengl3.cpp

LOCAL_C_INCLUDES := $(LOCAL_PATH) \
                    $(LOCAL_PATH)/../jni/include \
                    $(LOCAL_PATH)/../jni/include/ImGui \
                    $(LOCAL_PATH)/../jni/include/My_Utils \
                    $(LOCAL_PATH)/../jni/src \
                    $(LOCAL_PATH)/../tools/preview/stub

LOCAL_CPPFLAGS := -std=c++17 -DMENU_PREVIEW -DLSAETHER_WHITE_BG -w -fexceptions -fpermissive -Wno-error

LOCAL_LDLIBS := -llog -landroid -lEGL -lGLESv2 -lGLESv3

include $(BUILD_SHARED_LIBRARY)
