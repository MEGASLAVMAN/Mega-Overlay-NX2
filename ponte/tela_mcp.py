# Servidor MCP minimo: uma ferramenta "tela" que devolve a foto da tela do Switch
# (plugin Grok NX 2, porta 8765). O token e lido do cofre DPAPI e nunca e impresso.
import base64, ctypes, json, os, sys, time, urllib.request
from ctypes import wintypes

BASE = "http://IP-DO-SEU-SWITCH:8765"

class BLOB(ctypes.Structure):
    _fields_ = [("n", wintypes.DWORD), ("p", ctypes.POINTER(ctypes.c_char))]

def token():
    with open(os.path.join(os.environ["LOCALAPPDATA"], "MegaOverlayNX2", "ponte.dpapi")) as f:
        raw = bytes.fromhex(f.read().strip().lstrip("\ufeff"))
    buf = ctypes.create_string_buffer(raw, len(raw))
    entrada = BLOB(len(raw), ctypes.cast(buf, ctypes.POINTER(ctypes.c_char)))
    saida = BLOB()
    if not ctypes.windll.crypt32.CryptUnprotectData(ctypes.byref(entrada), None, None, None, None, 0, ctypes.byref(saida)):
        raise RuntimeError("nao consegui ler o token")
    texto = ctypes.string_at(saida.p, saida.n).decode("utf-16-le")
    ctypes.windll.kernel32.LocalFree(saida.p)
    return texto

def pedir(caminho, metodo="GET"):
    r = urllib.request.Request(BASE + caminho, method=metodo, headers={"X-NX2-Token": token()},
                               data=b"" if metodo == "POST" else None)
    with urllib.request.urlopen(r, timeout=30) as resp:
        return resp.read()

def foto():
    try:
        return pedir("/screenshot?size=720&q=70")
    except Exception:
        pedir("/reload", "POST")
        time.sleep(4)
        return pedir("/screenshot?size=720&q=70")

def avisar(texto):
    st = json.loads(pedir("/status"))
    tick = int(st["console_uptime_s"]) * 19200000 + int(time.time() * 1000) % 19200000
    corpo = json.dumps({"title": "Codex", "text": str(texto)[:150], "duration": 6000, "font_size": 22, "live": False}).encode()
    r = urllib.request.Request(BASE + "/file?path=%%2Fconfig%%2Fultrahand%%2Fnotifications%%2FCodex-%d.notify" % tick, method="POST",
                               data=corpo, headers={"X-NX2-Token": token(), "Content-Type": "application/octet-stream"})
    urllib.request.urlopen(r, timeout=30).read()

for linha in sys.stdin:
    try:
        m = json.loads(linha)
    except ValueError:
        continue
    if "id" not in m:
        continue
    metodo = m.get("method")
    if metodo == "initialize":
        r = {"protocolVersion": m.get("params", {}).get("protocolVersion", "2025-06-18"),
             "capabilities": {"tools": {}}, "serverInfo": {"name": "tela", "version": "1"}}
    elif metodo == "tools/list":
        r = {"tools": [{"name": "tela", "description": "Foto da tela do Switch agora.",
                        "inputSchema": {"type": "object", "properties": {}}}, {"name": "esperar", "description": "Espera ate 60 segundos.", "inputSchema": {"type": "object", "properties": {"segundos": {"type": "integer"}}}}, {"name": "avisar", "description": "Mostra ao jogador um aviso curto de andamento no canto da tela do Switch.", "inputSchema": {"type": "object", "properties": {"texto": {"type": "string"}}, "required": ["texto"]}}]}
    elif metodo == "tools/call" and m.get("params", {}).get("name") == "esperar":
        s = max(1, min(60, int(m["params"].get("arguments", {}).get("segundos", 30))))
        time.sleep(s)
        r = {"content": [{"type": "text", "text": "esperei %d s" % s}]}
    elif metodo == "tools/call" and m.get("params", {}).get("name") == "avisar":
        try:
            avisar(m["params"].get("arguments", {}).get("texto", ""))
            r = {"content": [{"type": "text", "text": "avisei"}]}
        except Exception as e:
            r = {"content": [{"type": "text", "text": "Falhou o aviso: " + type(e).__name__}], "isError": True}
    elif metodo == "tools/call":
        try:
            r = {"content": [{"type": "image", "mimeType": "image/jpeg",
                              "data": base64.b64encode(foto()).decode()}]}
        except Exception as e:
            r = {"content": [{"type": "text", "text": "Falhou a foto: " + type(e).__name__}], "isError": True}
    else:
        r = {}
    sys.stdout.write(json.dumps({"jsonrpc": "2.0", "id": m["id"], "result": r}) + "\n")
    sys.stdout.flush()
