// language: C++, file: trainer.cpp, target: Android ARM64, Unity IL2CPP, external root
// *StandFade: ESP (skeleton+HP), Aimbot (smooth), Silent Aim (snap-restore), floating GUI bridge*

#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <jni.h>
#include <android/log.h>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <vector>
#include <string>
#include <thread>
#include <mutex>
#include <atomic>
#include <chrono>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "SF", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "SF", __VA_ARGS__)

namespace off {
    constexpr uintptr_t PM_TYPEINFO   = 0x10995B0;
    constexpr uintptr_t CLASS_STATIC  = 0xB8;
    constexpr uintptr_t PM_DICT       = 0x20;
    constexpr uintptr_t PM_HASHSET    = 0x28;
    constexpr uintptr_t CTRL_BIPED    = 0x30;
    constexpr uintptr_t CTRL_LOCAL    = 0x44;
    constexpr uintptr_t CTRL_AIM      = 0x50;
    constexpr uintptr_t CTRL_STATS    = 0x70;
    constexpr uintptr_t CTRL_TEAM     = 0x90;
    constexpr uintptr_t CTRL_MAINCAM  = 0xB0;
    constexpr uintptr_t CTRL_TRANSFORM= 0xC8;
    constexpr uintptr_t CTRL_PHOTON   = 0x120;
    constexpr uintptr_t STATS_HP      = 0x10;
    constexpr uintptr_t STATS_MAXHP   = 0x14;
    constexpr uintptr_t TF_CACHED     = 0x10;
    constexpr uintptr_t TF_DATA       = 0x38;
    constexpr uintptr_t TF_INDEX      = 0x40;
    constexpr uintptr_t DATA_ENTRIES  = 0x18;
    constexpr uintptr_t ENTRY_SIZE    = 0x30;
    constexpr uintptr_t CAM_VIEW      = 0x70;
    constexpr uintptr_t CAM_PROJ      = 0xB0;
    constexpr uintptr_t CAM_W         = 0xF0;
    constexpr uintptr_t CAM_H         = 0xF4;
    constexpr uintptr_t AIM_PITCH     = 0xA8;
    constexpr uintptr_t AIM_YAW       = 0xAC;
}

enum Bone : int { Head=0, Neck, Spine1, Spine2, LS, LUA, LFA, LH, RS, RUA, RFA, RH,
    Hip, LUL, LL, LF, RUL, RL, RF, BONE_COUNT };
static const uint32_t kBoneOff[BONE_COUNT] = {
    0x18,0x20,0x28,0x30,0x38,0x40,0x48,0x50,0x58,0x60,0x68,0x70,
    0x78,0
