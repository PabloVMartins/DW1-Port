# Resultado do teste de compilação do decomp (jype0/dw_decomp, versão USA)

[English](DECOMP_NOTES_phase1.md)

Compilador: MinGW i686 (Windows 32 bits), -O0. Lista de fontes = a do próprio decomp
(`mk/version/us.mk`), 120 arquivos.

## Resumo
- **119 de 120 compilam.** O único que não compila é `src/main/_psstart.c`: é o código de
  inicialização do PS1 em assembly MIPS (CodeWarrior). O port o substitui pelo próprio `main`.
- `src/vs/vs_demo.c` só entra na versão japonesa (`mk/version/jp.mk`); não conta para a USA.
- O GTE (24 arquivos usavam `lwc2`/`cop2`) agora é emulado por `src/gte/` e as macros do
  decomp são traduzidas por `tools/gen_gte_macros.py` (245 macros).
- O decomp redeclara `memcpy` e `strlen` com os tipos antigos da Sony; `src/compat/dw_prelude.h`
  desvia esses dois nomes sem alterar o código do decomp.
- Use somente os `lib*.h`/`gte*.h`/`sys/` da Sony; os de libc (stddef, stdlib, ctype...) brigam
  com os do Windows. Os `text/*.h` vêm de `tools/gen_text.py us <yaml> <saida>`.

## O que falta: símbolos sem definição (230 no total)

Os binários da Sony (libgs, libgpu, libgte, libcd, libsnd, libspu...) estão no jogo como código
já compilado; o decomp os trata como assembly (`MAIN_BSS` em `mk/version/us.mk`). O port precisa
**reimplementá-los**. Já existem: `dw_gte_*`, `dw_memcpy`, `dw_strlen` (6 símbolos).

### Gráficos, matrizes e geometria (libgs / libgpu / libgte) (122)
A maior parte do trabalho. Primeiro: ResetGraph, PutDrawEnv/PutDispEnv, DrawSync, LoadImage/StoreImage, Gs*Ot, Gs*Sort*, matrizes e RotTransPers*.

`AddPrim ApplyMatrix ApplyMatrixLV ApplyMatrixSV ApplyTransposeMatrixLV ClearImage CompMatrix DrawSync GetClut GetTPage GsClearOt GsDefDispBuff GsDrawOt GsFCALL4 GsGetActiveBuff GsGetLs GsGetLw GsGetLws GsGetTimInfo GsGetWorkBase GsIDMATRIX GsInit3D GsInitCoordinate2 GsInitGraph GsLIGHTWSMATRIX GsLinkObject4 GsMapModelingData GsMulCoord0 GsMulCoord3 GsSetAmbient GsSetFlatLight GsSetLightMatrix GsSetLightMode GsSetLsMatrix GsSetNearClip GsSetOrign GsSetProjection GsSetRefView2 GsSetView2 GsSetWorkBase GsSortBoxFill GsSortClear GsSortFastSprite GsSortObject4J GsSortOt GsSortPoly GsSortSprite GsSwapDispBuff GsTMDdivTF3NL GsTMDdivTF4L GsTMDdivTF4NL GsTMDdivTG3NL GsTMDdivTG4NL GsTMDdivTNF3 GsTMDdivTNF4 GsTMDdivTNG3 GsTMDdivTNG4 GsTMDfastF3L GsTMDfastF4L GsTMDfastF4NL GsTMDfastG3L GsTMDfastG4L GsTMDfastNF4 GsTMDfastTF3L GsTMDfastTF3NL GsTMDfastTF4L GsTMDfastTF4NL GsTMDfastTG3L GsTMDfastTG3NL GsTMDfastTG4L GsTMDfastTG4NL GsTMDfastTNF3 GsTMDfastTNF4 GsTMDfastTNG3 GsTMDfastTNG4 GsWSMATRIX LoadClut LoadImage MoveImage MulMatrix MulMatrix0 NormalColorCol NormalColorCol3 OpenTIM PopMatrix PushMatrix PutDispEnv PutDrawEnv ReadTIM ResetCallback ResetGraph RotMatrix RotMatrixYXZ RotMatrixZYX RotNclip3 RotNclip4 RotTransPers RotTransPers3 RotTransPers4 ScaleMatrix SetDispMask SetDrawLoad SetDrawOffset SetLightMatrix SetLineF2 SetLineF3 SetLineF4 SetPolyF4 SetPolyFT3 SetPolyFT4 SetPolyG4 SetPolyGT4 SetRotMatrix SetSemiTrans SetTransMatrix SquareRoot0 StoreImage TransMatrix TransposeMatrix ratan2 rcos rsin`

### CD-ROM (libcd / libds) (9)
Leitura de arquivos do disco: dá para mapear direto para o leitor `src/disc`.

`CdControl CdControlB CdInit CdIntToPos CdPosToInt CdRead CdRead2 CdReadSync CdSearchFile`

### Áudio (libsnd / libspu) (27)
Sequências (SEQ) e bancos de som (VAB); exige um sintetizador SPU.

`SpuClearReverbWorkArea SpuGetKeyStatus SpuSetReverb SpuSetReverbDepth SpuSetReverbModeParam SpuSetReverbVoice SsEnd SsInit SsQuit SsSeqClose SsSeqOpen SsSeqPlay SsSeqSetVol SsSeqStop SsSetMVol SsSetTableSize SsSetTickMode SsStart SsUtAllKeyOff SsUtAutoVol SsUtGetVBaddrInSB SsUtKeyOffV SsUtKeyOnV SsVabClose SsVabOpenHeadSticky SsVabTransBody SsVabTransCompleted`

### Vídeo MDEC e streaming de CD (14)
Decodificador de imagens dos vídeos `.STR` (OP1, OP2, ED2, EDR).

`DecDCTReset DecDCTin DecDCTout DecDCToutCallback DecDCTvlc2 DecDCTvlcBuild StCdInterrupt StCdIntrFlag StFreeRing StGetBackloc StGetNext StSetRing StSetStream StUnSetRing`

### Memory card (11)


`MemCardAccept MemCardCreateFile MemCardDeleteFile MemCardExist MemCardFormat MemCardGetDirentry MemCardInit MemCardReadFile MemCardStart MemCardSync MemCardWriteFile`

### Sistema, controle e memória (8)
Controle (Pad*), VSync, heap (InitHeap3/malloc3/free3).

`PadInit PadRead SetDefDispEnv SetGraphDebug VSync free3 malloc3`

### Marcadores de overlay (vêm do script de link do decomp) (15)
Endereços de carga já conhecidos em `src/psx/psx_mem.c`.

`InitHeap3 btl_START dget_START doo2_START dooa_START eab_START endi_START evl_START fish_START kar_START mov_START murd_START std_START trn2_START trn_START vs_START`

### Inicialização do PS1 e runtime do compilador (7)
Somem com um `main` próprio.

`_end _imp____acrt_iob_func _imp__longjmp _setjmp3 _stack_addr _stack_size exit`

### libc comum (o Windows já tem) (11)


`__main __mingw_vfprintf __mingw_vsprintf memset rand strcat strcmp strcpy strlen strncpy strrchr`


Total listado: 224 (+ 6 já implementados = 230).
