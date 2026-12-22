Unicode true
!include "MUI2.nsh"
!include "nsDialogs.nsh"
!include "LogicLib.nsh"

!define NOME "Digimon World (port nativo)"
!define VERSAO "0.9.44 experimental"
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

!ifdef ICONE
  !define MUI_ICON "${ICONE}"
  !define MUI_UNICON "${ICONE}"
!endif
!define MUI_ABORTWARNING
!define MUI_COMPONENTSPAGE_NODESC
!define MUI_WELCOMEPAGE_TITLE "Instalação do ${NOME}"
!define MUI_WELCOMEPAGE_TEXT "Este instalador coloca o port nativo do Digimon World (PlayStation, versão americana) no seu computador.$
$
$
$
O port não inclui nada do jogo. Na primeira vez que você abrir o Digimon World, o menu pede o disco do SEU jogo (.bin, .cue, .img ou .iso) e faz a instalação dos dados; depois disso o disco não é mais necessário.$
$
$
$
São necessários cerca de 400 MB livres."
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\DigimonWorld.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Abrir o Digimon World agora"
!define MUI_FINISHPAGE_SHOWREADME "$INSTDIR\README.pt-BR.txt"
!define MUI_FINISHPAGE_SHOWREADME_TEXT "Abrir o LEIA-ME"
!define MUI_FINISHPAGE_SHOWREADME_NOTCHECKED
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "PortugueseBR"

Section "Jogo (obrigatório)" SecJogo
  SectionIn RO
  AddSize 400000
  SetOutPath "$INSTDIR"
  File "${ORIGEM}\DigimonWorld.exe"
  File "${ORIGEM}\README.pt-BR.txt"
  File "${ORIGEM}\README.txt"
  File "${ORIGEM}\LICENSE-dw1horizon.txt"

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
  CreateShortcut "$SMPROGRAMS\Digimon World\Jogar gravando para depuração.lnk" "$INSTDIR\DigimonWorld.exe" "--record-debug" "$INSTDIR\DigimonWorld.exe" 0
  CreateShortcut "$SMPROGRAMS\Digimon World\Pasta do jogo (saves e gravações).lnk" "$INSTDIR"
  CreateShortcut "$SMPROGRAMS\Digimon World\LEIA-ME.lnk" "$INSTDIR\README.pt-BR.txt"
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
  Delete "$INSTDIR\README.pt-BR.txt"
  Delete "$INSTDIR\README.txt"
  Delete "$INSTDIR\LICENSE-dw1horizon.txt"
  Delete "$INSTDIR\DigimonWorld.ini"
  ; as capturas de tela (pasta Screenshots) ficam
  Delete "$INSTDIR\Jogar gravando para depuracao.bat"
  Delete "$INSTDIR\Desinstalar.exe"
  IfFileExists "$INSTDIR\card1.mcd" 0 +3
    MessageBox MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2 "Apagar também os seus saves (card1.mcd)?$\r$\nSe escolher Não, eles ficam em:$\r$\n$INSTDIR" IDNO +2
    Delete "$INSTDIR\card1.mcd"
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
