; Makes the installer, TubeXPerience-<version>-setup.exe. Needs NSIS 3 (Ubuntu package nsis).
;   makensis -DIN=<folder with TubeXPerience.exe, .ini, README.txt ...> -DOUT=<file to make> installer.nsi
; Both must be absolute, because makensis goes to the folder of this file. The version comes from the .exe.
;
; TubeXPerience keeps its settings, logs, yt-dlp and MPlayer in its own folder and replaces its own .exe
; when it updates. So it goes where the user may write without being an administrator: Local Settings\
; Application Data on XP, AppData\Local on newer Windows. Everything here is for the current user only.
;
; zlib and not lzma: 0.2 MB larger, but NSIS then has no parts under the CPL.

Unicode true
SetCompressor /SOLID zlib
RequestExecutionLevel user
ManifestDPIAware true

!getdllversion "${IN}/TubeXPerience.exe" V
!if ${V3} == 0
  !define VERSION "${V1}.${V2}"
!else
  !define VERSION "${V1}.${V2}.${V3}"
!endif

!include MUI2.nsh
!include LogicLib.nsh
!include WinVer.nsh
!include WordFunc.nsh

!define APP "TubeXPerience"
!define KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APP}"

Name "${APP}"
OutFile "${OUT}"
InstallDir "$LOCALAPPDATA\${APP}"
InstallDirRegKey HKCU "${KEY}" "InstallLocation"
BrandingText "${APP} ${VERSION}"
XPStyle on
ShowInstDetails nevershow
ShowUninstDetails nevershow

VIProductVersion "${V1}.${V2}.${V3}.${V4}"
VIAddVersionKey "ProductName" "${APP}"
VIAddVersionKey "FileDescription" "${APP} Setup"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "Copyright (C) 2026 yotoprules, GPL 3"

!define MUI_ICON "app.ico"
!define MUI_UNICON "app.ico"
!define MUI_WELCOMEFINISHPAGE_BITMAP "setup.bmp"

!define MUI_WELCOMEPAGE_TITLE "Install ${APP} ${VERSION}"
!define MUI_WELCOMEPAGE_TEXT "A YouTube client for Windows XP SP3 and newer.$\r$\n$\r$\nTubeXPerience needs yt-dlp and a player, mpv or MPlayer. If they are missing, it offers to download them when it starts, 35 to 55 MB together with two small helpers.$\r$\n$\r$\nIf TubeXPerience is already installed, your settings and sign-in stay.$\r$\n$\r$\nTubeXPerience is free software under the GNU General Public License, version 3, and comes without any warranty."
!insertmacro MUI_PAGE_WELCOME

!define MUI_DIRECTORYPAGE_TEXT_TOP "TubeXPerience keeps its settings, yt-dlp and the player in this folder, so you must be able to write to it. The suggested one always works. With yt-dlp and the player it needs up to 210 MB."
!define MUI_PAGE_CUSTOMFUNCTION_LEAVE CheckFolder
!insertmacro MUI_PAGE_DIRECTORY

!insertmacro MUI_PAGE_INSTFILES

!define MUI_FINISHPAGE_RUN "$INSTDIR\${APP}.exe"
!define MUI_FINISHPAGE_SHOWREADME ""
!define MUI_FINISHPAGE_SHOWREADME_TEXT "Put an icon on the desktop"
!define MUI_FINISHPAGE_SHOWREADME_FUNCTION DesktopIcon
!insertmacro MUI_PAGE_FINISH

UninstPage custom un.AskPage un.AskLeave
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"

Var Forget        ; 1: also remove settings and sign-in
Var ForgetBox

; ---------------------------------------------------------------- checks

; Windows does not let anyone write to a program that is running. After an update of itself, the running one
; is called TubeXPerience.old.exe until it is closed.
!macro CLOSED un
Function ${un}CanWrite                   ; a file name on the stack, becomes 1 or 0. No file counts as 1.
  Exch $0
  ${If} ${FileExists} "$0"
    ClearErrors
    FileOpen $0 "$0" a
    ${If} ${Errors}                      ; reading it also clears it
      StrCpy $0 0
    ${Else}
      FileClose $0
      StrCpy $0 1
    ${EndIf}
  ${Else}
    StrCpy $0 1
  ${EndIf}
  Exch $0
FunctionEnd

Function ${un}WaitUntilClosed
  Push $0
  Push $1
  again:
    Push "$INSTDIR\${APP}.exe"
    Call ${un}CanWrite
    Pop $0
    Push "$INSTDIR\${APP}.old.exe"
    Call ${un}CanWrite
    Pop $1
    ${If} $0 = 0
    ${OrIf} $1 = 0
      MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "TubeXPerience is still running. Please close it, then press Retry." /SD IDCANCEL IDRETRY again
      SetErrorLevel 2
      Quit
    ${EndIf}
  Pop $1
  Pop $0
FunctionEnd
!macroend
!insertmacro CLOSED ""
!insertmacro CLOSED "un."

Function .onInit
  StrCpy $0 1
  ${If} ${IsWinXP}
  ${AndIfNot} ${AtLeastServicePack} 3
    StrCpy $0 0
  ${EndIf}
  ${IfNot} ${AtLeastWinXP}
  ${OrIf} $0 = 0
    MessageBox MB_OK|MB_ICONSTOP "TubeXPerience needs Windows XP with Service Pack 3, or a newer Windows." /SD IDOK
    Quit
  ${EndIf}
  System::Call 'kernel32::IsProcessorFeaturePresent(i 10) i .r0'      ; PF_XMMI64_INSTRUCTIONS_AVAILABLE
  ${If} $0 = 0
    MessageBox MB_OK|MB_ICONSTOP "TubeXPerience needs a processor with SSE2, such as a Pentium 4." /SD IDOK
    Quit
  ${EndIf}
FunctionEnd

; Pushes "" if TubeXPerience can live in $INSTDIR, or else why not. Leaves no trace.
Function FolderFault
  Push $0
  Push $1
  Push $2
  StrCpy $2 ""
  ; The uninstaller removes folders such as mplayer, so they must not be someone else's.
  ${If} ${FileExists} "$INSTDIR\*.*"
  ${AndIfNot} ${FileExists} "$INSTDIR\${APP}.exe"
  ${AndIfNot} ${FileExists} "$INSTDIR\${APP}.ini"
    FindFirst $0 $1 "$INSTDIR\*.*"
    ${DoWhile} $1 != ""
      ${If} $1 != "."
      ${AndIf} $1 != ".."
        StrCpy $2 "There are other files in this folder. Please choose an empty or new one, for example $INSTDIR\${APP}."
        ${ExitDo}
      ${EndIf}
      FindNext $0 $1
    ${Loop}
    FindClose $0
  ${EndIf}
  ${If} $2 == ""
    StrCpy $1 0
    ${IfNot} ${FileExists} "$INSTDIR\*.*"
      StrCpy $1 1
      CreateDirectory "$INSTDIR"
    ${EndIf}
    ClearErrors
    FileOpen $0 "$INSTDIR\${APP}.test" w
    ${If} ${Errors}
      StrCpy $2 "You can't write to this folder. TubeXPerience would not be able to keep its settings there or update itself. Please choose another one."
    ${Else}
      FileClose $0
      Delete "$INSTDIR\${APP}.test"
    ${EndIf}
    ${If} $1 = 1
      RMDir "$INSTDIR"
    ${EndIf}
  ${EndIf}
  StrCpy $0 $2
  Pop $2
  Pop $1
  Exch $0
FunctionEnd

Function CheckFolder
  Call FolderFault
  Pop $0
  ${If} $0 != ""
    MessageBox MB_OK|MB_ICONEXCLAMATION "$0"
    Abort
  ${EndIf}
FunctionEnd

; ---------------------------------------------------------------- install

Section
  Call FolderFault                       ; again, as a silent installation has no pages
  Pop $0
  ${If} $0 != ""
    SetErrorLevel 2
    Abort "$0"
  ${EndIf}
  Call WaitUntilClosed

  ; It updates itself, so the installed one can be newer than this file.
  ${If} ${FileExists} "$INSTDIR\${APP}.exe"
    GetDLLVersion "$INSTDIR\${APP}.exe" $0 $1
    IntOp $2 $0 >> 16
    IntOp $3 $0 & 0xFFFF
    IntOp $4 $1 >> 16
    IntOp $5 $1 & 0xFFFF
    ${VersionCompare} "$2.$3.$4.$5" "${V1}.${V2}.${V3}.${V4}" $0
    ${If} $0 = 1
      StrCpy $0 "$2.$3"
      ${IfThen} $4 <> 0 ${|} StrCpy $0 "$0.$4" ${|}
      MessageBox MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2 "A newer TubeXPerience, $0, is already installed. Replace it with ${VERSION}?" /SD IDNO IDYES +3
      SetErrorLevel 2
      Quit
    ${EndIf}
  ${EndIf}

  SetOutPath "$INSTDIR"
  SetOverwrite on
  File "${IN}/${APP}.exe"
  File "${IN}/README.txt"
  File "${IN}/LICENSE"
  File "${IN}/COPYRIGHT.txt"
  File "${IN}/THIRD-PARTY.txt"
  SetOverwrite off                       ; the user's settings
  File "${IN}/${APP}.ini"
  SetOverwrite on
  Delete "$INSTDIR\${APP}.old.exe"
  WriteUninstaller "$INSTDIR\uninstall.exe"

  CreateDirectory "$SMPROGRAMS\${APP}"
  CreateShortCut "$SMPROGRAMS\${APP}\${APP}.lnk" "$INSTDIR\${APP}.exe"
  CreateShortCut "$SMPROGRAMS\${APP}\Manual.lnk" "$INSTDIR\README.txt"
  CreateShortCut "$SMPROGRAMS\${APP}\Settings and logs.lnk" "$INSTDIR"
  CreateShortCut "$SMPROGRAMS\${APP}\Uninstall.lnk" "$INSTDIR\uninstall.exe"

  ; No version here: TubeXPerience updates itself and would leave an old number behind.
  WriteRegStr HKCU "${KEY}" "DisplayName" "${APP}"
  WriteRegStr HKCU "${KEY}" "DisplayIcon" "$INSTDIR\${APP}.exe"
  WriteRegStr HKCU "${KEY}" "Publisher" "yotoprules"
  WriteRegStr HKCU "${KEY}" "URLInfoAbout" "https://github.com/yotoprules/TubeXPerience"
  WriteRegStr HKCU "${KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${KEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegStr HKCU "${KEY}" "QuietUninstallString" '"$INSTDIR\uninstall.exe" /S'
  WriteRegDWORD HKCU "${KEY}" "NoModify" 1
  WriteRegDWORD HKCU "${KEY}" "NoRepair" 1
SectionEnd

Function DesktopIcon
  SetOutPath "$INSTDIR"                  ; becomes the folder that the icon starts it in
  CreateShortCut "$DESKTOP\${APP}.lnk" "$INSTDIR\${APP}.exe"
FunctionEnd

; ---------------------------------------------------------------- uninstall

Function un.onInit
  StrCpy $Forget 0                       ; a silent one keeps them
FunctionEnd

Function un.AskPage
  !insertmacro MUI_HEADER_TEXT "Uninstall ${APP}" "Remove ${APP} from this computer."
  nsDialogs::Create 1018
  Pop $0
  ${NSD_CreateLabel} 0 0 100% 36u "This removes TubeXPerience, its logs, and the yt-dlp, MPlayer, mpv and helpers that it downloaded, from:$\r$\n$INSTDIR"
  Pop $0
  ${NSD_CreateCheckbox} 0 46u 100% 12u "Also remove my settings, sign-in and watch positions"
  Pop $ForgetBox
  ${NSD_CreateLabel} 12u 60u 95% 36u "If you leave this off, they are there again when you install TubeXPerience again. If you tick it, any other copy of TubeXPerience that you use on this PC is signed out too."
  Pop $0
  GetDlgItem $0 $HWNDPARENT 1
  SendMessage $0 ${WM_SETTEXT} 0 "STR:Uninstall"
  nsDialogs::Show
FunctionEnd

Function un.AskLeave
  ${NSD_GetState} $ForgetBox $Forget
FunctionEnd

Section "Uninstall"
  Call un.WaitUntilClosed

  ; Out of the taskbar, unless it belongs to another copy. The program knows how.
  ${If} ${FileExists} "$INSTDIR\${APP}.exe"
    ExecWait '"$INSTDIR\${APP}.exe" /removetoolbar'
  ${EndIf}

  ; Only what TubeXPerience puts there, never the whole folder.
  Delete "$INSTDIR\${APP}.exe"
  Delete "$INSTDIR\${APP}.old.exe"
  Delete "$INSTDIR\qjs.exe"             ; 0.18 kept these here
  Delete "$INSTDIR\join.exe"
  Delete "$INSTDIR\qjs-*.cache"
  Delete "$INSTDIR\README.txt"
  Delete "$INSTDIR\LICENSE"
  Delete "$INSTDIR\COPYRIGHT.txt"
  Delete "$INSTDIR\THIRD-PARTY.txt"
  Delete "$INSTDIR\*.download"           ; of a download that was cut off
  RMDir /r "$INSTDIR\${APP}.new"
  !macro TOOL name
    RMDir /r "$INSTDIR\${name}"
    RMDir /r "$INSTDIR\${name}.new"
    ; mplayer-old, mplayer-old2 and so on, which updates.h keeps
    RMDir /r "$INSTDIR\${name}-old"
    ${For} $1 2 9
      RMDir /r "$INSTDIR\${name}-old$1"
    ${Next}
  !macroend
  !insertmacro TOOL "yt-dlp_x86_winXP"
  !insertmacro TOOL "yt-dlp_win7"
  !insertmacro TOOL "yt-dlp_win"
  !insertmacro TOOL "mplayer"
  !insertmacro TOOL "mpv"
  !insertmacro TOOL "helpers"
  RMDir /r "$INSTDIR\logs"
  ${If} $Forget = 1
    Delete "$INSTDIR\${APP}.ini"
    RMDir /r "$APPDATA\${APP}"
  ${EndIf}

  Delete "$DESKTOP\${APP}.lnk"
  Delete "$SMPROGRAMS\${APP}\${APP}.lnk"
  Delete "$SMPROGRAMS\${APP}\Manual.lnk"
  Delete "$SMPROGRAMS\${APP}\Settings and logs.lnk"
  Delete "$SMPROGRAMS\${APP}\Uninstall.lnk"
  RMDir "$SMPROGRAMS\${APP}"
  DeleteRegKey HKCU "${KEY}"
  Delete "$INSTDIR\uninstall.exe"
  SetOutPath "$TEMP"
  RMDir "$INSTDIR"                       ; only if nothing is left in it
SectionEnd
