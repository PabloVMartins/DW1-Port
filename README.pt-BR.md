# DW1-Port: Digimon World (PS1) nativo para Windows

[English](README.md) | **Português**

Port nativo do **Digimon World** de PlayStation (versão americana, `SLUS-01032`) para Windows,
construído sobre a decompilação [jype0/dw_decomp](https://github.com/jype0/dw_decomp) e com
patches do [dw1horizon](https://github.com/felixcarmona/dw1horizon) (60 fps e correções de bugs).

O código C do jogo (decompilado) é compilado como programa de PC. O que no PlayStation era
hardware ou biblioteca da Sony foi reimplementado aqui.

**Este repositório não contém nada do jogo.** Para jogar é preciso a imagem do seu próprio disco.

## Estado

Experimental, mas jogável do começo ao fim do que já foi testado:

- gráficos: GPU do PS1 desenhada na placa de vídeo (OpenGL 3.3) ou no processador (VRAM
  1024×512, polígonos, sprites, semitransparência, 24 bits), com resolução interna até 4×,
  tela larga 16:9 e 60 fps suave;
- geometria: GTE em software, libgte e libgs reimplementadas e verificadas contra o código original;
- som: a libsnd/libspu **originais** (código MIPS do executável do jogo) rodam num interpretador,
  sobre um SPU emulado (24 vozes ADPCM, ADSR, reverb);
- vídeos STR (MDEC + áudio XA), memory card em arquivo `.mcd` (formato dos emuladores),
  teclado e controle (SDL3);
- menu inicial (modos de jogo, ajustes, arquivos dos discos, saves) e instalação na primeira vez (o menu pede o disco e copia os dados)
  do usuário.

Comportamentos do PS1 dos quais o jogo depende e que o port emula: leituras e escritas em
ponteiros nulos (no PS1 o endereço 0 é RAM), divisão por zero (resultado do MIPS em vez de
exceção) e endereços fixos de RAM (janela de 2 MB em `0x80000000`).

### Adições (opcionais, em Ajustes no menu: abas Jogo e Mods)

- **Evoluções expandidas:** 23 Digimon que o jogo original só usa como inimigos podem ser criados
  (Tentomon, Myotismon, WaruMonzaemon...), com requisitos próprios, e existe um nível **Mega** depois do
  Ultimate: Machinedramon, Phoenixmon, HerculesKabuterimon e MetalEtemon. Todas as evoluções originais continuam possíveis. As novas ficam em
  `src/platform/evolution_tree.c`. O quadro do menu do jogador mostra todos.
- **Digimon 3D no cenário:** Digimon que o jogo desenha como figura plana (Punimon no sofá da
  casa do Jijimon, Tanemon e Palmon nos canteiros e Coelamon na
  barraca de itens de File City, o grupo do começo e do final do jogo) aparecem com
  os modelos 3D do próprio jogo.
- **Correr no R1** no mapa e **velocidade da batalha x1/x2 no R2**.
- **Encontros raros:** Mamemon, MetalMamemon e Piximon aparecem nos mapas deles 10% das vezes, em vez de 3%, até entrarem na cidade.
- **Escolher a quantidade:** quem vendia ou trocava um item por vez (Palmon, Vegiemon, os Mojyamon, as clínicas, uma máquina de vendas, os prêmios por pontos de mérito) pergunta quantos.
- **Bonus Try com super ajuda** (do Vicen04).

## Jogar

Rode o instalador (`Instalar Digimon World.exe`) e abra o jogo. Na primeira vez, escolha o modo
e abra a página **Arquivos**: cole ou edite o caminho da imagem de cada disco (`.bin`/`.cue`/`.img`/`.iso`), ou use
Procurar, e aperte **Instalar**. Só o Digimon World (EUA) é obrigatório. Os dados são copiados uma vez para
`DigimonWorld.dat`; ao terminar, o botão vira **Jogar**.
Ou rode direto com a imagem:

```
DigimonWorld.exe "caminho\Digimon World.bin" [--no-sound] [--no-videos] [--card arquivo.mcd]
```

Depuração: na seta ao lado do botão Jogar (e na aba Saves), **"Jogar gravando para depuração"** grava os controles, o log
e o memory card do começo na pasta `Debug`. `--record inputs.txt` grava os controles
quadro a quadro e `--replay` repete a partida, com as configurações e as ações do painel de testes, em uma cópia
do memory card (formato e cenários de teste: [docs/RECORDINGS.md](docs/RECORDINGS.md), em inglês);
`--debug` gera log detalhado.

### Atualizações

Ao abrir, o menu consulta os releases deste repositório. Se houver uma versão nova, **Atualizar** baixa o instalador, confere o SHA-256 com o que o GitHub publica, instala na mesma pasta e abre o menu de novo. Saves, configurações e dados do jogo são mantidos. Dá para desligar em Ajustes > Interface (`check_updates = 0` no `DigimonWorld.ini`).

Para um release ser oferecido, a tag precisa ser `v<versão>` e ele precisa ter o arquivo `Install_Digimon_World_<versão>.zip` com o instalador dentro (pre-releases valem, rascunhos não). O código está em `src/platform/updater.c`; `tests/test_updater.sh` testa sem usar a rede.

### Digimon novos

O launcher tem três modos, escolhidos na página **Início**, que também mostra o que cada um tem. O **Original** é como o jogo do PlayStation (4:3, 1x, 20 quadros por segundo, sem adições), com as correções de erros. O **Ascension** liga todas as melhorias (16:9, 4x, 60 fps, correr, velocidade da batalha, Digimon 3D, encontros raros, escolher a quantidade, evoluções expandidas) e acrescenta Digimon novos; os mods (Bonus Try com super ajuda e painel de testes) ficam desligados. No Ascension e no Custom, a tela de título e o menu seguinte têm arte própria. O **Custom** aparece quando você muda uma dessas opções nos Ajustes e fica guardado se você trocar de modo; volume, controles, janela e idioma não contam. Os Digimon novos são feitos dos seus outros discos: a página Arquivos pede *Digimon Rumble Arena* (EUA, SLUS-01404), *Digimon Digital Card Battle* (EUA, SLUS-01328) e *Digimon World 2* (EUA, SLUS-01193), confere os três e monta os arquivos em `New Digimon` (alguns segundos). Depois os discos não são mais necessários, a não ser que uma versão nova traga mais Digimon. O modo Ascension tem o próprio memory card, `Saves/card1_expanded.mcd`, que começa como uma cópia do `card1.mcd`; nele as evoluções expandidas ficam sempre ligadas.

Nada desses jogos acompanha o port. As receitas em `converter/` têm só o que é nosso (ajustes, animações e modelos próprios, pixel art) e leem todo o resto dos discos; elas rodam em um motor JavaScript embutido (`src/platform/converter.c`), e cada arquivo é comparado com o aprovado antes de ser salvo. Sem o launcher: `DigimonWorld.exe --install-species <Digimon World> <Rumble Arena> <Digital Card Battle> <Digimon World 2> <pasta>`.

No modo Ascension, espécies que não existem no disco são lidas de `New Digimon/<número>_<nome>/`, ao lado do executável, com números de 180 a 211. Cada pasta tem o modelo (`.MMD`), a textura (`.TIM`), o esqueleto (`*_skeleton.bin`) e um `digimon.txt` com nome, tamanho, nível, técnicas e qual espécie original empresta o esqueleto (`body`) e os dados de criação (`care`). Eles não substituem ninguém, aparecem na lista de Digimon do painel de testes e ficam guardados no save. O `.MMD` pode ter até 512 KB (cerca de 100 KB no PS1), então os modelos não precisam ser simplificados. Uma pasta com problema é ignorada e o motivo vai para `New Digimon/problems.txt`; um save cuja espécie sumiu abre como Agumon. Com as evoluções ampliadas ligadas, entram na árvore e no quadro de evolução (`from`, `to`, `req`), e cada um pode ter um golpe final próprio, com efeito desenhado pelo port (`src/platform/finishers.c`). Um Baby 1 pode trazer um ovo próprio para a escolha depois de uma morte (`egg`: um dos quatro ovos do jogo com outras cores, ou com textura e ícone próprios, `egg.tim`). As chaves do `digimon.txt` estão listadas no início de `src/platform/new_digimon.c`. Os modelos saem dos discos do próprio jogador e não devem ir para o repositório.

### Configurações no jogo (F1 ou Select)

Aperte **F1** no teclado ou **Select** no controle durante o jogo para mudar imagem, som, teclado, controle e extras. As mudanças valem na hora e ficam gravadas no `DigimonWorld.ini`. O jogo continua rodando, mas ignora a própria entrada enquanto o painel está aberto. Na batalha, o Select mantém a função original (mostra as barras de vida dos inimigos): pause com Start antes, ou use L3+R3. A escolha entre placa de vídeo e processador, o som ligado/desligado e o idioma ficam no menu inicial.

### Painel de testes

Ligue o **Painel de testes** em Ajustes > Mods no menu inicial ou no grupo Extras do F1 (`test_panel = 1` no `DigimonWorld.ini`) para ter mais grupos no painel do F1 (teclado, mouse e controle). Eles só aparecem com uma partida aberta, não na tela de título. **Tab** troca de grupo, **↑/↓** escolhe a linha, **←/→** muda o valor (**Shift** = passo grande), **Enter** executa uma ação. Clique em um número para digitá-lo. Listas longas (Digimon, técnicas, mapas, itens) abrem um seletor com busca. Grupos: stats e cuidado do parceiro, evolução e técnicas, teleporte e tempo (mais flags da história), itens e dinheiro. **Quadro completo** mostra todos os Digimon no quadro sem mudar o save. **Golpe final sempre pronto** mantém cheia a barra do golpe final do parceiro nas batalhas. Evoluir e teleportar só funcionam no campo, fora de menus e cenas. As alterações valem direto no save atual.

## Compilar

O código é compilado com GCC/MinGW (testado a partir do Linux, gerando o `.exe` de 32 bits).

Requisitos:
- `i686-w64-mingw32-gcc` (Windows) ou `gcc -m32` (Linux, para testes sem janela), `python3`;
- a base do jogo: o decomp no commit fixado pelo dw1horizon, com os patches dele que o port usa
  (`tools/prepare_base.sh <pasta>` clona os dois e aplica tudo; o submódulo dos headers vem junto);
- SDL3 estático para i686-mingw (janela, áudio e controle), compilado sem a API de processos
  e o gancho global de teclado, que o jogo não usa e que antivírus de detecção
  heurística associam a programas maliciosos:
  ```
  tools/sdl_slim.sh <fonte_da_SDL3> $PWD/sdl-i686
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
do `inline_n.h` do decomp. As mudanças do port no código do jogo (widescreen, interface, mods,
correções de bugs que só aparecem fora do PS1) ficam em `patches/` e são aplicadas numa cópia das
fontes durante a compilação (o decomp não é alterado). Mudanças na própria base (música entre
telas, velocidade da batalha, correr, Bonus Try, vagas de entidade) ficam em `base/` e são
aplicadas por `tools/prepare_base.sh`.

## Organização

| Pasta | Conteúdo |
|---|---|
| `src/gpu` | GPU em software e em OpenGL, libgpu |
| `src/gte`, `src/gs` | GTE, libgte, libgs |
| `src/spu` | SPU (chip de som) |
| `src/psx` | memória do PS1, carregador de executável, interpretador MIPS |
| `src/disc` | leitura de `.bin`/`.iso` (ISO9660) |
| `src/platform` | `main`, CD, controle, memory card, som, vídeos, janela (SDL3), instalação |
| `src/ui` | menu inicial |
| `src/compat` | adaptações dos headers do decomp/Sony |
| `base/` | patches sobre a base do decomp (aplicados por `tools/prepare_base.sh`) |
| `converter/` | receitas que montam os Digimon novos a partir dos discos do jogador |
| `patches/` | mudanças do port no código do jogo, aplicadas na compilação |
| `installer/` | script NSIS e arquivos do instalador |
| `tools/` | scripts de compilação, extrator de disco, verificador contra o código original |
| `tests/` | testes da GPU, GTE, libgpu e do interpretador |
| `docs/` | notas de desenvolvimento |

## Idioma

A documentação e o código são escritos em inglês; este README em português acompanha o
principal. Alguns comentários antigos do código e o menu do jogo ainda estão em português.

## Licença e créditos

Os leitores dos outros jogos em `converter/` foram escritos a partir dos projetos MIT listados em `converter/CREDITS.txt`; eles rodam no **quickjs-ng** (MIT) e usam o leitor de zlib do **fflate** (MIT).

O mod "Bonus Try com super ajuda" (Ajustes > Mods no menu) vem do **Vicen04/Dw1DataAndPatches**.
O ícone é um recorte de uma arte gerada pelo autor do projeto (installer/art/).

O 60 fps (lógica a 20 Hz com quadros interpolados), as correções do gcc e várias correções de bugs
do jogo original vêm do **dw1horizon** de Felix Carmona (licença MIT, © 2026 felixcarmona),
aplicados como patches sobre o decomp por `tools/prepare_base.sh`. Os patches `0006`–`0008` em
`patches/` adaptam esse código ao port.

Digimon World é © Bandai. Os headers e bibliotecas da Sony não fazem parte deste repositório.
Use apenas com uma cópia do jogo que você possua.

## Traduzindo os diálogos

Uma tradução para português do Brasil (diálogos e menus) vem junto em `translations/pt-BR/`; o instalador do Windows a copia para `Translation\` quando você escolhe Português e já deixa o jogo em português. Os arquivos contêm só a tradução, ligada a cada página pelo ID, sem texto original do jogo.

Alguns rótulos são imagens dentro das texturas do jogo (PROFILE, NAME, ITEM, ...). `Translation\labels*.txt` os substitui: o arquivo guarda só índices de paleta novos e uma soma de verificação dos pixels originais (o patch só é aplicado na textura correspondente), nunca a imagem original. `tools/make_labels.py` o gera a partir de `translations/pt-BR/labels_source.json` e das texturas extraídas do seu próprio disco.

Você também pode escrever a sua. O port mostra qualquer tradução colocada na pasta `Translation`, e nada do jogo fica neste repositório: o arquivo de texto é gerado a partir do seu disco. Os seus arquivos têm prioridade sobre os que vêm no instalador. O `tools/strip_translation.py` converte um arquivo de trabalho em um arquivo só com a tradução, para compartilhar.

1. Rode `DigimonWorld.exe --export-texts` na pasta do jogo. Ele cria `Translation\dialogues.txt`.
2. Escreva cada tradução embaixo da linha `=` do bloco. Mantenha as `{TAGS}`, linhas de até 32 caracteres, e não crie linhas a mais. Tradução vazia mantém o texto original.
3. Salve o(s) arquivo(s) como `Translation\dialogues*.txt` (pode ser mais de um) e abra o jogo. Os problemas ficam em `Translation\translation_log.txt`.

As letras acentuadas (á é í ó ú à â ê ô ã õ ç e maiúsculas) são desenhadas pelo port. Confira um arquivo com `tools/validate_translation.py`.

Menus e descrições (descrições de itens e golpes, mensagens de batalha, telas de save e status, ...) são exportados para `Translation\menus.txt` pelo mesmo comando e lidos de `Translation\menus*.txt`. Nomes de itens, golpes, Digimon e lugares não entram. Textos marcados `fixed` ficam em colunas e precisam manter o mesmo número de caracteres (texto mais curto é completado com espaços).
