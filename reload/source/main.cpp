// grok-reload: no boot, testa a captura do Grok NX 2 e chama /reload se ela falhar.
#include <switch.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include "../kaihen/include/kaihen/plugin.h"

u32 __nx_applet_type = AppletType_None;
size_t __nx_heap_size = 0x400000;
u32 __nx_fs_num_sessions = 1;
extern "C" void __appInit(void) {}
extern "C" void __appExit(void) {}

namespace {
constexpr int kPort = 8765;
Handle g_exit = INVALID_HANDLE;

bool waitOrExit(int seconds) {
    if (g_exit == INVALID_HANDLE) { svcSleepThread(seconds * 1000000000LL); return false; }
    return R_SUCCEEDED(svcWaitSynchronizationSingle(g_exit, seconds * 1000000000LL));
}

void logLine(const char* fmt, ...) {
    FILE* f = fopen("sdmc:/config/grok-overlay/reload.log", "a");
    if (!f) return;
    fprintf(f, "[%6llus] ", (unsigned long long)(armTicksToNs(armGetSystemTick()) / 1000000000ULL));
    va_list a;
    va_start(a, fmt);
    vfprintf(f, fmt, a);
    va_end(a);
    fputc('\n', f);
    fclose(f);
}

// devolve o status HTTP, ou -errno se nao conectou
int httpGet(u32 addr, const char* path) {
    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return -1;
    timeval tv{8, 0};
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(kPort);
    a.sin_addr.s_addr = addr;
    if (connect(s, (sockaddr*)&a, sizeof(a)) != 0) { close(s); return -2; }
    char req[256];
    int n = snprintf(req, sizeof(req), "GET %s HTTP/1.1\r\nHost: grok\r\nConnection: close\r\n\r\n", path);
    if (send(s, req, n, 0) != n) { close(s); return -3; }
    static char buf[4096];
    int got = recv(s, buf, 31, 0);
    int status = -4;
    if (got > 12) { buf[got] = 0; sscanf(buf, "HTTP/%*s %d", &status); }
    while (recv(s, buf, sizeof(buf), 0) > 0) {}
    close(s);
    return status;
}

void work() {
    if (waitOrExit(20)) return;
    SocketInitConfig cfg = {};
    cfg.tcp_tx_buf_size = 0x4000;
    cfg.tcp_rx_buf_size = 0x8000;
    cfg.tcp_tx_buf_max_size = 0x8000;
    cfg.tcp_rx_buf_max_size = 0x10000;
    cfg.udp_tx_buf_size = 0x1000;
    cfg.udp_rx_buf_size = 0x1000;
    cfg.sb_efficiency = 1;
    cfg.num_bsd_sessions = 1;
    cfg.bsd_service_type = BsdServiceType_System;
    Result rc = socketInitialize(&cfg);
    if (R_FAILED(rc)) { logLine("sockets nao subiram 0x%X", rc); return; }

    u32 addr = htonl(INADDR_LOOPBACK);
    for (int attempt = 1; attempt <= 5; attempt++) {
        int st = httpGet(addr, "/status");
        if (st != 200 && addr == htonl(INADDR_LOOPBACK)) {
            u32 ip = (u32)gethostid();
            int st2 = ip ? httpGet(ip, "/status") : -9;
            logLine("127.0.0.1 respondeu %d, IP do console respondeu %d", st, st2);
            if (st2 == 200) { addr = ip; st = 200; }
        }
        if (st == 200) {
            int shot = httpGet(addr, "/screenshot?size=360&q=40");
            logLine("tentativa %d via %s: captura %d", attempt, addr == htonl(INADDR_LOOPBACK) ? "loopback" : "IP", shot);
            if (shot == 200) break;
            logLine("chamando /reload: %d", httpGet(addr, "/reload"));
        } else {
            logLine("tentativa %d: servidor nao respondeu (%d)", attempt, st);
        }
        if (waitOrExit(5 * attempt)) break;
    }
    socketExit();
    logLine("fim");
}
}  // namespace

int main(int, char**) {
    Handle ready = INVALID_HANDLE, control = INVALID_HANDLE;
    Result rc = pluginRuntimeInitializeWithService(&ready, &control);
    if (R_FAILED(rc)) return rc;
    PluginService service = {};
    rc = pluginServiceStart(&service, control,
        [](u32, const void*, size_t, void*, size_t*, void*) -> Result { return MAKERESULT(Module_Libnx, LibnxError_BadInput); }, nullptr);
    if (R_SUCCEEDED(rc)) rc = pluginServiceAcceptExit(&service, &g_exit);
    if (R_FAILED(rc)) {
        if (service.started) pluginServiceStop(&service);
        pluginRuntimeExit();
        return rc;
    }
    Result fsRc = fsInitialize();
    if (R_SUCCEEDED(fsRc)) {
        fsdevMountSdmc();
        mkdir("sdmc:/config", 0777);
        mkdir("sdmc:/config/grok-overlay", 0777);
        remove("sdmc:/config/grok-overlay/reload.log");
    }
    svcSignalEvent(ready);
    work();
    if (R_SUCCEEDED(fsRc)) { fsdevUnmountAll(); fsExit(); }
    pluginServiceStop(&service);
    pluginRuntimeExit();
    return 0;
}
