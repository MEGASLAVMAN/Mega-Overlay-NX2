# Rotas fixas. Nenhum caminho recebido e usado no sistema de arquivos do PC.
function Get-CodexSDPath([string]$Valor) {
    $path = '/' + ($Valor.Trim().Trim('/') -replace ' +','/')
    if ($path -ne '/' -and ($path -notmatch '^(/[a-zA-Z0-9_.-]+)+$' -or $path -match '\.(/|$)')) {
        throw 'Caminho invalido'
    }
    return $path
}

function Invoke-SwitchCodex([string]$Tipo, [string]$Texto, [string]$Base) {
    Add-Type -AssemblyName System.Net.Http
    $handler = New-Object Net.Http.HttpClientHandler
    $handler.AllowAutoRedirect = $false
    $handler.UseProxy = $false
    $client = New-Object Net.Http.HttpClient($handler)
    $client.Timeout = [TimeSpan]::FromSeconds(20)
    $client.MaxResponseContentBufferSize = 4194304
    try {
        $token = Get-NX2Token
        if ($token) { $client.DefaultRequestHeaders.Add('X-NX2-Token',$token) }
        $rota = switch ($Tipo) {
            'status' { '/status' }
            'foto' { '/screenshot?size=720&q=70' }
            'log' { '/logs?tail=6000' }
            'texto' { '' }
            'outro' { '' }
            default { return @{resultado='Tipo nao suportado.'} }
        }
        $statusUrl = $null
        $to = $null
        $post = $false
        $corpo = ''
        if ($Tipo -eq 'texto' -and $Texto -match '^sd(?: |$)') {
            if ($Texto -notmatch '^sd (listar|ler|gravar|mover|apagar)(?: (.+))?$') {
                return @{resultado='sd listar [pasta], sd ler arquivo, sd gravar arquivo.txt,texto, sd mover origem,destino ou sd apagar arquivo. Espaco separa pastas.'}
            }
            $op = $Matches[1]
            $partes = $Matches[2] -split ',',2
            $path = Get-CodexSDPath $partes[0]
            if ($path -match '^/config/grok-nx2(/|$)') { return @{resultado='Pasta protegida pela ponte.'} }
            if ($path -eq '/config/grok-overlay/apps/linkpc/status.ini') { return @{resultado='Use ftp status para consultar sem expor a senha.'} }
            $p = [uri]::EscapeDataString($path)
            $post = $op -in 'gravar','mover','apagar'
            if ($op -ne 'listar' -and $path -eq '/') { throw 'Falta caminho' }
            if ($op -notin 'gravar','mover' -and $partes.Count -gt 1) { throw 'Separador' }
            $acao = "SD do Switch - $op $path"
            switch ($op) {
                'listar' { $rota = "/files?path=$p" }
                'ler' { $rota = "/file?path=$p&tail=6000" }
                'gravar' {
                    $corpo = $partes[1]
                    if (!$corpo) { throw 'Somente texto' }
                    $rota = "/file?path=$p"
                    $acao += " (SUBSTITUI o arquivo inteiro pelo texto depois da virgula)"
                }
                'apagar' { $rota = "/delete?path=$p"; $acao += ' (SEM LIXEIRA)' }
                'mover' {
                    $to = Get-CodexSDPath $partes[1]
                    if ($to -eq '/') { throw 'Falta destino' }
                    $rota = "/rename?path=$p&to=" + [uri]::EscapeDataString($to)
                    $acao += " para $to"
                }
            }
            if ($post) {
                foreach ($dest in @($path,$to)) {
                    if ($dest -match '^/config/(grok-nx2|grok-overlay/chat|grok-overlay/apps/linkpc|ultrahand/notifications)(/|$)|^/config(/grok-overlay(/apps)?|/ultrahand)?$') {
                        return @{resultado='Pasta protegida pela ponte.'}
                    }
                }
            }
        }
        $comando = $Texto.Trim() -replace '[.!?]+$',''
        if ($comando -match '^(des)?liga[r]? (?:o )?ftp$') {
            $comando = if ($Matches[1]) { 'ftp desligar' } else { 'ftp ligar' }
        }
        if ($Tipo -eq 'texto' -and $comando -match '^ftp( ligar| desligar| status)?$') {
            $ftp = $Matches[1]
            $rota = '/file?path=/config/grok-overlay/apps/linkpc/'
            $statusUrl = $Base + $rota + 'status.ini'
            if ($ftp -in ' ligar',' desligar') {
                $post = $true
                $rota += 'comandos.ini'
                $valor = [int]($ftp -eq ' ligar')
            } else {
                $rota += 'status.ini'
            }
        }
        if ($Tipo -eq 'outro') { return @{resultado="Aviso recebido. $Texto"} }
        if (!$rota) { return @{} }
        if ($statusUrl) {
            $st = $client.GetStringAsync($statusUrl).GetAwaiter().GetResult()
            if ($st -notmatch '(?m)^batimento=(\d+)\r?$') { return @{resultado='Abra o LinkPC no Switch.'} }
            $inicio = [long]$Matches[1]
            # Use o relogio do console e confirme que o LinkPC continua ativo.
            $beat = $inicio
            for ($i=0; $i -lt 5 -and $beat -le $inicio; $i++) {
                Start-Sleep -Seconds 1
                $st = $client.GetStringAsync($statusUrl).GetAwaiter().GetResult()
                if ($st -match '(?m)^batimento=(\d+)\r?$') { $beat = [long]$Matches[1] }
            }
            if ($beat -le $inicio) { return @{resultado='Abra o LinkPC no Switch.'} }
            if (!$post) {
                if ($st -match '(?m)^ftp=([01])\r?$') { return @{resultado="LinkPC FTP: $($Matches[1]) (1 ligado, 0 desligado)"} }
                return @{resultado='LinkPC: FTP sem status.'}
            }
            $corpo = "numero=$beat" + [char]10 + "ftp=$valor" + [char]10
        }
        if ($post) {
            $content = New-Object Net.Http.ByteArrayContent(,([Text.Encoding]::UTF8.GetBytes($corpo)))
            $r = $client.PostAsync($Base + $rota, $content).GetAwaiter().GetResult()
            if (!$r.IsSuccessStatusCode) { throw 'POST' }
            if ($statusUrl) {
                Start-Sleep -Seconds 2
                $st = $client.GetStringAsync($statusUrl).GetAwaiter().GetResult()
                if ($st -match "(?m)^ftp=$valor\r?$") {
                    $estado = if ($valor) { 'ligado' } else { 'desligado' }
                    return @{resultado="FTP $estado no LinkPC."}
                }
                return @{resultado='Pedido enviado. Confira com ftp status.'}
            }
            return @{resultado="Switch confirmou: $acao"}
        }
        $r = $client.GetAsync($Base + $rota).GetAwaiter().GetResult()
        if ($Tipo -eq 'foto' -and [int]$r.StatusCode -eq 500) {
            $modulo = $client.GetStringAsync($Base + '/module').GetAwaiter().GetResult() | ConvertFrom-Json
            if ($modulo.ok -and $modulo.loaded -eq $false) {
                $reload = $client.GetStringAsync($Base + '/reload').GetAwaiter().GetResult() | ConvertFrom-Json
                if ($reload.loaded) {
                    $r.Dispose()
                    $r = $client.GetAsync($Base + $rota).GetAwaiter().GetResult()
                }
            }
        }
        if (!$r.IsSuccessStatusCode) { throw 'GET' }
        $bytes = $r.Content.ReadAsByteArrayAsync().GetAwaiter().GetResult()
        if ($Tipo -eq 'foto') {
            if ($bytes[0] -ne 255 -or $bytes[1] -ne 216) { throw 'JPEG' }
            return @{foto=$bytes}
        }
        $dados = [Text.Encoding]::UTF8.GetString($bytes)
        $dados = $dados -replace '(?im)^codigo=.*$', 'codigo=[oculto]'
        if ($dados.Length -gt 6000) { $dados = $dados.Substring(0,6000) }
        if ($Tipo -eq 'status') {
            $dados += ' Nota do plugin: stream_fps volta a zero quando o espectador desconecta. Zero sozinho nao indica falha nem mede o FPS do jogo.'
        }
        return @{dados=$dados}
    } finally { $client.Dispose() }
}
