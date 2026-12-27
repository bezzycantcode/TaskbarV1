Unicode true
!include MUI2.nsh
!include FileFunc.nsh
Name "Barsmith"
OutFile "out\Barsmith-Setup.exe"
InstallDir "$LOCALAPPDATA\Programs\Barsmith"
RequestExecutionLevel user
SetCompressor /SOLID lzma
!define MUI_ICON "src\app.ico"
!define MUI_UNICON "src\app.ico"
!define MUI_COMPONENTSPAGE_NODESC
!define MUI_COMPONENTSPAGE_TEXT_TOP "Barsmith replaces your Windows taskbar while it is running. Exiting it brings the normal one back."
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\Barsmith.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Start Barsmith now"
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
VIProductVersion "0.3.0.0"
VIAddVersionKey "ProductName" "Barsmith"
VIAddVersionKey "FileDescription" "Barsmith installer"
VIAddVersionKey "FileVersion" "0.3.0"
!define UK "Software\Microsoft\Windows\CurrentVersion\Uninstall\Barsmith"
!insertmacro GetParameters
!insertmacro GetOptions
Function Relaunch
  ${GetParameters} $0
  ClearErrors
  ${GetOptions} $0 "/AUTO" $1
  IfErrors +3
    Exec '"$INSTDIR\Barsmith.exe"'
    Return
  Exec '"$INSTDIR\Barsmith.exe" --updated'
FunctionEnd
Section "Barsmith (required)"
  SectionIn RO
  SetOutPath "$INSTDIR"
  IfFileExists "$INSTDIR\Barsmith.exe" 0 +3
    ExecWait '"$INSTDIR\Barsmith.exe" --quit'
    Sleep 700
  File "out\Barsmith.exe"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateDirectory "$SMPROGRAMS\Barsmith"
  CreateShortcut "$SMPROGRAMS\Barsmith\Barsmith.lnk" "$INSTDIR\Barsmith.exe"
  CreateShortcut "$SMPROGRAMS\Barsmith\Barsmith settings.lnk" "$INSTDIR\Barsmith.exe" "--settings"
  CreateShortcut "$SMPROGRAMS\Barsmith\Bring back Windows taskbar.lnk" "$INSTDIR\Barsmith.exe" "--restore"
  WriteRegStr HKCU "${UK}" "DisplayName" "Barsmith"
  WriteRegStr HKCU "${UK}" "DisplayVersion" "0.3.0"
  WriteRegStr HKCU "${UK}" "Publisher" "Barsmith"
  WriteRegStr HKCU "${UK}" "DisplayIcon" "$INSTDIR\Barsmith.exe"
  WriteRegStr HKCU "${UK}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegDWORD HKCU "${UK}" "NoModify" 1
  WriteRegDWORD HKCU "${UK}" "NoRepair" 1
SectionEnd
Section "Start when I sign in to Windows"
  IfSilent +2
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "Barsmith" '"$INSTDIR\Barsmith.exe"'
SectionEnd
Section "-relaunch"
  IfSilent 0 +2
    Call Relaunch
SectionEnd
Section "Uninstall"
  ExecWait '"$INSTDIR\Barsmith.exe" --restore'
  Sleep 700
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "Barsmith"
  DeleteRegKey HKCU "${UK}"
  RMDir /r "$SMPROGRAMS\Barsmith"
  Delete "$INSTDIR\Barsmith.exe"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
SectionEnd
