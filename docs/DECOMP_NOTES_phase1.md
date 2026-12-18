# Decomp build test results (jype0/dw_decomp, US version)

[Português](DECOMP_NOTES_phase1.pt-BR.md)

Compiler: MinGW i686 (32-bit Windows), -O0. Source list = the decomp's own
(`mk/version/us.mk`), 120 files.

## Summary
- **119 of 120 compile.** The only one that does not is `src/main/_psstart.c`: it is the PS1
  startup code in MIPS assembly (CodeWarrior). The port replaces it with its own `main`.
- `src/vs/vs_demo.c` is only part of the Japanese version (`mk/version/jp.mk`); it does not count for US.
- The GTE (24 files used `lwc2`/`cop2`) is now emulated by `src/gte/`, and the decomp macros are
  translated by `tools/gen_gte_macros.py` (245 macros).
- The decomp redeclares `memcpy` and `strlen` with the old Sony types; `src/compat/dw_prelude.h`
  redirects those two names without changing the decomp code.
- Use only Sony's `lib*.h`/`gte*.h`/`sys/`; its libc headers (stddef, stdlib, ctype...) clash
  with Windows'. The `text/*.h` files come from `tools/gen_text.py us <yaml> <output>`.

## What is missing: undefined symbols (230 in total)

The Sony binaries (libgs, libgpu, libgte, libcd, libsnd, libspu...) are in the game as already
compiled code; the decomp treats them as assembly (`MAIN_BSS` in `mk/version/us.mk`). The port has
to **reimplement them**. Already present: `dw_gte_*`, `dw_memcpy`, `dw_strlen` (6 symbols).

### Graphics, matrices and geometry (libgs / libgpu / libgte) (122)
Most of the work. First: ResetGraph, PutDrawEnv/PutDispEnv, DrawSync, LoadImage/StoreImage, Gs*Ot, Gs*Sort*, matrices and RotTransPers*.

`AddPrim ApplyMatrix ApplyMatrixLV ApplyMatrixSV ApplyTransposeMatrixLV ClearImage CompMatrix DrawSync GetClut GetTPage GsClearOt GsDefDispBuff GsDrawOt GsFCALL4 GsGetActiveBuff GsGetLs GsGetLw GsGetLws GsGetTimInfo GsGetWorkBase GsIDMATRIX GsInit3D GsInitCoordinate2 GsInitGraph GsLIGHTWSMATRIX GsLinkObject4 GsMapModelingData GsMulCoord0 GsMulCoord3 GsSetAmbient GsSetFlatLight GsSetLightMatrix GsSetLightMode GsSetLsMatrix GsSetNearClip GsSetOrign GsSetProjection GsSetRefView2 GsSetView2 GsSetWorkBase GsSortBoxFill GsSortClear GsSortFastSprite GsSortObject4J GsSortOt GsSortPoly GsSortSprite GsSwapDispBuff GsTMDdivTF3NL GsTMDdivTF4L GsTMDdivTF4NL GsTMDdivTG3NL GsTMDdivTG4NL GsTMDdivTNF3 GsTMDdivTNF4 GsTMDdivTNG3 GsTMDdivTNG4 GsTMDfastF3L GsTMDfastF4L GsTMDfastF4NL GsTMDfastG3L GsTMDfastG4L GsTMDfastNF4 GsTMDfastTF3L GsTMDfastTF3NL GsTMDfastTF4L GsTMDfastTF4NL GsTMDfastTG3L GsTMDfastTG3NL GsTMDfastTG4L GsTMDfastTG4NL GsTMDfastTNF3 GsTMDfastTNF4 GsTMDfastTNG3 GsTMDfastTNG4 GsWSMATRIX LoadClut LoadImage MoveImage MulMatrix MulMatrix0 NormalColorCol NormalColorCol3 OpenTIM PopMatrix PushMatrix PutDispEnv PutDrawEnv ReadTIM ResetCallback ResetGraph RotMatrix RotMatrixYXZ RotMatrixZYX RotNclip3 RotNclip4 RotTransPers RotTransPers3 RotTransPers4 ScaleMatrix SetDispMask SetDrawLoad SetDrawOffset SetLightMatrix SetLineF2 SetLineF3 SetLineF4 SetPolyF4 SetPolyFT3 SetPolyFT4 SetPolyG4 SetPolyGT4 SetRotMatrix SetSemiTrans SetTransMatrix SquareRoot0 StoreImage TransMatrix TransposeMatrix ratan2 rcos rsin`

### CD-ROM (libcd / libds) (9)
Reading files from the disc: can map directly onto the `src/disc` reader.

`CdControl CdControlB CdInit CdIntToPos CdPosToInt CdRead CdRead2 CdReadSync CdSearchFile`

### Audio (libsnd / libspu) (27)
Sequences (SEQ) and sound banks (VAB); needs an SPU synthesizer.

`SpuClearReverbWorkArea SpuGetKeyStatus SpuSetReverb SpuSetReverbDepth SpuSetReverbModeParam SpuSetReverbVoice SsEnd SsInit SsQuit SsSeqClose SsSeqOpen SsSeqPlay SsSeqSetVol SsSeqStop SsSetMVol SsSetTableSize SsSetTickMode SsStart SsUtAllKeyOff SsUtAutoVol SsUtGetVBaddrInSB SsUtKeyOffV SsUtKeyOnV SsVabClose SsVabOpenHeadSticky SsVabTransBody SsVabTransCompleted`

### MDEC video and CD streaming (14)
Image decoder for the `.STR` movies (OP1, OP2, ED2, EDR).

`DecDCTReset DecDCTin DecDCTout DecDCToutCallback DecDCTvlc2 DecDCTvlcBuild StCdInterrupt StCdIntrFlag StFreeRing StGetBackloc StGetNext StSetRing StSetStream StUnSetRing`

### Memory card (11)

`MemCardAccept MemCardCreateFile MemCardDeleteFile MemCardExist MemCardFormat MemCardGetDirentry MemCardInit MemCardReadFile MemCardStart MemCardSync MemCardWriteFile`

### System, controller and memory (8)
Controller (Pad*), VSync, heap (InitHeap3/malloc3/free3).

`PadInit PadRead SetDefDispEnv SetGraphDebug VSync free3 malloc3`

### Overlay markers (from the decomp's link script) (15)
Load addresses already known in `src/psx/psx_mem.c`.

`InitHeap3 btl_START dget_START doo2_START dooa_START eab_START endi_START evl_START fish_START kar_START mov_START murd_START std_START trn2_START trn_START vs_START`

### PS1 startup and compiler runtime (7)
Go away with a custom `main`.

`_end _imp____acrt_iob_func _imp__longjmp _setjmp3 _stack_addr _stack_size exit`

### Common libc (Windows already has it) (11)

`__main __mingw_vfprintf __mingw_vsprintf memset rand strcat strcmp strcpy strlen strncpy strrchr`

Total listed: 224 (+ 6 already implemented = 230).
