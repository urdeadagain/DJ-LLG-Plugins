Unicode true
SetCompressor /SOLID lzma
!include MUI2.nsh
!include x64.nsh
!include nsDialogs.nsh
!include LogicLib.nsh
!define APP "LLG BackLine"
!define VER "0.3.0"
!define UKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\LLG BackLine"
Name "${APP}"
OutFile "..\out\LLG_BackLine_Setup.exe"
InstallDir "$PROGRAMFILES64\LLG BackLine"
RequestExecutionLevel admin
ManifestDPIAware true
BrandingText "DJ LLG  |  www.djllg.com"
VIProductVersion "0.3.0.0"
VIAddVersionKey ProductName "${APP}"
VIAddVersionKey CompanyName "DJ LLG"
VIAddVersionKey FileDescription "${APP} Setup"
VIAddVersionKey FileVersion "${VER}"
VIAddVersionKey LegalCopyright "DJ LLG"
!define MUI_ICON icon.ico
!define MUI_UNICON icon.ico
!define MUI_BGCOLOR 050505
!define MUI_TEXTCOLOR FFFFFF
!define MUI_HEADERIMAGE
!define MUI_HEADERIMAGE_RIGHT
!define MUI_HEADERIMAGE_BITMAP head.bmp
!define MUI_HEADERIMAGE_UNBITMAP head.bmp
!define MUI_WELCOMEFINISHPAGE_BITMAP side.bmp
!define MUI_UNWELCOMEFINISHPAGE_BITMAP side.bmp
!define MUI_ABORTWARNING
Var DAW
Var Found
Var Steps
Var List
Var Vst
!define MUI_WELCOMEPAGE_TITLE "Install LLG BackLine"
!define MUI_WELCOMEPAGE_TEXT "Writes chords, bass, melodies and drums, with or without audio, inside your DAW or on its own.$\r$\n$\r$\nClose your DAW before you carry on, then press Next."
!insertmacro MUI_PAGE_WELCOME
Page custom DawPage DawLeave
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_TITLE "LLG BackLine is installed"
!define MUI_FINISHPAGE_TEXT_LARGE
!define MUI_FINISHPAGE_TEXT "$Steps"
!define MUI_FINISHPAGE_RUN
!define MUI_FINISHPAGE_RUN_TEXT "Open the standalone app now"
!define MUI_FINISHPAGE_RUN_NOTCHECKED
!define MUI_FINISHPAGE_RUN_FUNCTION RunApp
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE English

; start through Explorer so the app is not elevated: Windows blocks drag and drop into elevated apps
Function RunApp
  Exec '"$WINDIR\explorer.exe" "$INSTDIR\LLG BackLine.exe"'
FunctionEnd

!macro Look PATH NAME
  FindFirst $R0 $R1 "${PATH}"
  ${If} $R1 != ""
    ${If} $Found == ""
      StrCpy $Found "${NAME}"
      StrCpy $DAW "${NAME}"
    ${ElseIf} $R9 != "${NAME}"
      StrCpy $Found "$Found, ${NAME}"
    ${EndIf}
    StrCpy $R9 "${NAME}"
  ${EndIf}
  FindClose $R0
!macroend

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "LLG BackLine needs 64-bit Windows." /SD IDOK
    Abort
  ${EndIf}
  SetRegView 64
  SetShellVarContext all
  StrCpy $Vst "$COMMONFILES64\VST3\LLG BackLine.vst3"
  StrCpy $Found ""
  StrCpy $DAW ""
  StrCpy $R9 ""
  !insertmacro Look "$APPDATA\Ableton\Live*" "Ableton Live"
  !insertmacro Look "$PROGRAMFILES64\Image-Line\FL Studio*" "FL Studio"
  !insertmacro Look "$PROGRAMFILES64\Steinberg\Cubase*" "Cubase or Nuendo"
  !insertmacro Look "$PROGRAMFILES64\Steinberg\Nuendo*" "Cubase or Nuendo"
  !insertmacro Look "$PROGRAMFILES64\PreSonus\Studio One*" "Studio One / Fender Studio Pro"
  !insertmacro Look "$PROGRAMFILES64\Fender\*Studio Pro*" "Studio One / Fender Studio Pro"
  !insertmacro Look "$PROGRAMFILES64\Bitwig Studio*" "Bitwig Studio"
  !insertmacro Look "$PROGRAMFILES64\REAPER*" "REAPER"
  !insertmacro Look "$PROGRAMFILES64\Propellerhead\Reason*" "Reason"
  !insertmacro Look "$PROGRAMFILES64\Reason Studios\Reason*" "Reason"
  !insertmacro Look "$PROGRAMFILES64\Cakewalk\Cakewalk*" "Cakewalk / Sonar"
  !insertmacro Look "$PROGRAMFILES64\Cakewalk\Sonar*" "Cakewalk / Sonar"
  !insertmacro Look "$PROGRAMFILES64\MOTU\Digital Performer*" "Digital Performer"
  !insertmacro Look "$PROGRAMFILES64\Tracktion\Waveform*" "Waveform"
  !insertmacro Look "$PROGRAMFILES64\Acoustica Mixcraft*" "Mixcraft"
  !insertmacro Look "$PROGRAMFILES64\Acoustica\Mixcraft*" "Mixcraft"
  !insertmacro Look "$PROGRAMFILES64\MAGIX\Samplitude*" "Samplitude"
  !insertmacro Look "$PROGRAMFILES64\Mixbus*" "Mixbus"
  !insertmacro Look "$PROGRAMFILES64\Ardour*" "Ardour"
  !insertmacro Look "$PROGRAMFILES64\Renoise*" "Renoise"
  !insertmacro Look "$PROGRAMFILES64\Adobe\Adobe Audition*" "Adobe Audition"
  !insertmacro Look "$PROGRAMFILES64\Avid\Pro Tools*" "Pro Tools"
  ${If} $DAW == ""
    StrCpy $DAW "Another DAW"
  ${EndIf}
FunctionEnd

Function DawPage
  !insertmacro MUI_HEADER_TEXT "Which DAW do you mainly use?" "This sets the instructions you get at the end."
  nsDialogs::Create 1018
  Pop $0
  ${If} $Found == ""
    ${NSD_CreateLabel} 0 0 100% 12u "Pick your DAW:"
  ${Else}
    ${NSD_CreateLabel} 0 0 100% 18u "Found on this PC: $Found.$\r$\nPick the one you mainly use:"
  ${EndIf}
  Pop $0
  ${NSD_CreateDropList} 0 22u 60% 150u ""
  Pop $List
  ${NSD_CB_AddString} $List "Ableton Live"
  ${NSD_CB_AddString} $List "FL Studio"
  ${NSD_CB_AddString} $List "Cubase or Nuendo"
  ${NSD_CB_AddString} $List "Studio One / Fender Studio Pro"
  ${NSD_CB_AddString} $List "Bitwig Studio"
  ${NSD_CB_AddString} $List "REAPER"
  ${NSD_CB_AddString} $List "Reason"
  ${NSD_CB_AddString} $List "Cakewalk / Sonar"
  ${NSD_CB_AddString} $List "Digital Performer"
  ${NSD_CB_AddString} $List "Waveform"
  ${NSD_CB_AddString} $List "Mixcraft"
  ${NSD_CB_AddString} $List "Samplitude"
  ${NSD_CB_AddString} $List "Mixbus"
  ${NSD_CB_AddString} $List "Ardour"
  ${NSD_CB_AddString} $List "Renoise"
  ${NSD_CB_AddString} $List "Adobe Audition"
  ${NSD_CB_AddString} $List "Pro Tools"
  ${NSD_CB_AddString} $List "Another DAW"
  ${NSD_CB_AddString} $List "No DAW, just the standalone app"
  ${NSD_CB_SelectString} $List $DAW
  ${NSD_CreateLabel} 0 50u 100% 40u "The plugin goes in the standard Windows VST3 folder, which every VST3 DAW on this PC can use:$\r$\n$Vst"
  Pop $0
  ${NSD_CreateLabel} 0 92u 100% 24u "The standalone app goes in $INSTDIR and gets a Start menu shortcut."
  Pop $0
  nsDialogs::Show
FunctionEnd
Function DawLeave
  ${NSD_GetText} $List $DAW
FunctionEnd

Function MakeSteps
  ${If} $DAW == "Ableton Live"
    StrCpy $Steps "In Ableton Live:$\r$\n$\r$\n1. Open Settings, then Plug-Ins.$\r$\n2. Turn on VST3 System Folders and press Rescan.$\r$\n3. Find LLG BackLine under Plug-Ins and drop it on an audio track."
  ${ElseIf} $DAW == "FL Studio"
    StrCpy $Steps "In FL Studio:$\r$\n$\r$\n1. Open Options, then Manage plugins.$\r$\n2. Press Find installed plugins.$\r$\n3. Load LLG BackLine as an effect on a mixer track."
  ${ElseIf} $DAW == "Cubase or Nuendo"
    StrCpy $Steps "In Cubase or Nuendo:$\r$\n$\r$\n1. Start it. New VST3 plugins are found at start-up.$\r$\n2. Add LLG BackLine as an insert on an audio track.$\r$\n3. If it's missing, rescan from the VST Plug-in Manager."
  ${ElseIf} $DAW == "Studio One / Fender Studio Pro"
    StrCpy $Steps "In Studio One or Fender Studio Pro:$\r$\n$\r$\n1. Start it. New VST3 plugins are found at start-up.$\r$\n2. Drag LLG BackLine from the effects list to an audio track."
  ${ElseIf} $DAW == "Bitwig Studio"
    StrCpy $Steps "In Bitwig Studio:$\r$\n$\r$\n1. Start it and let it finish scanning.$\r$\n2. Add LLG BackLine to an audio track."
  ${ElseIf} $DAW == "REAPER"
    StrCpy $Steps "In REAPER:$\r$\n$\r$\n1. Start it. New plugins are scanned at start-up.$\r$\n2. Add LLG BackLine from the track's FX window.$\r$\n3. If it's missing, re-scan from Preferences, Plug-ins, VST."
  ${ElseIf} $DAW == "Reason"
    StrCpy $Steps "In Reason:$\r$\n$\r$\n1. Start it and let it finish scanning.$\r$\n2. Add LLG BackLine as an effect on an audio track."
  ${ElseIf} $DAW == "Pro Tools"
    StrCpy $Steps "Pro Tools uses its own plugin format (AAX), so it can't load this one.$\r$\n$\r$\nUse the standalone app from the Start menu: drop a loop in, pick an idea, then drag the MIDI or WAV into Pro Tools."
  ${ElseIf} $DAW == "Another DAW"
    StrCpy $Steps "In your DAW:$\r$\n$\r$\n1. Rescan your VST3 plugins.$\r$\n2. Add LLG BackLine as an effect on an audio track."
  ${ElseIf} $DAW != "No DAW, just the standalone app"
    StrCpy $Steps "In $DAW:$\r$\n$\r$\n1. Start it and let it scan for new VST3 plugins, or rescan from its plugin settings.$\r$\n2. Add LLG BackLine as an effect on an audio track."
  ${Else}
    StrCpy $Steps "Open LLG BackLine from the Start menu, drop a loop in and pick an idea. Then drag the MIDI or WAV where you want it."
  ${EndIf}
FunctionEnd

Section
  SetRegView 64
  SetShellVarContext all
  ; a loaded plugin can't be replaced, so check before touching anything
  retry:
  IfFileExists "$Vst\Contents\x86_64-win\LLG BackLine.vst3" 0 free
  ClearErrors
  FileOpen $0 "$Vst\Contents\x86_64-win\LLG BackLine.vst3" a
  IfErrors 0 closeit
  MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "LLG BackLine is in use. Close your DAW, then press Retry." /SD IDCANCEL IDRETRY retry
  SetErrorLevel 2
  Abort "Cancelled. Nothing was changed."
  closeit:
  FileClose $0
  free:
  DetailPrint "Installing the plugin"
  RMDir /r "$Vst"
  ClearErrors
  SetOutPath "$Vst"
  File /r "..\pkg\LLG BackLine\LLG BackLine.vst3\*.*"
  SetOutPath "$INSTDIR"
  File "..\pkg\LLG BackLine\LLG BackLine.exe"
  File "..\pkg\LLG BackLine\LICENCES.txt"
  File "..\pkg\LLG BackLine\READ ME.txt"
  File "..\pkg\LLG BackLine\Apache-2.0.txt"
  File "..\pkg\LLG BackLine\GPL-3.0.txt"
  File "..\pkg\LLG BackLine\LLG BackLine User Guide.pdf"
  IfErrors 0 good
  MessageBox MB_ICONSTOP "Some files could not be written. Close your DAW and the LLG BackLine app, then run this again." /SD IDOK
  SetErrorLevel 3
  Abort "Installation did not finish."
  good:
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortCut "$SMPROGRAMS\LLG BackLine.lnk" "$INSTDIR\LLG BackLine.exe"
  CreateShortCut "$SMPROGRAMS\LLG BackLine User Guide.lnk" "$INSTDIR\LLG BackLine User Guide.pdf"
  WriteRegStr HKLM "${UKEY}" DisplayName "${APP}"
  WriteRegStr HKLM "${UKEY}" DisplayVersion "${VER}"
  WriteRegStr HKLM "${UKEY}" Publisher "DJ LLG"
  WriteRegStr HKLM "${UKEY}" URLInfoAbout "https://www.djllg.com"
  WriteRegStr HKLM "${UKEY}" DisplayIcon "$INSTDIR\LLG BackLine.exe"
  WriteRegStr HKLM "${UKEY}" UninstallString '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKLM "${UKEY}" QuietUninstallString '"$INSTDIR\Uninstall.exe" /S'
  WriteRegDWORD HKLM "${UKEY}" NoModify 1
  WriteRegDWORD HKLM "${UKEY}" NoRepair 1
  SectionGetSize 0 $0
  WriteRegDWORD HKLM "${UKEY}" EstimatedSize $0
  Call MakeSteps
SectionEnd

Section Uninstall
  SetRegView 64
  SetShellVarContext all
  StrCpy $Vst "$COMMONFILES64\VST3\LLG BackLine.vst3"
  IfFileExists "$Vst\Contents\x86_64-win\LLG BackLine.vst3" 0 gone
  ClearErrors
  FileOpen $0 "$Vst\Contents\x86_64-win\LLG BackLine.vst3" a
  IfErrors 0 ok
  MessageBox MB_ICONEXCLAMATION "LLG BackLine is in use. Close your DAW, then uninstall again." /SD IDOK
  SetErrorLevel 2
  Abort
  ok:
  FileClose $0
  RMDir /r "$Vst"
  gone:
  Delete "$INSTDIR\LLG BackLine.exe"
  Delete "$INSTDIR\LICENCES.txt"
  Delete "$INSTDIR\READ ME.txt"
  Delete "$INSTDIR\Apache-2.0.txt"
  Delete "$INSTDIR\GPL-3.0.txt"
  Delete "$INSTDIR\LLG BackLine User Guide.pdf"
  Delete "$SMPROGRAMS\LLG BackLine User Guide.lnk"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\LLG BackLine.lnk"
  DeleteRegKey HKLM "${UKEY}"
  ; recordings and exported MIDI in the user's AppData are deliberately left alone
SectionEnd
