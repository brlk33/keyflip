Unicode true
!include "MUI2.nsh"
!include "x64.nsh"
Name "keyflip"
OutFile "..\out\KeyFlipSetup.exe"
InstallDir "$LOCALAPPDATA\Programs\keyflip"
InstallDirRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\keyflip" "InstallLocation"
RequestExecutionLevel user
SetCompressor /SOLID lzma
!ifndef KEYFLIP_NSIS_DICT_MB
  !define KEYFLIP_NSIS_DICT_MB 1
!endif
SetCompressorDictSize ${KEYFLIP_NSIS_DICT_MB}
UninstallIcon "..\assets\icon.ico"
!define MUI_ICON "..\assets\icon.ico"
!define MUI_WELCOMEFINISHPAGE_BITMAP "..\assets\banner.bmp"
!define MUI_WELCOMEFINISHPAGE_BITMAP_NOSTRETCH
SetFont "Segoe UI" 9
Caption "keyflip"
UninstallCaption "keyflip"
BrandingText " "
ShowInstDetails nevershow
ShowUninstDetails nevershow
!define MUI_BGCOLOR "F8F8F7"
!define MUI_TEXTCOLOR "202020"
!define MUI_WELCOMEPAGE_TITLE "дважды нажмите shift"
!define MUI_WELCOMEPAGE_TEXT "набрали «ghbdtn»? два нажатия — и получится «привет».$\r$\n$\r$\nвыделите фразу, чтобы исправить только её. нажмите shift ещё дважды, чтобы вернуть исходный текст.$\r$\n$\r$\nkeyflip будет запускаться при входе в windows."
!insertmacro MUI_PAGE_WELCOME
!define MUI_PAGE_HEADER_TEXT "установка keyflip"
!define MUI_PAGE_HEADER_SUBTEXT "копируем файлы"
!define MUI_INSTFILESPAGE_FINISHHEADER_TEXT "готово"
!define MUI_INSTFILESPAGE_FINISHHEADER_SUBTEXT "keyflip установлен"
!define MUI_INSTFILESPAGE_ABORTHEADER_TEXT "установка прервана"
!define MUI_INSTFILESPAGE_ABORTHEADER_SUBTEXT "попробуйте ещё раз"
!insertmacro MUI_PAGE_INSTFILES
!undef MUI_INSTFILESPAGE_ABORTHEADER_TEXT
!undef MUI_INSTFILESPAGE_ABORTHEADER_SUBTEXT
!define MUI_FINISHPAGE_TITLE "готово"
!define MUI_FINISHPAGE_TEXT "ищите «k» рядом с часами.$\r$\n$\r$\nщелчок по значку ставит keyflip на паузу. ещё один — включает снова."
!define MUI_FINISHPAGE_TEXT_LARGE
!define MUI_FINISHPAGE_RUN "$INSTDIR\keyflip.exe"
!define MUI_FINISHPAGE_RUN_TEXT "запустить keyflip"
!define MUI_FINISHPAGE_BUTTON "закрыть"
!insertmacro MUI_PAGE_FINISH
!define MUI_PAGE_HEADER_TEXT "удалить keyflip?"
!define MUI_PAGE_HEADER_SUBTEXT "программа больше не будет запускаться при входе"
!define MUI_UNCONFIRMPAGE_TEXT_TOP "закройте keyflip через меню в трее и нажмите «удалить»."
!define MUI_UNCONFIRMPAGE_TEXT_LOCATION "папка программы"
!insertmacro MUI_UNPAGE_CONFIRM
!define MUI_PAGE_HEADER_TEXT "удаление keyflip"
!define MUI_PAGE_HEADER_SUBTEXT "удаляем файлы"
!define MUI_INSTFILESPAGE_FINISHHEADER_TEXT "готово"
!define MUI_INSTFILESPAGE_FINISHHEADER_SUBTEXT "keyflip удалён"
!define MUI_INSTFILESPAGE_ABORTHEADER_TEXT "удаление прервано"
!define MUI_INSTFILESPAGE_ABORTHEADER_SUBTEXT "попробуйте ещё раз"
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "Russian"
LangString ^Font ${LANG_RUSSIAN} "Segoe UI"
LangString ^InstallBtn ${LANG_RUSSIAN} "установить"
LangString ^NextBtn ${LANG_RUSSIAN} "далее"
LangString ^BackBtn ${LANG_RUSSIAN} "назад"
LangString ^CancelBtn ${LANG_RUSSIAN} "отмена"
LangString ^UninstallBtn ${LANG_RUSSIAN} "удалить"
LangString ^CloseBtn ${LANG_RUSSIAN} "закрыть"
LangString ^Completed ${LANG_RUSSIAN} "готово"
LangString ^ConfirmSubCaption ${LANG_RUSSIAN} " — удаление"
LangString ^InstallingSubCaption ${LANG_RUSSIAN} " — установка"
LangString ^CompletedSubCaption ${LANG_RUSSIAN} " — готово"
LangString ^UninstallingSubCaption ${LANG_RUSSIAN} " — удаление"
LangString ^UnCompletedSubCaption ${LANG_RUSSIAN} " — готово"
!define KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\keyflip"
Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "для keyflip нужна 64-разрядная версия windows."
    Abort
  ${EndIf}
FunctionEnd
!macro CheckRunning
  FindWindow $0 "KeyFlipWindowV1"
  ${If} $0 != 0
    MessageBox MB_ICONEXCLAMATION "закройте keyflip через меню в трее и повторите попытку." /SD IDOK
    Abort
  ${EndIf}
!macroend
Section
  !insertmacro CheckRunning
  SetOutPath "$INSTDIR"
  ClearErrors
  File /oname=keyflip.exe "..\out\KeyFlip.exe"
  IfErrors 0 +3
    SetErrorLevel 1
    Abort
  File "..\DATA.md"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortcut "$SMPROGRAMS\keyflip.lnk" "$INSTDIR\keyflip.exe"
  ReadRegStr $0 HKCU "${KEY}" "InstallLocation"
  ${If} $0 == ""
    CreateShortcut "$SMSTARTUP\keyflip.lnk" "$INSTDIR\keyflip.exe" "--background"
  ${ElseIf} ${FileExists} "$SMSTARTUP\keyflip.lnk"
    CreateShortcut "$SMSTARTUP\keyflip.lnk" "$INSTDIR\keyflip.exe" "--background"
  ${EndIf}
  WriteRegStr HKCU "${KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${KEY}" "DisplayName" "keyflip"
  WriteRegStr HKCU "${KEY}" "DisplayIcon" "$INSTDIR\keyflip.exe"
  WriteRegStr HKCU "${KEY}" "DisplayVersion" "1.0.16"
  WriteRegStr HKCU "${KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
SectionEnd
Section "Uninstall"
  !insertmacro CheckRunning
  Delete "$SMPROGRAMS\keyflip.lnk"
  Delete "$SMSTARTUP\keyflip.lnk"
  Delete "$INSTDIR\keyflip.exe"
  Delete "$INSTDIR\DATA.md"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKCU "${KEY}"
SectionEnd
