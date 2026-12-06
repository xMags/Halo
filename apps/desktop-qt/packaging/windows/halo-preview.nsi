; The all-users installer for Halo Preview.
;
;   makensis /DSOURCE_DIR=<cmake --install folder> /DICON_FILE=<halo.ico> /DVERSION=0.1.0 /DOUT_FILE=<setup.exe> halo-preview.nsi
;
; It installs under Program Files, adds a Start menu shortcut and an entry in
; Apps & features, and removes only what it installed. Per-user data (the
; preferences, the download index and the saved videos) stays when the app is
; uninstalled, unless the person asks for it to go.

Unicode true
RequestExecutionLevel admin
ManifestDPIAware true

!ifndef SOURCE_DIR
  !error "SOURCE_DIR must name the folder `cmake --install` produced"
!endif
!ifndef ICON_FILE
  !error "ICON_FILE must name the .ico the installer shows"
!endif
!ifndef VERSION
  !define VERSION "0.0.0"
!endif
!ifndef OUT_FILE
  !define OUT_FILE "HaloPreview-${VERSION}-setup.exe"
!endif

!define APP_NAME "Halo Preview"
!define APP_EXE "halo-preview.exe"
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\HaloPreview"

!include "MUI2.nsh"
!include "x64.nsh"
!include "FileFunc.nsh"

Name "${APP_NAME}"
OutFile "${OUT_FILE}"
InstallDir "$PROGRAMFILES64\${APP_NAME}"
InstallDirRegKey HKLM "Software\HaloPreview" "InstallDir"
VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "${APP_NAME}"
VIAddVersionKey "FileDescription" "${APP_NAME} setup"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "ProductVersion" "${VERSION}"

!define MUI_ICON "${ICON_FILE}"
!define MUI_UNICON "${ICON_FILE}"
!define MUI_ABORTWARNING
!define MUI_PAGE_CUSTOMFUNCTION_LEAVE OwnFolder
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN
!define MUI_FINISHPAGE_RUN_TEXT "Run ${APP_NAME}"
!define MUI_FINISHPAGE_RUN_FUNCTION RunAsThePerson
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_OK|MB_ICONSTOP "${APP_NAME} needs 64-bit Windows."
    Abort
  ${EndIf}
  SetRegView 64
FunctionEnd

; The app gets a folder of its own: a chosen folder such as D:\Apps gets
; "Halo Preview" inside it, so the uninstaller never empties a folder that
; holds anything else. Run when the folder page is left, so the page after it
; shows the real folder, and again as the install starts, for a silent
; install (/S /D=...) that shows no pages.
Function OwnFolder
  ${GetFileName} "$INSTDIR" $0
  ${If} $0 != "${APP_NAME}"
    StrCpy $INSTDIR "$INSTDIR\${APP_NAME}"
  ${EndIf}
FunctionEnd

; The installer runs as administrator, and whatever it starts would too.
; Explorer starts the app with the person's ordinary rights instead.
Function RunAsThePerson
  Exec '"$WINDIR\explorer.exe" "$INSTDIR\bin\${APP_EXE}"'
FunctionEnd

Function un.onInit
  SetRegView 64
FunctionEnd

Section "Install"
  Call OwnFolder
  SetShellVarContext all
  SetOutPath "$INSTDIR"
  File /r "${SOURCE_DIR}\*"
  WriteUninstaller "$INSTDIR\uninstall.exe"

  CreateShortcut "$SMPROGRAMS\${APP_NAME}.lnk" "$INSTDIR\bin\${APP_EXE}"

  WriteRegStr HKLM "Software\HaloPreview" "InstallDir" "$INSTDIR"
  WriteRegStr HKLM "${UNINSTALL_KEY}" "DisplayName" "${APP_NAME}"
  WriteRegStr HKLM "${UNINSTALL_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "${UNINSTALL_KEY}" "DisplayIcon" "$INSTDIR\bin\${APP_EXE}"
  WriteRegStr HKLM "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegDWORD HKLM "${UNINSTALL_KEY}" "NoModify" 1
  WriteRegDWORD HKLM "${UNINSTALL_KEY}" "NoRepair" 1
SectionEnd

Section "Uninstall"
  SetShellVarContext all
  Delete "$SMPROGRAMS\${APP_NAME}.lnk"
  ; Only what this installer put there; the person's own data lives
  ; elsewhere. The folder itself goes only once it is empty. The app's
  ; files are removed whole only from a folder of its own: an install made
  ; before that rule may sit straight in a shared folder, whose bin is not
  ; all the app's.
  ${GetFileName} "$INSTDIR" $0
  ${If} $0 == "${APP_NAME}"
    RMDir /r "$INSTDIR\bin"
  ${Else}
    DetailPrint "Kept $INSTDIR\bin: it is not in a folder of the app's own."
  ${EndIf}
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKLM "${UNINSTALL_KEY}"
  DeleteRegKey HKLM "Software\HaloPreview"
SectionEnd
