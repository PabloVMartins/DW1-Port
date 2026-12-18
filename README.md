# DW1-Port: Digimon World (PS1) nativo para Windows

Port nativo do **Digimon World** de PlayStation (versão americana, `SLUS-01032`) para Windows,
construído sobre a decompilação [jype0/dw_decomp](https://github.com/jype0/dw_decomp) e com
patches do [dw1horizon](https://github.com/felixcarmona/dw1horizon) (60 fps e correções de bugs).

O código C do jogo (decompilado) é compilado como programa de PC. O que no PlayStation era
hardware ou biblioteca da Sony foi reimplementado aqui.

**Este repositório não contém nada do jogo.** Para jogar é preciso a imagem do seu próprio disco.

## Estado

Experimental, mas jogável do começo ao fim do que já foi testado:

- gráficos: GPU do PS1 em software (VRAM 1024×512, polígonos, sprites, semitransparência, 24 bits);
- geometria: GTE em software, libgte e libgs reimplementadas e verificadas contra o código original;
- som: a libsnd/libspu **originais** (código MIPS do executável do jogo) rodam num interpretador,
  sobre um SPU emulado (24 vozes ADPCM, ADSR, reverb);
- vídeos STR (MDEC + áudio XA), memory card em arquivo `.mcd` (formato dos emuladores),
  teclado e controle (SDL3);
- instalador que copia os dados da imagem do usuário.

Comportamentos do PS1 dos quais o jogo depende e que o port emula: leituras e escritas em
ponteiros nulos (no PS1 o endereço 0 é RAM), divisão por zero (resultado do MIPS em vez de
exceção) e endereços fixos de RAM (janela de 2 MB em `0x80000000`).

## Jogar

Use o instalador (`Instalar Digimon World.exe`) e indique a imagem do disco (`.bin`/`.cue`/`.img`/`.iso`).
Ou rode direto com a imagem:

```
DigimonWorld.exe "caminho\Digimon World.bin" [--sem-som] [--sem-videos] [--cartao arquivo.mcd]
```

Depuração: `--gravar controles.txt` grava os controles quadro a quadro e `--reproduzir` repete
a partida exatamente (o jogo é determinístico); `--debug` gera log detalhado.

## Compilar

O código é compilado com GCC/MinGW (testado a partir do Linux, gerando o `.exe` de 32 bits).

Requisitos:
- `i686-w64-mingw32-gcc` (Windows) ou `gcc -m32` (Linux, para testes sem janela), `python3`;
- a base do jogo: o decomp no commit fixado pelo dw1horizon, com os patches dele que o port usa
  (`tools/preparar_base.sh <pasta>` clona os dois e aplica tudo; o submódulo dos headers vem junto);
- SDL3 estático para i686-mingw (janela, áudio e controle), por exemplo:
  ```
  cmake -S SDL -B b -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_C_COMPILER=i686-w64-mingw32-gcc \
        -DSDL_SHARED=OFF -DSDL_STATIC=ON -DCMAKE_INSTALL_PREFIX=$PWD/sdl-i686
  cmake --build b --target install
  ```
- NSIS (`makensis`) para o instalador.

```
# jogo (Windows)
tools/build_game.sh <base> auto DigimonWorld.exe win <sdl-i686>
# jogo (Linux, sem janela: roda N quadros e salva a tela; usado nos testes)
tools/build_game.sh <base> auto game32 linux
./game32 imagem.bin --frames 3600 --png tela.ppm
# instalador (usa o ícone do port, installer/DigimonWorld.ico, se nenhum for dado)
tools/build_installer.sh <base> <sdl-i686> "Instalar Digimon World.exe" [icone.ico]
```

`auto` monta os headers da Sony a partir do submódulo do decomp; `src/gte/gte_macros.h` é gerado
do `inline_n.h` do decomp. Correções de bugs do jogo original que só aparecem fora do PS1 ficam em
`patches/` e são aplicadas numa cópia das fontes durante a compilação (o decomp não é alterado).

## Organização

| Pasta | Conteúdo |
|---|---|
| `src/gpu` | GPU em software e libgpu |
| `src/gte`, `src/gs` | GTE, libgte, libgs |
| `src/spu` | SPU (chip de som) |
| `src/psx` | memória do PS1, carregador de executável, interpretador MIPS |
| `src/disc` | leitura de `.bin`/`.iso` (ISO9660) |
| `src/platform` | `main`, CD, controle, memory card, som, vídeos, janela (SDL3), instalação |
| `src/compat` | adaptações dos headers do decomp/Sony |
| `patches/` | correções no código do jogo aplicadas na compilação |
| `installer/` | script NSIS e arquivos do instalador |
| `tools/` | scripts de compilação, extrator de disco, verificador contra o código original |
| `tests/` | testes da GPU, GTE, libgpu e do interpretador |

## Licença e direitos

O mod "Bonus Try com super ajuda" (aba Mods do menu) vem do **Vicen04/Dw1DataAndPatches**.
O ícone é um recorte da fan art de **Robbie Does Stuff** (installer/arte/), usada com crédito.

O 60 fps (lógica a 20 Hz com quadros interpolados), as correções do gcc e várias correções de bugs
do jogo original vêm do **dw1horizon** de Felix Carmona (licença MIT, © 2026 felixcarmona),
aplicados como patches sobre o decomp por `tools/preparar_base.sh`. Os patches `0006`–`0008` em
`patches/` adaptam esse código ao port.

Digimon World é © Bandai. Os headers e bibliotecas da Sony não fazem parte deste repositório.
Use apenas com uma cópia do jogo que você possua.
