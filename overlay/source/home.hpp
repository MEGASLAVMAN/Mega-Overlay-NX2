// Aba Inicio do design aprovado: Status, Acoes, Avisos e Abas.
#pragma once

#include <kaihen.h>
#include <zlib.h>

struct Aviso { int cor; std::string hora, texto; };          // 0 ok, 1 atencao, 2 erro

std::mutex g_homeLock;
std::vector<Aviso> g_avisos;          // desta sessao (o mais novo primeiro)
std::vector<Aviso> g_avisosArq;       // /config/grok-overlay/avisos.txt: cor|hora|texto
std::atomic<int> g_job{0};            // 1 foto, 2 recarregar, 4 atualizar
std::atomic<bool> g_captura{false};
std::atomic<int> g_ftp{-1};   // -1 LinkPC fechado, 0 desligado, 1 ligado
void sendCommand(const char* app, const char* key, const std::string& val);

std::string agora(const char* fmt) {
    time_t t = time(nullptr);
    tm* l = localtime(&t);
    char b[32] = "";
    if (l) strftime(b, sizeof(b), fmt, l);
    return b;
}

void avisar(int cor, const std::string& texto) {
    logLine(texto.c_str(), cor, 0);
    std::lock_guard<std::mutex> hold(g_homeLock);
    g_avisos.insert(g_avisos.begin(), {cor, agora("%H:%M"), texto});
    if (g_avisos.size() > 3) g_avisos.resize(3);
}

// GET no plugin; se file != nullptr grava o corpo nele. Devolve o status HTTP.
int pluginGet(const std::string& route, const char* file, std::string* out = nullptr) {
    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return -1;
    timeval tv{6, 0};
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(8765);
    a.sin_addr.s_addr = htonl(0x7F000001u);
    if (connect(s, (sockaddr*)&a, sizeof(a)) != 0) { close(s); return -2; }
    const std::string req = "GET " + route + " HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n";
    send(s, req.data(), req.size(), 0);
    static char buf[4096];            // so a thread de trabalho chama
    std::string head;
    FILE* f = nullptr;
    int status = -3, got;
    bool body = false;
    while ((got = recv(s, buf, sizeof(buf), 0)) > 0) {
        if (body) {
            if (f) fwrite(buf, 1, got, f);
            if (out && out->size() < 4096) out->append(buf, got);
            continue;
        }
        head.append(buf, got);
        const size_t end = head.find("\r\n\r\n");
        if (end == std::string::npos) { if (head.size() > 8192) break; continue; }
        sscanf(head.c_str(), "HTTP/%*s %d", &status);
        body = true;
        if (out) out->assign(head, end + 4, std::string::npos);
        if (file && status == 200 && (f = fopen(file, "wb")))
            fwrite(head.data() + end + 4, 1, head.size() - end - 4, f);
    }
    if (f) fclose(f);
    close(s);
    return status;
}

// 500 depois de reiniciar o plugin: recarrega o modulo e tenta de novo
bool fotografar(const std::string& path) {
    mkdir(CFG "/fotos", 0777);
    int st = pluginGet("/screenshot", path.c_str());
    if (st == 500 && pluginGet("/reload", nullptr) == 200) {
        svcSleepThread(1000000000LL);
        st = pluginGet("/screenshot", path.c_str());
        if (st == 200) avisar(1, "Plugin recarregado (500 > ok)");
    }
    return st == 200;
}

void readNotices() {
    std::vector<Aviso> arq;
    if (FILE* f = fopen(CFG "/avisos.txt", "r")) {
        char line[256];
        while (fgets(line, sizeof(line), f)) {
            std::string l(line);
            while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
            const size_t a = l.find('|'), b = a == std::string::npos ? a : l.find('|', a + 1);
            if (b == std::string::npos) continue;
            arq.insert(arq.begin(), {atoi(l.c_str()), l.substr(a + 1, b - a - 1), l.substr(b + 1)});
            if (arq.size() > 3) arq.resize(3);
        }
        fclose(f);
    }
    std::lock_guard<std::mutex> hold(g_homeLock);
    g_avisosArq = std::move(arq);
}

// versao gravada no NACP de um NRO ("" se nao achar)
std::string nroVersion(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return "";
    u32 size = 0, magic = 0;
    u64 nacp[2] = {0, 0};          // offset e tamanho, dentro do bloco ASET
    char ver[17] = "";
    if (fseek(f, 0x18, SEEK_SET) == 0 && fread(&size, 4, 1, f) == 1 &&
        fseek(f, size, SEEK_SET) == 0 && fread(&magic, 4, 1, f) == 1 && magic == 0x54455341u &&
        fseek(f, size + 0x18, SEEK_SET) == 0 && fread(nacp, 8, 2, f) == 2 && nacp[1] >= 0x3070 &&
        fseek(f, size + nacp[0] + 0x3060, SEEK_SET) == 0) {
        if (fread(ver, 1, 16, f) != 16) ver[0] = 0;
    }
    fclose(f);
    return ver;
}

std::string g_gnVer;   // protegido por g_homeLock

std::string g_ram = "-", g_app = "-";   // protegidos por g_homeLock

// nome do jogo/app instalado; "" se o console nao deixar perguntar
std::string g_titleVer;
std::string g_verAberto;   // versao do app aberto; so a thread de trabalho mexe

std::string titleName(u64 id) {
    std::string name;
    g_titleVer.clear();
    Result rc = nsInitialize();
    if (R_FAILED(rc)) {
        logLine("nome do app: ns", (int)rc, 0);
        return name;
    }
    constexpr size_t kTam = 0x100000;   // o icone de alguns jogos nao cabe no tamanho padrao
    NsApplicationControlData* data = (NsApplicationControlData*)malloc(kTam);
    size_t tam = kTam;
    if (!data) {
        tam = sizeof(NsApplicationControlData);
        data = (NsApplicationControlData*)malloc(tam);
    }
    if (data) {
        const NsApplicationControlSource fonte[3] = {NsApplicationControlSource_Storage,
                                                     NsApplicationControlSource_CacheOnly,
                                                     NsApplicationControlSource_StorageOnly};
        for (int tentativa = 0; tentativa < 6 && name.empty(); tentativa++) {
            u64 got = 0;
            u32 unk = 0;
            const NsApplicationControlSource f = fonte[tentativa % 3];
            rc = tentativa < 3 ? nsGetApplicationControlData(f, id, data, tam, &got)
                               : nsGetApplicationControlData2(f, id, data, tam, 0xFF, 0, &got, &unk);
            if (R_FAILED(rc)) {
                logLine("nome do app: rc/tentativa", (int)rc, tentativa);
                continue;
            }
            // [21.0.0+] alguns jogos gravam os nomes comprimidos (DEFLATE); se nao abrir assim,
            // vale a lista normal
            static NacpLanguageEntry abertos[32];
            const auto& z = data->nacp.lang_data.compressed_data;
            const NacpLanguageEntry* lista = data->nacp.lang_data.lang;
            int quantos = 16;
            if (z.buffer_size && z.buffer_size <= sizeof(z.buffer)) {
                z_stream zs = {};
                if (inflateInit2(&zs, -15) == Z_OK) {
                    memset(abertos, 0, sizeof(abertos));
                    zs.next_in = (Bytef*)z.buffer;
                    zs.avail_in = z.buffer_size;
                    zs.next_out = (Bytef*)abertos;
                    zs.avail_out = sizeof(abertos);
                    if (inflate(&zs, Z_FINISH) == Z_STREAM_END) {
                        lista = abertos;
                        quantos = 32;
                    }
                    inflateEnd(&zs);
                }
            }
            for (int i = 0; name.empty() && i < quantos; i++)
                if (lista[i].name[0]) name.assign(lista[i].name, std::find(lista[i].name, lista[i].name + sizeof(lista[i].name), 0));
            g_titleVer.assign(data->nacp.display_version,
                              std::find(data->nacp.display_version,
                                        data->nacp.display_version + sizeof(data->nacp.display_version), 0));
        }
        free(data);
    }
    nsExit();
    return name;
}

// NRO que o carregador de homebrew esta rodando. O registro so vale se o PID
// for o do aplicativo aberto agora; num jogo de verdade ele e outro.
std::string readNro() {
    FILE* f = fopen("sdmc:/kaihen/nro-running.txt", "r");
    if (!f) return "";
    unsigned long long pid = 0;
    char path[768] = "";
    const bool lido = fscanf(f, "pid=%llu\nprogram=%767[^\n]", &pid, path) == 2;
    fclose(f);
    u64 atual = 0;
    if (!lido || R_FAILED(pmshellInitialize())) return "";
    if (R_FAILED(pmshellGetApplicationProcessIdForShell(&atual))) atual = 0;
    pmshellExit();
    if (!atual || atual != pid) return "";
    g_verAberto = nroVersion(path);
    std::string nome(path);
    const size_t barra = nome.find_last_of('/');
    if (barra != std::string::npos) nome.erase(0, barra + 1);
    if (nome.size() > 4 && !strcasecmp(nome.c_str() + nome.size() - 4, ".nro")) nome.resize(nome.size() - 4);
    return nome;
}

// FPS e RAM do app aberto, so leitura, pelo ro:dmnt do kaiHEN (como o nx2-monitor,
// de Pyro1992). A RAM e a consulta ao kernel sobre o processo aberto. O FPS vem do
// bloco HKFPS001: nos jogos quem conta e o Lite Salt (precisa estar ligado antes de
// abrir o jogo); em NRO, o carregador de homebrew. So leitura, nada e escrito.
std::string g_fpsTxt = "-";   // protegido por g_homeLock

u64 acharFps(Service* ro, Handle proc) {
    static u8* buf = static_cast<u8*>(aligned_alloc(0x1000, 0x2000));
    if (!buf) return 0;
    u64 addr = 0, salto[3][2] = {};
    const u32 tipo[3][2] = {{InfoType_HeapRegionAddress, InfoType_HeapRegionSize},
                            {InfoType_AliasRegionAddress, InfoType_AliasRegionSize},
                            {InfoType_StackRegionAddress, InfoType_StackRegionSize}};
    for (int i = 0; i < 3; i++) {
        u64 a = 0, n = 0;
        if (R_SUCCEEDED(svcGetInfo(&a, tipo[i][0], proc, 0)) && R_SUCCEEDED(svcGetInfo(&n, tipo[i][1], proc, 0))) {
            salto[i][0] = a;
            salto[i][1] = a + n;
        }
    }
    for (int volta = 0; volta < 4096; volta++) {
        for (int i = 0; i < 3; i++)
            if (addr >= salto[i][0] && addr < salto[i][1]) addr = salto[i][1];
        MemoryInfo mi = {};
        if (R_FAILED(kaihenQueryApplicationMemory(ro, proc, addr, &mi))) break;
        if (mi.type == MemType_CodeMutable && (mi.perm & Perm_R)) {
            const size_t quer = mi.size < 0x2000 ? mi.size : 0x2000;
            memset(buf, 0, 0x2000);
            for (size_t n = 0; n + 0x400 <= quer; n += 0x400)
                if (R_FAILED(kaihenReadApplicationMemory(ro, proc, mi.addr + n, buf + n, 0x400)))
                    n = ((n + 0x1000) & ~(size_t)0xfff) - 0x400;   // pagina recusada: pula
            for (size_t o = 0; o + 0x60 <= quer; o += 8)
                if (!memcmp(buf + o, "HKFPS001", 8)) return mi.addr + o;
        }
        const u64 prox = mi.addr + mi.size;
        if (prox <= addr) break;
        addr = prox;
    }
    return 0;
}

void readUso(std::string& ram, std::string& fps) {
    ram = "-";
    fps = "-";
    static u64 pidAntes = 0, bloco = 0, quadros = 0;
    static int espera = 0;
    u64 pid = 0;
    if (R_FAILED(pmshellInitialize())) return;
    if (R_FAILED(pmshellGetApplicationProcessIdForShell(&pid))) pid = 0;
    pmshellExit();
    if (pid != pidAntes) {
        pidAntes = pid;
        bloco = quadros = 0;
        espera = 0;
    }
    if (!pid) return;
    static u64 pidLogado = 0;
    const bool registra = pid != pidLogado;   // um registro por processo aberto
    pidLogado = pid;
    Service ro = {};
    const Result rcRo = kaihenOpenProcessMemoryService(&ro);
    if (registra) logLine("ram: ro:dmnt rc", (int)rcRo, (int)pid);
    if (R_FAILED(rcRo)) return;
    Handle proc = INVALID_HANDLE;
    const Result rcProc = kaihenGetApplicationProcess(&ro, pid, &proc);
    if (registra) logLine("ram: processo do app rc", (int)rcProc, (int)pid);
    if (R_SUCCEEDED(rcProc)) {
        u64 total = 0, usado = 0;
        const Result rcT = svcGetInfo(&total, InfoType_TotalMemorySize, proc, 0);
        const Result rcU = svcGetInfo(&usado, InfoType_UsedMemorySize, proc, 0);
        if (registra) logLine("ram: svcGetInfo rc", (int)rcT, (int)rcU);
        if (R_SUCCEEDED(rcT) && R_SUCCEEDED(rcU) && total) {
            char t[40];
            snprintf(t, sizeof(t), "%.1f / %.1f GB", usado / 1073741824.0, total / 1073741824.0);
            ram = t;
        }
        {
            if (!bloco && espera-- <= 0) {
                bloco = acharFps(&ro, proc);
                espera = 3;
                if (bloco) logLine("fps: contador achado", 0, 0);
            }
            struct { char magic[8]; u32 versao, flags, seq, r0, r1, fps; u64 frames; } b = {};
            if (bloco && R_SUCCEEDED(kaihenReadApplicationMemory(&ro, proc, bloco, &b, sizeof(b))) &&
                !memcmp(b.magic, "HKFPS001", 8)) {
                if (b.frames && b.frames != quadros) fps = std::to_string(b.fps);
                quadros = b.frames;
            }
        }
        svcCloseHandle(proc);
    }
    serviceClose(&ro);
}

// o que esta aberto: o NRO, senao o que o /status do plugin disser
std::string readApp_() {
    g_verAberto.clear();
    const std::string nro = readNro();
    if (!nro.empty()) return nro;
    if (readApp("linkpc").online) { g_verAberto = nroVersion("sdmc:/switch/LinkPC.nro"); return "LinkPC"; }
    std::string body;
    if (pluginGet("/status", nullptr, &body) != 200) return "-";
    const size_t p = body.find("\"running_application\":\"");
    if (p == std::string::npos) return "-";
    const u64 id = strtoull(body.c_str() + p + 23, nullptr, 16);
    if (!id) return "nenhum (Home)";
    static u64 last = 0;
    static std::string lastName;
    if (id != last) {
        last = id;
        lastName = titleName(id);
        if (lastName.empty()) {
            char hex[32];
            snprintf(hex, sizeof(hex), "%016llX", (unsigned long long)id);
            lastName = hex;
        }
    }
    g_verAberto = g_titleVer;
    return lastName;
}

// chamado pela thread de trabalho, uma vez por segundo
void homePoll() {
    {
        static int volta = 0;
        if (volta++ % 2 == 0) {
            const std::string app = readApp_();
            std::string ram, fps;
            readUso(ram, fps);
            std::lock_guard<std::mutex> hold(g_homeLock);
            g_ram = ram;
            g_fpsTxt = fps;
            g_app = app;
            g_gnVer = g_verAberto;
        }
    }
    {
        const AppState lp = readApp("linkpc");
        const auto it = lp.kv.find("ftp");
        g_ftp = !lp.online ? -1 : (it != lp.kv.end() && it->second == "1");
        // o LinkPC informa o proprio FPS e a RAM que usa: valem mais que a leitura de fora
        if (lp.online) {
            const auto f = lp.kv.find("fps"), r = lp.kv.find("ram_mb");
            std::lock_guard<std::mutex> hold(g_homeLock);
            if (f != lp.kv.end()) g_fpsTxt = f->second;
            if (r != lp.kv.end()) g_ram = r->second + " MB";
        }
    }
    const int job = g_job.exchange(0);
    if (job == 1) {
        svcSleepThread(700000000LL);   // o painel precisa sair da tela antes
        const std::string path = CFG "/fotos/" + agora("%Y%m%d-%H%M%S") + ".jpg";
        const bool ok = fotografar(path);
        avisar(ok ? 0 : 2, ok ? "Foto salva em fotos/" : "A foto falhou");
    } else if (job == 2) {
        const bool ok = pluginGet("/reload", nullptr) == 200;
        avisar(ok ? 0 : 2, ok ? "Plugin recarregado" : "N\xC3\xA3o recarregou");
    }
    if (g_captura && !fotografar(CFG "/fotos/ultima.jpg")) {
        g_captura = false;
        avisar(2, "Captura 1/s parou: falhou");
    }
    static int ticks = 0;
    if (job == 4 || ticks++ % 5 == 0) readNotices();
}

void limparAvisos() {
    std::lock_guard<std::mutex> hold(g_homeLock);
    g_avisos.clear();
    g_avisosArq.clear();
    remove(CFG "/avisos.txt");
}

struct AbaBtn { int tab; const char* nome; int x, y, w; };
const AbaBtn ABAS[14] = {
    {6, "Grok", 32, 609, 60},        {0, "GameNative", 98, 609, 104}, {1, "LinkPC", 208, 609, 68},
    {2, "DropLink", 282, 609, 82},   {8, "Plugins", 370, 609, 72},
    {3, "Mugen", 32, 636, 60},       {4, "Autorun", 96, 636, 68},     {5, "MegaTransfer", 168, 636, 106},
    {7, "Claude", 278, 636, 62},     {10, "Settings", 344, 636, 72},
    {11, "Cheats PC", 32, 662, 88},  {12, "Cheats Switch 1", 124, 662, 122},
    {13, "Cheats Switch 2", 250, 662, 122}, {14, "Codex", 378, 662, 60},
};

class HomeView {
    int row = 0;   // 0 a 3 acoes, 4 em diante as abas

public:
    void draw(tsl::gfx::Renderer* r, int x, const AppState& gn, bool server) {
        std::vector<Aviso> avisos;
        std::string gnVer, ram, app, fps;
        {
            std::lock_guard<std::mutex> hold(g_homeLock);
            gnVer = g_gnVer;
            ram = g_ram;
            fps = g_fpsTxt;
            app = g_app;
            avisos = g_avisos;
            avisos.insert(avisos.end(), g_avisosArq.begin(), g_avisosArq.end());
        }
        auto titulo = [&](const char* s, int y) {
            r->drawString(s, false, x + 32, y, 14, ORANGE, 384);
            r->drawRect(x + 32, y + 8, 384, 1, LINE);
        };
        r->drawString(server ? "8765 ok" : "8765 fora", false, x + 370, 68, 12, GRAY);

        titulo("STATUS", 122);
        auto kv = [&](const char* k) {
            const auto it = gn.kv.find(k);
            return it == gn.kv.end() ? std::string("-") : it->second;
        };
        const char* const nome[5] = {"FPS", "RAM", "Aberto", "Vers\xC3\xA3o", "kaiHEN"};
        const std::string val[5] = {fps != "-" ? fps : kv("fps"), ram, app, gnVer.empty() ? std::string("-") : gnVer, "1.0.0"};
        for (int i = 0, linha = 0; i < 5; i++) {
            if (!g_cfg[2 + i]) continue;
            r->drawString(nome[i], false, x + 32, 156 + linha * 27, 16, GRAY);
            r->drawString(val[i], false, x + 160, 156 + linha * 27, 16, WHITE, 256);
            linha++;
        }

        titulo("A\xC3\x87\xC3\x95" "ES", 288);
        const char* const acao[4] = {"Tirar foto", "Captura 1/s", "Recarregar plugin", "FTP (LinkPC)"};
        for (int i = 0; i < 4; i++) {
            const int y = 325 + i * 41;
            if (i == row) {
                r->drawRoundedRect(x + 24, y - 19, 400, 37, 8, ORANGE);
                r->drawRoundedRect(x + 25, y - 18, 398, 35, 7, SEL);
            }
            r->drawString(acao[i], false, x + 40, y + 4, 16, i == 3 && g_ftp < 0 ? GRAY : WHITE, 290);
            if (i == 1 || i == 3) {
                const bool on = i == 1 ? (bool)g_captura : g_ftp == 1;
                r->drawRoundedRect(x + 361, y - 11, 44, 20, 10, on ? ORANGE : LINE);
                r->drawCircle(x + 361 + (on ? 33 : 11), y - 1, 8, true, i == 3 && g_ftp < 0 ? DIM : WHITE);
            } else {
                r->drawString("\xE2\x80\xBA", false, x + 389, y + 6, 19, i == row ? ORANGE : GRAY);
            }
        }

        if (!g_cfg[7]) avisos.clear();
        else titulo("AVISOS", 488);
        if (g_cfg[7] && avisos.empty()) r->drawString("Nenhum aviso.", false, x + 32, 522, 14, GRAY);
        for (int i = 0; i < (int)avisos.size() && i < 3; i++) {
            const int y = 523 + i * 29;
            if (avisos[i].cor == 2) r->drawString("!", false, x + 33, y, 16, RED);   // erro: "!" para nao confundir com o tema
            else r->drawCircle(x + 36, y - 5, 4, true, avisos[i].cor == 1 ? YELLOW : GREEN);
            r->drawString(avisos[i].hora, false, x + 48, y, 13, GRAY);
            r->drawString(avisos[i].texto, false, x + 96, y, 14, WHITE, 320);
        }

        titulo("ABAS", 598);
        for (int i = 0; i < 14; i++) {
            const AbaBtn& b = ABAS[i];
            r->drawRoundedRect(x + b.x, b.y, b.w, 24, 12, row == 4 + i ? ORANGE : PILL);
            r->drawString(b.nome, false, x + b.x + 10, b.y + 17, 14, WHITE, b.w - 12);
        }
    }

    // true se usou a tecla; "foto" pede pra esconder o painel
    bool input(u64 down, bool& foto, int& abrir, std::string& note) {
        const int n = 4 + 14;
        if (down & KEY_UP) { row = (row + n - 1) % n; return true; }
        if (down & KEY_DOWN) { row = (row + 1) % n; return true; }
        if (row >= 4 && (down & KEY_LEFT)) { row = 4 + (row - 4 + 13) % 14; return true; }
        if (row >= 4 && (down & KEY_RIGHT)) { row = 4 + (row - 4 + 1) % 14; return true; }
        if (down & KEY_Y) { g_job = 4; note = "Atualizando"; return true; }
        if (!(down & KEY_A)) return false;
        if (row >= 4) abrir = ABAS[row - 4].tab;
        else if (row == 0) { g_job = 1; foto = true; }
        else if (row == 1) { g_captura = !g_captura; avisar(0, g_captura ? "Captura 1/s ligada" : "Captura 1/s desligada"); }
        else if (row == 2) { g_job = 2; note = "Recarregando..."; }
        else if (g_ftp < 0) note = "Abra o LinkPC primeiro";
        else { sendCommand("linkpc", "ftp", g_ftp == 1 ? "0" : "1"); note = g_ftp == 1 ? "Desligando o FTP..." : "Ligando o FTP..."; }
        return true;
    }
};
