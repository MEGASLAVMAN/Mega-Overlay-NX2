// Abas com o app fechado: ajustes que cada app le do proprio arquivo (valem na proxima
// abertura) e informacoes. So muda a linha do ajuste; o resto do arquivo fica igual.
#pragma once

struct FileRow {
    int tab;
    const char* label;
    const char* file;
    const char* key;
    std::vector<std::string> values;   // o que vai no arquivo
    std::vector<std::string> names;    // o que aparece (vazio = o proprio valor)
    bool json;
};

#define ENV_FILE "sdmc:/GameNativePC-NX2/wine/env.txt"
#define MUGEN_FILE "sdmc:/switch/Mugen-NX2/options.cfg"
#define WINE_JSON "sdmc:/switch/wine/config/settings.json"
#define MTO_JSON "sdmc:/switch/Mega Transfer Online/interface.json"
#define TARGET_FILE "sdmc:/switch/wine/target.txt"

const std::vector<std::string> ONOFF = {"0", "1"}, SIMNAO = {"false", "true"};
const std::vector<std::string> NOMES = {"N\xC3\xA3o", "Sim"};

// abas: 0 GameNativePC, 1 LinkPC, 2 DropLink, 3 Mugen, 4 Autorun, 5 MegaTransfer
const std::vector<FileRow> FILE_ROWS = {
    {0, "HUD na tela", ENV_FILE, "SG_HUD", ONOFF, NOMES, false},
    {0, "Zoom", ENV_FILE, "SG_ZOOM", ONOFF, NOMES, false},
    {0, "Teclado e mouse", ENV_FILE, "SG_KBM", ONOFF, NOMES, false},
    {3, "Dificuldade", MUGEN_FILE, "diff", {"1", "2", "3", "4", "5", "6", "7", "8"}, {}, false},
    {3, "Tempo do round", MUGEN_FILE, "secs", {"0", "30", "60", "99"}, {}, false},
    {3, "Vida (%)", MUGEN_FILE, "life", {"50", "100", "150", "200", "300"}, {}, false},
    {3, "Rounds para vencer", MUGEN_FILE, "rounds", {"1", "2", "3"}, {}, false},
    {3, "Volume da m\xC3\xBAsica", MUGEN_FILE, "music", {"0", "25", "55", "75", "100"}, {}, false},
    {3, "Volume dos efeitos", MUGEN_FILE, "sfx", {"0", "25", "50", "70", "100"}, {}, false},
    {4, "Jogo escolhido", TARGET_FILE, "", {}, {}, false},
    {4, "Abrir o jogo direto", WINE_JSON, "run-the-chosen-program", SIMNAO, NOMES, true},
    {4, "Voltar ao menu ao sair", WINE_JSON, "reopen-the-launcher-on-exit", SIMNAO, NOMES, true},
    {4, "DXVK em jogos novos", WINE_JSON, "dxvk-for-new-games", SIMNAO, NOMES, true},
    {4, "Log detalhado", WINE_JSON, "verbose-log", SIMNAO, NOMES, true},
    {5, "Tema claro", MTO_JSON, "claro", ONOFF, NOMES, true},
};

std::string readAll(const char* path) {
    std::string s;
    FILE* f = fopen(path, "rb");
    if (!f) return s;
    char buf[512];
    size_t n;
    while (s.size() < 32768 && (n = fread(buf, 1, sizeof(buf), f)) > 0) s.append(buf, n);
    fclose(f);
    return s;
}

// grava num arquivo ao lado e so entao troca, pra nunca deixar o original pela metade
bool writeAll(const std::string& path, const std::string& data) {
    const std::string tmp = path + ".tmp", old = path + ".old";
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) return false;
    const bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    if (fclose(f) != 0 || !ok) { remove(tmp.c_str()); return false; }
    remove(old.c_str());
    rename(path.c_str(), old.c_str());
    if (rename(tmp.c_str(), path.c_str()) != 0) { rename(old.c_str(), path.c_str()); return false; }
    remove(old.c_str());
    return true;
}

// posicao e tamanho do valor de uma chave; false se o arquivo nao tem a chave
bool findValue(const std::string& s, const FileRow& row, size_t& at, size_t& len) {
    if (row.json) {
        const std::string k = std::string("\"") + row.key + "\"";
        size_t p = s.find(k);
        if (p == std::string::npos || (p = s.find(':', p + k.size())) == std::string::npos) return false;
        at = s.find_first_not_of(" \t", p + 1);
        if (at == std::string::npos) return false;
        size_t end = s.find_first_of(",}\r\n ", at);
        len = (end == std::string::npos ? s.size() : end) - at;
        return true;
    }
    const std::string k = std::string(row.key) + "=";
    for (size_t p = 0; p < s.size();) {
        size_t end = s.find('\n', p);
        if (end == std::string::npos) end = s.size();
        if (s.compare(p, k.size(), k) == 0) {
            at = p + k.size();
            len = end - at;
            if (len && s[at + len - 1] == '\r') len--;
            return true;
        }
        p = end + 1;
    }
    return false;
}

// jogos da biblioteca do Autorun: (nome, caminho)
std::vector<std::pair<std::string, std::string>> library() {
    std::vector<std::pair<std::string, std::string>> out;
    const std::string s = readAll("sdmc:/switch/wine/launcher-library-v2.ini");
    std::string path;
    for (size_t p = 0; p < s.size();) {
        size_t end = s.find('\n', p);
        if (end == std::string::npos) end = s.size();
        std::string l = s.substr(p, end - p);
        if (!l.empty() && l.back() == '\r') l.pop_back();
        if (l.rfind("path=", 0) == 0) path = l.substr(5);
        if (l.rfind("title=", 0) == 0 && !path.empty()) out.push_back({l.substr(6), path});
        p = end + 1;
    }
    return out;
}

std::vector<std::string> received() {
    std::vector<std::string> out;
    DIR* dir = opendir("sdmc:/GameNativePC-NX2/games");
    if (!dir) return out;
    while (dirent* e = readdir(dir))
        if (e->d_name[0] != '.') out.push_back(e->d_name);
    closedir(dir);
    std::sort(out.begin(), out.end());
    return out;
}

class FileView {
    int row = 0, shown = -1;
    // lido ao entrar na aba e depois de mudar, nao a cada quadro
    std::vector<const FileRow*> rows;
    std::vector<std::string> vals, extra;

    void load(int tab) {
        shown = tab;
        rows.clear();
        vals.clear();
        extra.clear();
        for (const FileRow& fr : FILE_ROWS) {
            if (fr.tab != tab) continue;
            rows.push_back(&fr);
            const std::string s = readAll(fr.file);
            std::string v = "-";
            if (!*fr.key) {   // o jogo escolhido e o arquivo inteiro
                std::string t = s;
                while (!t.empty() && (t.back() == '\n' || t.back() == '\r')) t.pop_back();
                for (const auto& g : library()) if (g.second == t) v = g.first;
            } else {
                size_t at, len;
                if (findValue(s, fr, at, len)) {
                    v = s.substr(at, len);
                    for (size_t i = 0; i < fr.names.size(); i++) if (fr.values[i] == v) v = fr.names[i];
                }
            }
            vals.push_back(v);
        }
        if (tab == 1 || tab == 2) extra = received();
        if (row >= (int)rows.size()) row = 0;
    }

    bool change(const FileRow& fr) {
        if (!*fr.key) {
            const auto games = library();
            if (games.empty()) return false;
            std::string t = readAll(fr.file);
            while (!t.empty() && (t.back() == '\n' || t.back() == '\r')) t.pop_back();
            size_t next = 0;
            for (size_t i = 0; i < games.size(); i++) if (games[i].second == t) next = (i + 1) % games.size();
            return writeAll(fr.file, games[next].second + "\n");
        }
        std::string s = readAll(fr.file);
        size_t at, len;
        if (!findValue(s, fr, at, len)) return false;
        const std::string cur = s.substr(at, len);
        size_t next = 0;
        for (size_t i = 0; i < fr.values.size(); i++) if (fr.values[i] == cur) next = (i + 1) % fr.values.size();
        s.replace(at, len, fr.values[next]);
        return writeAll(fr.file, s);
    }

public:
    void reset() { shown = -1; row = 0; }

    void draw(tsl::gfx::Renderer* r, int x, int tab) {
        if (shown != tab) load(tab);
        r->drawString("APP FECHADO", false, x + 32, 150, 14, GRAY, 384);
        r->drawRect(x + 32, 158, 384, 1, LINE);
        for (size_t i = 0; i < rows.size(); i++) {
            const int y = 192 + (int)i * 40;
            if ((int)i == row) {
                r->drawRoundedRect(x + 24, y - 23, 400, 36, 8, ORANGE);
                r->drawRoundedRect(x + 25, y - 22, 398, 34, 7, SEL);
            }
            r->drawString(rows[i]->label, false, x + 40, y + 1, 16, WHITE, 220);
            r->drawString(vals[i], false, x + 272, y + 1, 16, ORANGE, 140);
        }
        if (!rows.empty()) {
            r->drawString("Vale na pr\xC3\xB3xima vez que abrir o app.", false, x + 32, 192 + (int)rows.size() * 40, 13, GRAY, 384);
            return;
        }
        r->drawString(tab == 1 ? "Abra o LinkPC pra ver o FTP." : "O DropLink roda no PC.", false, x + 32, 188, 15, WHITE, 384);
        r->drawString("JOGOS NO CART\xC3\x83O", false, x + 32, 236, 14, GRAY, 384);
        r->drawRect(x + 32, 244, 384, 1, LINE);
        for (size_t i = 0; i < extra.size() && i < 12; i++)
            r->drawString(extra[i], false, x + 32, 274 + (int)i * 28, 15, WHITE, 384);
    }

    bool input(u64 down, int tab, std::string& note) {
        if (shown != tab) load(tab);
        const int n = (int)rows.size();
        if (!n) return false;
        if (down & KEY_UP) { row = (row + n - 1) % n; return true; }
        if (down & KEY_DOWN) { row = (row + 1) % n; return true; }
        if (!(down & KEY_A)) return false;
        note = change(*rows[row]) ? "Salvo" : "N\xC3\xA3o consegui mudar (arquivo ou chave n\xC3\xA3o existe)";
        load(tab);
        return true;
    }
};
