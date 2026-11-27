# Instalador do MiniSO 95

O instalador instala o MiniSO para o usuario atual, sem pedir privilegios de
administrador. O destino e `%LOCALAPPDATA%\MiniSO`; os arquivos do programa
ficam em `Program` e o disco virtual continua separado em `VirtualDisk`.

## Gerar o pacote

No VS Code, execute a tarefa **Build MiniSO Installer Package**. Ela compila a
GUI e o instalador, e monta o pacote em `Instalador/bin/Release`, incluindo o
kernel e os arquivos de runtime necessarios.
O pacote tambem inclui Chocolate Doom, o IWAD livre Freedoom e os avisos de
licenca/fonte correspondentes.

Distribua a pasta `Instalador/bin/Release` inteira: `MiniSO-Installer.exe` e a
pasta `payload` precisam permanecer lado a lado. Abra o instalador e escolha
**Instalar**. Ele valida os arquivos, copia o sistema, configura o kernel para
iniciar no modo Windows e cria um marcador de instalacao somente depois da
copia. A GUI recusa iniciar fora da instalacao validada ou se algum arquivo
essencial estiver ausente. A janela segue o estilo classico do Windows 95, com
painel lateral azul e etapas de boas-vindas, instalacao e conclusao.

Opcoes para verificacao automatizada:

- `MiniSO-Installer.exe /CHECK` valida se o pacote ao lado do instalador esta
  completo, sem instalar.
- `MiniSO-Installer.exe /SILENT /NO-LAUNCH /NO-SHORTCUT` instala sem abrir a
  GUI nem criar o atalho.
