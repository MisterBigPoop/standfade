// language: C++, file: trainer.cpp, target: Android ARM64 bionic, NDK clang via CMake
// *external memory reader для com.b3bl1.standfade.*
// *реальные оффсеты из дампа + script.json. читает через /proc/pid/mem.*

#include <jni.h>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <android/log.h>
#include <cerrno>
#include <vector>
#include <cmath>
#include <algorithm>

#define LOG_TAG "Trainer"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

static const char* GAME_PACKAGE = "com.b3bl1.standfade";
static const char* MODULE_NAME  = "libil2cpp.so";

namespace O {
    constexpr uint64_t TI_LazySingleton_PM = 0x10995B0;
    constexpr uint64_t TI_PlayerManager    = 0x108F7F0;
    constexpr uint64_t TI_PlayerController = 0x108F7B0;
    constexpr uint64_t TI_HitController    = 0x1090430;
    constexpr uint64_t TI_MovementCtrl     = 0x108FFE0;
    constexpr uint64_t TI_Transform        = 0x1047FA4;
    constexpr uint64_t TI_Camera           = 0x1045D00;

    constexpr uint64_t Class_StaticFields[] = {0xB8, 0xB0, 0xC0};
    constexpr uint64_t LS_Instance = 0x0;

    constexpr uint64_t PM_Dict   = 0x20;
    constexpr uint64_t PM_HSet   = 0x28;

    constexpr uint64_t PC_Movement   = 0x68;
    constexpr uint64_t PC_HitCtrl    = 0x78;
    constexpr uint64_t PC_MainCam    = 0xB0;
    constexpr uint64_t PC_Transform  = 0xC8;
    constexpr uint64_t PC_CharCtrl   = 0xE0;

    constexpr uint64_t HC_HP1 = 0xC4;
    constexpr uint64_t HC_HP2 = 0xC8;
    constexpr uint64_t HC_HP3 = 0xCC;

    constexpr uint64_t MC_Transform      = 0x68;
    constexpr uint64_t MC_CharTransform  = 0xB8;

    constexpr uint64_t PMC_Camera    = 0x18;
    constexpr uint64_t PMC_Transform = 0x30;

    constexpr uint64_t D_Entries     = 0x18;
    constexpr uint64_t D_Count       = 0x20;
    constexpr uint64_t D_EntrySize   = 24;
    constexpr uint64_t D_ValueOff    = 16;

    constexpr uint64_t HS_Slots      = 0x18;
    constexpr uint64_t HS_Count      = 0x20;
    constexpr uint64_t HS_SlotSize   = 16;
    constexpr uint64_t HS_ValueOff   = 8;

    constexpr uint64_t Arr_Data      = 0x20;
    constexpr uint64_t Arr_Len       = 0x18;

    constexpr uint64_t T_CachedPtr   = 0x10;
    constexpr uint64_t NT_MatrixData = 0x38;
    constexpr uint64_t NT_EntryIdx   = 0x40;
    constexpr uint64_t MD_pMatrices  = 0x18;
    constexpr uint64_t Mat_Size      = 48;
}

static int      g_fd   = -1;
static pid_t    g_pid  = -1;
static uint64_t g_base = 0;
static uint64_t g_pm   = 0;
static uint64_t g_hp_off = 0;

struct Player { uint64_t ptr; float hp, x, y, z; bool local; };

static pid_t find_pid(const char *pkg) {
    DIR *d = opendir("/proc");
    if (!d) return -1;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (e->d_type != DT_DIR || e->d_name[0] < '0' || e->d_name[0] > '9') continue;
        pid_t p = atoi(e->d_name);
        if (p <= 0) continue;
        char cp[64]; snprintf(cp, sizeof(cp), "/proc/%d/cmdline", p);
        FILE *f = fopen(cp, "r");
        if (!f) continue;
        char cmd[256]{};
        size_t n = fread(cmd, 1, 255, f); fclose(f);
        for (size_t i = 0; i < n; i++) if (!cmd[i] || cmd[i]=='\n') { cmd[i]=0; break; }
        if (!strcmp(cmd, pkg)) { closedir(d); return p; }
    }
    closedir(d); return -1;
}

static uint64_t find_base(pid_t pid, const char *mod) {
    char path[64]; snprintf(path, sizeof(path), "/proc/%d/maps", pid);
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    uint64_t base = 0; char line[512];
    while (fgets(line, sizeof(line), f))
        if (strstr(line, mod) && strstr(line, "r-xp")) { sscanf(line, "%lx-", &base); break; }
    fclose(f); return base;
}

template<typename T> T rd(uint64_t a) {
    T v{};
    if (g_fd < 0 || !a) return v;
    if (lseek64(g_fd, (off64_t)a, SEEK_SET) == (off64_t)-1) return v;
    return (read(g_fd, &v, sizeof(T)) == (ssize_t)sizeof(T)) ? v : T{};
}
uint64_t rp(uint64_t a) { return rd<uint64_t>(a); }
bool rb(uint64_t a, void *b, size_t n) {
    if (g_fd < 0 || !a) return false;
    if (lseek64(g_fd, (off64_t)a, SEEK_SET) == (off64_t)-1) return false;
    return read(g_fd, b, n) == (ssize_t)n;
}

static uint64_t resolve_static(uint64_t ti_rva, uint64_t sf_off) {
    uint64_t cls = rp(g_base + ti_rva);
    if (!cls) { LOGE("TypeInfo null @0x%lx", (unsigned long)ti_rva); return 0; }
    for (auto off : O::Class_StaticFields) {
        uint64_t sf = rp(cls + off);
        if (!sf) continue;
        uint64_t inst = rp(sf + sf_off);
        if (inst) {
            LOGI("static resolved: cls=0x%lx sf_off=0x%lx inst=0x%lx",
                 (unsigned long)cls, (unsigned long)off, (unsigned long)inst);
            return inst;
        }
    }
    LOGE("all static_fields offsets failed for TypeInfo 0x%lx", (unsigned long)ti_rva);
    return 0;
}

static bool open_mem() {
    g_pid = find_pid(GAME_PACKAGE);
    if (g_pid <= 0) { LOGE("game not running"); return false; }
    char p[64]; snprintf(p, sizeof(p), "/proc/%d/mem", g_pid);
    g_fd = open(p, O_RDWR | O_CLOEXEC);
    if (g_fd < 0) { LOGE("open mem: %s", strerror(errno)); return false; }
    g_base = find_base(g_pid, MODULE_NAME);
    if (!g_base) { close(g_fd); g_fd=-1; LOGE("module not found"); return false; }
    LOGI("ready pid=%d base=0x%lx", g_pid, (unsigned long)g_base);
    g_pm = resolve_static(O::TI_LazySingleton_PM, O::LS_Instance);
    if (g_pm) LOGI("PlayerManager=0x%lx", (unsigned long)g_pm);
    else LOGI("PM not yet available (lobby?)");
    return true;
}

static void close_mem() {
    if (g_fd >= 0) close(g_fd);
    g_fd=-1; g_pid=-1; g_base=0; g_pm=0; g_hp_off=0;
}

static std::vector<uint64_t> get_controllers() {
    std::vector<uint64_t> out;
    if (!g_pm) {
        g_pm = resolve_static(O::TI_LazySingleton_PM, O::LS_Instance);
        if (!g_pm) return out;
    }
    uint64_t hs = rp(g_pm + O::PM_HSet);
    if (hs) {
        int cnt = rd<int>(hs + O::HS_Count);
        uint64_t slots = rp(hs + O::HS_Slots);
        if (cnt > 0 && cnt <= 64 && slots) {
            int alen = rd<int>(slots + O::Arr_Len);
            for (int i = 0; i < std::min(cnt, alen); i++) {
                uint64_t v = rp(slots + O::Arr_Data + i * O::HS_SlotSize + O::HS_ValueOff);
                if (v) out.push_back(v);
            }
            if (!out.empty()) return out;
        }
    }
    uint64_t dict = rp(g_pm + O::PM_Dict);
    if (dict) {
        int cnt = rd<int>(dict + O::D_Count);
        uint64_t ent = rp(dict + O::D_Entries);
        if (cnt > 0 && cnt <= 64 && ent) {
            int alen = rd<int>(ent + O::Arr_Len);
            for (int i = 0; i < std::min(cnt, alen); i++) {
                uint64_t v = rp(ent + O::Arr_Data + i * O::D_EntrySize + O::D_ValueOff);
                if (v) out.push_back(v);
            }
        }
    }
    return out;
}

static float read_hp(uint64_t hc) {
    if (!hc) return -1.f;
    if (g_hp_off) return rd<float>(hc + g_hp_off);
    float v1 = rd<float>(hc + O::HC_HP1);
    float v2 = rd<float>(hc + O::HC_HP2);
    float v3 = rd<float>(hc + O::HC_HP3);
    LOGI("HP probe @0x%lx: C4=%.1f C8=%.1f CC=%.1f", (unsigned long)hc, v1, v2, v3);
    auto ok = [](float v){ return v > 0.f && v <= 200.f && !std::isnan(v); };
    if (ok(v1)) { g_hp_off = O::HC_HP1; return v1; }
    if (ok(v2)) { g_hp_off = O::HC_HP2; return v2; }
    if (ok(v3)) { g_hp_off = O::HC_HP3; return v3; }
    return -1.f;
}

struct V3 { float x,y,z; };
static V3 read_pos(uint64_t transform) {
    V3 p{0,0,0};
    if (!transform) return p;
    uint64_t cached = rp(transform + O::T_CachedPtr);
    if (!cached) return p;
    uint64_t md = rp(cached + O::NT_MatrixData);
    if (!md) return p;
    uint64_t mats = rp(md + O::MD_pMatrices);
    if (!mats) return p;
    int idx = rd<int>(cached + O::NT_EntryIdx);
    if (idx < 0 || idx > 1000) return p;
    float raw[4];
    if (rb(mats + idx * O::Mat_Size, raw, sizeof(raw))) {
        p.x = raw[0]; p.y = raw[1]; p.z = raw[2];
    }
    return p;
}

static std::vector<Player> get_players() {
    std::vector<Player> out;
    for (auto pc : get_controllers()) {
        Player pl; pl.ptr = pc;
        pl.hp = read_hp(rp(pc + O::PC_HitCtrl));
        V3 pos = read_pos(rp(pc + O::PC_Transform));
        pl.x=pos.x; pl.y=pos.y; pl.z=pos.z;
        pl.local = (rp(pc + O::PC_MainCam) != 0);
        out.push_back(pl);
    }
    return out;
}

extern "C" {
JNIEXPORT jboolean JNICALL Java_com_b3bl1_trainer_MainActivity_nativeInit(JNIEnv*,jobject) {
    return open_mem() ? JNI_TRUE : JNI_FALSE;
}
JNIEXPORT void JNICALL Java_com_b3bl1_trainer_MainActivity_nativeDeinit(JNIEnv*,jobject) {
    close_mem();
}
JNIEXPORT jstring JNICALL Java_com_b3bl1_trainer_MainActivity_nativeGetPlayersJson(JNIEnv *env,jobject) {
    auto pls = get_players();
    std::string j = "[";
    bool first = true;
    for (auto &p : pls) {
        if (!first) j += ",";
        first = false;
        char b[256];
        snprintf(b,sizeof(b),"{\"ptr\":\"0x%lx\",\"hp\":%.1f,\"x\":%.2f,\"y\":%.2f,\"z\":%.2f,\"local\":%s}",
            (unsigned long)p.ptr,p.hp,p.x,p.y,p.z,p.local?"true":"false");
        j += b;
    }
    j += "]";
    return env->NewStringUTF(j.c_str());
}
JNIEXPORT jstring JNICALL Java_com_b3bl1_trainer_MainActivity_nativeGetStatus(JNIEnv *env,jobject) {
    char b[512];
    snprintf(b,sizeof(b),"pid=%d base=0x%lx pm=0x%lx hp_off=0x%lx players=%zu",
        g_pid,(unsigned long)g_base,(unsigned long)g_pm,(unsigned long)g_hp_off,get_controllers().size());
    return env->NewStringUTF(b);
}
}
