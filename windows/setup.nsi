Unicode true
!include "MUI2.nsh"
!include "x64.nsh"
Name "KeyFlip"
OutFile "..\out\KeyFlipSetup.exe"
InstallDir "$LOCALAPPDATA\Programs\KeyFlip"
RequestExecutionLevel user
SetCompressor /SOLID lzma
UninstallIcon "..\assets\icon.ico"
!define MUI_ICON "..\assets\icon.ico"
!define MUI_WELCOMEFINISHPAGE_BITMAP "..\assets\banner.bmp"
!define MUI_WELCOMEFINISHPAGE_BITMAP_NOSTRETCH
!define MUI_BGCOLOR "F4EFEE"
!define MUI_TEXTCOLOR "2B2829"
!define MUI_WELCOMEPAGE_TITLE "KeyFlip"
!define MUI_WELCOMEPAGE_TEXT "Два нажатия Shift меняют раскладку слова или фразы. Выделите текст, чтобы выбрать фрагмент вручную.$\r$\n$\r$\nПередумали? Снова дважды нажмите Shift.$\r$\n$\r$\nKeyFlip запустится при входе в Windows. Один щелчок по яйцу в трее включает или выключает переключение."
!insertmacro MUI_PAGE_WELCOME
!define MUI_FINISHPAGE_TITLE "Готово"
!define MUI_FINISHPAGE_TEXT "Ищите яйцо в трее рядом с часами.$\r$\n$\r$\nТочка справа — включено, слева — выключено."
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\KeyFlip.exe"
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "Russian"
!insertmacro MUI_LANGUAGE "English"
!define KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\KeyFlip"
Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "KeyFlip requires 64-bit Windows."
    Abort
  ${EndIf}
FunctionEnd
!macro CheckRunning
  FindWindow $0 "KeyFlipWindowV1"
  ${If} $0 != 0
    MessageBox MB_ICONEXCLAMATION "Закройте KeyFlip через меню в трее и повторите попытку." /SD IDOK
    Abort
  ${EndIf}
!macroend
Section
  !insertmacro CheckRunning
  SetOutPath "$INSTDIR"
  File "..\out\KeyFlip.exe"
  File "..\DATA.md"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortcut "$SMPROGRAMS\KeyFlip.lnk" "$INSTDIR\KeyFlip.exe"
  CreateShortcut "$SMSTARTUP\KeyFlip.lnk" "$INSTDIR\KeyFlip.exe" "--background"
  WriteRegStr HKCU "${KEY}" "DisplayName" "KeyFlip"
  WriteRegStr HKCU "${KEY}" "DisplayIcon" "$INSTDIR\KeyFlip.exe"
  WriteRegStr HKCU "${KEY}" "DisplayVersion" "1.0.0"
  WriteRegStr HKCU "${KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
SectionEnd
Section "Uninstall"
  !insertmacro CheckRunning
  Delete "$SMPROGRAMS\KeyFlip.lnk"
  Delete "$SMSTARTUP\KeyFlip.lnk"
  Delete "$INSTDIR\KeyFlip.exe"
  Delete "$INSTDIR\DATA.md"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKCU "${KEY}"
SectionEnd
