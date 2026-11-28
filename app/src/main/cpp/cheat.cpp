// language: C++, file: cheat.cpp, target: Android ARM64, NDK clang via CMake
// *пейлоад. конструктор срабатывает при dlopen, запускает фоновый поток.*
// *пишет в logcat с тегом CHEAT_PAYLOAD — проверяй через logcat -s CHEAT_PAYLOAD*

#include <cstdio>
#include <cstdlib>
#include <unistd.h>
#include <pthread.h>
#include <android/log.h>

#define LOG_TAG "CHEAT_PAYLOAD"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)

static void *cheat_thread(void *) {
    sleep(5); // ждем инициализации игры
    LOGI("payload injected. pid=%d uid=%d", getpid(), getuid());

    while (true) {
        // сюда вставляется логика чита: поиск libil2cpp.so, хуки, ESP, чтение памяти
        sleep(2);
    }
    return nullptr;
}

__attribute__((constructor))
static void on_load() {
    LOGI("constructor triggered, spawning thread");
    pthread_t t;
    pthread_create(&t, nullptr, cheat_thread, nullptr);
    pthread_detach(t);
}
