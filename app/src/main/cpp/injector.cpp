// language: C++, file: injector.cpp, target: Android ARM64, NDK clang via CMake
// *вызывается из Kotlin через JNI. делает ptrace-инъекцию libcheat.so в целевой PID.*
// *OFF_DLOPEN и OFF_MMAP нужно пересчитать под версию Android целевого устройства через readelf.*

#include <jni.h>
#include <string>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <sys/mman.h>
#include <dlfcn.h>
#include <android/log.h>
#include <cerrno>

#define LOG_TAG "InjectorJNI"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

// Android 13 ARM64 libc.so offsets. Пересчитать для своей версии:
// readelf -s /apex/com.android.runtime/lib64/bionic/libc.so | grep -E "dlopen|mmap"
#define OFF_DLOPEN  0x000C2A10
#define OFF_MMAP    0x000E5B00

struct pt_regs_64 {
    uint64_t regs[31];
    uint64_t sp;
    uint64_t pc;
    uint64_t pstate;
};

static int ptrace_attach(pid_t pid) {
    if (ptrace(PTRACE_ATTACH, pid, nullptr, nullptr) < 0) {
        LOGE("PTRACE_ATTACH failed: %s", strerror(errno));
        return -1;
    }
    int status;
    waitpid(pid, &status, WUNTRACED);
    return 0;
}

static void ptrace_detach(pid_t pid) {
    ptrace(PTRACE_DETACH, pid, nullptr, nullptr);
}

static int ptrace_getregs(pid_t pid, struct pt_regs_64 *regs) {
    if (ptrace(PTRACE_GETREGS, pid, nullptr, regs) < 0) {
        LOGE("GETREGS failed: %s", strerror(errno));
        return -1;
    }
    return 0;
}

static int ptrace_setregs(pid_t pid, const struct pt_regs_64 *regs) {
    if (ptrace(PTRACE_SETREGS, pid, nullptr, (void*)regs) < 0) {
        LOGE("SETREGS failed: %s", strerror(errno));
        return -1;
    }
    return 0;
}

static int ptrace_write(pid_t pid, uint64_t addr, const void *buf, size_t len) {
    const long *src = (const long*)buf;
    long *dst = (long*)addr;
    size_t words = (len + sizeof(long) - 1) / sizeof(long);
    for (size_t i = 0; i < words; i++) {
        if (ptrace(PTRACE_POKETEXT, pid, (void*)(dst + i), (void*)src[i]) < 0) {
            LOGE("POKETEXT failed at word %zu: %s", i, strerror(errno));
            return -1;
        }
    }
    return 0;
}

static uint64_t get_module_base(pid_t pid, const char *module_name) {
    char maps_path[64];
    snprintf(maps_path, sizeof(maps_path), "/proc/%d/maps", pid);
    FILE *fp = fopen(maps_path, "r");
    if (!fp) return 0;

    uint64_t base = 0;
    char line[512];
    while (fgets(line, sizeof(line), fp)) {
        if (strstr(line, module_name) && strchr(line, 'r')) {
            char *dash = strchr(line, '-');
            if (dash) {
                *dash = '\0';
                base = strtoull(line, nullptr, 16);
            }
            break;
        }
    }
    fclose(fp);
    return base;
}

static int ptrace_call(pid_t pid, uint64_t func_addr, uint64_t *params, int param_count, struct pt_regs_64 *regs) {
    for (int i = 0; i < param_count && i < 8; i++) {
        regs->regs[i] = params[i];
    }
    regs->pc = func_addr;
    regs->regs[30] = 0; // LR = 0, поймаем SIGSEGV

    if (ptrace_setregs(pid, regs) < 0) return -1;
    if (ptrace(PTRACE_CONT, pid, nullptr, nullptr) < 0) return -1;

    int status;
    waitpid(pid, &status, WUNTRACED);

    // Если упали в SIGSEGV — это нормально, мы сами поставили LR=0
    if (WIFSTOPPED(status) && WSTOPSIG(status) == SIGSEGV) {
        ptrace(PTRACE_CONT, pid, nullptr, nullptr);
        waitpid(pid, &status, WUNTRACED);
    }

    if (ptrace_getregs(pid, regs) < 0) return -1;
    return 0;
}

static int do_inject(pid_t target_pid, const char *so_path) {
    if (ptrace_attach(target_pid) < 0) return -1;

    struct pt_regs_64 old_regs, regs;
    if (ptrace_getregs(target_pid, &old_regs) < 0) goto fail;
    memcpy(&regs, &old_regs, sizeof(regs));

    uint64_t libc_base = get_module_base(target_pid, "libc.so");
    if (!libc_base) {
        LOGE("libc.so base not found");
        goto fail;
    }
    LOGI("libc base: 0x%lx", (unsigned long)libc_base);

    uint64_t mmap_addr = libc_base + OFF_MMAP;
    uint64_t dlopen_addr = libc_base + OFF_DLOPEN;

    // 1. mmap в целевом процессе для строки пути
    uint64_t mmap_params[6] = {
        0, 0x1000, PROT_READ | PROT_WRITE,
        MAP_PRIVATE | MAP_ANONYMOUS, (uint64_t)-1, 0
    };
    if (ptrace_call(target_pid, mmap_addr, mmap_params, 6, &regs) < 0) goto fail;
    uint64_t remote_buf = regs.regs[0];
    if (remote_buf == (uint64_t)-1 || remote_buf == 0) {
        LOGE("remote mmap failed, ret=0x%lx", (unsigned long)remote_buf);
        goto fail;
    }
    LOGI("remote mmap at 0x%lx", (unsigned long)remote_buf);

    // 2. записываем путь к .so
    size_t path_len = strlen(so_path) + 1;
    if (ptrace_write(target_pid, remote_buf, so_path, path_len) < 0) goto fail;

    // 3. dlopen(remote_buf, RTLD_NOW=2)
    uint64_t dlopen_params[2] = { remote_buf, 2 };
    if (ptrace_call(target_pid, dlopen_addr, dlopen_params, 2, &regs) < 0) goto fail;
    uint64_t handle = regs.regs[0];
    LOGI("dlopen handle: 0x%lx", (unsigned long)handle);

    if (handle == 0) {
        LOGE("dlopen returned NULL — check SELinux and path");
        goto fail;
    }

    // 4. восстанавливаем регистры
    ptrace_setregs(target_pid, &old_regs);
    ptrace_detach(target_pid);
    return 0;

fail:
    ptrace_setregs(target_pid, &old_regs);
    ptrace_detach(target_pid);
    return -1;
}

extern "C"
JNIEXPORT jint JNICALL
Java_com_injector_app_MainActivity_nativeInject(
        JNIEnv *env, jobject /* this */, jint pid, jstring so_path) {
    const char *path = env->GetStringUTFChars(so_path, nullptr);
    if (!path) return -1;

    LOGI("injecting %s into pid %d", path, pid);
    int result = do_inject((pid_t)pid, path);

    env->ReleaseStringUTFChars(so_path, path);
    return result;
}
