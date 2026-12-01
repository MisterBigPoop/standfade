// language: C++, file: memhelper.cpp, target: Android ARM64, runs as root via su
// *abstract socket "@sfmem": read/write /proc/<pid>/mem for the trainer app*
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <unistd.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/un.h>

struct Req { uint8_t op; uint64_t addr; uint32_t size; } __attribute__((packed));

int main(int argc, char** argv) {
    if (argc < 2) return 1;
    int pid = atoi(argv[1]);
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/mem", pid);
    int mem = open(path, O_RDWR);
    if (mem < 0) return 2;

    int srv = socket(AF_UNIX, SOCK_STREAM, 0);
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    strcpy(addr.sun_path + 1, "sfmem");
    socklen_t len = offsetof(sockaddr_un, sun_path) + 1 + strlen("sfmem");
    bind(srv, (sockaddr*)&addr, len);
    listen(srv, 1);

    while (true) {
        int cli = accept(srv, nullptr, nullptr);
        if (cli < 0) continue;
        Req r;
        while (recv(cli, &r, sizeof(r), MSG_WAITALL) == sizeof(r)) {
            char buf[4096];
            if (r.size > sizeof(buf)) { close(cli); break; }
            if (r.op == 0) {
                ssize_t n = pread(mem, buf, r.size, r.addr);
                if (n > 0) send(cli, buf, n, MSG_NOSIGNAL);
            } else {
                ssize_t n = recv(cli, buf, r.size, MSG_WAITALL);
                if (n > 0) pwrite(mem, buf, n, r.addr);
                char ack = 1; send(cli, &ack, 1, MSG_NOSIGNAL);
            }
        }
        close(cli);
    }
}
