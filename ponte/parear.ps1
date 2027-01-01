# Rodar somente com o cartao montado e a versao com token instalada.
param([Parameter(Mandatory)][string]$RaizSD)
$ErrorActionPreference = 'Stop'
$dir = Join-Path $env:LOCALAPPDATA 'MegaOverlayNX2'
$file = Join-Path $dir 'ponte.dpapi'
$sd = Join-Path $RaizSD 'config\grok-nx2'
$dest = Join-Path $sd 'nx2.token'
$plugin = Join-Path $RaizSD 'kaihen\plugins\grok-loader.nso'
$build = Join-Path $PSScriptRoot '..\plugin-token-nx2\grok-loader.nso'
if ((Get-FileHash -LiteralPath $plugin).Hash -ne (Get-FileHash -LiteralPath $build).Hash) {
    throw 'Instale o loader com token antes do pareamento.'
}
if ((Test-Path $file) -or (Test-Path $dest)) { throw 'Pareamento existente. Nada alterado.' }
New-Item -ItemType Directory -Force $dir,$sd | Out-Null
$bytes = New-Object byte[] 32
$rng = [Security.Cryptography.RandomNumberGenerator]::Create()
try { $rng.GetBytes($bytes) } finally { $rng.Dispose() }
$key = [BitConverter]::ToString($bytes).Replace('-','').ToLowerInvariant()
$sealed = ConvertFrom-SecureString (ConvertTo-SecureString $key -AsPlainText -Force)
function Write-NewKey($Path,$Value) {
    $stream = [IO.File]::Open($Path,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write)
    try {
        $data = [Text.Encoding]::ASCII.GetBytes($Value)
        $stream.Write($data,0,$data.Length)
    } finally { $stream.Dispose() }
}
Write-NewKey $dest $key
Write-NewKey $file $sealed
'Pareamento salvo. Nao compartilhe o arquivo nx2.token.'
