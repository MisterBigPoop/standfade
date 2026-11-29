// language: C++, file: trainer.cpp, target: Android ARM64, NDK clang via CMake
// *external memory access через /proc/<pid>/mem. обходит ptrace-блокировки KernelSU.*
// *для работы нужен root (UID 0). вызывается из Kotlin через JNI.*

#include <jni.h>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <android/log.h>
#include <cerrno>

#define LOG_TAG "TrainerJNI"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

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
        LOGE("read 0x%llx (%zu bytes) got %zd: %s", (unsigned long long)addr, len, got, strerror(errno));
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
        LOGE("write 0x%llx (%zu bytes) put %zd: %s", (unsigned long long)addr, len, put, strerror(errno));
        return false;
    }
    return true;
}

extern "C" {

JNIEXPORT jlong JNICALL
Java_com_injector_app_MainActivity_nativeOpenMem(JNIEnv *env, jobject, jint pid) {
    int fd = open_proc_mem((pid_t)pid);
    if (fd < 0) return -1;
    LOGI("opened /proc/%d/mem, fd=%d", pid, fd);
    return (jlong)fd;
}

JNIEXPORT jboolean JNICALL
Java_com_injector_app_MainActivity_nativeRead(JNIEnv *env, jobject, jlong fd, jlong addr, jbyteArray buf, jint offset, jint len) {
    jbyte *tmp = new jbyte[len];
    bool ok = read_memory((int)fd, (uint64_t)addr, tmp, (size_t)len);
    if (ok) {
        env->SetByteArrayRegion(buf, offset, len, tmp);
    }
    delete[] tmp;
    return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_injector_app_MainActivity_nativeWrite(JNIEnv *env, jobject, jlong fd, jlong addr, jbyteArray buf, jint offset, jint len) {
    jbyte *tmp = new jbyte[len];
    env->GetByteArrayRegion(buf, offset, len, tmp);
    bool ok = write_memory((int)fd, (uint64_t)addr, tmp, (size_t)len);
    delete[] tmp;
    return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_injector_app_MainActivity_nativeClose(JNIEnv *, jobject, jlong fd) {
    if (fd >= 0) close((int)fd);
}

}
