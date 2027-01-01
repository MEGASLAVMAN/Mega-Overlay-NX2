// Abas de conversa (Grok, Claude e Codex). O overlay so grava saida.ini e le entrada.ini.
//   saida.ini:   msg=numero|hora|tipo|texto      (tipo: texto, foto, log, status, outro)
//   entrada.ini: msg=numero|hora|texto
// Quem responde e um programa no PC, pela porta 8765. O aviso no canto e um .notify do Ultrahand.

struct Msg { long long num; long long when; std::string tipo, texto; bool mine; };

const char* const CHAT_ID[3] = {"grok", "claude", "codex"};
const char* const CHAT_NAME[3] = {"Grok", "Claude", "Codex"};
std::mutex g_chatLock;
std::vector<Msg> g_chat[3];

// cada aba avisa as outras duas: n = 1 ou 2
int chatOutro(int who, int n) { return (who + n) % 3; }

std::string chatDir(int who) { return std::string(CFG "/chat/") + CHAT_ID[who]; }

void readMsgs(const std::string& path, bool mine, std::vector<Msg>& out) {
    FILE* f = fopen(path.c_str(), "r");
    if (!f) return;
    char line[1024];
    while (fgets(line, sizeof(line), f)) {
        std::string l(line);
        while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
        if (l.rfind("msg=", 0) != 0) continue;
        size_t a = l.find('|', 4);
        if (a == std::string::npos) continue;
        size_t b = l.find('|', a + 1);
        if (b == std::string::npos) continue;
        Msg m{atoll(l.c_str() + 4), atoll(l.c_str() + a + 1), "texto", "", mine};
        if (mine) {
            size_t c = l.find('|', b + 1);
            if (c == std::string::npos) continue;
            m.tipo = l.substr(b + 1, c - b - 1);
            m.texto = l.substr(c + 1);
        } else {
            m.texto = l.substr(b + 1);
        }
        out.push_back(m);
    }
    fclose(f);
}

void chatPoll() {
    for (int w = 0; w < 3; w++) {
        std::vector<Msg> all;
        readMsgs(chatDir(w) + "/saida.ini", true, all);
        readMsgs(chatDir(w) + "/entrada.ini", false, all);
        std::stable_sort(all.begin(), all.end(), [](const Msg& a, const Msg& b) { return a.when < b.when; });
        std::lock_guard<std::mutex> hold(g_chatLock);
        g_chat[w] = std::move(all);
    }
}

bool chatSend(int who, const char* tipo, const std::string& texto) {
    mkdir(CFG "/chat", 0777);
    std::string dir = chatDir(who);
    mkdir(dir.c_str(), 0777);
    std::vector<Msg> mine;
    readMsgs(dir + "/saida.ini", true, mine);
    static int seq = 0;
    long long now = (long long)time(nullptr);
    mine.push_back({now * 100 + (seq++ % 100), now, tipo, texto, true});
    size_t from = mine.size() > 20 ? mine.size() - 20 : 0;
    std::string tmp = dir + "/saida.tmp", final = dir + "/saida.ini";
    FILE* f = fopen(tmp.c_str(), "w");
    if (!f) return false;
    for (size_t i = from; i < mine.size(); i++)
        fprintf(f, "msg=%lld|%lld|%s|%s\n", mine[i].num, mine[i].when, mine[i].tipo.c_str(), mine[i].texto.c_str());
    fclose(f);
    remove(final.c_str());
    return rename(tmp.c_str(), final.c_str()) == 0;
}

// quebra em linhas de ate max bytes, sem partir um caractere UTF-8
std::vector<std::string> wrapText(std::string s, size_t max) {
    std::vector<std::string> out;
    while (s.size() > max) {
        size_t cut = s.rfind(' ', max);
        if (cut == std::string::npos || cut < max / 2) {
            cut = max;
            while (cut > 1 && (s[cut] & 0xC0) == 0x80) cut--;
        }
        out.push_back(s.substr(0, cut));
        s.erase(0, s[cut] == ' ' ? cut + 1 : cut);
    }
    out.push_back(s);
    return out;
}

const char* const KEYS[4] = {"1234567890", "qwertyuiop", "asdfghjkl?", "zxcvbnm,.!"};
const char* const QUICK[5] = {"Foto da tela", "Log do jogo", "O que t\xC3\xA1 acontecendo?", "Avisar", "Avisar"};
const char* const QUICK_TYPE[5] = {"foto", "log", "status", "outro", "outro"};

struct ChatView {
    bool typing = false;
    int row = 0, kx = 0, ky = 1;
    std::string draft;

    void reset() { typing = false; row = 0; }

    // coordenadas do design 672x1080 divididas por 1,5 (previa 0-Grok.png)
    void draw(tsl::gfx::Renderer* r, int who, int x) {
        std::vector<Msg> msgs;
        {
            std::lock_guard<std::mutex> hold(g_chatLock);
            msgs = g_chat[who];
        }
        const std::string nome = CHAT_NAME[who];
        std::string titulo = "CONVERSA COM O ";
        titulo += who == 0 ? "GROK" : who == 1 ? "CLAUDE" : "CODEX";
        r->drawString(titulo, false, x + 32, 179, 14, GRAY, 384);
        r->drawRect(x + 32, 189, 384, 1, LINE);

        // baloes de baixo pra cima: o mais novo fica junto dos botoes
        int bottom = 362;
        for (int i = (int)msgs.size() - 1; i >= 0; i--) {
            const Msg& m = msgs[i];
            std::vector<std::string> lines = wrapText(m.texto, 40);
            int fit = (bottom - 197 - 27) / 18;
            if (fit < 1) break;
            if ((int)lines.size() > fit) {
                if (i != (int)msgs.size() - 1) break;
                lines.resize(fit);
                lines.back() += "...";
            }
            int h = 27 + (int)lines.size() * 18, top = bottom - h;
            int bx = m.mine ? x + 112 : x + 32, bw = m.mine ? 304 : 356;
            if (m.mine) {
                r->drawRoundedRect(bx, top, bw, h, 9, Color(4, 1, 0, 15));
            } else {
                r->drawRoundedRect(bx, top, bw, h, 9, LINE);
                r->drawRoundedRect(bx + 1, top + 1, bw - 2, h - 2, 8, SEL);
            }
            r->drawString(m.mine ? "voc\xC3\xAA" : nome, false, bx + 11, top + 16, 12, m.mine ? GRAY : ORANGE, bw - 20);
            for (size_t k = 0; k < lines.size(); k++)
                r->drawString(lines[k], false, bx + 11, top + 35 + (int)k * 18, 14, WHITE, bw - 18);
            bottom = top - 8;
        }
        if (msgs.empty()) r->drawString("Nenhuma mensagem ainda.", false, x + 32, 215, 14, GRAY, 384);

        if (!typing) {
            r->drawString("PEDIR R\xC3\x81PIDO", false, x + 32, 386, 14, GRAY, 384);
            r->drawRect(x + 32, 396, 384, 1, LINE);
            const std::string quick[5] = {"Tirar foto e mandar pro " + nome, who == 2 ? std::string("Criar cheats do jogo aberto") : "Mandar log do jogo pro " + nome,
                                          "O que t\xC3\xA1 acontecendo?", std::string("Avisar o ") + CHAT_NAME[chatOutro(who, 1)],
                                          std::string("Avisar o ") + CHAT_NAME[chatOutro(who, 2)]};
            for (int i = 0; i < 5; i++) {
                int cy = 414 + i * 31;
                bool sel = i == row;
                if (sel) {
                    r->drawRoundedRect(x + 24, cy - 14, 400, 29, 8, ORANGE);
                    r->drawRoundedRect(x + 25, cy - 13, 398, 27, 7, SEL);
                }
                r->drawString(quick[i], false, x + 40, cy + 6, 16, WHITE, 340);
                r->drawString("\xE2\x80\xBA", false, x + 389, cy + 7, 20, sel ? ORANGE : GRAY);
            }
            r->drawRoundedRect(x + 32, 560, 384, 40, 20, ORANGE);
            r->drawRoundedRect(x + 33, 561, 382, 38, 19, SEL);
            std::string campo = draft.empty() ? "Escrever pro " + nome + "..." : draft;
            r->drawString(campo, false, x + 48, 586, 15, draft.empty() ? GRAY : WHITE, 310);
            r->drawCircle(x + 392, 579, 16, true, ORANGE);
            r->drawString("\xE2\x80\xBA", false, x + 388, 587, 24, WHITE);
            r->drawString("(X) teclado", false, x + 32, 623, 13, GRAY);
            r->drawCircle(x + 37, 642, 4, true, GRAY);
            r->drawString("resposta aparece aqui e como aviso no canto", false, x + 48, 647, 13, GRAY, 370);
            return;
        }
        r->drawRoundedRect(x + 32, 384, 384, 40, 20, ORANGE);
        r->drawRoundedRect(x + 33, 385, 382, 38, 19, SEL);
        std::string shown = draft.size() > 38 ? draft.substr(draft.size() - 38) : draft;
        while (!shown.empty() && (shown[0] & 0xC0) == 0x80) shown.erase(0, 1);
        r->drawString(shown + "_", false, x + 48, 410, 15, WHITE, 350);
        for (int j = 0; j < 4; j++)
            for (int i = 0; i < 10; i++) {
                int cx = x + 25 + i * 40, cy = 442 + j * 40;
                r->drawRoundedRect(cx, cy, 36, 36, 6, (i == kx && j == ky) ? ORANGE : PILL);
                r->drawString(std::string(1, KEYS[j][i]), false, cx + 13, cy + 25, 18, WHITE);
            }
        r->drawString("(A) Letra  (Y) Espa\xC3\xA7o  (X) Apagar", false, x + 32, 625, 13, GRAY, 384);
        r->drawString("(+) Enviar  (B) Fechar teclado", false, x + 32, 645, 13, GRAY, 384);
    }

    // true se usou a tecla
    bool input(u64 down, int who, std::string& note) {
        if (typing) {
            if (down & KEY_B) typing = false;
            else if (down & KEY_PLUS) {
                if (!draft.empty()) {
                    note = chatSend(who, "texto", draft) ? "Mensagem gravada" : "N\xC3\xA3o consegui gravar";
                    draft.clear();
                    typing = false;
                }
            } else if (down & KEY_A) { if (draft.size() < 300) draft += KEYS[ky][kx]; }
            else if (down & KEY_Y) { if (!draft.empty() && draft.size() < 300) draft += ' '; }
            else if (down & KEY_X) { if (!draft.empty()) draft.pop_back(); }
            else if (down & KEY_UP) ky = (ky + 3) % 4;
            else if (down & KEY_DOWN) ky = (ky + 1) % 4;
            else if (down & KEY_LEFT) kx = (kx + 9) % 10;
            else if (down & KEY_RIGHT) kx = (kx + 1) % 10;
            return true;
        }
        if (down & KEY_X) { typing = true; return true; }
        if (down & KEY_UP) { row = (row + 4) % 5; return true; }
        if (down & KEY_DOWN) { row = (row + 1) % 5; return true; }
        if (down & KEY_A) {
            std::string texto = QUICK[row];
            if (who == 2 && row == 1) { note = chatSend(who, "cheats", "Criar cheats do jogo aberto") ? "Pedido enviado" : "N\xC3\xA3o consegui gravar"; return true; }
            bool ok;
            if (std::string(QUICK_TYPE[row]) == "outro") {
                texto = std::string("Aviso: veja a conversa da aba ") + CHAT_NAME[who];
                ok = chatSend(chatOutro(who, row - 2), "outro", texto);
            } else {
                ok = chatSend(who, QUICK_TYPE[row], texto);
            }
            note = ok ? "Mensagem gravada" : "N\xC3\xA3o consegui gravar";
            return true;
        }
        return false;
    }
};
