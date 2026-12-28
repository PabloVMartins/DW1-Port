Unicode true
!include "MUI2.nsh"
!include "nsDialogs.nsh"
!include "LogicLib.nsh"
!include "FileFunc.nsh"

!define NAME "Digimon World (native port)"
!define VERSION "0.9.65 experimental"
!define UNINST "Software\Microsoft\Windows\CurrentVersion\Uninstall\DigimonWorldNativePort"

Name "${NAME}"
OutFile "${OUT}"
InstallDir "$LOCALAPPDATA\Programs\Digimon World"
InstallDirRegKey HKCU "${UNINST}" "InstallLocation"
RequestExecutionLevel user
SetCompressor /SOLID lzma
BrandingText "${NAME} ${VERSION}"

; installer version information (Properties > Details)
!ifndef VERSION_NUM
  !define VERSION_NUM "0.0.0.0"
!endif
VIProductVersion "${VERSION_NUM}"
VIFileVersion "${VERSION_NUM}"
VIAddVersionKey /LANG=1033 "ProductName" "${NAME}"
VIAddVersionKey /LANG=1033 "FileDescription" "${NAME} installer"
VIAddVersionKey /LANG=1033 "CompanyName" "DW1-Port project (fan project, non-commercial)"
VIAddVersionKey /LANG=1033 "LegalCopyright" "Open project. The game data comes from the user's disc."
VIAddVersionKey /LANG=1033 "FileVersion" "${VERSION}"
VIAddVersionKey /LANG=1033 "ProductVersion" "${VERSION}"

!ifdef ICON
  !define MUI_ICON "${ICON}"
  !define MUI_UNICON "${ICON}"
!endif
!define MUI_ABORTWARNING
!define MUI_COMPONENTSPAGE_NODESC
!define MUI_LANGDLL_ALLLANGUAGES


!define MUI_WELCOMEPAGE_TITLE "$(WelcomeTitle)"
!define MUI_WELCOMEPAGE_TEXT "$(WelcomeText)"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\DigimonWorld.exe"
!define MUI_FINISHPAGE_RUN_TEXT "$(RunNow)"
!define MUI_FINISHPAGE_SHOWREADME "$INSTDIR\README.txt"
!define MUI_FINISHPAGE_SHOWREADME_TEXT "$(OpenReadme)"
!define MUI_FINISHPAGE_SHOWREADME_NOTCHECKED
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "PortugueseBR"

; ---- texts (English first, Brazilian Portuguese second) ----
LangString WelcomeTitle ${LANG_ENGLISH} "${NAME} setup"
LangString WelcomeTitle ${LANG_PORTUGUESEBR} "Instalação do ${NAME}"
LangString WelcomeText ${LANG_ENGLISH} "This installer puts the native port of Digimon World (PlayStation, US version) on your computer.$\r$\n$\r$\nThe port includes nothing from the game. The first time you open Digimon World, the launcher asks for the disc of YOUR copy (.bin, .cue, .img or .iso) and installs the data; after that the disc is no longer needed.$\r$\n$\r$\nAbout 400 MB of free space are needed."
LangString WelcomeText ${LANG_PORTUGUESEBR} "Este instalador coloca o port nativo do Digimon World (PlayStation, versão americana) no seu computador.$\r$\n$\r$\nO port não inclui nada do jogo. Na primeira vez que você abrir o Digimon World, o menu pede o disco do SEU jogo (.bin, .cue, .img ou .iso) e faz a instalação dos dados; depois disso o disco não é mais necessário.$\r$\n$\r$\nSão necessários cerca de 400 MB livres."
LangString CloseGame ${LANG_ENGLISH} "Digimon World is still open. Close it and press Retry to finish the update."
LangString CloseGame ${LANG_PORTUGUESEBR} "O Digimon World ainda está aberto. Feche-o e aperte Repetir para terminar a atualização."
LangString RunNow ${LANG_ENGLISH} "Open Digimon World now"
LangString RunNow ${LANG_PORTUGUESEBR} "Abrir o Digimon World agora"
LangString OpenReadme ${LANG_ENGLISH} "Open the README"
LangString OpenReadme ${LANG_PORTUGUESEBR} "Abrir o LEIA-ME"
LangString SecGame ${LANG_ENGLISH} "Game (required)"
LangString SecGame ${LANG_PORTUGUESEBR} "Jogo (obrigatório)"
LangString SecMenu ${LANG_ENGLISH} "Start menu shortcuts"
LangString SecMenu ${LANG_PORTUGUESEBR} "Atalhos no Menu Iniciar"
LangString SecDesktop ${LANG_ENGLISH} "Desktop shortcut"
LangString SecDesktop ${LANG_PORTUGUESEBR} "Atalho na área de trabalho"
LangString LnkDebug ${LANG_ENGLISH} "Play while recording for debugging"
LangString LnkDebug ${LANG_PORTUGUESEBR} "Jogar gravando para depuração"
LangString LnkFolder ${LANG_ENGLISH} "Game folder (saves and recordings)"
LangString LnkFolder ${LANG_PORTUGUESEBR} "Pasta do jogo (saves e gravações)"
LangString LnkReadmePt ${LANG_ENGLISH} "README (Português)"
LangString LnkReadmePt ${LANG_PORTUGUESEBR} "LEIA-ME"
LangString LnkReadmeEn ${LANG_ENGLISH} "README (English)"
LangString LnkReadmeEn ${LANG_PORTUGUESEBR} "README (English)"
LangString LnkUninstall ${LANG_ENGLISH} "Uninstall"
LangString LnkUninstall ${LANG_PORTUGUESEBR} "Desinstalar"
LangString AskSaves ${LANG_ENGLISH} "Also delete your saves (Saves folder)?$\r$\nIf you choose No, they stay in:$\r$\n$INSTDIR\Saves"
LangString AskSaves ${LANG_PORTUGUESEBR} "Apagar também os seus saves (pasta Saves)?$\r$\nSe escolher Não, eles ficam em:$\r$\n$INSTDIR\Saves"

; /S /UPDATE /D=<folder>: opened by the launcher to update itself (src/platform/updater.c).
; Replaces the files, keeps the shortcuts as the player left them and opens the launcher again
Var Update

Function .onInit
  StrCpy $Update 0
  ${GetParameters} $0
  ClearErrors
  ${GetOptions} $0 "/UPDATE" $1
  ${IfNot} ${Errors}
    StrCpy $Update 1
  ${EndIf}
  !insertmacro MUI_LANGDLL_DISPLAY
FunctionEnd

Function un.onInit
  !insertmacro MUI_UNGETLANGUAGE
FunctionEnd

Section "$(SecGame)" SecGame
  SectionIn RO
  AddSize 400000
  ${If} $Update = 1
    ; the launcher is still closing: wait up to 15 s until the .exe can be written
    StrCpy $1 0
    ${Do}
      ClearErrors
      FileOpen $0 "$INSTDIR\DigimonWorld.exe" a
      ${IfNot} ${Errors}
        FileClose $0
        ${ExitDo}
      ${EndIf}
      IntOp $1 $1 + 1
      ${If} $1 >= 60
        MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "$(CloseGame)" IDRETRY +2
        Abort
        StrCpy $1 0
      ${EndIf}
      Sleep 250
    ${Loop}
  ${EndIf}
  SetOutPath "$INSTDIR"
  File "${SOURCE}\DigimonWorld.exe"
  File "${SOURCE}\README.pt-BR.txt"
  File "${SOURCE}\README.txt"
  SetOutPath "$INSTDIR\Licenses"
  File "${SOURCE}\Licenses\LICENSE-dw1horizon.txt"
  File "${SOURCE}\Licenses\LICENSE-converter.txt"
  File "${SOURCE}\Licenses\LICENSE-fonts.txt"
  ; up to 0.9.64 they were next to the .exe
  Delete "$INSTDIR\LICENSE-dw1horizon.txt"
  Delete "$INSTDIR\LICENSE-converter.txt"

  ; The Brazilian Portuguese translation is always installed, so it can be picked later in the
  ; launcher; it is only used when the game language is Portuguese (English never applies it)
  SetOutPath "$INSTDIR\Translation"
  File "${SOURCE}\translations\dialogues_bundled_pt-BR.txt"
  File "${SOURCE}\translations\menus_bundled_pt-BR.txt"
  File "${SOURCE}\translations\menus_new_bundled_pt-BR.txt"
  File "${SOURCE}\translations\labels_bundled_pt-BR.txt"
  SetOutPath "$INSTDIR"

  ; the installer language decides the game language at first install (an existing
  ; DigimonWorld.ini is never touched)
  ${IfNot} ${FileExists} "$INSTDIR\DigimonWorld.ini"
    FileOpen $0 "$INSTDIR\DigimonWorld.ini" w
    ${If} $LANGUAGE == ${LANG_PORTUGUESEBR}
      FileWrite $0 "[general]$\r$\nlanguage = pt$\r$\n"
    ${Else}
      FileWrite $0 "[general]$\r$\nlanguage = en$\r$\n"
    ${EndIf}
    FileClose $0
  ${EndIf}

  ; a copy that was only unpacked somewhere, without the installer, stays unregistered
  ${If} $Update = 0
  ${OrIf} ${FileExists} "$INSTDIR\Uninstall.exe"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  WriteRegStr HKCU "${UNINST}" "DisplayName" "${NAME}"
  WriteRegStr HKCU "${UNINST}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${UNINST}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINST}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKCU "${UNINST}" "DisplayIcon" "$INSTDIR\DigimonWorld.exe"
  WriteRegDWORD HKCU "${UNINST}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINST}" "NoRepair" 1
  ${EndIf}
SectionEnd

Section "$(SecMenu)" SecMenu
  ${If} $Update = 0
  CreateDirectory "$SMPROGRAMS\Digimon World"
  CreateShortcut "$SMPROGRAMS\Digimon World\Digimon World.lnk" "$INSTDIR\DigimonWorld.exe"
  CreateShortcut "$SMPROGRAMS\Digimon World\$(LnkDebug).lnk" "$INSTDIR\DigimonWorld.exe" "--record-debug" "$INSTDIR\DigimonWorld.exe" 0
  CreateShortcut "$SMPROGRAMS\Digimon World\$(LnkFolder).lnk" "$INSTDIR"
  CreateShortcut "$SMPROGRAMS\Digimon World\$(LnkReadmePt).lnk" "$INSTDIR\README.pt-BR.txt"
  CreateShortcut "$SMPROGRAMS\Digimon World\$(LnkReadmeEn).lnk" "$INSTDIR\README.txt"
  CreateShortcut "$SMPROGRAMS\Digimon World\$(LnkUninstall).lnk" "$INSTDIR\Uninstall.exe"
  ${EndIf}
SectionEnd

Section "$(SecDesktop)" SecDesktop
  ${If} $Update = 0
  CreateShortcut "$DESKTOP\Digimon World.lnk" "$INSTDIR\DigimonWorld.exe"
  ${EndIf}
SectionEnd

Function .onInstSuccess
  ${If} $Update = 1
    SetOutPath "$INSTDIR"
    Exec '"$INSTDIR\DigimonWorld.exe" --updated'
  ${EndIf}
FunctionEnd

Section "Uninstall"
  Delete "$INSTDIR\DigimonWorld.exe"
  Delete "$INSTDIR\DigimonWorld.dat"
  Delete "$INSTDIR\DigimonWorld.dat.tmp"
  Delete "$INSTDIR\README.pt-BR.txt"
  Delete "$INSTDIR\README.txt"
  Delete "$INSTDIR\Licenses\LICENSE-dw1horizon.txt"
  Delete "$INSTDIR\Licenses\LICENSE-converter.txt"
  Delete "$INSTDIR\Licenses\LICENSE-fonts.txt"
  RMDir "$INSTDIR\Licenses"
  Delete "$INSTDIR\DigimonWorld.ini"
  Delete "$INSTDIR\Translation\dialogues_bundled_pt-BR.txt"
  Delete "$INSTDIR\Translation\menus_bundled_pt-BR.txt"
  Delete "$INSTDIR\Translation\menus_new_bundled_pt-BR.txt"
  Delete "$INSTDIR\Translation\labels_bundled_pt-BR.txt"
  RMDir "$INSTDIR\Translation"   ; only if empty: the player's own files stay
  ; the screenshots (Screenshots folder) stay
  RMDir /r "$INSTDIR\New Digimon"   ; built from the player's discs by the launcher
  Delete "$INSTDIR\Update\Install_Digimon_World.exe"
  RMDir "$INSTDIR\Update"
  Delete "$INSTDIR\Uninstall.exe"
  IfFileExists "$INSTDIR\Saves\*.*" 0 +4
    MessageBox MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2 "$(AskSaves)" IDNO +3
    Delete "$INSTDIR\Saves\*.mcd"
    RMDir "$INSTDIR\Saves"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\Digimon World\*.lnk"
  RMDir "$SMPROGRAMS\Digimon World"
  Delete "$DESKTOP\Digimon World.lnk"
  DeleteRegKey HKCU "${UNINST}"
SectionEnd
