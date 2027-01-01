// Aba Settings: aparencia do painel e o que aparece no Inicio. Salva em ajustes.ini.
#pragma once

const char* const SET_KEY[9] = {"fundo", "animacao", "fps", "ram", "aberto", "gamenative", "kaihen", "avisos", ""};
const char* const FUNDO_NOME[4] = {"Claro", "M\xC3\xA9" "dio", "Escuro", "S\xC3\xB3lido"};
const u8 FUNDO_ALFA[4] = {10, 12, 14, 15};
int g_cfg[8] = {2, 1, 1, 1, 1, 1, 1, 1};   // fundo (0 a 3), depois liga/desliga

void cfgLoad() {
    if (FILE* f = fopen(CFG "/ajustes.ini", "r")) {
        char line[64];
        while (fgets(line, sizeof(line), f)) {
            char key[24];
            int val;
            if (sscanf(line, "%23[^=]=%d", key, &val) != 2) continue;
            for (int i = 0; i < 8; i++)
                if (!strcmp(key, SET_KEY[i])) g_cfg[i] = i == 0 ? std::clamp(val, 0, 3) : val != 0;
        }
        fclose(f);
    }
}

void cfgSave() {
    mkdir(CFG, 0777);
    if (FILE* f = fopen(CFG "/ajustes.ini", "w")) {
        for (int i = 0; i < 8; i++) fprintf(f, "%s=%d\n", SET_KEY[i], g_cfg[i]);
        fclose(f);
    }
}

Color panelBg() {
    static bool lido = false;
    if (!lido) { lido = true; cfgLoad(); }
    return Color(1, 1, 1, FUNDO_ALFA[g_cfg[0]]);
}

void limparAvisos();   // em home.hpp

class SettingsView {
    int row = 0;   // 0 a 7 = g_cfg, 8 limpar avisos, 9 padrao

    static int rowY(int i) { return i < 2 ? 176 + i * 38 : i < 8 ? 290 + (i - 2) * 38 : 562 + (i - 8) * 38; }

public:
    void reset() { row = 0; }

    void draw(tsl::gfx::Renderer* r, int x) {
        const char* const nome[10] = {"Fundo do painel", "Anima\xC3\xA7\xC3\xA3o ao abrir", "FPS", "RAM",
                                      "Aplicativo aberto", "Vers\xC3\xA3o do aplicativo", "Vers\xC3\xA3o do kaiHEN",
                                      "Avisos", "Limpar avisos", "Voltar ao padr\xC3\xA3o"};
        auto titulo = [&](const char* s, int y) {
            r->drawString(s, false, x + 32, y, 14, GRAY, 384);
            r->drawRect(x + 32, y + 8, 384, 1, LINE);
        };
        titulo("PAINEL", 140);
        titulo("MOSTRAR NO IN\xC3\x8D" "CIO", 254);
        titulo("OUTROS", 526);
        for (int i = 0; i < 10; i++) {
            const int y = rowY(i);
            if (i == row) {
                r->drawRoundedRect(x + 24, y - 18, 400, 35, 8, ORANGE);
                r->drawRoundedRect(x + 25, y - 17, 398, 33, 7, SEL);
            }
            r->drawString(nome[i], false, x + 40, y + 5, 16, WHITE, 270);
            if (i == 0) {
                r->drawString(FUNDO_NOME[g_cfg[0]], false, x + 340, y + 5, 16, ORANGE, 70);
            } else if (i < 8) {
                const bool on = g_cfg[i] != 0;
                r->drawRoundedRect(x + 361, y - 10, 44, 20, 10, on ? ORANGE : LINE);
                r->drawCircle(x + 361 + (on ? 33 : 11), y, 8, true, WHITE);
            } else {
                r->drawString("\xE2\x80\xBA", false, x + 389, y + 7, 19, i == row ? ORANGE : GRAY);
            }
        }
    }

    bool input(u64 down, std::string& note) {
        if (down & KEY_UP) { row = (row + 9) % 10; return true; }
        if (down & KEY_DOWN) { row = (row + 1) % 10; return true; }
        if (row == 0 && (down & (KEY_A | KEY_RIGHT | KEY_LEFT))) {
            g_cfg[0] = (g_cfg[0] + ((down & KEY_LEFT) ? 3 : 1)) % 4;
            cfgSave();
            return true;
        }
        if (!(down & KEY_A)) return false;
        if (row < 8) {
            g_cfg[row] = !g_cfg[row];
            cfgSave();
        } else if (row == 8) {
            limparAvisos();
            note = "Avisos apagados";
        } else {
            const int padrao[8] = {2, 1, 1, 1, 1, 1, 1, 1};
            std::copy(padrao, padrao + 8, g_cfg);
            cfgSave();
            note = "Ajustes no padr\xC3\xA3o";
        }
        return true;
    }
};
