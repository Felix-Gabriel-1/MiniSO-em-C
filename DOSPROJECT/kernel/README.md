# MiniSO kernel para QEMU

Este alvo adiciona um kernel x86 de 32 bits, freestanding, carregado pelo GRUB
via Multiboot 1. Ele nao usa Win32, a biblioteca C do hospedeiro nem o programa
de console existente. A interface grafica freestanding esta isolada em
`miniso_gui.c`, usando os recursos de framebuffer e entrada de `gui_platform.c`;
a aplicacao SDL2 em [GUI/main.cpp](../../GUI/main.cpp) continua sendo a versao
do hospedeiro e nao e ligada ao kernel. O kernel instala sua propria GDT flat i386, ativa
paginacao i386 com mapa identidade de 256 MiB e pagina nula protegida, instala
IDT e temporizador. Excecoes da CPU mostram o vetor, codigo de erro e endereco da
instrucao; falhas de pagina tambem mostram CR2, e o kernel para em seguranca.
A interface grafica usa framebuffer Multiboot, teclado e mouse PS/2 e visual
inspirado no Windows 95; quando o bootloader nao fornece o modo grafico
solicitado, o kernel permanece no console VGA/serial COM1 (38400 baud, 8N1),
acessivel pelo QEMU com `-serial stdio`. `physmem` informa e testa o alocador de
paginas fisicas baseado no
mapa Multiboot (com fallback para `mem_upper`); as paginas retornadas sao
limpas, acessadas por identidade e limitadas aos primeiros 256 MiB. Tambem
oferece memoria simulada de 1 MiB com alocacao/compactacao e cache hash,
calculadora inteira com precedencia, parenteses e verificacao de overflow
(com caminho i386 em assembly para operacoes simples em `calcasm`),
jogos de adivinhacao, cobra, Campo Minado, Pong contra o computador e Tetris, e
armazenamento persistente MiniSOFS por ATA PIO. Campo Minado usa `r linha coluna`
para revelar, `f linha coluna` para marcar e `q` para sair; Pong usa `w`/`s`;
Tetris usa `a`/`d` para mover, `w` para girar, `s` para descer e `q` para sair.
Os jogos tambem estao no menu textual (`menu`) e podem ser iniciados pelo shell
com `minas`, `pong` ou `tetris`. `defrag` abre uma simulacao de 64 blocos que
nao altera o disco MiniSOFS. O comando `hora` le a data e hora do RTC CMOS. O PIT
gera 100 interrupcoes por segundo; `uptime` e `sleep <segundos>` usam esses
ticks. `sched [trocas]` demonstra a alternancia
cooperativa; `sched start` inicia duas tarefas preemptivas e `sched stop` as
para. O escalonador alterna o shell e as tarefas em fatias de 100 ms, usando
paginas fisicas para as stacks quando disponiveis. `paging` mostra o estado da
paginacao. `rv16cm` executa no kernel o simulador C com a imagem
`DOSPROJECT/src/program.mif` embutida na ISO, ou com um arquivo MIF de ate
64 KiB no diretorio atual do MiniSOFS (`rv16cm arquivo.mif`), limitando a
execucao a 20 buscas.

## Compilar e executar

Em Debian/Ubuntu WSL, instale as ferramentas de compilacao e criacao da ISO:

```sh
sudo apt update
sudo apt install clang lld make grub-pc-bin grub-common xorriso
```

Para executar QEMU dentro do Linux/WSL, instale tambem `qemu-system-x86`.
Na raiz do repositorio, gere a ISO e o disco virtual:

```sh
make -C DOSPROJECT/kernel iso
make -C DOSPROJECT/kernel disk
make -C DOSPROJECT/kernel run
```

`make run` anexa um disco ATA de 4 MiB em
`DOSPROJECT/kernel/build/miniso.disk`. No primeiro boot, um disco zerado recebe
o formato MiniSOFS; um disco que nao esteja vazio e nao tenha o formato MiniSOFS
nao e formatado automaticamente. O sistema de arquivos suporta 64 entradas,
diretorios aninhados e arquivos contiguos no disco. `vcopy` copia arquivos
inteiros; `vwrite` grava texto em uma linha; `editor <arquivo>` permite editar
ate 4 KiB e salvar com `salvar`. Os comandos de arquivo operam no diretorio
atual; `vcd ..` retorna ao pai. O explorador do menu textual tambem oferece
expressoes inteiras com parenteses e precedencia; `calcasm` mantem operacoes
i386 simples. A cobra avanca em tempo real: `w/a/s/d` mudam a direcao e `q`
sai.

Na interface grafica, o Explorador usa clique duplo para abrir pastas e
arquivos; `F2` renomeia e `Delete` exclui. O Editor grava com `Ctrl+S`, e a
Calculadora aceita botoes ou teclado. Campo Minado usa clique esquerdo para
revelar, clique direito para marcar e `R` para reiniciar. Cobra aceita WASD ou
setas; Pong usa `W`/`S` e termina em cinco pontos; Tetris usa as setas (cima
gira) e `R` reinicia; o jogo de adivinhacao aceita numeros e `Enter`. O
Desfragmentador da GUI reorganiza apenas uma simulacao visual de blocos, sem
alterar o disco. O menu de contexto da area de trabalho tambem reorganiza os
icones. O menu Iniciar segue a hierarquia classica do Windows 95
(Programas com Acessorios e Jogos, Documentos, Configuracoes e Localizar), e
Meu Computador mostra unidades, Painel de Controle e pastas; a unidade C:
abre os arquivos MiniSOFS.

A area de trabalho inclui atalhos para Meu Computador, Documentos, Lixeira,
Prompt MS-DOS, Calculadora, Editor, Jogos e Programas ELF. Clique uma vez para
selecionar e duas vezes para abrir. A barra de tarefas tem atalhos rapidos para
Meu Computador, Calculadora e Prompt MS-DOS, alem de botoes para restaurar ou
minimizar as janelas abertas.

Na inicializacao, um POST visual conta a RAM detectada pelo Multiboot e toca
um beep curto; ao terminar, toca o som de inicializacao do MiniSO. O Gerenciador
de Tarefas mostra a memoria fisica alocada a cada aplicativo ELF, incluindo as
paginas do executavel, a pilha e as estruturas de paginacao. O painel de
memoria distingue a RAM detectada da memoria que o alocador pode gerenciar.

O Prompt MS-DOS aceita `HELP`, `VER`, `DIR`, `APPS`, `MEM`, `TIME`, `CLS`,
`RUN nome.elf` e `EXIT`. `RUN` inicia um aplicativo ELF ja instalado em
`/PROGRAMS`; use `APPS` para ver os nomes disponiveis.

A ISO fica em `DOSPROJECT/kernel/build/miniso.iso`. Para compilar somente o ELF
do kernel, use `make -C DOSPROJECT/kernel kernel`.

## Aplicativos ELF32 de terceiros

O kernel oferece um formato de aplicativo nativo **ELF32/i386**, executado em
ring 3, com ate dois processos simultaneos e uma janela independente por
aplicativo. Isso nao executa `.exe` do Windows. O SDK minimo fica em
`DOSPROJECT/kernel/sdk/miniso.h`; ele fornece `miniso_puts`, `miniso_write`,
`miniso_clear`, `miniso_poll_event`, `miniso_ticks` e `miniso_exit`.
Aplicativos recebem eventos de teclado e cliques do mouse quando sua janela
esta em foco. O exemplo em `DOSPROJECT/kernel/apps/hello` demonstra a API.

No Debian/Ubuntu WSL, instale tambem Python 3 e compile o exemplo:

```sh
sudo apt install python3
make -C DOSPROJECT/kernel/apps/hello
```

A calculadora e o jogo de adivinhacao estao sendo migrados para processos ELF
separados:

```sh
make -C DOSPROJECT/kernel/apps/calculator
make -C DOSPROJECT/kernel/apps/guess
```

Com a VM desligada, instale os aplicativos em `/PROGRAMS` no disco MiniSOFS:

```sh
python3 DOSPROJECT/kernel/tools/miniso_install.py \
  --disk DOSPROJECT/kernel/build/miniso.disk \
  --app DOSPROJECT/kernel/apps/calculator/build/calculator.elf \
  --target PROGRAMS
python3 DOSPROJECT/kernel/tools/miniso_install.py \
  --disk DOSPROJECT/kernel/build/miniso.disk \
  --app DOSPROJECT/kernel/apps/guess/build/guess.elf \
  --target PROGRAMS
```

Inicie a ISO com esse disco. Os atalhos Calculadora e Adivinhar abrem os
processos ELF quando instalados; caso contrario, continuam usando as versoes
integradas como fallback. O Gerenciador de Tarefas contabiliza a RAM dos
processos ELF. Os fallbacks permanecem durante esta etapa da migracao.

Com a VM desligada, importe o ELF para o diretorio de pacotes `/INSTALL` do
disco MiniSOFS. O importador cria o formato MiniSOFS e os diretorios
`INSTALL`/`PROGRAMS` se o disco estiver zerado; use uma copia do disco se
precisar preservar dados:

```sh
python3 DOSPROJECT/kernel/tools/miniso_install.py \
  --disk DOSPROJECT/kernel/build/miniso.disk \
  --app DOSPROJECT/kernel/apps/hello/build/hello.elf
```

Inicie a ISO com esse mesmo disco. Na GUI, abra **Iniciar > Programas >
Acessorios > Programas ELF**, selecione **Instalar**, clique em `hello.elf` e
use o botao **Instalar**. Depois selecione **Instalados**, clique no app e use
**Executar**. O duplo clique tambem executa a acao selecionada. Clique na
janela do app e pressione Esc para encerrar o exemplo. Fechar uma janela
tambem encerra seu processo.

O importador aceita ELF estatico ELF32 little-endian/i386 de ate 256 KiB e
valida cabecalhos, segmentos e enderecos antes de gravar. O carregador ainda e
experimental: usa uma faixa de endereco fixa, ate dois apps, nao implementa
arquivos, rede, bibliotecas dinamicas, protecao W^X nem compatibilidade Win32.
Desligue a VM antes de alterar o arquivo de disco no host.

No Windows, depois de gerar a ISO pelo WSL, execute no PowerShell (ajuste o
caminho se QEMU tiver sido instalado em outro local):

```powershell
& "$env:LOCALAPPDATA\Programs\QEMU\qemu-system-i386.exe" -machine pc -m 32M -cdrom .\DOSPROJECT\kernel\build\miniso.iso -drive file=.\DOSPROJECT\kernel\build\miniso.disk,format=raw,if=ide,index=0
```

O alvo `run` aceita outro caminho de executavel, por exemplo:
`make -C DOSPROJECT/kernel run QEMU=/caminho/para/qemu-system-i386`.

## Recursos ainda nao portados

Esta e uma migracao em andamento, nao uma conversao completa do aplicativo
legado. O escalonador das tarefas estaticas do kernel continua sem prioridades
ou sincronizacao; o runtime ELF tem isolamento de endereco em ring 3, mas nao
possui W^X, bibliotecas dinamicas ou uma API de desenho. A GUI SDL, o instalador
do hospedeiro e o restante do aplicativo de console nao fazem parte do kernel
QEMU. O simulador RV16Cm esta integrado; a integracao fisica FPGA nao faz parte
do alvo QEMU. O console legado de Windows, seus binarios e a GUI SDL continuam
aplicativos separados do kernel. MiniSOFS e um formato proprio simples, ainda
sem journaling, caminhos textuais para subdiretorios ou recuperacao automatica
contra remocao inesperada de energia.
