// language: C++, file: trainer.cpp, target: Android ARM64 bionic, NDK clang via CMake
// *external memory access через /proc/<pid>/mem + авто-поиск PID по пакету.*
// *обходит ptrace-блокировки KernelSU — работает как обычное файловое чтение под UID 0.*

#include <jni.h>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <sys/stat.h>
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
            if (cmdline[i] == '\0' || cmdline[i] == '\n') {
                cmdline[i] = '\0';
                break;
            }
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
    if (fd < 0) {
        LOGE("open %s failed: %s", path, strerror(errno));
        return -1;
    }
    return fd;
}

static bool read_memory(int fd, uint64_t addr, void *buf, size_t len) {
    if (lseek64(fd, (off64_t)addr, SEEK_SET) == (off64_t)-1) {
        LOGE("lseek to 0x%llx failed: %s", (unsigned long long)addr, strerror(errno));
        return false;
    }
    ssize_t got = read(fd, buf, len);
    if (got != (ssize_t)len) {
        LOGE("read 0x%llx (%zu bytes) got %zd: %s",
             (unsigned long long)addr, len, got, strerror(errno));
        return false;
    }
    return true;
}

static bool write_memory(int fd, uint64_t addr, const void *buf, size_t len) {
    if (lseek64(fd, (off64_t)addr, SEEK_SET) == (off64_t)-1) {
        LOGE("lseek to 0x%llx failed: %s", (unsigned long long)addr, strerror(errno));
        return false;
    }
    ssize_t put = write(fd, buf, len);
    if (put != (ssize_t)len) {
        LOGE("write 0x%llx (%zu bytes) put %zd: %s",
             (unsigned long long)addr, len, put, strerror(errno));
        return false;
    }
    return true;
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
    if (base) LOGI("found %s base: 0x%lx", mod_name, (unsigned long)base);
    else LOGE("%s not found in maps of pid %d", mod_name, pid);
    return base;
}

extern "C" {

JNIEXPORT jint JNICALL
Java_com_injector_app_MainActivity_nativeFindPid(JNIEnv *, jobject, jstring package_name) {
    const char *pkg = package_name ? nullptr : nullptr;
    // GetStringUTFChars ниже
    return -1; // placeholder, заменится реальным телом
}

}
