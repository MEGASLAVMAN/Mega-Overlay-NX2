# Manda um aviso ou resposta para o overlay: powershell -File responder.ps1 claude "copiei, hash ok"
param([Parameter(Mandatory)][ValidateSet('grok', 'claude', 'codex')][string]$Quem, [Parameter(Mandatory)][string]$Texto)
. "$PSScriptRoot\comum.ps1"
Send-Resposta $Quem $Texto
"enviado"
