# Codex no Mega Overlay NX2

A aba Codex processa os pedidos automaticamente, sem confirmação no PC. Fotos e logs seguem ao modelo ao usar os atalhos. Comandos explícitos do cartão podem substituir ou apagar arquivos imediatamente. Restrinja a rede e use o token do plugin.

Cada conversa usa uma execução nova do Codex CLI com a conta do PC. O texto e o anexo solicitado seguem para o modelo e consomem cota. As respostas ficam no cartão, com até 20 mensagens. A sessão não herda o histórico do aplicativo. Ações do SD e FTP são comandos explícitos da ponte. O modelo não recebe um terminal do PC.

- Escreva uma pergunta ou use os atalhos de foto, status e log. "screen o que aparece" ou "print" envia uma captura pontual de 720p. Não há vídeo contínuo.
- Com LinkPC aberto, use "ftp status", "ftp ligar" ou "ftp desligar". Ligar o FTP disponibiliza o serviço na rede. A ponte não transfere arquivos via FTP.
- "sd listar" ou "sd listar switch" consulta uma pasta. "sd ler switch teste.txt" consulta o fim do arquivo. Leituras enviam até 6000 caracteres ao modelo. Evite arquivos sensíveis.
- "sd gravar switch teste.txt,ola" cria ou substitui todo o arquivo por texto UTF-8. "sd mover switch teste.txt,switch novo.txt" renomeia. "sd apagar switch novo.txt" apaga sem lixeira. Não use gravação textual para binários. Espaço separa pastas. Os caminhos aceitam letras ASCII, números, ponto, hífen e sublinhado. A ponte protege as pastas de chat e notificações.
- Execute python teste-codex.py para simular o plugin, as aprovações e o modelo localmente sem usar a conta nem o cartão.

## Pareamento da versão com token

O loader em plugin-token-nx2 exige X-NX2-Token na rede, inclusive para /status. A lista ips.txt continua independente. Os clientes antigos sem esse cabeçalho perdem acesso pela rede. O HTTP local não cifra o tráfego. Use apenas rede confiável e proteja também o acesso FTP ao cartão.

Com o cartão montado, depois de instalar esse loader em kaihen/plugins/grok-loader.nso, execute parear.ps1 -RaizSD com a raiz do cartão. O script verifica o hash e cria uma chave aleatória de 32 bytes no cartão e uma cópia protegida por DPAPI no PC. Não substitui chaves existentes. A ponte lê a chave a cada pedido, sem digitá-la na aba. Sem pareamento o cliente mantém compatibilidade com o plugin antigo.

O LinkPC também aceita "Liga o FTP" e "Desliga o FTP" pela aba Codex, sem confirmação no PC.
