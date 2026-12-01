#include <jni.h>
#include <android/log.h>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "SF", __VA_ARGS__)

extern "C" JNIEXPORT jstring JNICALL
Java_com_b3bl1_trainer_MainActivity_nativePing(JNIEnv* env, jobject) {
    // find game pid
    DIR* d = opendir("/proc");
    int pid = 0;
    if (d) {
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
                    pid = atoi(e->d_name);
                    break;
                }
            }
        }
        closedir(d);
    }

    // try open /proc/pid/mem
    int fd = -1;
    if (pid > 0) {
        char path[64];
        snprintf(path, sizeof(path), "/proc/%d/mem", pid);
        fd = open(path, O_RDWR);
    }

    char out[128];
    if (pid == 0) snprintf(out, sizeof(out), "game not running");
    else if (fd < 0) snprintf(out, sizeof(out), "pid=%d mem DENIED (need KernelSU root)", pid);
    else { close(fd); snprintf(out, sizeof(out), "pid=%d mem OK", pid); }

    LOGI("ping: %s", out);
    return env->NewStringUTF(out);
}
