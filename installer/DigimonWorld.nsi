Unicode true
!include "MUI2.nsh"
!include "nsDialogs.nsh"
!include "LogicLib.nsh"

!define NOME "Digimon World (port nativo)"
!define VERSAO "0.9.28 experimental"
!define UNINST "Software\Microsoft\Windows\CurrentVersion\Uninstall\DigimonWorldPortNativo"

Name "${NOME}"
OutFile "${SAIDA}"
InstallDir "$LOCALAPPDATA\Programs\Digimon World"
InstallDirRegKey HKCU "${UNINST}" "InstallLocation"
RequestExecutionLevel user
SetCompressor /SOLID lzma
BrandingText "${NOME} ${VERSAO}"

; informacoes de versao do instalador (Propriedades > Detalhes)
!ifndef VERSAO_NUM
  !define VERSAO_NUM "0.0.0.0"
!endif
VIProductVersion "${VERSAO_NUM}"
VIFileVersion "${VERSAO_NUM}"
VIAddVersionKey /LANG=1046 "ProductName" "${NOME}"
VIAddVersionKey /LANG=1046 "FileDescription" "Instalador do ${NOME}"
VIAddVersionKey /LANG=1046 "CompanyName" "Projeto DW1-Port (fan project, sem fins comerciais)"
VIAddVersionKey /LANG=1046 "LegalCopyright" "Projeto aberto. Os dados do jogo vem do disco do usuario."
VIAddVersionKey /LANG=1046 "FileVersion" "${VERSAO}"
VIAddVersionKey /LANG=1046 "ProductVersion" "${VERSAO}"

Var Imagem
Var CampoImagem
Var Dialogo

!ifdef ICONE
  !define MUI_ICON "${ICONE}"
  !define MUI_UNICON "${ICONE}"
!endif
!define MUI_ABORTWARNING
!define MUI_COMPONENTSPAGE_NODESC
!define MUI_WELCOMEPAGE_TITLE "Instalação do ${NOME}"
!define MUI_WELCOMEPAGE_TEXT "Este instalador prepara o port nativo do Digimon World (PlayStation, versão americana) para rodar no Windows.$\r$\n$\r$\nO port não inclui nada do jogo: você vai indicar a imagem do SEU disco (.bin, .cue, .img ou .iso). Os dados são copiados para a pasta do jogo e, depois de instalado, a imagem não é mais necessária.$\r$\n$\r$\nSão necessários cerca de 400 MB livres."
!insertmacro MUI_PAGE_WELCOME
Page custom PaginaImagem PaginaImagemSair
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\DigimonWorld.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Jogar agora"
!define MUI_FINISHPAGE_SHOWREADME "$INSTDIR\LEIA-ME.txt"
!define MUI_FINISHPAGE_SHOWREADME_TEXT "Abrir o LEIA-ME"
!define MUI_FINISHPAGE_SHOWREADME_NOTCHECKED
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "PortugueseBR"

Function .onInit
  InitPluginsDir
  File "/oname=$PLUGINSDIR\DigimonWorld.exe" "${ORIGEM}\DigimonWorld.exe"
FunctionEnd

Function PaginaImagem
  !insertmacro MUI_HEADER_TEXT "Imagem do disco" "Indique a imagem do seu Digimon World (EUA)."
  nsDialogs::Create 1018
  Pop $Dialogo
  ${NSD_CreateLabel} 0 0 100% 36u "Escolha o arquivo da imagem do disco americano (SLUS-01032). Formatos aceitos: .bin, .cue, .img, .iso.$\r$\nCom .iso de 2048 bytes os vídeos ficam desativados; prefira .bin ou .cue."
  Pop $0
  ${NSD_CreateText} 0 44u 80% 12u "$Imagem"
  Pop $CampoImagem
  ${NSD_CreateBrowseButton} 82% 43u 18% 14u "Procurar..."
  Pop $0
  ${NSD_OnClick} $0 Procurar
  nsDialogs::Show
FunctionEnd

Function Procurar
  ${NSD_GetText} $CampoImagem $1
  nsDialogs::SelectFileDialog open "$1" "Imagens de disco (*.bin;*.cue;*.img;*.iso)|*.bin;*.cue;*.img;*.iso|Todos os arquivos (*.*)|*.*"
  Pop $1
  ${If} $1 != ""
    ${NSD_SetText} $CampoImagem $1
  ${EndIf}
FunctionEnd

Function PaginaImagemSair
  ${NSD_GetText} $CampoImagem $Imagem
  ${If} $Imagem == ""
    MessageBox MB_ICONEXCLAMATION "Escolha a imagem do disco."
    Abort
  ${EndIf}
  nsExec::ExecToStack '"$PLUGINSDIR\DigimonWorld.exe" --verificar "$Imagem"'
  Pop $0
  Pop $1
  ${If} $0 != 0
    MessageBox MB_ICONSTOP "Esta imagem não pode ser usada:$\r$\n$\r$\n$1"
    Abort
  ${EndIf}
FunctionEnd

Section "Jogo (obrigatório)" SecJogo
  SectionIn RO
  AddSize 380000
  SetOutPath "$INSTDIR"
  File "${ORIGEM}\DigimonWorld.exe"
  File "${ORIGEM}\LEIA-ME.txt"
  File "${ORIGEM}\README.txt"
  File "${ORIGEM}\LICENCA-dw1horizon.txt"
  DetailPrint "Copiando os dados do jogo da sua imagem (pode levar alguns instantes)..."
  nsExec::ExecToLog '"$INSTDIR\DigimonWorld.exe" --instalar "$Imagem" "$INSTDIR\DigimonWorld.dat"'
  Pop $0
  ${If} $0 != 0
    MessageBox MB_ICONSTOP "Não foi possível copiar os dados do jogo (código $0). Veja os detalhes na lista acima."
    Abort
  ${EndIf}

  WriteUninstaller "$INSTDIR\Desinstalar.exe"
  WriteRegStr HKCU "${UNINST}" "DisplayName" "${NOME}"
  WriteRegStr HKCU "${UNINST}" "DisplayVersion" "${VERSAO}"
  WriteRegStr HKCU "${UNINST}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINST}" "UninstallString" '"$INSTDIR\Desinstalar.exe"'
  WriteRegStr HKCU "${UNINST}" "DisplayIcon" "$INSTDIR\DigimonWorld.exe"
  WriteRegDWORD HKCU "${UNINST}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINST}" "NoRepair" 1
SectionEnd

Section "Atalhos no Menu Iniciar" SecMenu
  CreateDirectory "$SMPROGRAMS\Digimon World"
  CreateShortcut "$SMPROGRAMS\Digimon World\Digimon World.lnk" "$INSTDIR\DigimonWorld.exe"
  CreateShortcut "$SMPROGRAMS\Digimon World\Jogar gravando para depuração.lnk" "$INSTDIR\DigimonWorld.exe" "--depuracao" "$INSTDIR\DigimonWorld.exe" 0
  CreateShortcut "$SMPROGRAMS\Digimon World\Pasta do jogo (saves e gravações).lnk" "$INSTDIR"
  CreateShortcut "$SMPROGRAMS\Digimon World\LEIA-ME.lnk" "$INSTDIR\LEIA-ME.txt"
  CreateShortcut "$SMPROGRAMS\Digimon World\README (English).lnk" "$INSTDIR\README.txt"
  CreateShortcut "$SMPROGRAMS\Digimon World\Desinstalar.lnk" "$INSTDIR\Desinstalar.exe"
SectionEnd

Section "Atalho na área de trabalho" SecDesktop
  CreateShortcut "$DESKTOP\Digimon World.lnk" "$INSTDIR\DigimonWorld.exe"
SectionEnd

Section "Uninstall"
  Delete "$INSTDIR\DigimonWorld.exe"
  Delete "$INSTDIR\DigimonWorld.dat"
  Delete "$INSTDIR\DigimonWorld.dat.tmp"
  Delete "$INSTDIR\LEIA-ME.txt"
  Delete "$INSTDIR\README.txt"
  Delete "$INSTDIR\LICENCA-dw1horizon.txt"
  Delete "$INSTDIR\DigimonWorld.ini"
  ; as capturas de tela (pasta Capturas) ficam
  Delete "$INSTDIR\Jogar gravando para depuracao.bat"
  Delete "$INSTDIR\Desinstalar.exe"
  IfFileExists "$INSTDIR\cartao1.mcd" 0 +3
    MessageBox MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2 "Apagar também os seus saves (cartao1.mcd)?$\r$\nSe escolher Não, eles ficam em:$\r$\n$INSTDIR" IDNO +2
    Delete "$INSTDIR\cartao1.mcd"
  IfFileExists "$INSTDIR\Saves\*.*" 0 +4
    MessageBox MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2 "Apagar também os seus saves (pasta Saves)?$\r$\nSe escolher Não, eles ficam em:$\r$\n$INSTDIR\Saves" IDNO +3
    Delete "$INSTDIR\Saves\*.mcd"
    RMDir "$INSTDIR\Saves"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\Digimon World\*.lnk"
  RMDir "$SMPROGRAMS\Digimon World"
  Delete "$DESKTOP\Digimon World.lnk"
  DeleteRegKey HKCU "${UNINST}"
SectionEnd
