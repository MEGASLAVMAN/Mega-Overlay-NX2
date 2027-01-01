// Aba Plugins: os mesmos controles da tela sdmc:/kaihen/plugins do hbmenu,
// pelo IPC do kaiHEN (henRunPluginAction). No 1.0.0 um plugin pode pedir acao
// (o overlay roda dentro do Mega-Overlay-NX2, o nx-ovlloader renomeado); recarregar o HEN nao pode.
#pragma once
#include <kaihen.h>
#include <dirent.h>

struct PluginRow { std::string name; u32 state; bool boot; };

std::mutex g_plugLock;
std::vector<PluginRow> g_plugins;
std::string g_plugMsg = "Lendo...";
std::string g_plugTarget;
u32 g_plugAction = 0;               // HenPluginAction pedido, 0 = nenhum
std::atomic<bool> g_plugView{false}, g_plugRefresh{false};

void plugMessage(const std::string& s) {
    std::lock_guard<std::mutex> hold(g_plugLock);
    g_plugMsg = s;
}

Result henOpenSession(Service* ro, Service* hen) {
    Result rc = smInitialize();
    if (R_FAILED(rc)) return rc;
    rc = smGetService(ro, "ldr:ro");
    smExit();
    if (R_FAILED(rc)) return rc;
    rc = kaihenAttachProcess(ro);
    if (R_SUCCEEDED(rc)) rc = kaihenOpenHomebrewSession(ro, hen);
    if (R_FAILED(rc)) serviceClose(ro);
    return rc;
}

std::string plugError(Result rc) {
    switch (rc) {
        case KAIHEN_RESULT_BAD_PLUGIN_FILE: return "Arquivo .nso inv\xC3\xA1lido; o antigo continua";
        case KAIHEN_RESULT_PLUGIN_BUSY: return "kaiHEN ocupado, tente de novo";
        case KAIHEN_RESULT_PLUGIN_STILL_RUNNING: return "Ainda fechando; (\xE2\x88\x92) for\xC3\xA7\x61";
        case KAIHEN_RESULT_PLUGIN_EXITED: return "O plugin fechou sozinho";
    }
    if (rc == MAKERESULT(Module_Libnx, LibnxError_BadInput))
        return "Este kaiHEN n\xC3\xA3o deixa plugin fazer isso; use o hbmenu";
    char buf[32];
    snprintf(buf, sizeof(buf), "Erro 0x%x", rc);
    return buf;
}

void plugList(Service* hen) {
    std::vector<PluginRow> rows;
    DIR* dir = opendir("sdmc:/kaihen/plugins");
    if (dir) {
        while (dirent* e = readdir(dir)) {
            std::string n = e->d_name;
            if (n.empty() || n[0] == '.' || n.size() >= HEN_PLUGIN_NAME_SIZE) continue;
            const std::string base = "sdmc:/kaihen/plugins/" + n + "/";
            struct stat st;
            if (stat((base + n + ".nso").c_str(), &st) != 0) continue;
            HenPluginName pn{};
            snprintf(pn.name, sizeof(pn.name), "%s", n.c_str());
            HenPluginProcess p{};
            u32 state = HenPluginState_Unknown;
            if (hen && R_SUCCEEDED(henGetPluginProcess(hen, &pn, &p))) state = p.state;
            rows.push_back({n, state, stat((base + "flags/manual.flag").c_str(), &st) != 0});
        }
        closedir(dir);
    }
    std::sort(rows.begin(), rows.end(), [](const PluginRow& a, const PluginRow& b) { return a.name < b.name; });
    std::lock_guard<std::mutex> hold(g_plugLock);
    g_plugins = std::move(rows);
}

void plugRun(Service* hen, const std::string& name, u32 action) {
    HenPluginName pn{};
    snprintf(pn.name, sizeof(pn.name), "%s", name.c_str());
    Result rc = henRunPluginAction(hen, &pn, (HenPluginAction)action);
    logLine("plugin acao", (int)action, (int)rc);
    if (R_FAILED(rc)) { plugMessage(plugError(rc)); return; }
    plugMessage(name + ": pedido aceito...");
    for (int i = 0; i < 100 && g_run; i++) {
        svcSleepThread(100000000LL);
        HenPluginActionStatus s{};
        rc = henGetPluginActionStatus(hen, &s);
        if (R_FAILED(rc)) { plugMessage(plugError(rc)); return; }
        if (s.phase != HenPluginActionPhase_Finished) continue;
        if (R_FAILED(s.result)) plugMessage(name + ": " + plugError(s.result));
        else plugMessage(name + (s.outcome == HenPluginOutcome_Stopped ? ": parado"
                               : s.outcome == HenPluginOutcome_NotReady ? ": rodando, mas n\xC3\xA3o ficou pronto"
                               : ": rodando"));
        return;
    }
    plugMessage(name + ": sem resposta final");
}

// chamado pelo worker; so abre sessao quando a aba precisa
void plugPoll() {
    static int ticks = 0;
    std::string target;
    u32 action;
    {
        std::lock_guard<std::mutex> hold(g_plugLock);
        target = g_plugTarget;
        action = g_plugAction;
        g_plugAction = 0;
    }
    const bool refresh = g_plugRefresh.exchange(false);
    if (!action && !refresh && (!g_plugView || ++ticks < 3)) return;
    ticks = 0;
    Service ro{}, hen{};
    const Result rc = henOpenSession(&ro, &hen);
    if (R_FAILED(rc)) {
        plugList(nullptr);
        plugMessage("S\xC3\xB3 a lista: o kaiHEN n\xC3\xA3o deixa daqui. Use o hbmenu");
        return;
    }
    if (action) plugRun(&hen, target, action);
    else if (refresh) plugMessage("");
    plugList(&hen);
    serviceClose(&hen);
    serviceClose(&ro);
}

class PluginView {
    int row = 0;
    u32 asked = 0;
    std::string askedName;
    u64 askedAt = 0;

public:
    void reset() { asked = 0; }

    void draw(tsl::gfx::Renderer* r, int x) {
        std::vector<PluginRow> rows;
        std::string msg;
        {
            std::lock_guard<std::mutex> hold(g_plugLock);
            rows = g_plugins;
            msg = g_plugMsg;
        }
        r->drawString("PLUGINS DO KAIHEN", false, x + 32, 179, 14, GRAY, 384);
        r->drawRect(x + 32, 189, 384, 1, LINE);
        const int n = (int)rows.size();
        if (row >= n) row = n ? n - 1 : 0;
        const int first = row > 6 ? row - 6 : 0;
        for (int i = first; i < n && i < first + 7; i++) {
            const PluginRow& p = rows[i];
            int cy = 222 + (i - first) * 52;
            if (i == row) {
                r->drawRoundedRect(x + 24, cy - 23, 400, 48, 9, ORANGE);
                r->drawRoundedRect(x + 25, cy - 22, 398, 46, 8, SEL);
            }
            const Color& dot = p.state == HenPluginState_Running ? GREEN
                             : p.state == HenPluginState_Stopped ? RED : YELLOW;
            r->drawCircle(x + 44, cy, 5, true, dot);
            r->drawString(p.name, false, x + 60, cy - 2, 17, WHITE, 340);
            std::string info = p.state == HenPluginState_Running ? "rodando"
                             : p.state == HenPluginState_Stopped ? "parado"
                             : p.state == HenPluginState_Closing ? "fechando" : "desconhecido";
            info += p.boot ? "  \xC2\xB7  inicia no boot" : "  \xC2\xB7  s\xC3\xB3 manual";
            r->drawString(info, false, x + 60, cy + 17, 13, GRAY, 340);
        }
        if (!n) r->drawString("Nenhum plugin listado.", false, x + 32, 215, 14, GRAY, 384);
        r->drawString(msg, false, x + 32, 610, 14, YELLOW, 384);
        r->drawString("(A) Reiniciar   (X) Parar   (\xE2\x88\x92) For\xC3\xA7\x61r   (Y) Atualizar", false, x + 32, 642, 13, GRAY, 384);
        r->drawString("Recarregar o kaiHEN: s\xC3\xB3 pelo hbmenu", false, x + 32, 664, 13, DIM, 384);
    }

    bool input(u64 down) {
        std::string name;
        int n;
        {
            std::lock_guard<std::mutex> hold(g_plugLock);
            n = (int)g_plugins.size();
            if (row < n) name = g_plugins[row].name;
        }
        if ((down & KEY_UP) && n) { row = (row + n - 1) % n; asked = 0; return true; }
        if ((down & KEY_DOWN) && n) { row = (row + 1) % n; asked = 0; return true; }
        if (down & KEY_Y) { g_plugRefresh = true; asked = 0; return true; }
        u32 action = (down & KEY_A) ? HenPluginAction_Restart
                   : (down & KEY_X) ? HenPluginAction_Stop
                   : (down & KEY_MINUS) ? HenPluginAction_ForceStop : 0;
        if (!action || name.empty()) return false;
        // parar o servidor ou o carregador (e reiniciar o carregador) pede confirmacao
        const bool risky = (name == "Mega-Overlay-NX2") ||
                           (name == "grok-loader" && action != HenPluginAction_Restart);
        const bool confirmed = asked == action && askedName == name &&
                               armTicksToNs(armGetSystemTick() - askedAt) < 5000000000ULL;
        if (risky && !confirmed) {
            asked = action;
            askedName = name;
            askedAt = armGetSystemTick();
            plugMessage(name == "Mega-Overlay-NX2" ? "Isso fecha o overlay. Aperte de novo pra confirmar"
                                               : "Isso derruba a porta 8765. Aperte de novo");
            return true;
        }
        asked = 0;
        std::lock_guard<std::mutex> hold(g_plugLock);
        g_plugTarget = name;
        g_plugAction = action;
        return true;
    }
};
