Unicode true
!include "MUI2.nsh"
!include "x64.nsh"
Name "KeyFlip"
OutFile "..\out\KeyFlipSetup.exe"
InstallDir "$LOCALAPPDATA\Programs\KeyFlip"
RequestExecutionLevel user
SetCompressor /SOLID lzma
Icon "..\assets\icon.ico"
UninstallIcon "..\assets\icon.ico"
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\KeyFlip.exe"
!insertmacro MUI_PAGE_DIRECTORY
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
