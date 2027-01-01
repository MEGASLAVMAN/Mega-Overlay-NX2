# Mega Overlay NX2

## Baixar e instalar

[**MegaOverlayNX2-0.1.0.zip**](download/MegaOverlayNX2-0.1.0.zip)

1. Você precisa de um Switch 2 com kaiHEN 1.0.0 e do [Ultrahand 2.7.0](https://github.com/ppkantorski/Ultrahand-Overlay) (com o nx-ovlloader).
2. Extraia o zip na raiz do cartão. O arquivo fica em `/switch/.overlays/mega-overlay.ovl`.
3. Abra o menu do Ultrahand e escolha **Mega Overlay NX2**.

Para o **C** abrir direto o Mega Overlay: guarde uma cópia do seu `ovlmenu.ovl` e coloque uma cópia do `mega-overlay.ovl` com o nome `ovlmenu.ovl`.

**Download (English):** extract the zip to the SD card root, then open Mega Overlay NX2 from the Ultrahand menu. Needs kaiHEN 1.0.0 and Ultrahand 2.7.0.

## Português

Overlay para o Switch 2 com kaiHEN: segure o **C** e um painel aparece à esquerda, por cima do jogo ou do menu. Feito com [libultrahand](https://github.com/ppkantorski/libultrahand).

**O que tem**
- Início: FPS, RAM, aplicativo aberto, versão e kaiHEN.
- Abas de conversa com IAs no PC (Grok, Claude e Codex).
- Aba Codex com **Criar cheats do jogo aberto** (só modos offline, com [TalNX2](https://github.com/Talixme/TalNX2); cria e salva, não ativa).
- Abas dos apps, Plugins e Settings.

**Limites**
- FPS e RAM não aparecem em todos os programas.
- Precisa do plugin [Grok NX 2](https://github.com/MEGASLAVMAN/Grok-NX-2) (porta 8765) [1.0.1](https://github.com/MEGASLAVMAN/Grok-NX-2/releases/tag/v1.0.1) ou mais novo.
- As abas de conversa só funcionam com a ponte do PC ligada e as suas próprias contas.
- Use por sua conta e risco. Nunca use cheats em partidas online.

**Pastas**
- `overlay/` o overlay (inclui a libultrahand com mudanças para o Switch 2)
- `reload/` plugin que recarrega a captura de tela no boot
- `ponte/` scripts do PC (Windows). Copie `ponte.exemplo.json` para `ponte.json` e troque `IP-DO-SEU-SWITCH` também em `codex-cheats.ps1` e `tela_mcp.py`. Os caminhos usados no meu PC precisam ser ajustados.
- `patches/` mudanças no ounce-hbloader para mostrar o nome do NRO

**Compilar** (devkitPro e SDK do kaiHEN 1.0.0): `cd overlay && make SWITCH2=1`. Ajuste no `Makefile` o caminho do `kaihen-sdk`.

## English

A Switch 2 (kaiHEN) overlay: hold **C** and a side panel opens over the game or the menu. Built on libultrahand.

- Home: FPS, RAM, running app, version and kaiHEN.
- Chat tabs with AIs on your PC (Grok, Claude, Codex).
- Codex tab can create cheats for the open game (offline modes only, through TalNX2; it saves them and never turns them on).
- App, Plugins and Settings tabs.

It needs the Grok NX 2 plugin (port 8765) adapted to kaiHEN 1.0.0, and the PC bridge for the chat tabs. The interface and scripts are in Portuguese. Use at your own risk and never use cheats in online matches.

## Licença / License

GPL-2.0. libultrahand © ppkantorski (GPL-2.0, ver `overlay/lib/libultrahand`). Autor / Author: MEGASLAVMAN.