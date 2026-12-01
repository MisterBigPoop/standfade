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
#include <cstddef>
#include <array>
#include <vector>
#include <string>
#include <thread>
#include <mutex>
#include <atomic>
#include <chrono>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>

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
    constexpr uintptr_t STATS_HP      = 0x10;
    constexpr uintptr_t STATS_MAXHP   = 0x14;
    constexpr uintptr_t TF_CACHED     = 0x10;
    constexpr uintptr_t TF_DATA       = 0x38;
    constexpr uintptr_t TF_INDEX      = 0x40;
    constexpr uintptr_t DATA_ENTRIES  = 0x18;
    constexpr uintptr_t ENTRY_SIZE    = 0x30;
    constexpr uintptr_t CAM_VIEW      = 0x70;
    constexpr uintptr_t CAM_PROJ      = 0xB0;
    constexpr uintptr_t AIM_PITCH     = 0xA8;
    constexpr uintptr_t AIM_YAW       = 0xAC;
}

enum Bone : int { Head=0, Neck, Spine1, Spine2, LS, LUA, LFA, LH, RS, RUA, RFA, RH,
    Hip, LUL, LL, LF, RUL, RL, RF, BONE_COUNT };
static const uint32_t kBoneOff[BONE_COUNT] = {
    0x18,0x20,0x28,0x30,0x38,0x40,0x48,0x50,0x58,0x60,0x68,0x70,
    0x78,0x80,0x88,0x90,0x98,0xA0,0xA8 };

struct Vec3 { float x=0,y=0,z=0; };
struct Vec4 { float x=0,y=0,z=0,w=0; };
using Mat4 = float[16];

static const int kConn[][2] = {{0,1},{1,2},{2,3},{3,12},{12,13},{13,14},{14,15},
    {12,16},{16,17},{17,18},{2,4},{4,5},{5,6},{6,7},{2,8},{8,9},{9,10},{10,11}};

class RootMem {
    int fd = -1;
    std::mutex mtx;
public:
    ~RootMem() { if (fd>=0) close(fd); }
    bool Attach(int pid) {
        if (fd>=0) { close(fd); fd=-1; }
        char p[64]; snprintf(p, sizeof(p), "/proc/%d/mem", pid);
        fd = open(p, O_RDWR);
        if (fd >= 0) { LOGI("mem: direct ok pid=%d", pid); return true; }
        LOGE("mem: cannot open /proc/%d/mem — need KernelSU root", pid);
        return false;
    }
    bool Read(uintptr_t addr, void* buf, size_t n) {
        if (fd<0 || !buf || n==0) return false;
        std::lock_guard<std::mutex> lk(mtx);
        return pread(fd, buf, n, addr) == (ssize_t)n;
    }
    bool Write(uintptr_t addr, const void* buf, size_t n) {
        if (fd<0 || !buf || n==0) return false;
        std::lock_guard<std::mutex> lk(mtx);
        return pwrite(fd, buf, n, addr) == (ssize_t)n;
    }
    uintptr_t Ptr(uintptr_t a){ uintptr_t v=0; Read(a,&v,8); return v; }
    float F32(uintptr_t a){ float v=0; Read(a,&v,4); return v; }
    uint8_t U8(uintptr_t a){ uint8_t v=0; Read(a,&v,1); return v; }
    int32_t I32(uintptr_t a){ int32_t v=0; Read(a,&v,4); return v; }
};

struct Player {
    uintptr_t ctrl=0; Vec3 pos{}; float hp=0,maxhp=0; uint8_t team=0;
    bool local=false; Vec3 bones[BONE_COUNT]{}; bool skelOk=false; bool alive=false;
};
static RootMem g_mem;
static uintptr_t g_il2cpp=0, g_pm=0;
static std::vector<Player> g_players;
static std::mutex g_gm;
static std::atomic<bool> g_run{false};
static float g_sw=0, g_sh=0;

struct Cfg { std::atomic<bool> esp{true}, aim{false}, silent{false};
             std::atomic<float> fov{100.f}, smooth{0.3f}; };
static Cfg g_cfg;

static int FindGamePid() {
    DIR* d = opendir("/proc"); if (!d) return 0;
    dirent* e;
    while ((e = readdir(d))) {
        if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
        char p[64]; snprintf(p,sizeof(p),"/proc/%s/cmdline",e->d_name);
        FILE* f = fopen(p,"r"); if (!f) continue;
        char buf[256]={}; size_t r = fread(buf,1,255,f); fclose(f);
        if (r>0 && strstr(buf,"com.b3bl1.standfade")) { int pid=atoi(e->d_name); closedir(d); return pid; }
    }
    closedir(d); return 0;
}

static uintptr_t FindLibBase(int pid, const char* name) {
    char p[64]; snprintf(p,sizeof(p),"/proc/%d/maps",pid);
    FILE* f = fopen(p,"r"); if (!f) return 0;
    char line[512]; uintptr_t base=0;
    while (fgets(line,sizeof(line),f))
        if (strstr(line,name) && strstr(line,"r-xp")) { sscanf(line,"%lx",&base); break; }
    fclose(f); return base;
}

static Vec3 ReadWorld(uintptr_t tf) {
    if (!tf) return {};
    uintptr_t it = g_mem.Ptr(tf + off::TF_CACHED); if (!it) return {};
    uintptr_t data = g_mem.Ptr(it + off::TF_DATA); if (!data) return {};
    uint32_t idx = (uint32_t)(g_mem.Ptr(it + off::TF_INDEX) & 0xFFFFFFFF);
    if (idx > 0x10000) return {};
    uintptr_t ent = g_mem.Ptr(data + off::DATA_ENTRIES); if (!ent) return {};
    Vec4 v{}; if (!g_mem.Read(ent + (uintptr_t)idx*off::ENTRY_SIZE, &v, 16)) return {};
    return {v.x, v.y, v.z};
}

static bool W2S(const Mat4& v, const Mat4& p, float w, float h, const Vec3& wp, Vec3& o) {
    float x = v[0]*wp.x+v[1]*wp.y+v[2]*wp.z+v[3];
    float y = v[4]*wp.x+v[5]*wp.y+v[6]*wp.z+v[7];
    float z = v[8]*wp.x+v[9]*wp.y+v[10]*wp.z+v[11];
    float q = v[12]*wp.x+v[13]*wp.y+v[14]*wp.z+v[15];
    float cx=p[0]*x+p[1]*y+p[2]*z+p[3]*q, cy=p[4]*x+p[5]*y+p[6]*z+p[7]*q, cw=p[12]*x+p[13]*y+p[14]*z+p[15]*q;
    if (cw < 0.001f || cw > 10000.f) return false;
    o.x=(cx/cw+1)*0.5f*w; o.y=(1-cy/cw)*0.5f*h; o.z=cw; return true;
}

static void PollPlayers() {
    std::lock_guard<std::mutex> lk(g_gm);
    g_players.clear();
    if (!g_pm) return;
    uintptr_t hs = g_mem.Ptr(g_pm + off::PM_HASHSET);
    if (!hs) return;
    uintptr_t list = g_mem.Ptr(hs + 0x10);
    if (!list) { uintptr_t dict=g_mem.Ptr(g_pm+off::PM_DICT); list=g_mem.Ptr(dict+0x18); }
    if (!list) return;
    int32_t cnt = g_mem.I32(list + 0x18);
    if (cnt <= 0 || cnt > 64) return;
    uintptr_t data = g_mem.Ptr(list + 0x20);
    if (!data) return;
    for (int32_t i = 0; i < cnt; i++) {
        uintptr_t ctrl = g_mem.Ptr(data + i*8);
        if (!ctrl) continue;
        Player p; p.ctrl = ctrl;
        p.local = g_mem.U8(ctrl+off::CTRL_LOCAL) != 0;
        uintptr_t st = g_mem.Ptr(ctrl+off::CTRL_STATS);
        p.hp = st ? g_mem.F32(st+off::STATS_HP) : 0;
        p.maxhp = st ? g_mem.F32(st+off::STATS_MAXHP) : 100;
        p.alive = p.hp > 0;
        uintptr_t tf = g_mem.Ptr(ctrl+off::CTRL_TRANSFORM);
        p.pos = ReadWorld(tf);
        uintptr_t bip = g_mem.Ptr(ctrl+off::CTRL_BIPED);
        if (bip) {
            p.skelOk=true;
            for (int b=0;b<BONE_COUNT;b++) {
                uintptr_t bt = g_mem.Ptr(bip + kBoneOff[b]);
                if (bt) p.bones[b] = ReadWorld(bt); else p.skelOk=false;
            }
        }
        g_players.push_back(p);
    }
}

struct Silent { bool armed=false; float sp=0, sy=0;
    std::chrono::steady_clock::time_point t; };
static Silent g_sil;

static void AimTick() {
    if (!g_cfg.aim.load() && !g_cfg.silent.load()) return;
    std::lock_guard<std::mutex> lk(g_gm);
    const Player* loc=nullptr; for (auto& p:g_players) if (p.local) { loc=&p; break; }
    if (!loc) return;
    uintptr_t pmc=g_mem.Ptr(loc->ctrl+off::CTRL_MAINCAM);
    if (!pmc) return;
    uintptr_t cam=g_mem.Ptr(pmc+0x18); if (!cam) return;
    Mat4 view,proj;
    if (!g_mem.Read(cam+off::CAM_VIEW,view,64)) return;
    if (!g_mem.Read(cam+off::CAM_PROJ,proj,64)) return;
    Vec3 cp = ReadWorld(g_mem.Ptr(cam+0x08));
    float best=g_cfg.fov.load(), bx=0,by=0,bz=0; bool found=false;
    for (auto& p:g_players) {
        if (p.local||!p.alive) continue;
        Vec3 hs; if (!p.skelOk||!W2S(view,proj,g_sw,g_sh,p.bones[Head],hs)) continue;
        float d=std::hypot(hs.x-g_sw/2, hs.y-g_sh/2);
        if (d<best){best=d;bx=p.bones[Head].x;by=p.bones[Head].y;bz=p.bones[Head].z;found=true;}
    }
    if (!found) return;
    Vec3 dl{bx-cp.x, by-cp.y, bz-cp.z};
    float pitch=std::atan2(-dl.y,std::hypot(dl.x,dl.z))*57.29578f;
    float yaw=std::atan2(dl.z,dl.x)*57.29578f;
    uintptr_t ac=g_mem.Ptr(loc->ctrl+off::CTRL_AIM); if (!ac) return;
    if (g_cfg.silent.load()) {
        auto now=std::chrono::steady_clock::now();
        if (!g_sil.armed){ g_sil.sp=g_mem.F32(ac+off::AIM_PITCH); g_sil.sy=g_mem.F32(ac+off::AIM_YAW);
            g_sil.armed=true; g_sil.t=now;
            g_mem.Write(ac+off::AIM_PITCH,&pitch,4); g_mem.Write(ac+off::AIM_YAW,&yaw,4);
        } else if (std::chrono::duration_cast<std::chrono::milliseconds>(now-g_sil.t).count()>=16){
            g_mem.Write(ac+off::AIM_PITCH,&g_sil.sp,4); g_mem.Write(ac+off::AIM_YAW,&g_sil.sy,4);
            g_sil.armed=false; }
    } else {
        float s=g_cfg.smooth.load();
        float cp2=g_mem.F32(ac+off::AIM_PITCH), cy2=g_mem.F32(ac+off::AIM_YAW);
        float np=cp2+(pitch-cp2)*(1-s), ny=cy2+(yaw-cy2)*(1-s);
        g_mem.Write(ac+off::AIM_PITCH,&np,4); g_mem.Write(ac+off::AIM_YAW,&ny,4);
    }
}

static void LogicLoop(){ while(g_run.load()){ PollPlayers(); AimTick();
    std::this_thread::sleep_for(std::chrono::milliseconds(50)); } }

static const char* VS="attribute vec2 a;uniform vec2 s;void main(){gl_Position=vec4(a.x/s.x*2.-1.,1.-a.y/s.y*2.,0.,1.);}";
static const char* FS="precision mediump float;uniform vec4 c;void main(){gl_FragColor=c;}";
struct Overlay { ANativeWindow* win; EGLDisplay dpy; EGLContext ctx; EGLSurface srf;
    GLuint prog, vbo; int locA, locS, locC; };
static Overlay g_ov{};
static std::vector<float> g_verts;
static std::vector<std::array<float,4>> g_cols;

static void DrawLines(){
    if (g_verts.empty()) return;
    glUseProgram(g_ov.prog);
    glUniform2f(g_ov.locS, g_sw, g_sh);
    glBindBuffer(GL_ARRAY_BUFFER, g_ov.vbo);
    glBufferData(GL_ARRAY_BUFFER, g_verts.size()*4, g_verts.data(), GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(g_ov.locA);
    glVertexAttribPointer(g_ov.locA,2,GL_FLOAT,GL_FALSE,0,0);
    for (size_t i=0;i<g_cols.size();i++)
        { glUniform4fv(g_ov.locC,1,g_cols[i].data());
          glDrawArrays(GL_LINES,(GLint)i*2,2); }
    g_verts.clear(); g_cols.clear();
}
static void Line(float x1,float y1,float x2,float y2,float r,float g,float b,float a){
    g_verts.insert(g_verts.end(),{x1,y1,x2,y2}); g_cols.push_back({r,g,b,a}); }

static void RenderLoop(){
    while(g_run.load()){
        glClearColor(0,0,0,0); glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        if (g_cfg.esp.load()) {
            std::lock_guard<std::mutex> lk(g_gm);
            const Player* loc=nullptr; for(auto&p:g_players) if(p.local){loc=&p;break;}
            for (auto& p:g_players){
                if (p.local||!p.alive) continue;
                if (loc && p.team==loc->team) continue;
                uintptr_t pmc=g_mem.Ptr(p.ctrl+off::CTRL_MAINCAM);
                if (!pmc) continue;
                uintptr_t cam=g_mem.Ptr(pmc+0x18); if(!cam) continue;
                Mat4 view,proj;
                if (!g_mem.Read(cam+off::CAM_VIEW,view,64)) continue;
                if (!g_mem.Read(cam+off::CAM_PROJ,proj,64)) continue;
                if (p.skelOk) for (auto& c:kConn){
                    Vec3 a,b; if(!W2S(view,proj,g_sw,g_sh,p.bones[c[0]],a)) continue;
                    if(!W2S(view,proj,g_sw,g_sh,p.bones[c[1]],b)) continue;
                    Line(a.x,a.y,b.x,b.y,1.f,0.f,0.f,1.f);
                }
                Vec3 head; if (W2S(view,proj,g_sw,g_sh,p.bones[Head],head)){
                    float h=60.f, r=p.hp/(p.maxhp>0?p.maxhp:1);
                    Line(head.x-10,head.y,head.x-10,head.y+h,1,1,1,1);
                    Line(head.x-10,head.y+h*(1-r),head.x-10,head.y+h,0,1,0,1);
                }
            }
        }
        DrawLines();
        if (g_ov.dpy && g_ov.srf) eglSwapBuffers(g_ov.dpy, g_ov.srf);
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
}

static std::thread g_logic, g_render;

extern "C" JNIEXPORT jboolean JNICALL
Java_com_b3bl1_trainer_OverlayService_nativeStart(JNIEnv* env, jobject, jobject surface,
                                                jint sw, jint sh){
    LOGI("nativeStart: sw=%d sh=%d", sw, sh);
    
    int pid = FindGamePid();
    if (!pid) { LOGE("game not running"); return JNI_FALSE; }
    LOGI("found game pid=%d", pid);
    
    if (!g_mem.Attach(pid)) { LOGE("mem attach failed"); return JNI_FALSE; }
    
    g_il2cpp = FindLibBase(pid, "libil2cpp.so");
    if (!g_il2cpp) { LOGE("libil2cpp not found"); return JNI_FALSE; }
    LOGI("il2cpp base=%lx", g_il2cpp);
    
    uintptr_t typeinfo_addr = g_il2cpp + off::PM_TYPEINFO;
    g_pm = g_mem.Ptr(typeinfo_addr + off::CLASS_STATIC);
    LOGI("pm=%lx (from typeinfo=%lx)", g_pm, typeinfo_addr);
    if (!g_pm) { LOGE("pm is null"); return JNI_FALSE; }
    
    g_sw = sw; g_sh = sh;

    g_ov.win = ANativeWindow_fromSurface(env, surface);
    if (!g_ov.win) { LOGE("window from surface failed"); return JNI_FALSE; }
    
    g_ov.dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (g_ov.dpy == EGL_NO_DISPLAY) { LOGE("egl display failed"); return JNI_FALSE; }
    if (!eglInitialize(g_ov.dpy, nullptr, nullptr)) { LOGE("egl init failed"); return JNI_FALSE; }
    
    EGLint at[]={EGL_SURFACE_TYPE,EGL_WINDOW_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,
                 EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_NONE};
    EGLConfig cfg; int n;
    if (!eglChooseConfig(g_ov.dpy,at,&cfg,1,&n) || n==0) { LOGE("egl config failed"); return JNI_FALSE; }
    
    EGLint ca[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE};
    g_ov.ctx=eglCreateContext(g_ov.dpy,cfg,EGL_NO_CONTEXT,ca);
    if (g_ov.ctx == EGL_NO_CONTEXT) { LOGE("egl context failed"); return JNI_FALSE; }
    
    g_ov.srf=eglCreateWindowSurface(g_ov.dpy,cfg,g_ov.win,nullptr);
    if (g_ov.srf == EGL_NO_SURFACE) { LOGE("egl surface failed"); return JNI_FALSE; }
    
    if (!eglMakeCurrent(g_ov.dpy,g_ov.srf,g_ov.srf,g_ov.ctx)) { LOGE("egl makecurrent failed"); return JNI_FALSE; }
    
    GLuint vs=glCreateShader(GL_VERTEX_SHADER), fs=glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(vs,1,&VS,nullptr); glCompileShader(vs);
    glShaderSource(fs,1,&FS,nullptr); glCompileShader(fs);
    g_ov.prog=glCreateProgram(); glAttachShader(g_ov.prog,vs); glAttachShader(g_ov.prog,fs);
    glLinkProgram(g_ov.prog);
    g_ov.locA=glGetAttribLocation(g_ov.prog,"a");
    g_ov.locS=glGetUniformLocation(g_ov.prog,"s");
    g_ov.locC=glGetUniformLocation(g_ov.prog,"c");
    glGenBuffers(1,&g_ov.vbo);

    g_run.store(true);
    g_logic=std::thread(LogicLoop); g_render=std::thread(RenderLoop);
    LOGI("started");
    return JNI_TRUE;
}

extern "C" JNIEXPORT void JNICALL
Java_com_b3bl1_trainer_OverlayService_nativeStop(JNIEnv*, jobject){
    g_run.store(false);
    if (g_logic.joinable()) g_logic.join();
    if (g_render.joinable()) g_render.join();
    LOGI("stopped");
}

#define SETTER(name, field, type, jtype) \
extern "C" JNIEXPORT void JNICALL \
Java_com_b3bl1_trainer_FloatingMenu_nativeSet##name(JNIEnv*, jobject, jtype v){ g_cfg.field=v; }
SETTER(Esp, esp, bool, jboolean)
SETTER(Aim, aim, bool, jboolean)
SETTER(Silent, silent, bool, jboolean)
SETTER(Fov, fov, float, jfloat)
SETTER(Smooth, smooth, float, jfloat)
