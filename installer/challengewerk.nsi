; Challengewerk – per-user installer (no admin rights needed). Build: .\build.ps1 -Installer
Unicode true
ManifestDPIAware true
SetCompressor /SOLID lzma
RequestExecutionLevel user

!define APP       "Challengewerk"
!define VERSION   "2.0.0"
!define PUBLISHER "Forg1ve"
!define EXE       "Challengewerk.exe"
!define UNINSTKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\Challengewerk"

Name "${APP}"
OutFile "..\dist\Challengewerk-Setup-${VERSION}.exe"
InstallDir "$LOCALAPPDATA\Programs\Challengewerk"
InstallDirRegKey HKCU "Software\${PUBLISHER}\${APP}" "InstallDir"
BrandingText "${APP} ${VERSION}"

!include "MUI2.nsh"
!define MUI_ICON   "..\assets\icon.ico"
!define MUI_UNICON "..\assets\icon.ico"
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\${EXE}"
!define MUI_FINISHPAGE_RUN_TEXT "Challengewerk jetzt starten"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "German"

VIProductVersion "${VERSION}.0"
VIAddVersionKey /LANG=${LANG_GERMAN} "ProductName" "${APP}"
VIAddVersionKey /LANG=${LANG_GERMAN} "CompanyName" "${PUBLISHER}"
VIAddVersionKey /LANG=${LANG_GERMAN} "FileDescription" "${APP} Setup"
VIAddVersionKey /LANG=${LANG_GERMAN} "FileVersion" "${VERSION}"
VIAddVersionKey /LANG=${LANG_GERMAN} "ProductVersion" "${VERSION}"
VIAddVersionKey /LANG=${LANG_GERMAN} "LegalCopyright" "(c) 2026 ${PUBLISHER} - MIT"

!macro CloseRunningApp
  FindWindow $0 "ChallengewerkWnd"
  StrCmp $0 0 +3
    SendMessage $0 ${WM_CLOSE} 0 0
    Sleep 800
!macroend

Section "Install"
  !insertmacro CloseRunningApp
  ; Replace the previous Electron-based version (1.x) if it was installed into the same folder.
  IfFileExists "$INSTDIR\Uninstall Challengewerk.exe" 0 no_old
    DetailPrint "Entferne die alte Version 1.x …"
    ExecWait '"$INSTDIR\Uninstall Challengewerk.exe" /S _?=$INSTDIR'
    Delete "$INSTDIR\Uninstall Challengewerk.exe"
    RMDir /r "$INSTDIR\resources"
    RMDir /r "$INSTDIR\locales"
  no_old:

  SetOutPath "$INSTDIR"
  File "..\build\${EXE}"
  File /oname=LICENSE.txt "..\LICENSE"
  WriteUninstaller "$INSTDIR\Uninstall.exe"

  CreateShortcut "$DESKTOP\${APP}.lnk" "$INSTDIR\${EXE}"
  CreateShortcut "$SMPROGRAMS\${APP}.lnk" "$INSTDIR\${EXE}"

  WriteRegStr HKCU "Software\${PUBLISHER}\${APP}" "InstallDir" "$INSTDIR"
  WriteRegStr HKCU "${UNINSTKEY}" "DisplayName" "${APP}"
  WriteRegStr HKCU "${UNINSTKEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${UNINSTKEY}" "Publisher" "${PUBLISHER}"
  WriteRegStr HKCU "${UNINSTKEY}" "DisplayIcon" "$INSTDIR\${EXE}"
  WriteRegStr HKCU "${UNINSTKEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINSTKEY}" "URLInfoAbout" "https://github.com/Forg1ve/challengewerk"
  WriteRegStr HKCU "${UNINSTKEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKCU "${UNINSTKEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
  WriteRegDWORD HKCU "${UNINSTKEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINSTKEY}" "NoRepair" 1
  WriteRegDWORD HKCU "${UNINSTKEY}" "EstimatedSize" 800
SectionEnd

Section "Uninstall"
  !insertmacro CloseRunningApp
  Delete "$INSTDIR\${EXE}"
  Delete "$INSTDIR\LICENSE.txt"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$DESKTOP\${APP}.lnk"
  Delete "$SMPROGRAMS\${APP}.lnk"
  DeleteRegKey HKCU "${UNINSTKEY}"
  DeleteRegKey HKCU "Software\${PUBLISHER}\${APP}"
  DeleteRegKey /ifempty HKCU "Software\${PUBLISHER}"
  ; Settings and favourites in %APPDATA%\Challengewerk are kept on purpose.
SectionEnd
