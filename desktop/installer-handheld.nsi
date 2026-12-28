Unicode true
!include "MUI2.nsh"
Name "Chop Lab Handheld"
OutFile "dist-handheld/ChopLab-Handheld-LegionGoS-Setup-2.7.0.exe"
InstallDir "$LOCALAPPDATA\Programs\Chop Lab Handheld"
InstallDirRegKey HKCU "Software\ECHOSCAPE\Chop Lab Handheld" "InstallDir"
RequestExecutionLevel user
SetCompressor /SOLID lzma
!define MUI_ICON "build/icon.ico"
!define MUI_UNICON "build/icon.ico"
!define MUI_FINISHPAGE_RUN "$INSTDIR\Chop Lab Handheld.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Open Chop Lab Handheld"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
VIProductVersion "2.7.0.0"
VIAddVersionKey "ProductName" "Chop Lab Handheld"
VIAddVersionKey "CompanyName" "ECHOSCAPE"
VIAddVersionKey "FileDescription" "Chop Lab installer"
VIAddVersionKey "FileVersion" "2.7.0"
VIAddVersionKey "LegalCopyright" "ECHOSCAPE"

Section "Install"
  SetOutPath "$INSTDIR"
  File /r "dist-handheld/win-unpacked/*"
  WriteUninstaller "$INSTDIR\Uninstall Chop Lab Handheld Handheld.exe"
  CreateDirectory "$SMPROGRAMS\ECHOSCAPE"
  CreateShortCut "$SMPROGRAMS\ECHOSCAPE\Chop Lab Handheld.lnk" "$INSTDIR\Chop Lab Handheld.exe" "" "$INSTDIR\choplab.ico"
  CreateShortCut "$DESKTOP\Chop Lab Handheld.lnk" "$INSTDIR\Chop Lab Handheld.exe" "" "$INSTDIR\choplab.ico"
  WriteRegStr HKCU "Software\ECHOSCAPE\Chop Lab Handheld" "InstallDir" "$INSTDIR"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\ChopLabHandheld" "DisplayName" "Chop Lab Handheld"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\ChopLabHandheld" "Publisher" "ECHOSCAPE"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\ChopLabHandheld" "DisplayVersion" "2.7.0"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\ChopLabHandheld" "DisplayIcon" "$INSTDIR\choplab.ico"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\ChopLabHandheld" "UninstallString" '"$INSTDIR\Uninstall Chop Lab Handheld Handheld.exe"'
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\ChopLabHandheld" "NoModify" 1
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\ChopLabHandheld" "NoRepair" 1
SectionEnd

Section "Uninstall"
  Delete "$SMPROGRAMS\ECHOSCAPE\Chop Lab Handheld.lnk"
  RMDir "$SMPROGRAMS\ECHOSCAPE"
  Delete "$DESKTOP\Chop Lab Handheld.lnk"
  RMDir /r "$INSTDIR"
  DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\ChopLabHandheld"
  DeleteRegKey HKCU "Software\ECHOSCAPE\Chop Lab Handheld"
SectionEnd
