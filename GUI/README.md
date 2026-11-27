# MiniSO GUI

Interface gráfica independente em C++/SDL2, inspirada no Windows 95. Sua
memória simulada é separada da RAM do kernel C; o kernel usa seu próprio BSOD
simulado no console quando uma alocação válida fica sem espaço.

## Separacao do kernel QEMU

O [kernel x86 QEMU](../DOSPROJECT/kernel/README.md) agora fornece apenas console
VGA em modo texto, teclado e serial. Esta [GUI SDL2](./main.cpp) continua sendo
um aplicativo separado no hospedeiro: ela nao desenha dentro do kernel nem
controla a instancia QEMU. O tema, as janelas e os aplicativos descritos abaixo
permanecem nesta GUI.

A organizacao de eventos SDL e desenho foi conferida com o backend oficial
[Dear ImGui para SDL2](https://github.com/ocornut/imgui/blob/master/backends/imgui_impl_sdl2.cpp).
O antigo [imgui_sdl](https://github.com/Tyyppi77/imgui_sdl) tambem foi avaliado,
mas esta arquivado e recomenda o backend oficial nas versoes recentes. Foram
usados apenas como referencias de arquitetura; a GUI mantem seu desenho SDL
proprio e nao adiciona Dear ImGui ou codigo desses projetos.

Ao iniciar, a GUI mostra uma sequência inspirada no POST de PCs de 1995:
autoteste, memória, detecção de dispositivos e carregamento do desktop. Enter,
Espaço ou um clique permitem pular a animação. Ao terminar ou pular o boot, a
GUI toca `sons/windows95_startup.wav`; o arquivo é localizado a partir da pasta
do executável. Os demais efeitos são sintetizados pela SDL2 em estéreo. Se não
houver dispositivo de áudio, a GUI continua sem som.

## Área de trabalho

Os 13 atalhos podem ser selecionados com um clique, abertos com duplo clique
ou movidos por arraste e soltos na grade. O botão direito abre um menu de
contexto para abrir atalhos, organizar os ícones, atualizar a área de trabalho,
alternar o papel de parede e consultar propriedades. As opções também podem
ser percorridas com as setas e ativadas com Enter; Esc fecha o menu.

## Aplicativos gráficos

- **Meu Computador:** abre as unidades do Windows e o disco virtual MiniSO
  (`V:`). O disco virtual persiste em `%LOCALAPPDATA%\MiniSO\VirtualDisk`,
  é compartilhado com o kernel C e não altera as unidades reais. Cada pasta
  virtual é listada em ordem alfabética por um índice B-tree reconstruído a
  partir do conteúdo persistente. O Explorador inspirado no Windows 95 oferece
  histórico, navegação para pasta acima, atualização e barra de endereço. A
  tela inicial agrupa as unidades em ícones grandes por tipo; no menu **Exibir**
  também há ícones pequenos, lista e detalhes. Duplo clique ou Enter abre o
  item selecionado; arquivos de texto
  de até 64 KB abrem no editor e WAV/MP3 e BMP/PNG/JPEG abrem no visualizador.
  Use o menu **Arquivo** ou o botão direito para criar pastas e arquivos,
  renomear e excluir itens; a exclusão pede confirmação. As mesmas operações
  funcionam no disco virtual e nas unidades reais.
  Cada aplicativo abre em uma janela sem moldura nativa, com barra e botões
  desenhados no estilo Windows 95. As janelas podem coexistir, minimizar,
  maximizar, mover e redimensionar pelas bordas.
- **Calculadora:** operações `+`, `-`, `*`, `/` e parênteses, pelo teclado ou
  pelos botões.
- **Editor de texto:** abre arquivos de texto e salva com Ctrl+S ou pelo botão
  Salvar. A opção no menu Iniciar cria `miniso-notas.txt` na pasta do projeto.
- **Visualizar memória:** exibe o mapa de 1 MiB: 20 KiB reservados para o
  sistema, 620 KiB convencionais, 128 KiB upper e 256 KiB ROM/video
  indisponíveis para alocações. Os botões permitem testar blocos de 16 KiB e
  salvar `gui-memory-dump.txt`; limpar libera somente os blocos de teste. Se
  não houver RAM para uma alocação manual, a tela azul pode ser reiniciada com
  Enter ou F1 sem encerrar os processos gráficos.
- **Gerenciador de Tarefas:** lista processos gráficos e Chocolate Doom, com
  PID, estado e RAM simulada. Selecione um processo e use **Finalizar tarefa**
  para fechá-lo e liberar sua memória.
- **Jogos:** adivinhação, cobra, Campo Minado, Pong contra o computador e
  Tetris. **Doom** abre Chocolate Doom 3.1.1 em uma janela própria usando o
  IWAD livre Freedoom e reserva 256 KiB de RAM simulada enquanto estiver
  aberto; o menu Iniciar pode trazer a janela existente para frente em vez de
  criar outra instância. O código-fonte e as licenças dos recursos acompanham
  `GUI/third_party/doom/runtime`.
- **Ajuda:** janela própria com moldura, painel e botões no estilo Windows 95.
  Abra pelo menu Iniciar ou pressione F1; Esc ou OK fecha a janela.
- **Modo MS-DOS:** inicia o `DOSPROJECT.exe` original numa janela de console
  própria, 80x25, com título MiniSO 95. Uma segunda chamada retorna à janela
  existente em vez de abrir outra; o ícone DOS na área de notificação também
  recupera o console. O MiniSO acompanha o encerramento do processo.
- **Efeito VGA:** scanlines CRT animadas sobem pela tela; alterne pelo menu
  Iniciar ou com F2. As janelas também podem ser fechadas pelo botão X ou com
  Esc.
- **Desfragmentador virtual:** organiza blocos fragmentados de um disco de teste
  próprio do MiniSO e anima a compactação. Não altera arquivos nem setores do
  disco C: real.

A calculadora, o editor, o visualizador, os jogos e as demais janelas gráficas
reservam memória na RAM simulada ao iniciar; o editor, a calculadora e a cobra
também ampliam a reserva conforme seus dados crescem. Doom mantém 256 KiB
reservados enquanto o processo está ativo e libera o bloco ao encerrar.
Fechar um processo libera seus blocos.
Cada bloco tem armazenamento de apoio no processo da GUI, e a alocação respeita
as faixas e a fragmentação do mapa. Essa RAM de 1 MiB é uma simulação do MiniSO,
não mede nem reserva a memória física do Windows. Os aplicativos gráficos
continuam independentes dos aplicativos C; para usar o alocador do kernel, abra
o atalho **MS-DOS**.

## Compilar

1. Compile o projeto C `DOSPROJECT` em Debug ou Release.
2. Instale os arquivos de desenvolvimento da SDL2 para MinGW.
3. Abra `MiniSO-GUI.cbp` no Code::Blocks e configure os caminhos de include e
   library da SDL2, ou compile pelo VS Code com a tarefa **Build MiniSO GUI
   (Debug, SDL2)**.
4. Execute `GUI/bin/Debug-GUI/MiniSO-GUI.exe`.

A tarefa do VS Code usa SDL2 2.32.10 instalada em
`%LOCALAPPDATA%\MiniSO-SDL2\SDL2-2.32.10\x86_64-w64-mingw32` e copia
`SDL2.dll` e `libwinpthread-1.dll` ao lado do executável. A saída Debug fica em
`GUI/bin/Debug-GUI` para que seja possível compilar uma nova versão mesmo se o
executável antigo estiver aberto. O build também liga as bibliotecas nativas
do Windows para WIC (imagens) e MCI (áudio), e copia o runtime Doom para a
subpasta `Doom`. O pacote do instalador inclui esse runtime. Se a SDL2 estiver
em outro local, ajuste os caminhos em `.vscode/tasks.json`.

### Linux

A GUI tambem pode ser compilada no Linux sem Win32. Instale CMake, um
compilador C/C++ e as bibliotecas SDL2, SDL2_image e SDL2_mixer; no Debian ou
Ubuntu:

```sh
sudo apt install build-essential cmake pkg-config libsdl2-dev \
  libsdl2-image-dev libsdl2-mixer-dev
cmake -S GUI -B build/gui
cmake --build build/gui
./build/gui/MiniSO-GUI
```

O Explorador usa o sistema de arquivos POSIX do host, e o disco virtual
continua separado dos arquivos reais. Imagens sao decodificadas com
SDL_image; WAV/MP3 usam SDL_mixer. Se nao houver saida de audio, a GUI continua
funcionando sem reproducao de audio. O instalador e o runtime Doom empacotado
no repositorio ainda sao especificos do Windows. Para Doom no Linux, instale
Chocolate Doom e Freedoom (`sudo apt install chocolate-doom freedoom`) ou
aponte `MINISO_DOOM_DIR` para uma pasta com `chocolate-doom` e
`freedoom1.wad`. O kernel x86 inicializavel no QEMU e compilado separadamente
em `DOSPROJECT/kernel`.
