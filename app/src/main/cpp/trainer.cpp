// language: C++, file: trainer.cpp, target: Android ARM64 bionic, NDK clang via CMake
#include <jni.h>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <string>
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
    constexpr uint64_t Class_StaticFields[] = {0xB8, 0xB0, 0xC0};
    constexpr uint64_t LS_Instance = 0x0;
    constexpr uint64_t PM_Dict = 0x20, PM_HSet = 0x28;
    constexpr uint64_t PC_HitCtrl = 0x78, PC_MainCam = 0xB0, PC_Transform = 0xC8;
    constexpr uint64_t HC_HP1 = 0xC4, HC_HP2 = 0xC8, HC_HP3 = 0xCC;
    constexpr uint64_t D_Entries = 0x18, D_Count = 0x20, D_EntrySize = 24, D_ValueOff = 16;
    constexpr uint64_t HS_Slots = 0x18, HS_Count = 0x20, HS_SlotSize = 16, HS_ValueOff = 8;
    constexpr uint64_t Arr_Data = 0x20, Arr_Len = 0x18;
    constexpr uint64_t T_CachedPtr = 0x10, NT_MatrixData = 0x38, NT_EntryIdx = 0x40;
    constexpr uint64_t MD_pMatrices = 0x18, Mat_Size = 48;
}

static int      g_fd   = -1;
static pid_t    g_pid  = -1;
static uint64_t g_base = 0;
static uint64_t g_pm   = 0;
static uint64_t g_hp_off = 0;
static bool     g_use_su = false;

struct Player { uint64_t ptr; float hp, x, y, z; bool local; };

static bool su_read(uint64_t addr, void* buf, size_t size) {
    if (!g_pid || !addr || !size) return false;
    char cmd[512];
    if (size == 8 && (addr % 8 == 0))
        snprintf(cmd, sizeof(cmd), "su -c 'dd if=/proc/%d/mem bs=8 skip=%lu count=1 2>/dev/null'", g_pid, (unsigned long)(addr/8));
    else if (size == 4 && (addr % 4 == 0))
        snprintf(cmd, sizeof(cmd), "su -c 'dd if=/proc/%d/mem bs=4 skip=%lu count=1 2>/dev/null'", g_pid, (unsigned long)(addr/4));
    else
        snprintf(cmd, sizeof(cmd), "su -c 'dd if=/proc/%d/mem bs=1 skip=%lu count=%zu 2>/dev/null'", g_pid, (unsigned long)addr, size);
    FILE* pipe = popen(cmd, "r");
    if (!pipe) return false;
    size_t got = fread(buf, 1, size, pipe);
    pclose(pipe);
    return got == size;
}

static bool direct_read(uint64_t addr, void* buf, size_t size) {
    if (g_fd < 0 || !addr) return false;
    if (lseek64(g_fd, (off64_t)addr, SEEK_SET) == (off64_t)-1) return false;
    return read(g_fd, buf, size) == (ssize_t)size;
}

static bool mem_read(uint64_t addr, void* buf, size_t size) {
    return g_use_su ? su_read(addr, buf, size) : direct_read(addr, buf, size);
}

template<typename T> T rd(uint64_t a) { T v{}; mem_read(a, &v, sizeof(T)); return v; }
uint64_t rp(uint64_t a) { return rd<uint64_t>(a); }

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
    bool use_popen = false;
    if (!f) {
        char cmd[256]; snprintf(cmd, sizeof(cmd), "su -c 'cat /proc/%d/maps'", pid);
        f = popen(cmd, "r"); use_popen = true;
        if (!f) return 0;
    }
    uint64_t base = 0; char line[512];
    while (fgets(line, sizeof(line), f))
        if (strstr(line, mod) && strstr(line, "r-xp")) { sscanf(line, "%lx-", &base); break; }
    if (use_popen) pclose(f); else fclose(f);
    return base;
}

static uint64_t resolve_static(uint64_t ti_rva, uint64_t sf_off) {
    uint64_t cls = rp(g_base + ti_rva);
    if (!cls) { LOGE("TypeInfo null @0x%lx", (unsigned long)ti_rva); return 0; }
    for (auto off : O::Class_StaticFields) {
        uint64_t sf = rp(cls + off);
        if (!sf) continue;
        uint64_t inst = rp(sf + sf_off);
        if (inst) { LOGI("static resolved sf_off=0x%lx inst=0x%lx", (unsigned long)off, (unsigned long)inst); return inst; }
    }
    LOGE("static_fields failed for 0x%lx", (unsigned long)ti_rva);
    return 0;
}

static bool open_mem() {
    g_pid = find_pid(GAME_PACKAGE);
    if (g_pid <= 0) { LOGE("game not running"); return false; }
    LOGI("pid=%d", g_pid);

    char p[64]; snprintf(p, sizeof(p), "/proc/%d/mem", g_pid);
    g_fd = open(p, O_RDWR | O_CLOEXEC);
    if (g_fd >= 0) {
        g_use_su = false;
        LOGI("direct mem OK");
    } else {
        LOGI("direct failed (%s), trying su", strerror(errno));
        g_use_su = true;
        g_base = find_base(g_pid, MODULE_NAME);
        if (!g_base) { LOGE("no module via su"); return false; }
        uint64_t test = rp(g_base);
        if (!test) { LOGE("su read test failed"); return false; }
        LOGI("su mem OK test=0x%lx", (unsigned long)test);
    }

    if (!g_base) g_base = find_base(g_pid, MODULE_NAME);
    if (!g_base) { LOGE("no module"); return false; }
    LOGI("base=0x%lx mode=%s", (unsigned long)g_base, g_use_su?"su":"direct");

    g_pm = resolve_static(O::TI_LazySingleton_PM, O::LS_Instance);
    if (g_pm) LOGI("PM=0x%lx", (unsigned long)g_pm);
    else LOGI("PM not yet available");
    return true;
}

static void close_mem() {
    if (g_fd >= 0) close(g_fd);
    g_fd=-1; g_pid=-1; g_base=0; g_pm=0; g_hp_off=0; g_use_su=false;
}

static std::vector<uint64_t> get_controllers() {
    std::vector<uint64_t> out;
    if (!g_pm) { g_pm = resolve_static(O::TI_LazySingleton_PM, O::LS_Instance); if (!g_pm) return out; }
    uint64_t hs = rp(g_pm + O::PM_HSet);
    if (hs) {
        int cnt = rd<int>(hs + O::HS_Count); uint64_t slots = rp(hs + O::HS_Slots);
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
        int cnt = rd<int>(dict + O::D_Count); uint64_t ent = rp(dict + O::D_Entries);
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
    float v1=rd<float>(hc+O::HC_HP1), v2=rd<float>(hc+O::HC_HP2), v3=rd<float>(hc+O::HC_HP3);
    LOGI("HP probe: %.1f %.1f %.1f", v1, v2, v3);
    auto ok=[](float v){return v>0.f&&v<=200.f&&!std::isnan(v);};
    if(ok(v1)){g_hp_off=O::HC_HP1;return v1;}
    if(ok(v2)){g_hp_off=O::HC_HP2;return v2;}
    if(ok(v3)){g_hp_off=O::HC_HP3;return v3;}
    return -1.f;
}

struct V3{float x,y,z;};
static V3 read_pos(uint64_t t){
    V3 p{0,0,0}; if(!t)return p;
    uint64_t c=rp(t+O::T_CachedPtr); if(!c)return p;
    uint64_t md=rp(c+O::NT_MatrixData); if(!md)return p;
    uint64_t m=rp(md+O::MD_pMatrices); if(!m)return p;
    int idx=rd<int>(c+O::NT_EntryIdx); if(idx<0||idx>1000)return p;
    float raw[4];
    if(mem_read(m+idx*O::Mat_Size,raw,sizeof(raw))){p.x=raw[0];p.y=raw[1];p.z=raw[2];}
    return p;
}

static std::vector<Player> get_players(){
    std::vector<Player> out;
    for(auto pc:get_controllers()){
        Player pl;pl.ptr=pc;
        pl.hp=read_hp(rp(pc+O::PC_HitCtrl));
        V3 pos=read_pos(rp(pc+O::PC_Transform));
        pl.x=pos.x;pl.y=pos.y;pl.z=pos.z;
        pl.local=(rp(pc+O::PC_MainCam)!=0);
        out.push_back(pl);
    }
    return out;
}

extern "C"{
JNIEXPORT jboolean JNICALL Java_com_b3bl1_trainer_MainActivity_nativeInit(JNIEnv*,jobject){return open_mem()?JNI_TRUE:JNI_FALSE;}
JNIEXPORT void JNICALL Java_com_b3bl1_trainer_MainActivity_nativeDeinit(JNIEnv*,jobject){close_mem();}
JNIEXPORT jstring JNICALL Java_com_b3bl1_trainer_MainActivity_nativeGetPlayersJson(JNIEnv*env,jobject){
    auto pls=get_players();std::string j="[";bool first=true;
    for(auto&p:pls){if(!first)j+=",";first=false;char b[256];
        snprintf(b,sizeof(b),"{\"ptr\":\"0x%lx\",\"hp\":%.1f,\"x\":%.2f,\"y\":%.2f,\"z\":%.2f,\"local\":%s}",
            (unsigned long)p.ptr,p.hp,p.x,p.y,p.z,p.local?"true":"false");j+=b;}
    j+="]";return env->NewStringUTF(j.c_str());}
JNIEXPORT jstring JNICALL Java_com_b3bl1_trainer_MainActivity_nativeGetStatus(JNIEnv*env,jobject){
    char b[512];snprintf(b,sizeof(b),"pid=%d base=0x%lx pm=0x%lx hp=0x%lx n=%zu mode=%s",
        g_pid,(unsigned long)g_base,(unsigned long)g_pm,(unsigned long)g_hp_off,get_controllers().size(),g_use_su?"su":"direct");
    return env->NewStringUTF(b);}
}
