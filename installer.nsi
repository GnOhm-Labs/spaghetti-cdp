; makensis installer.nsi   (after ninja -C build)
Unicode true
!define NAME "Spaghetti CDP"
!define VERSION "0.1.6"
!define KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\${NAME}"
!include "MUI2.nsh"
!include "x64.nsh"

Name "${NAME} ${VERSION}"
OutFile "Spaghetti-CDP-Setup-${VERSION}.exe"
InstallDir "$PROGRAMFILES64\${NAME}" ; the standalone program, notes and uninstaller
RequestExecutionLevel admin
Var VstDir ; the VST3 folder the plugin goes into
SetCompressor /SOLID lzma
SetCompressorDictSize 64 ; the CDP programs go in twice, and are found to be the same
!define MUI_ICON "res\spaghetti.ico"

!define MUI_WELCOMEPAGE_TEXT "An early build of Spaghetti CDP for 64-bit Windows: the Composers Desktop Project sound tools, as a VST3 and as a program of its own. You choose which on the way, or take both.$\r$\n$\r$\nUnofficial.$\r$\n$\r$\nClose your DAW before going on."
!define MUI_FINISHPAGE_TEXT "Installed. The standalone program is in the Start menu; for the VST3, re-scan plugins in your DAW and add $\"Spaghetti CDP$\" to a track as an effect.$\r$\n$\r$\nLoad a WAV or record the track, pick a process, press Render. Manual.pdf in $INSTDIR says more."
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "cdp8\LICENSE"
!define MUI_PAGE_CUSTOMFUNCTION_LEAVE OneAtLeast
!insertmacro MUI_PAGE_COMPONENTS
; where the program goes, the notes and uninstaller with it; not asked for the plugin alone
!define MUI_PAGE_CUSTOMFUNCTION_PRE AppOnly
!define MUI_PAGE_HEADER_TEXT "Program folder"
!define MUI_PAGE_HEADER_SUBTEXT "For the standalone program, with its manual, licences and uninstaller."
!insertmacro MUI_PAGE_DIRECTORY
!define MUI_PAGE_CUSTOMFUNCTION_PRE VstOnly
!define MUI_PAGE_HEADER_TEXT "VST3 folder"
!define MUI_PAGE_HEADER_SUBTEXT "Where your DAW looks for VST3 plugins."
!define MUI_DIRECTORYPAGE_TEXT_TOP "Leave this as it is unless your DAW scans another folder: nearly all look here. The plugin is put in it as $\"Spaghetti CDP.vst3$\"."
!define MUI_DIRECTORYPAGE_TEXT_DESTINATION "VST3 folder"
!define MUI_DIRECTORYPAGE_VARIABLE $VstDir
!insertmacro MUI_PAGE_DIRECTORY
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
  ; what was chosen the last time
  ReadRegStr $0 HKLM "${KEY}" "InstallLocation"
  ${If} $0 != ""
    StrCpy $INSTDIR $0
  ${EndIf}
  ReadRegStr $VstDir HKLM "${KEY}" "VstFolder"
  ${If} $VstDir == ""
    StrCpy $VstDir "$COMMONFILES64\VST3"
  ${EndIf}
FunctionEnd

Section "-both" ; what either of them comes with: beside the program, or in the plugin if that is all there is
  SetShellVarContext all
  SetOverwrite on
  Call NotesPlace
  ; it was first called CDP Render, with the same plugin ID: that one has to go
  RMDir /r "$COMMONFILES64\VST3\CDP Render.vst3"
  RMDir /r "$PROGRAMFILES64\CDP Render"
  DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\CDP Render"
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
SectionEnd

Section "VST3 plugin, for your DAW" SecVst
  SetOutPath "$VstDir\${NAME}.vst3"
  ClearErrors
  File /r /x "*.old-*" "L:\VST3-Test\${NAME}.vst3\*.*"
  IfErrors 0 +3
    MessageBox MB_ICONSTOP "The plugin could not be written. Close your DAW and run this again."
    Abort
  WriteRegStr HKLM "${KEY}" "VstFolder" "$VstDir"
SectionEnd

Section "Standalone program, no DAW needed" SecApp
  SetOutPath "$INSTDIR"
  ; what it needs is beside it
  ClearErrors
  File "standalone\Spaghetti CDP.exe"
  IfErrors 0 +3
    MessageBox MB_ICONSTOP "The program could not be written. Close Spaghetti CDP and run this again."
    Abort
  File /r "standalone\Resources"
  CreateShortcut "$SMPROGRAMS\${NAME}.lnk" "$INSTDIR\${NAME}.exe"
  WriteRegStr HKLM "${KEY}" "InstallLocation" "$INSTDIR"
  ; notes of a plugin installed alone before: they are beside the program now (the plugin keeps its licences)
  StrCpy $0 "$VstDir\${NAME}.vst3\Contents\Resources"
  ${If} $0 != "$INSTDIR\Resources"
    Delete "$0\Read me.txt"
    Delete "$0\cdp-changes.md"
    Delete "$0\cdp8-fixes.patch"
    Delete "$0\uninstall.exe"
  ${EndIf}
SectionEnd

Section "-remember"
  SetOutPath "$INSTDIR"
  WriteUninstaller "$INSTDIR\uninstall.exe"
  WriteRegStr HKLM "${KEY}" "DisplayName" "${NAME}"
  WriteRegStr HKLM "${KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "${KEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegDWORD HKLM "${KEY}" "NoModify" 1
  WriteRegDWORD HKLM "${KEY}" "NoRepair" 1
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecVst} "The plugin, in your VST3 folder. For Reaper, Ableton and other DAWs that load VST3."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecApp} "Spaghetti CDP as a program of its own, with a Start menu shortcut."
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Function OneAtLeast
  SectionGetFlags ${SecVst} $0
  SectionGetFlags ${SecApp} $1
  IntOp $0 $0 | $1
  IntOp $0 $0 & ${SF_SELECTED}
  ${If} $0 = 0
    MessageBox MB_ICONEXCLAMATION "Tick the VST3 plugin, the standalone program, or both."
    Abort
  ${EndIf}
FunctionEnd

Function AppOnly ; no program ticked, no program folder to ask about
  SectionGetFlags ${SecApp} $0
  IntOp $0 $0 & ${SF_SELECTED}
  ${If} $0 = 0
    Abort
  ${EndIf}
FunctionEnd

Function NotesPlace ; the plugin alone keeps them in itself, unless a program is already installed
  SectionGetFlags ${SecApp} $0
  IntOp $0 $0 & ${SF_SELECTED}
  ${If} $0 = 0
  ${AndIfNot} ${FileExists} "$INSTDIR\${NAME}.exe"
    StrCpy $INSTDIR "$VstDir\${NAME}.vst3\Contents\Resources"
  ${EndIf}
FunctionEnd

Function VstOnly ; no VST3 ticked, no VST3 folder to ask about
  SectionGetFlags ${SecVst} $0
  IntOp $0 $0 & ${SF_SELECTED}
  ${If} $0 = 0
    Abort
  ${EndIf}
FunctionEnd

Section "Uninstall"
  SetRegView 64
  SetShellVarContext all
  ReadRegStr $VstDir HKLM "${KEY}" "VstFolder"
  ${If} $VstDir == ""
    StrCpy $VstDir "$COMMONFILES64\VST3"
  ${EndIf}
  RMDir /r "$VstDir\${NAME}.vst3"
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
