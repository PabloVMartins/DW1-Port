Digimon World - port nativo para Windows (experimental)
(English version: README.txt)

JOGAR
  Menu Iniciar > Digimon World, ou o atalho na area de trabalho.
  Na primeira vez, o menu abre direto e pede o disco do seu jogo (.bin, .cue, .img ou .iso):
  cole o caminho ou use Procurar, e aperte Instalar. Os dados sao copiados para
  DigimonWorld.dat nesta pasta; depois o botao vira Jogar e o disco nao e mais necessario.

MODOS DE JOGO
  Original: so os Digimon do disco de Digimon World.
  Expandido: tambem Digimon novos, feitos dos seus proprios discos de Digimon Rumble Arena
  (EUA), Digimon Digital Card Battle (EUA) e Digimon World 2 (EUA). O menu pede os tres uma vez
  so. Este modo tem o proprio memory card, Saves\card1_expanded.mcd, que comeca como uma copia
  do card1.mcd.

CONTROLES
  Controle (gamepad): botoes pela posicao do controle de PlayStation; pode conectar com o
  jogo aberto.
  Teclado: setas = direcional, Z = X, X = bolinha, A = quadrado, S = triangulo,
           Q/W = L1/R1, E/R = L2/R2, Enter = START, Backspace = SELECT.
  No mapa, segure R1 para correr mais rapido (o andar devagar, que era no R1, foi para o R2).
  Na batalha, R2 alterna a velocidade entre x1 e x2 (a placa no canto mostra qual).
  As duas coisas podem ser desligadas na aba Mods do menu inicial.
  A musica continua tocando entre telas que usam a mesma musica.
  Digimon que o jogo desenhava como figura plana (como o do sofa na casa do Jijimon)
  aparecem com o modelo 3D do proprio jogo; da para desligar na aba Mods.
  F1, ou Select no controle (L3+R3 na batalha) = configuracoes durante o jogo.
  Alt+Enter = tela cheia. F12 = salva uma foto da tela em PNG na pasta Screenshots. Feche pelo X da janela.

Evolucoes expandidas (aba Mods, ligada por padrao): 23 Digimon que eram so inimigos podem ser
criados, existe o nivel Mega, e o quadro do menu do jogador mostra todos os Digimon.

F10 durante o jogo: mostra no titulo da janela quanto tempo cada quadro leva
(media, pior caso e quantos passaram do limite de 16,7 ms). Aperte de novo para esconder.

Proporcao 16:9 (aba Imagem): tela larga que mostra mais cenario dos lados. Os
ladrilhos do mapa que o jogo original nao desenha sao completados pelo port.

60 fps suave (aba Imagem): o jogo original desenha 20 quadros por segundo; com
esta opcao o port mostra quadros intermediarios e a imagem fica a 60, sem
acelerar o jogo. Desligue se notar algum modelo se deformando nas trocas de pose.

Resolucao interna 2x ou mais: alem de mais nitida, tira o tremor dos modelos 3D.

CONFIGURACOES
  Resolucao interna (menu: Jogar ou Imagem): 1x e o original do PS1; 2x, 3x e 4x desenham o
  jogo com mais definicao (modelos 3D e bordas nitidos). 4x pede mais do processador.
  Ao abrir o jogo aparece o menu inicial: Jogar, Imagem, Som e videos, Controles, Saves e
  Sobre. Em Controles, clique no campo e aperte a tecla ou o botao desejado (Esc cancela).
  Em Saves da para abrir a pasta e fazer copia de seguranca do memory card.
  Enter ou Start do controle comecam o jogo.
  Para abrir direto no jogo, desmarque "Mostrar este menu ao abrir o jogo"; para ve-lo de
  novo, segure Shift ao abrir o jogo.
  As escolhas ficam em DigimonWorld.ini (pode ser editado no Bloco de Notas tambem).

ATUALIZACOES
  Ao abrir, o menu procura uma versao nova na pagina do projeto no GitHub. Se houver, aperte
  Atualizar no canto: ele baixa, confere, instala e abre de novo. Saves, configuracoes e os dados
  do jogo sao mantidos. Nada sobre voce ou o jogo e enviado.
  Para desligar ou procurar na hora, use a aba Sobre.

MEMORY CARD
  O cartao da porta 1 e o arquivo Saves\card1.mcd nesta pasta (criado na primeira vez;
  formato .mcd, que emuladores como o DuckStation tambem abrem).
  Formato de 128 KB dos emuladores: um .mcd do DuckStation ou .mcr do ePSXe pode ser
  copiado para a pasta Saves com o nome card1.mcd (faca backup antes). Guarde copias dos seus saves.
  Atalho no Menu Iniciar: Digimon World > Pasta do jogo.

QUANDO ALGO DER ERRADO
  No menu do jogo, aba Saves: "Jogar gravando para depuracao" (ou Menu Iniciar > Digimon
  World > Jogar gravando para depuracao). Repita o problema, feche o jogo e envie os arquivos
  da pasta Debug, dentro da pasta do jogo: inputs.txt, log.txt e card1_start.mcd.

OPCOES (linha de comando)
  DigimonWorld.exe [imagem.bin] [opcoes]   (sem imagem: usa DigimonWorld.dat)
    --no-sound   --no-videos   --card arquivo   --record arquivo   --replay arquivo
    --record-debug (joga gravando, arquivos na pasta Debug)
    --debug (log detalhado)
