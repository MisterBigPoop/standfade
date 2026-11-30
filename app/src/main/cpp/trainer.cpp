// language: C++, file: trainer.cpp, target: Android ARM64 bionic, NDK clang via CMake
// *external memory access через /proc/<pid>/mem + авто-поиск PID и базы модуля.*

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

#define LOG_TAG "TrainerJNI"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

static pid_t find_pid_by_package(const char *pkg_name) {
    DIR *dir = opendir("/proc");
    if (!dir) return -1;
    struct dirent *entry;
    while ((entry = readdir(dir)) != nullptr) {
        if (entry->d_type != DT_DIR) continue;
        if (entry->d_name[0] < '0' || entry->d_name[0] > '9') continue;
        pid_t pid = atoi(entry->d_name);
        if (pid <= 0) continue;
        char cmd_path[64];
        snprintf(cmd_path, sizeof(cmd_path), "/proc/%d/cmdline", pid);
        FILE *fp = fopen(cmd_path, "r");
        if (!fp) continue;
        char cmdline[256] = {0};
        size_t len = fread(cmdline, 1, sizeof(cmdline) - 1, fp);
        fclose(fp);
        for (size_t i = 0; i < len; i++) {
            if (cmdline[i] == '\0' || cmdline[i] == '\n') { cmdline[i] = '\0'; break; }
        }
        if (strcmp(cmdline, pkg_name) == 0) {
            closedir(dir);
            LOGI("found %s at pid=%d", pkg_name, pid);
            return pid;
        }
    }
    closedir(dir);
    LOGE("%s not running", pkg_name);
    return -1;
}

static int open_proc_mem(pid_t pid) {
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/mem", pid);
    int fd = open(path, O_RDWR | O_CLOEXEC);
    if (fd < 0) LOGE("open %s failed: %s", path, strerror(errno));
    return fd;
}

static bool read_memory(int fd, uint64_t addr, void *buf, size_t len) {
    if (lseek64(fd, (off64_t)addr, SEEK_SET) == (off64_t)-1) return false;
    ssize_t got = read(fd, buf, len);
    return got == (ssize_t)len;
}

static bool write_memory(int fd, uint64_t addr, const void *buf, size_t len) {
    if (lseek64(fd, (off64_t)addr, SEEK_SET) == (off64_t)-1) return false;
    ssize_t put = write(fd, buf, len);
    return put == (ssize_t)len;
}

static uint64_t find_module_base(pid_t pid, const char *mod_name) {
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/maps", pid);
    FILE *fp = fopen(path, "r");
    if (!fp) return 0;
    uint64_t base = 0;
    char line[512];
    while (fgets(line, sizeof(line), fp)) {
        if (strstr(line, mod_name) && strstr(line, "r-xp")) {
            sscanf(line, "%lx-", &base);
            break;
        }
    }
    fclose(fp);
    if (base) LOGI("module %s base=0x%lx", mod_name, (unsigned long)base);
    return base;
}

extern "C" {

JNIEXPORT jint JNICALL
Java_com_injector_app_MainActivity_nativeFindPid(JNIEnv *env, jobject, jstring pkg) {
    const char *name = env->GetStringUTFChars(pkg, nullptr);
    pid_t pid = name ? find_pid_by_package(name) : -1;
    if (name) env->ReleaseStringUTFChars(pkg, name);
    return (jint)pid;
}

JNIEXPORT jlong JNICALL
Java_com_injector_app_MainActivity_nativeOpenMem(JNIEnv *, jobject, jint pid) {
    return (jlong)open_proc_mem((pid_t)pid);
}

JNIEXPORT jlong JNICALL
Java_com_injector_app_MainActivity_nativeFindBase(JNIEnv *env, jobject, jint pid, jstring mod) {
    const char *name = env->GetStringUTFChars(mod, nullptr);
    uint64_t base = name ? find_module_base((pid_t)pid, name) : 0;
    if (name) env->ReleaseStringUTFChars(mod, name);
    return (jlong)base;
}

JNIEXPORT jboolean JNICALL
Java_com_injector_app_MainActivity_nativeRead(JNIEnv *env, jobject, jlong fd, jlong addr, jbyteArray buf, jint off, jint len) {
    jbyte *tmp = new jbyte[len];
    bool ok = read_memory((int)fd, (uint64_t)addr, tmp, (size_t)len);
    if (ok) env->SetByteArrayRegion(buf, off, len, tmp);
    delete[] tmp;
    return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_injector_app_MainActivity_nativeWrite(JNIEnv *env, jobject, jlong fd, jlong addr, jbyteArray buf, jint off, jint len) {
    jbyte *tmp = new jbyte[len];
    env->GetByteArrayRegion(buf, off, len, tmp);
    bool ok = write_memory((int)fd, (uint64_t)addr, tmp, (size_t)len);
    delete[] tmp;
    return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_injector_app_MainActivity_nativeClose(JNIEnv *, jobject, jlong fd) {
    if (fd >= 0) close((int)fd);
}

}
