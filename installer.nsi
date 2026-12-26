; makensis installer.nsi   (after ninja -C build)
Unicode true
!define NAME "Spaghetti CDP"
!define VERSION "0.1.5"
!define KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\${NAME}"
!include "MUI2.nsh"
!include "x64.nsh"

Name "${NAME} ${VERSION}"
OutFile "Spaghetti-CDP-Setup-${VERSION}.exe"
InstallDir "$PROGRAMFILES64\${NAME}" ; the standalone program, notes and uninstaller
RequestExecutionLevel admin
SetCompressor /SOLID lzma
SetCompressorDictSize 64 ; the CDP programs go in twice, and are found to be the same
!define MUI_ICON "res\spaghetti.ico"

!define MUI_WELCOMEPAGE_TEXT "An early build of Spaghetti CDP for 64-bit Windows: the Composers Desktop Project sound tools, as a VST3 and as a program of its own.$\r$\n$\r$\nUnofficial.$\r$\n$\r$\nClose your DAW before going on."
!define MUI_FINISHPAGE_TEXT "Installed. Start Spaghetti CDP from the Start menu, or in your DAW re-scan plugins and add $\"Spaghetti CDP$\" to a track as an effect.$\r$\n$\r$\nLoad a WAV or record the track, pick a process, press Render. Manual.pdf in $INSTDIR says more."
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "cdp8\LICENSE"
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "This needs 64-bit Windows."
    Abort
  ${EndIf}
  SetRegView 64
FunctionEnd

Section
  SetShellVarContext all
  SetOverwrite on
  ; it was first called CDP Render, with the same plugin ID: that one has to go
  RMDir /r "$COMMONFILES64\VST3\CDP Render.vst3"
  RMDir /r "$PROGRAMFILES64\CDP Render"
  DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\CDP Render"
  SetOutPath "$COMMONFILES64\VST3\${NAME}.vst3"
  ClearErrors
  File /r /x "*.old-*" "L:\VST3-Test\${NAME}.vst3\*.*"
  IfErrors 0 +3
    MessageBox MB_ICONSTOP "The plugin could not be written. Close your DAW and run this again."
    Abort
  SetOutPath "$INSTDIR"
  File "/oname=LICENSE-CDP8.txt" "cdp8\LICENSE"
  File "LICENSE-CDP.sc.txt"
  File "LICENSE.txt"
  File "LICENSE-VST3.txt"
  File "LICENSE-runtime.txt"
  File "/oname=Read me.txt" "friend-notes.txt"
  Delete "$INSTDIR\Manual.html" ; the manual of earlier builds
  File "Manual.pdf"
  File "docs\cdp-changes.md"
  File "docs\cdp8-fixes.patch"
  ; the program without a DAW, and what it needs beside it
  ClearErrors
  File "standalone\Spaghetti CDP.exe"
  IfErrors 0 +3
    MessageBox MB_ICONSTOP "The program could not be written. Close Spaghetti CDP and run this again."
    Abort
  File /r "standalone\Resources"
  CreateShortcut "$SMPROGRAMS\${NAME}.lnk" "$INSTDIR\${NAME}.exe"
  WriteUninstaller "$INSTDIR\uninstall.exe"
  WriteRegStr HKLM "${KEY}" "DisplayName" "${NAME}"
  WriteRegStr HKLM "${KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "${KEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegDWORD HKLM "${KEY}" "NoModify" 1
  WriteRegDWORD HKLM "${KEY}" "NoRepair" 1
SectionEnd

Section "Uninstall"
  SetRegView 64
  SetShellVarContext all
  RMDir /r "$COMMONFILES64\VST3\${NAME}.vst3"
  Delete "$INSTDIR\LICENSE-CDP8.txt"
  Delete "$INSTDIR\LICENSE-CDP.sc.txt"
  Delete "$INSTDIR\LICENSE.txt"
  Delete "$INSTDIR\LICENSE-VST3.txt"
  Delete "$INSTDIR\LICENSE-runtime.txt"
  Delete "$INSTDIR\Read me.txt"
  Delete "$INSTDIR\Manual.pdf"
  Delete "$INSTDIR\cdp-changes.md"
  Delete "$INSTDIR\cdp8-fixes.patch"
  Delete "$SMPROGRAMS\${NAME}.lnk"
  Delete "$INSTDIR\${NAME}.exe"
  RMDir /r "$INSTDIR\Resources"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKLM "${KEY}"
SectionEnd
