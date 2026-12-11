Unicode true
!include "MUI2.nsh"
Name "Chop Lab"
OutFile "dist/ChopLab-Setup-1.0.0.exe"
InstallDir "$LOCALAPPDATA\Programs\Chop Lab"
InstallDirRegKey HKCU "Software\ECHOSCAPE\Chop Lab" "InstallDir"
RequestExecutionLevel user
SetCompressor /SOLID lzma
!define MUI_ICON "build/icon.ico"
!define MUI_UNICON "build/icon.ico"
!define MUI_FINISHPAGE_RUN "$INSTDIR\Chop Lab.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Open Chop Lab"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
VIProductVersion "1.0.0.0"
VIAddVersionKey "ProductName" "Chop Lab"
VIAddVersionKey "CompanyName" "ECHOSCAPE"
VIAddVersionKey "FileDescription" "Chop Lab installer"
VIAddVersionKey "FileVersion" "1.0.0"
VIAddVersionKey "LegalCopyright" "ECHOSCAPE"

Section "Install"
  SetOutPath "$INSTDIR"
  File /r "dist/win-unpacked/*"
  WriteUninstaller "$INSTDIR\Uninstall Chop Lab.exe"
  CreateDirectory "$SMPROGRAMS\ECHOSCAPE"
  CreateShortCut "$SMPROGRAMS\ECHOSCAPE\Chop Lab.lnk" "$INSTDIR\Chop Lab.exe" "" "$INSTDIR\choplab.ico"
  CreateShortCut "$DESKTOP\Chop Lab.lnk" "$INSTDIR\Chop Lab.exe" "" "$INSTDIR\choplab.ico"
  WriteRegStr HKCU "Software\ECHOSCAPE\Chop Lab" "InstallDir" "$INSTDIR"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\ChopLab" "DisplayName" "Chop Lab"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\ChopLab" "Publisher" "ECHOSCAPE"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\ChopLab" "DisplayVersion" "1.0.0"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\ChopLab" "DisplayIcon" "$INSTDIR\choplab.ico"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\ChopLab" "UninstallString" '"$INSTDIR\Uninstall Chop Lab.exe"'
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\ChopLab" "NoModify" 1
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\ChopLab" "NoRepair" 1
SectionEnd

Section "Uninstall"
  Delete "$SMPROGRAMS\ECHOSCAPE\Chop Lab.lnk"
  RMDir "$SMPROGRAMS\ECHOSCAPE"
  Delete "$DESKTOP\Chop Lab.lnk"
  RMDir /r "$INSTDIR"
  DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\ChopLab"
  DeleteRegKey HKCU "Software\ECHOSCAPE\Chop Lab"
SectionEnd
