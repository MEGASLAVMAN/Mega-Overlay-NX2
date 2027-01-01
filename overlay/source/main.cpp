// Mega Overlay NX2: so a tela. Dados vem do plugin (127.0.0.1:8765) e de
// sdmc:/config/grok-overlay/apps/<app>/status.ini. Nada de memoria de jogo.
#define TESLA_INIT_IMPL
#include <tesla.hpp>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <ctime>
#include <map>
#include <mutex>
#include <string>
#include <vector>

extern "C" long gethostid(void);

namespace {
using tsl::Color;
const Color BG(1, 1, 1, 10), FOOTER(0, 0, 0, 6), SEL(2, 1, 1, 15), PILL(2, 1, 1, 15), LINE(3, 2, 2, 15);
const Color WHITE(15, 15, 15, 15), GRAY(8, 8, 8, 15), DIM(6, 6, 6, 15), ORANGE(14, 2, 3, 15);   // vermelho do Mega
const Color GREEN(4, 13, 8, 15), YELLOW(15, 12, 1, 15), RED(15, 7, 7, 15);

#define CFG "sdmc:/config/grok-overlay"

enum Kind { TOGGLE, VALUE, ACTION };
struct Item { const char* key; const char* label; Kind kind; };
struct Info { const char* key; const char* label; };
struct Tab {
    const char* id; const char* pill; const char* title; const char* section;
    std::vector<Info> info; std::vector<Item> items; std::vector<Item> shortcuts;
};

const std::vector<Tab> TABS = {
    {"gamenative", "GameNative", "GAMENATIVEPC", "AJUSTES AO VIVO",
     {{"tempo", "Rodando há"}, {"fps", "FPS"}, {"ram", "RAM"}},
     {{"hud", "HUD na tela", TOGGLE}, {"zoom", "Zoom", VALUE}, {"kbm", "Teclado e mouse", TOGGLE},
      {"mapa", "Mapeamento", VALUE}, {"fpsmax", "Limite de FPS", VALUE}, {"diag", "Diagnóstico", TOGGLE}},
     {{"salvar_env", "Salvar env.txt deste jogo", ACTION}, {"reabrir", "Reabrir jogo (aplica o resto)", ACTION}}},
    {"linkpc", "LinkPC", "LINKPC NX2", "SERVIDOR",
     {{"ip", "Endereço"}, {"porta", "Porta"}, {"codigo", "Código"}},
     {{"ftp", "FTP ligado", TOGGLE}, {"tela", "Tela sempre acesa", TOGGLE}, {"novo_codigo", "Novo código", ACTION},
      {"conectados", "Conectados", VALUE}},
     {{"aba_transferencia", "Abrir aba Transferência", ACTION}, {"aviso_codigo", "Copiar código pro aviso", ACTION}}},
    {"droplink", "DropLink", "DROPLINK", "ENVIO",
     {{"pasta", "Pasta de jogos"}, {"ultimo", "Último envio"}, {"velocidade", "Velocidade"}},
     {{"receber", "Receber do PC", TOGGLE}, {"som", "Som ao terminar", TOGGLE}, {"destino", "Pasta de destino", VALUE},
      {"pausar", "Pausar envio", ACTION}},
     {{"mostrar", "Mostrar no GameNativePC", ACTION}, {"abrir_pasta", "Abrir pasta", ACTION}}},
    {"mugen", "Mugen", "MUGEN NX2", "AJUSTES",
     {{"build", "Build"}, {"personagens", "Personagens"}, {"estado", "Estado"}},
     {{"abrir", "Abrir Mugen", ACTION}, {"tela_cheia", "Tela cheia", TOGGLE}, {"mostrar_fps", "Mostrar FPS", TOGGLE},
      {"pasta_chars", "Pasta de chars", VALUE}},
     {{"log", "Último log", ACTION}, {"limpar", "Limpar cache", ACTION}}},
    {"autorun", "Autorun", "AUTORUN (PC-NX2)", "INICIALIZAÇÃO",
     {{"jogo", "Jogo no boot"}, {"estado", "Estado"}, {"atraso", "Atraso"}},
     {{"no_boot", "Abrir jogo no boot", TOGGLE}, {"escolhido", "Jogo escolhido", VALUE},
      {"atraso_boot", "Atraso", VALUE}, {"cancelar_b", "Cancelar com B", TOGGLE}},
     {{"testar", "Testar agora", ACTION}, {"log_boot", "Ver log do boot", ACTION}}},
    {"megatransfer", "MegaTransfer", "MEGA TRANSFER ONLINE", "TRANSFERÊNCIA",
     {{"estado", "Estado"}, {"ultimo_save", "Último save"}, {"fila", "Fila"}},
     {{"abrir", "Abrir Mega Transfer", ACTION}, {"editor", "Editor de saves", ACTION},
      {"backup", "Backup antes", TOGGLE}, {"novidades", "Novidades", ACTION}},
     {{"ver_novidades", "Ver novidades.txt", ACTION}, {"log", "Último log", ACTION}}},
};

struct AppState { bool online = false; std::map<std::string, std::string> kv; };

std::mutex g_lock;
std::vector<AppState> g_apps(TABS.size());
bool g_server = false;
std::string g_ip = "—";
std::atomic<bool> g_run{false};
Thread g_thread;

void logLine(const char* text, int a, int b) {
    FILE* f = fopen(CFG "/overlay.log", "a");
    if (!f) return;
    fprintf(f, "%s %d %d\n", text, a, b);
    fclose(f);
}

// 200 se o plugin respondeu; negativo se nao conectou
int fetchStatus(u32 addr) {
    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return -1;
    timeval tv{2, 0};
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(8765);
    a.sin_addr.s_addr = addr;
    if (connect(s, (sockaddr*)&a, sizeof(a)) != 0) { close(s); return -2; }
    const char req[] = "GET /status HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n";
    send(s, req, sizeof(req) - 1, 0);
    char buf[512];
    int got = recv(s, buf, sizeof(buf) - 1, 0);
    int status = -3;
    if (got > 12) { buf[got] = 0; sscanf(buf, "HTTP/%*s %d", &status); }
    while (recv(s, buf, sizeof(buf), 0) > 0) {}
    close(s);
    return status;
}

AppState readApp(const char* id) {
    AppState st;
    std::string path = std::string(CFG "/apps/") + id + "/status.ini";
    FILE* f = fopen(path.c_str(), "r");
    if (!f) return st;
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        std::string l(line);
        while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
        size_t eq = l.find('=');
        if (eq != std::string::npos) st.kv[l.substr(0, eq)] = l.substr(eq + 1);
    }
    fclose(f);
    auto it = st.kv.find("batimento");
    if (it != st.kv.end()) {
        long long beat = atoll(it->second.c_str());
        long long age = (long long)time(nullptr) - beat;
        st.online = age >= -5 && age <= 5;
    }
    return st;
}

#include "chat.hpp"
#include "plugins.hpp"
#include "ajustes.hpp"
#include "home.hpp"
#include "files.hpp"

void worker(void*) {
    u32 ip = (u32)gethostid();
    u32 addr = htonl(0x7F000001u);
    int lastLogged = 12345;
    while (g_run) {
        int st = fetchStatus(addr);
        if (st != 200 && ip) {
            u32 other = (addr == htonl(0x7F000001u)) ? ip : htonl(0x7F000001u);
            int st2 = fetchStatus(other);
            if (st2 == 200) { addr = other; st = 200; }
        }
        if (st != lastLogged) {
            logLine("status / via loopback", st, addr == htonl(0x7F000001u));
            lastLogged = st;
        }
        std::vector<AppState> apps;
        for (const Tab& t : TABS) apps.push_back(readApp(t.id));
        chatPoll();
        plugPoll();
        homePoll();
        {
            std::lock_guard<std::mutex> hold(g_lock);
            g_server = st == 200;
            if (ip) { in_addr in{ip}; g_ip = inet_ntoa(in); }
            g_apps = std::move(apps);
        }
        for (int i = 0; i < 10 && g_run; i++) svcSleepThread(100000000LL);
    }
}

bool supports(const AppState& a, const char* key) {
    if (!a.online) return false;
    auto it = a.kv.find("suporta");
    if (it == a.kv.end()) return false;
    return ("," + it->second + ",").find("," + std::string(key) + ",") != std::string::npos;
}

std::string value(const AppState& a, const char* key, const char* fallback = "—") {
    auto it = a.kv.find(key);
    return (a.online && it != a.kv.end()) ? it->second : std::string(fallback);
}

void sendCommand(const char* app, const char* key, const std::string& val) {
    std::string dir = std::string(CFG "/apps/") + app;
    mkdir(CFG "/apps", 0777);
    mkdir(dir.c_str(), 0777);
    FILE* f = fopen((dir + "/comandos.ini").c_str(), "w");
    if (!f) return;
    fprintf(f, "numero=%llu\n%s=%s\n", (unsigned long long)time(nullptr), key, val.c_str());
    fclose(f);
}

bool g_direct = false;

class MainGui : public tsl::Gui {
    ChatView chat;
    PluginView plugins;
    HomeView home;
    FileView files;
    SettingsView settings;
    int tab = 9, row = 0;  // abre no Inicio, a tela do design
    u64 shownAt = armGetSystemTick(), noteAt = 0;
    std::string note;

    int rows() const { return (int)(TABS[tab].items.size() + TABS[tab].shortcuts.size()); }

    void text(tsl::gfx::Renderer* r, const std::string& s, int x, int y, int size, const Color& c, int maxW = 0) {
        r->drawString(s, false, x, y, size, c, maxW);
    }
    int width(tsl::gfx::Renderer* r, const std::string& s, int size) {
        return r->getTextDimensions(s, false, size).first;
    }
    void section(tsl::gfx::Renderer* r, const std::string& s, int x, int y) {
        text(r, s, x + 32, y, 14, GRAY, 384);
        r->drawRect(x + 32, y + 9, 384, 1, LINE);
    }
    void toggle(tsl::gfx::Renderer* r, int x, int y, bool on, bool enabled) {
        const Color& bar = !enabled ? PILL : on ? ORANGE : LINE;
        r->drawRoundedRect(x, y - 10, 44, 21, 10, bar);
        r->drawCircle(x + (on ? 33 : 11), y, 8, true, enabled ? WHITE : DIM);
    }

    void draw(tsl::gfx::Renderer* r) {
        // entrada deslizando da esquerda em 150 ms
        u64 ms = armTicksToNs(armGetSystemTick() - shownAt) / 1000000ULL;
        const Color bg = panelBg();
        int x = ms >= 150 || !g_cfg[1] ? 0 : -(int)(448 * (150 - ms) / 150);

        std::vector<AppState> apps;
        bool server;
        std::string ip;
        {
            std::lock_guard<std::mutex> hold(g_lock);
            apps = g_apps;
            server = g_server;
            ip = g_ip;
        }
        // vidro fosco como o do Ultrahand; sem memoria ou sem captura, fundo translucido.
        // O ajuste de alfa do Switch 2 segue a cor de fundo do tema, por isso ela e trocada aqui.
        tsl::defaultBackgroundColor = bg;
        ult::useFrostedGlass = false;
        r->fillScreen(r->a(bg));

        // titulo
        // icone: quadrado vermelho com o "M"
        r->drawRoundedRect(x + 28, 23, 40, 40, 9, ORANGE);
        const Color escuro(1, 1, 1, 15);
        for (int k = 0; k < 5; k++) {
            r->drawLine(x + 35 + k, 54, x + 35 + k, 32, escuro);
            r->drawLine(x + 35 + k, 32, x + 46 + k, 46, escuro);
            r->drawLine(x + 46 + k, 46, x + 57 + k, 32, escuro);
            r->drawLine(x + 57 + k, 32, x + 57 + k, 54, escuro);
        }
        // "Mega" vermelho e "Overlay" em negrito (desenhados duas vezes), "NX2" cinza
        int tx = x + 79;
        text(r, "Mega", tx, 53, 28, ORANGE);
        text(r, "Mega", tx + 1, 53, 28, ORANGE);
        tx += width(r, "Mega", 28) + 10;
        text(r, "Overlay", tx, 53, 28, WHITE);
        text(r, "Overlay", tx + 1, 53, 28, WHITE);
        tx += width(r, "Overlay", 28) + 10;
        text(r, "NX2", tx, 53, 28, GRAY);
        r->drawCircle(x + 389, 43, 6, true, server ? GREEN : RED);

        if (tab == (int)TABS.size() + 3) {   // Inicio: igual ao design, sem os botoes de abas
            home.draw(r, x, apps[0], server);
            r->drawRect(x, 687, 448, 33, FOOTER);
            if (!note.empty() && armTicksToNs(armGetSystemTick() - noteAt) < 2500000000ULL)
                text(r, note, x + 32, 708, 14, YELLOW, 384);
            else
                text(r, "(A) Selecionar   (B) Voltar   (Y) Atualizar", x + 32, 708, 15, GRAY);
            return;
        }

        // nome da aba aberta; as outras ficam no Inicio
        const int plug = (int)TABS.size() + 2;
        g_plugView = tab == plug;
        const int sett = (int)TABS.size() + 4;
        // abas de cheats: so o lugar reservado, para depois (ids depois de Settings)
        const char* const cheats[3] = {"Cheats PC", "Cheats Switch 1", "Cheats Switch 2"};
        const int codex = (int)TABS.size() + 8;
        const char* nome = tab == codex ? CHAT_NAME[2] : tab > sett ? cheats[tab - sett - 1] : tab == sett ? "Settings" : tab == plug ? "Plugins"
            : tab >= (int)TABS.size() ? CHAT_NAME[tab - TABS.size()] : TABS[tab].pill;
        r->drawRoundedRect(x + 32, 79, width(r, nome, 15) + 28, 29, 14, ORANGE);
        text(r, nome, x + 46, 99, 15, WHITE);
        if (tab == sett + 3) {   // Cheats Switch 2: abre o menu do TalNX2 (talnx2.ovl)
            const bool tem = access("sdmc:/switch/.overlays/talnx2.ovl", F_OK) == 0;
            r->drawRoundedRect(x + 24, 132, 400, 44, 10, tem ? ORANGE : PILL);
            text(r, "Abrir cheats do jogo", x + 44, 160, 18, WHITE, 360);
            text(r, tem ? "Abra o jogo antes. No menu dos cheats, B volta para cá."
                        : "Falta o talnx2.ovl em /switch/.overlays.", x + 32, 210, 14, GRAY, 384);
            text(r, "O plugin talnx2 precisa estar rodando. Só offline.", x + 32, 234, 14, GRAY, 384);
            r->drawRect(x, 687, 448, 33, FOOTER);
            text(r, "(A) Abrir   (B) Voltar", x + 32, 708, 15, GRAY);
            return;
        }
        if (tab > sett && tab != codex) {
            text(r, "Em breve.", x + 32, 160, 18, WHITE);
            text(r, "Aba reservada, ainda sem nada dentro.", x + 32, 192, 14, GRAY, 384);
            r->drawRect(x, 687, 448, 33, FOOTER);
            text(r, "(B) Voltar", x + 32, 708, 15, GRAY);
            return;
        }
        if (tab < (int)TABS.size() && !apps[tab].online) {
            files.draw(r, x, tab);
            if (!note.empty() && armTicksToNs(armGetSystemTick() - noteAt) < 2500000000ULL)
                text(r, note, x + 32, 675, 13, YELLOW, 384);
            r->drawRect(x, 687, 448, 33, FOOTER);
            text(r, "(A) Mudar   (B) Voltar", x + 32, 708, 15, GRAY);
            return;
        }
        files.reset();   // ao voltar, le os arquivos de novo
        if (tab == plug) {
            plugins.draw(r, x);
            r->drawRect(x, 687, 448, 33, FOOTER);
            text(r, "(B) Voltar", x + 32, 708, 15, GRAY);
            return;
        }
        if (tab == sett) {
            settings.draw(r, x);
            if (!note.empty() && armTicksToNs(armGetSystemTick() - noteAt) < 2500000000ULL)
                text(r, note, x + 32, 675, 13, YELLOW, 384);
            r->drawRect(x, 687, 448, 33, FOOTER);
            text(r, "(A) Mudar   (B) Voltar", x + 32, 708, 15, GRAY);
            return;
        }
        if (tab >= (int)TABS.size()) {
            chat.draw(r, tab == codex ? 2 : tab - (int)TABS.size(), x);
            if (!note.empty() && armTicksToNs(armGetSystemTick() - noteAt) < 2500000000ULL)
                text(r, note, x + 32, 675, 13, YELLOW, 384);
            r->drawRect(x, 687, 448, 33, FOOTER);
            text(r, "(A) Enviar   (B) Voltar", x + 32, 708, 15, GRAY);
            return;
        }
        const Tab& t = TABS[tab];
        const AppState& a = apps[tab];

        // cabecalho e informacoes
        std::string title = t.title;
        if (a.online && a.kv.count("versao")) title += " " + a.kv.at("versao");
        if (a.online && a.kv.count("jogo_nome")) title += " · " + a.kv.at("jogo_nome");
        section(r, title, x, 180);
        for (size_t i = 0; i < t.info.size(); i++) {
            int y = 213 + (int)i * 24;
            std::string v = value(a, t.info[i].key);
            if (std::string(t.id) == "linkpc") {
                if (std::string(t.info[i].key) == "ip") v = ip;
                if (std::string(t.info[i].key) == "porta") v = "1337";
            }
            text(r, t.info[i].label, x + 32, y, 15, GRAY);
            text(r, v, x + 199, y, 15, WHITE, 217);
        }

        section(r, t.section, x, 307);
        for (size_t i = 0; i < t.items.size(); i++) {
            const Item& it = t.items[i];
            int y = 338 + (int)i * 37;
            bool sel = (int)i == row, ok = supports(a, it.key);
            if (sel) {
                r->drawRoundedRect(x + 24, y - 17, 400, 34, 8, ORANGE);
                r->drawRoundedRect(x + 25, y - 16, 398, 32, 7, SEL);
            }
            text(r, it.label, x + 40, y + 6, 17, ok ? WHITE : GRAY, 280);
            if (it.kind == TOGGLE) {
                toggle(r, x + 361, y, ok && value(a, it.key, "0") == "1", ok);
            } else {
                std::string v = it.kind == VALUE ? value(a, it.key) + "  ›" : "›";
                text(r, v, x + 407 - width(r, v, 15), y + 6, 15, sel ? ORANGE : GRAY);
            }
        }

        section(r, "ATALHOS", x, 580);
        for (size_t i = 0; i < t.shortcuts.size(); i++) {
            int y = 613 + (int)i * 27;
            bool sel = (int)(t.items.size() + i) == row, ok = supports(a, t.shortcuts[i].key);
            if (sel) {
                r->drawRoundedRect(x + 24, y - 18, 400, 26, 7, ORANGE);
                r->drawRoundedRect(x + 25, y - 17, 398, 24, 6, SEL);
            }
            text(r, std::string("›  ") + t.shortcuts[i].label, x + 40, y, 15, ok ? WHITE : GRAY, 370);
        }

        if (!note.empty() && armTicksToNs(armGetSystemTick() - noteAt) < 2500000000ULL)
            text(r, note, x + 32, 678, 14, YELLOW, 384);
        r->drawRect(x, 687, 448, 33, FOOTER);
        text(r, "(A) Mudar   (B) Voltar", x + 32, 708, 15, GRAY);
    }

    void press() {
        const Tab& t = TABS[tab];
        const Item& it = row < (int)t.items.size() ? t.items[row] : t.shortcuts[row - t.items.size()];
        AppState a;
        {
            std::lock_guard<std::mutex> hold(g_lock);
            a = g_apps[tab];
        }
        if (!supports(a, it.key)) {
            note = std::string(t.pill) + " ainda não responde a este comando";
        } else {
            std::string val = it.kind == TOGGLE ? (value(a, it.key, "0") == "1" ? "0" : "1") : "proximo";
            sendCommand(t.id, it.key, val);
            note = "Comando enviado";
        }
        noteAt = armGetSystemTick();
    }

public:
    tsl::elm::Element* createUI() override {
        return new tsl::elm::CustomDrawer([this](tsl::gfx::Renderer* r, s32, s32, s32, s32) { draw(r); });
    }

    bool handleInput(u64 down, u64, const HidTouchState&, HidAnalogStickState, HidAnalogStickState) override {
        const int plug = (int)TABS.size() + 2;
        if (tab == plug && plugins.input(down)) return true;
        const int inicio = (int)TABS.size() + 3;
        if (tab == inicio) {
            bool foto = false;
            const std::string antes = note;
            int abrir = -1;
            if (home.input(down, foto, abrir, note)) {
                noteAt = armGetSystemTick();
                if (foto) { note.clear(); tsl::Overlay::get()->hide(); }
                if (abrir >= 0) { tab = abrir; row = 0; chat.reset(); plugins.reset(); settings.reset(); note.clear(); g_plugRefresh = tab == (int)TABS.size() + 2; }
                return true;
            }
        }
        if (tab == (int)TABS.size() + 4 && settings.input(down, note)) { noteAt = armGetSystemTick(); return true; }
        const int codex = (int)TABS.size() + 8;
        if ((tab >= (int)TABS.size() && tab < plug) || tab == codex) {
            if (chat.input(down, tab == codex ? 2 : tab - (int)TABS.size(), note)) {
                noteAt = armGetSystemTick();
                return true;
            }
        }
        if (tab < (int)TABS.size() && !readApp(TABS[tab].id).online) {
            if (files.input(down, tab, note)) { noteAt = armGetSystemTick(); return true; }
        }
        if (tab == (int)TABS.size() + 7 && (down & KEY_A) && access("sdmc:/switch/.overlays/talnx2.ovl", F_OK) == 0) {
            tsl::setNextOverlay("sdmc:/switch/.overlays/talnx2.ovl");
            tsl::Overlay::get()->close();
            return true;
        }
        if (down & KEY_B) {
            if (tab != inicio) { tab = inicio; row = 0; chat.reset(); plugins.reset(); note.clear(); }
            else if (g_direct) tsl::Overlay::get()->hide();
            else tsl::Overlay::get()->close();
            return true;
        }
        if (tab >= (int)TABS.size()) return false;
        if (down & KEY_UP) { row = (row + rows() - 1) % rows(); return true; }
        if (down & KEY_DOWN) { row = (row + 1) % rows(); return true; }
        if (down & KEY_A) { press(); return true; }
        return false;
    }
};

class GrokOverlay : public tsl::Overlay {
    bool net = false;
public:
    void initServices() override {
        mkdir("sdmc:/config", 0777);
        mkdir(CFG, 0777);
        remove(CFG "/overlay.log");
        SocketInitConfig cfg = {};
        cfg.tcp_tx_buf_size = 0x1000;
        cfg.tcp_rx_buf_size = 0x2000;
        cfg.tcp_tx_buf_max_size = 0x4000;
        cfg.tcp_rx_buf_max_size = 0x4000;
        cfg.udp_tx_buf_size = 0x400;
        cfg.udp_rx_buf_size = 0x400;
        cfg.sb_efficiency = 1;
        cfg.num_bsd_sessions = 1;
        cfg.bsd_service_type = BsdServiceType_User;
        Result rc = socketInitialize(&cfg);
        net = R_SUCCEEDED(rc);
        logLine("sockets", (int)rc, 0);
        if (!net) return;
        g_run = true;
        if (R_FAILED(threadCreate(&g_thread, worker, nullptr, nullptr, 0x10000, 0x2C, -2)) ||
            R_FAILED(threadStart(&g_thread))) {
            g_run = false;
            logLine("thread nao subiu", 0, 0);
        }
    }
    void exitServices() override {
        if (g_run) {
            g_run = false;
            threadWaitForExit(&g_thread);
            threadClose(&g_thread);
        }
        if (net) socketExit();
    }
    std::unique_ptr<tsl::Gui> loadInitialGui() override { return initially<MainGui>(); }
};
}  // namespace

int main(int argc, char** argv) {
    const std::string self = argc > 0 ? argv[0] : "";
    g_direct = self.find("ovlmenu.ovl") != std::string::npos;
    return tsl::loop<GrokOverlay>(argc, argv);
}
