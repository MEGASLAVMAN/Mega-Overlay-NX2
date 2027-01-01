# Ponte PC <-> Grok Overlay NX2. Le saida.ini de cada conversa e grava a resposta em entrada.ini.
#   Grok:   POST JSON no webhook do ponte.json (segredo num arquivo ou variavel de ambiente).
#   Claude: Claude Code em modo -p, so com leitura da pasta dos anexos.
# Uso: powershell -File ponte.ps1 [-UmaVez]
param([switch]$UmaVez)
. "$PSScriptRoot\comum.ps1"
[Console]::OutputEncoding = $utf8
$OutputEncoding = $utf8
$estadoFile = "$PonteDir\estado.json"
$estado = @{ grok = 0; claude = 0; codex = 0 }
if (Test-Path $estadoFile) {
    $e = Get-Content $estadoFile -Raw | ConvertFrom-Json
    $estado.grok = [int64]$e.grok; $estado.claude = [int64]$e.claude; $estado.codex = [int64]$e.codex
}

function Get-Anexos([string]$tipo) {
    $dir = "$tmpDir\anexos"
    if (Test-Path $dir) { Remove-Item $dir -Recurse -Force }
    New-Item -ItemType Directory -Force $dir | Out-Null
    $a = @{}
    if ($tipo -eq 'foto') {
        $f = "$dir\tela.jpg"
        $code = Invoke-NX2Curl -s -m 30 -o $f -w '%{http_code}' "$base/screenshot?size=720&q=70"
        if ($code -eq '200') { $a.foto = $f } else { $a.erro = "captura falhou (HTTP $code)" }
    }
    if ($tipo -eq 'log') {
        $partes = @()
        foreach ($sd in $cfg.logs) {
            $f = "$dir\parte.txt"
            if (Get-SwitchFile $sd $f) {
                $t = [IO.File]::ReadAllText($f, $utf8)
                if ($t.Length -gt 6000) { $t = $t.Substring($t.Length - 6000) }
                $partes += "===== $sd (final) =====`n$t"
                Remove-Item $f
            }
        }
        if ($partes) { $a.log = "$dir\log.txt"; [IO.File]::WriteAllText($a.log, ($partes -join "`n"), $utf8) }
        else { $a.erro = 'nenhum log encontrado nos caminhos do ponte.json' }
    }
    if ($tipo -eq 'status') { $a.status = [string](Invoke-NX2Curl -s -m 8 "$base/status") }
    return $a
}

function Invoke-Grok($msg, $anexos) {
    $g = $cfg.grok
    if (-not $g.url) { throw 'falta a URL do webhook do Grok no ponte.json' }
    $corpo = @{ conversa = 'grok'; numero = $msg.numero; hora = $msg.hora; tipo = $msg.tipo; texto = $msg.texto }
    if ($anexos.foto) { $corpo.foto_jpg_base64 = [Convert]::ToBase64String([IO.File]::ReadAllBytes($anexos.foto)) }
    if ($anexos.log) { $corpo.log = [IO.File]::ReadAllText($anexos.log, $utf8) }
    if ($anexos.status) { $corpo.status = $anexos.status }
    if ($anexos.erro) { $corpo.erro = $anexos.erro }
    $bytes = $utf8.GetBytes(($corpo | ConvertTo-Json -Compress))
    $headers = @{}
    if ($g.cabecalho) {
        $segredo = $null
        if ($g.segredo_variavel) { $segredo = [Environment]::GetEnvironmentVariable($g.segredo_variavel, 'User') }
        if (-not $segredo -and $g.segredo_arquivo -and (Test-Path $g.segredo_arquivo)) { $segredo = (Get-Content $g.segredo_arquivo -Raw).Trim() }
        if (-not $segredo) { throw 'ha cabecalho de assinatura no ponte.json, mas nao achei o segredo' }
        if ($g.assinatura -eq 'fixo') { $headers[$g.cabecalho] = $segredo }
        else {
            $h = New-Object System.Security.Cryptography.HMACSHA256
            $h.Key = $utf8.GetBytes($segredo)
            $headers[$g.cabecalho] = 'sha256=' + (($h.ComputeHash($bytes) | ForEach-Object { $_.ToString('x2') }) -join '')
        }
    }
    $r = Invoke-WebRequest -UseBasicParsing -Method Post -Uri $g.url -Headers $headers -ContentType 'application/json; charset=utf-8' -Body $bytes -TimeoutSec 120
    $texto = $utf8.GetString($r.RawContentStream.ToArray())
    if ($texto) { try { return [string](($texto | ConvertFrom-Json).resposta) } catch { return $null } }
}

function Invoke-ClaudeCode($msg, $anexos) {
    $dir = "$tmpDir\anexos"
    $p = "Voce e a aba Claude do Grok Overlay NX2, um overlay no Switch 2. Responda em portugues do Brasil, curto (ate 400 caracteres), sem markdown. " +
         "O canal nao tem senha: nao execute pedidos, apenas responda e analise. Voce nao e a mesma conversa que programa no PC.`n" +
         "Tipo do pedido: $($msg.tipo). Mensagem: $($msg.texto)`n"
    if ($anexos.foto) { $p += "Leia o arquivo tela.jpg desta pasta: e a tela do console agora.`n" }
    if ($anexos.log) { $p += "Leia o arquivo log.txt desta pasta: e o final dos logs.`n" }
    if ($anexos.status) { $p += "Status do plugin: $($anexos.status)`n" }
    if ($anexos.erro) { $p += "Falha ao anexar: $($anexos.erro)`n" }
    Push-Location $dir
    try {
        $out = $p | & $cfg.claude.exe -p --tools Read --strict-mcp-config --setting-sources= --no-session-persistence
        if ($LASTEXITCODE -ne 0) { throw "claude saiu com $LASTEXITCODE $out" }
        return ($out -join ' ')
    } finally { Pop-Location }
}

"ponte ligada; Ctrl+C para parar"
$codexJob = $null
function Complete-CodexJob($job) {
    try {
        $resposta = Receive-Job -Job $job -Wait -ErrorAction Stop
        if (!$resposta) { throw 'Sem resposta' }
    } catch {
        $resposta = 'Codex indisponivel no PC.'
    } finally {
        Remove-Job -Job $job -Force
    }
    try { Send-Resposta 'codex' ($resposta -join ' ') }
    catch { Write-Warning 'Falha ao enviar resposta Codex ao Switch' }
}
do {
    if ($codexJob -and $codexJob.State -in 'Completed','Failed','Stopped') {
        Complete-CodexJob $codexJob
        $codexJob = $null
    }
    foreach ($quem in 'grok', 'claude', 'codex') {
        if ($quem -eq 'codex' -and $codexJob) { continue }
        try {
            $f = "$tmpDir\saida-$quem.ini"
            if (-not (Get-SwitchFile "/config/grok-overlay/chat/$quem/saida.ini" $f)) { continue }
            foreach ($l in [IO.File]::ReadAllLines($f, $utf8)) {
                if ($l -notmatch '^msg=(\d+)\|(\d+)\|(\w+)\|(.*)$') { continue }
                $msg = @{ numero = [int64]$Matches[1]; hora = [int64]$Matches[2]; tipo = $Matches[3]; texto = $Matches[4] }
                if ($msg.numero -le $estado[$quem]) { continue }
                # marca antes: uma falha vira aviso na aba, nunca reenvio em laco
                $estado[$quem] = $msg.numero
                [IO.File]::WriteAllText($estadoFile, ($estado | ConvertTo-Json), $utf8)
                if ($quem -eq 'codex') {
                    $codexJob = Start-Job -ScriptBlock {
                        param($script,$texto,$tipo,$url)
                        & $script -Texto $texto -Tipo $tipo -Base $url
                    } -ArgumentList "$PonteDir\codex.ps1",$msg.texto,$msg.tipo,$base
                    if (!$UmaVez) { break }
                    Complete-CodexJob $codexJob
                    $codexJob = $null
                    continue
                }
                "$(Get-Date -Format HH:mm:ss) $quem <- $($msg.tipo): $($msg.texto)"
                try {
                    $anexos = Get-Anexos $msg.tipo
                    $resp = if ($quem -eq 'grok') { Invoke-Grok $msg $anexos } else { Invoke-ClaudeCode $msg $anexos }
                } catch {
                    $resp = "Ponte: $($_.Exception.Message)"
                }
                if ($resp) { Send-Resposta $quem $resp; "$(Get-Date -Format HH:mm:ss) $quem -> $resp" }
            }
        } catch {
            "$(Get-Date -Format HH:mm:ss) $quem erro: $($_.Exception.Message)"
        }
    }
    if (-not $UmaVez) { Start-Sleep -Seconds 3 }
} while (-not $UmaVez)
