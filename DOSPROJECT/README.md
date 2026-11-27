# MiniSO C e simulador RV16Cm

O arquivo `controle.txt`, localizado nesta pasta, seleciona o modo de inicializacao:

- `windows`: inicia o MiniSO atual para Windows.
- `vhdl`: executa em C uma simulacao do processador RV16Cm descrito nos arquivos VHDL.

Se `controle.txt` nao existir, o programa mantem o comportamento Windows. O arquivo pode ser encontrado a partir da pasta de execucao ou da pasta do executavel.

No modo Windows, o comando `gui` abre a interface SDL2. O comando antigo `so` continua como alias. O lancador procura `GUI/bin/Debug-GUI`, `GUI/bin/Debug` e `GUI/bin/Release`, exigindo `MiniSO-GUI.exe` e `SDL2.dll` na mesma pasta.

O kernel e a GUI compartilham um disco virtual persistente em
`%LOCALAPPDATA%\MiniSO\VirtualDisk`, separado das unidades reais do Windows.
Os comandos `vfs`, `vdir`, `vcd`, `vmd`, `vnew`, `vtype`, `vren`, `vdel`,
`vcopy` e `vmove` listam e manipulam seus arquivos. O Explorador o apresenta
como unidade `V:`; cada diretório recebe um índice B-tree em memória, ordenado
e reconstruído ao listar o conteúdo.

A VFS tambem tem backend POSIX. No Linux, seu diretorio padrao e
`$XDG_DATA_HOME/MiniSO/VirtualDisk` ou `$HOME/.local/share/MiniSO/VirtualDisk`;
`MINISO_VFS_ROOT` pode definir outro diretorio. O backend POSIX rejeita
travessia acima da raiz e links simbolicos. Para executar os testes isolados com Clang e Make:

```sh
make -C DOSPROJECT/tests test
```

O boot do console apresenta um POST inspirado em PCs de 1995, com detecção de
CPU, memória, vídeo e discos. A RAM do host e mostrada separadamente da RAM
simulada de 1 MiB do MiniSO; os sons de POST usam tons curtos em sequencia.

Se uma alocacao valida nao encontrar espaco na memoria simulada, o kernel mostra
uma tela azul simulada e encerra o MiniSO apos uma tecla. Isso nao afeta o
Windows hospedeiro.

No modo `vhdl`, o simulador carrega `src/program.mif`, segue os estados e sinais de controle de `src/FSM.vhd` e simula ate 20 buscas de instrucao. Ele mostra o PC, as instrucoes buscadas e os registradores ao final. A simulacao inicializa registradores e memoria nao especificados com zero e nao emula a saida fisica VGA nem programa a placa FPGA.

## Kernel independente para QEMU

O alvo `kernel/` e um kernel x86 freestanding, carregado pelo GRUB, sem APIs ou
bibliotecas do Windows. Ele oferece shell VGA/serial COM1, teclado por
interrupcao, tratamento de excecoes x86, alocador de paginas fisicas a partir
do mapa Multiboot e paginacao i386 com pagina nula protegida, disco MiniSOFS,
temporizador PIT,
escalonamento preemptivo basico com stacks alocadas em paginas fisicas,
desktop texto e o simulador RV16Cm. Para
compilar a ISO e criar o disco virtual:

```sh
make -C DOSPROJECT/kernel iso
make -C DOSPROJECT/kernel disk
```

Instrucoes completas, comandos e limitacoes estao em [kernel/README.md](kernel/README.md).
Esse kernel e um alvo separado: o console Windows/SDL e o instalador grafico
continuam sendo aplicativos do hospedeiro e nao sao executados dentro do QEMU.

O projeto Code::Blocks usa `src/system.c` como ponto de entrada. `main.c` e uma versao antiga do mesmo ponto de entrada e permanece no repositorio, mas nao deve ser compilada junto para evitar duas funcoes `main`.
