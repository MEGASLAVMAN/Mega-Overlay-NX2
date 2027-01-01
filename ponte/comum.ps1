# Funcoes usadas pela ponte e pelo responder. Fala com o plugin Grok NX 2 (porta 8765).
$ErrorActionPreference = 'Stop'
$PonteDir = $PSScriptRoot
. "$PonteDir\auth.ps1"
$cfg = Get-Content "$PonteDir\ponte.json" -Raw -Encoding UTF8 | ConvertFrom-Json
$base = $cfg.switch
$utf8 = New-Object System.Text.UTF8Encoding($false)
$tmpDir = "$PonteDir\tmp"
New-Item -ItemType Directory -Force $tmpDir | Out-Null

function Get-SwitchFile([string]$sd, [string]$dest, [int]$max = 8388608) {
    if (Test-Path $dest) { Remove-Item $dest -Force }
    $u = "$base/file?path=" + [uri]::EscapeDataString($sd)
    $code = Invoke-NX2Curl -s -m 60 --max-filesize $max -o $dest -w '%{http_code}' $u
    if ($code -notin '200','404') { throw "Switch HTTP $code" }
    return ($code -eq '200')
}
function Set-SwitchText([string]$sd, [string]$text) {
    $local = "$tmpDir\envio.bin"
    [IO.File]::WriteAllText($local, $text, $utf8)
    $u = "$base/file?path=" + [uri]::EscapeDataString($sd)
    $code = Invoke-NX2Curl -s -m 30 -o NUL -w '%{http_code}' -X POST -H 'Content-Type: application/octet-stream' -H 'Expect:' --data-binary "@$local" $u
    if ($code -ne '200') { throw "nao gravei $sd (HTTP $code)" }
}
# grava a resposta na aba e o aviso no canto
function Send-Resposta([string]$quem, [string]$texto) {
    $texto = ($texto -replace '[\r\n|]+', ' ').Trim()
    if (-not $texto) { return }
    if ($texto.Length -gt 600) { $texto = $texto.Substring(0, 600) + '...' }
    $sd = "/config/grok-overlay/chat/$quem/entrada.ini"
    $linhas = @()
    $atual = "$tmpDir\entrada.ini"
    if (Get-SwitchFile $sd $atual) { $linhas = @([IO.File]::ReadAllLines($atual, $utf8) | Where-Object { $_ }) }
    $agora = [DateTimeOffset]::UtcNow.ToUnixTimeSeconds()
    $numero = $agora * 100
    if ($linhas.Count -and $linhas[-1] -match '^msg=(\d+)\|') {
        $numero = [Math]::Max($numero, [long]$Matches[1] + 1)
    }
    $linhas += "msg=$numero|$agora|$texto"
    Set-SwitchText $sd ((@($linhas | Select-Object -Last 20) -join "`n") + "`n")
    $st = Invoke-NX2Curl -s -m 8 "$base/status" | ConvertFrom-Json
    $tick = [int64]$st.console_uptime_s * 19200000
    $nome = @{ grok = 'Grok'; claude = 'Claude'; codex = 'Codex' }[$quem]
    $curto = if ($texto.Length -gt 160) { $texto.Substring(0, 160) + '...' } else { $texto }
    $json = @{ title = $nome; text = $curto; duration = 6000; font_size = 22; live = $false } | ConvertTo-Json -Compress
    Set-SwitchText "/config/ultrahand/notifications/$nome-$tick.notify" $json
}
