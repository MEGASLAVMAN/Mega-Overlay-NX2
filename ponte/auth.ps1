# Token local protegido pelo Windows. Nunca passar o valor na linha de comando.
function Get-NX2Token {
    $path = Join-Path $env:LOCALAPPDATA 'MegaOverlayNX2\ponte.dpapi'
    if (![IO.File]::Exists($path)) { return }
    if ($PSVersionTable.PSEdition -eq 'Desktop' -and !(Get-Module Microsoft.PowerShell.Security)) {
        Import-Module "$PSHOME\Modules\Microsoft.PowerShell.Security\Microsoft.PowerShell.Security.psd1" -ErrorAction Stop
    }
    $secure = ConvertTo-SecureString ([IO.File]::ReadAllText($path))
    $cred = [PSCredential]::new('NX2',$secure)
    $value = $cred.GetNetworkCredential().Password
    if ($value -cnotmatch '\A[0-9a-f]{64}\z') { throw 'Token local invalido' }
    return $value
}

function Invoke-NX2Curl {
    $token = Get-NX2Token
    $curl = "$env:SystemRoot\System32\curl.exe"
    if ($token) {
        "X-NX2-Token: $token" | & $curl -q --noproxy '*' -H '@-' @args
    } else {
        & $curl -q --noproxy '*' @args
    }
    if ($LASTEXITCODE -ne 0) { throw 'Switch indisponivel' }
}
