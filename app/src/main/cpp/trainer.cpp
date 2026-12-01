#include <jni.h>
#include <android/log.h>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "SF", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "SF", __VA_ARGS__)

// offsets
constexpr uintptr_t PM_TYPEINFO = 0x10995B0;
constexpr uintptr_t CLASS_STATIC = 0xB8;
constexpr uintptr_t PM_HASHSET = 0x28;
constexpr uintptr_t CTRL_LOCAL = 0x44;
constexpr uintptr_t CTRL_STATS = 0x70;
constexpr uintptr_t STATS_HP = 0x10;
constexpr uintptr_t STATS_MAXHP = 0x14;

static int FindGamePid() {
    DIR* d = opendir("/proc");
    if (!d) return 0;
    dirent* e;
    while ((e = readdir(d))) {
        if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
        char p[64]; snprintf(p, sizeof(p), "/proc/%s/cmdline", e->d_name);
        FILE* f = fopen(p, "r");
        if (f) {
            char buf[256] = {};
            size_t r = fread(buf, 1, 255, f);
            fclose(f);
            if (r > 0 && strstr(buf, "com.b3bl1.standfade")) {
                int pid = atoi(e->d_name);
                closedir(d);
                return pid;
            }
        }
    }
    closedir(d);
    return 0;
}

static uintptr_t FindLibBase(int pid, const char* name) {
    char p[64]; snprintf(p, sizeof(p), "/proc/%d/maps", pid);
    FILE* f = fopen(p, "r");
    if (!f) return 0;
    char line[512];
    uintptr_t base = 0;
    while (fgets(line, sizeof(line), f)) {
        if (strstr(line, name) && strstr(line, "r-xp")) {
            sscanf(line, "%lx", &base);
            break;
        }
    }
    fclose(f);
    return base;
}

static bool ReadMem(int fd, uintptr_t addr, void* buf, size_t n) {
    return pread(fd, buf, n, addr) == (ssize_t)n;
}

static uintptr_t ReadPtr(int fd, uintptr_t addr) {
    uintptr_t v = 0;
    ReadMem(fd, addr, &v, 8);
    return v;
}

static float ReadF32(int fd, uintptr_t addr) {
    float v = 0;
    ReadMem(fd, addr, &v, 4);
    return v;
}

static uint8_t ReadU8(int fd, uintptr_t addr) {
    uint8_t v = 0;
    ReadMem(fd, addr, &v, 1);
    return v;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_b3bl1_trainer_MainActivity_nativeReadHP(JNIEnv* env, jobject) {
    char out[256] = {};

    // find game
    int pid = FindGamePid();
    if (pid == 0) {
        snprintf(out, sizeof(out), "game not running");
        return env->NewStringUTF(out);
    }

    // open mem
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/mem", pid);
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        snprintf(out, sizeof(out), "pid=%d mem DENIED — need KernelSU root", pid);
        return env->NewStringUTF(out);
    }

    // find libil2cpp
    uintptr_t il2cpp = FindLibBase(pid, "libil2cpp.so");
    if (il2cpp == 0) {
        snprintf(out, sizeof(out), "libil2cpp not found");
        close(fd);
        return env->NewStringUTF(out);
    }

    // PlayerManager
    uintptr_t typeinfo = il2cpp + PM_TYPEINFO;
    uintptr_t pm = ReadPtr(fd, typeinfo + CLASS_STATIC);
    if (pm == 0) {
        snprintf(out, sizeof(out), "pm=null (typeinfo=%lx)", typeinfo);
        close(fd);
        return env->NewStringUTF(out);
    }

    // HashSet
    uintptr_t hs = ReadPtr(fd, pm + PM_HASHSET);
    if (hs == 0) {
        snprintf(out, sizeof(out), "hs=null");
        close(fd);
        return env->NewStringUTF(out);
    }

    uintptr_t list = ReadPtr(fd, hs + 0x10);
    if (list == 0) {
        snprintf(out, sizeof(out), "list=null");
        close(fd);
        return env->NewStringUTF(out);
    }

    int32_t cnt = 0;
    ReadMem(fd, list + 0x18, &cnt, 4);
    if (cnt <= 0 || cnt > 64) {
        snprintf(out, sizeof(out), "cnt=%d invalid", cnt);
        close(fd);
        return env->NewStringUTF(out);
    }

    uintptr_t data = ReadPtr(fd, list + 0x20);
    if (data == 0) {
        snprintf(out, sizeof(out), "data=null");
        close(fd);
        return env->NewStringUTF(out);
    }

    // find local player
    uintptr_t localCtrl = 0;
    for (int32_t i = 0; i < cnt; i++) {
        uintptr_t ctrl = ReadPtr(fd, data + i * 8);
        if (ctrl == 0) continue;
        uint8_t isLocal = ReadU8(fd, ctrl + CTRL_LOCAL);
        if (isLocal != 0) {
            localCtrl = ctrl;
            break;
        }
    }

    if (localCtrl == 0) {
        snprintf(out, sizeof(out), "local player not found (cnt=%d)", cnt);
        close(fd);
        return env->NewStringUTF(out);
    }

    // read HP
    uintptr_t stats = ReadPtr(fd, localCtrl + CTRL_STATS);
    if (stats == 0) {
        snprintf(out, sizeof(out), "stats=null");
        close(fd);
        return env->NewStringUTF(out);
    }

    float hp = ReadF32(fd, stats + STATS_HP);
    float maxhp = ReadF32(fd, stats + STATS_MAXHP);

    snprintf(out, sizeof(out), "pid=%d il2cpp=%lx pm=%lx cnt=%d local=%lx hp=%.1f/%.1f",
             pid, il2cpp, pm, cnt, localCtrl, hp, maxhp);
    close(fd);
    return env->NewStringUTF(out);
}
