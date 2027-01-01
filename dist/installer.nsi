; SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
; SPDX-FileCopyrightText: Copyright 2026 Ember contributors
; SPDX-License-Identifier: GPL-3.0-or-later

; Ember's Windows installer. Needs NSIS 3 (no extra plugins) and Windows PowerShell.
;
; 1. Put the complete program folder (ember.exe, its DLLs, LICENSE.txt, LICENSES...) in ..\bin.
; 2. In this folder:
;
;      makensis /V3 /DPRODUCT_VERSION=1.0 installer.nsi
;
;    That writes Ember-v1.0-Setup.exe here.
;
; Optional: /DBINARY_SOURCE_DIR=<folder>  the program folder, when it isn't ..\bin
;           /DVARIANT=v2                  a build for processors without AVX2: leaves the check out
;
; - Installs for the current user only: no administrator rights, nothing outside the user's folders.
; - Goes into a new or empty folder, or over an Ember that is already there. It never starts an
;   uninstaller it finds, and never touches another program's folder.
; - The uninstaller deletes the installed files by name (installer-files.ps1 lists them at compile
;   time). The player's data stays unless they tick the box, and links are never followed.
; - Silent: Setup.exe /S [/PORTABLE] [/NODESKTOP] [/D=C:\folder]. Uninstalling silently keeps data.

Unicode true
ManifestDPIAware true
ManifestSupportedOS Win10
RequestExecutionLevel user

!ifndef PRODUCT_VERSION
  !error "PRODUCT_VERSION must be defined, as in /DPRODUCT_VERSION=1.0"
!endif
!ifndef BINARY_SOURCE_DIR
  !define BINARY_SOURCE_DIR "..\bin"
!endif
!ifndef VARIANT
  !define VARIANT "v3"
!endif

!define PRODUCT_NAME "Ember"
!define PRODUCT_EXE "ember.exe"
!define PRODUCT_PUBLISHER "Ember contributors"
!define PRODUCT_WEB_SITE "https://yehsukasthelomassus.github.io/Ember-Emu/"
!define PRODUCT_ISSUES "https://github.com/YehsukasThelomassus/Ember-Emu/issues"
!define PRODUCT_RELEASES "https://github.com/YehsukasThelomassus/Ember-Emu/releases"
!define PRODUCT_APPPATH_KEY "Software\Microsoft\Windows\CurrentVersion\App Paths\${PRODUCT_EXE}"
!define PRODUCT_UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\${PRODUCT_NAME}"
!define UNINSTALLER "uninstall-ember.exe"
; In every Ember package. With ember.exe it tells an Ember folder from any other.
!define MARKER "LICENSES\Fritchii-Additional-Terms.txt"
!define DATA_NAME "ember-emu"

; EMBER_FILE_VERSION, EMBER_SWITCHES_SIZE and the macro EMBER_DELETE_FILES.
!tempfile FILE_LIST
!system 'powershell.exe -NoProfile -ExecutionPolicy Bypass -File "installer-files.ps1" -Bin "${BINARY_SOURCE_DIR}" -Version "${PRODUCT_VERSION}" -Out "${FILE_LIST}"' = 0
!include "${FILE_LIST}"
!delfile "${FILE_LIST}"

Name "${PRODUCT_NAME}"
Caption "${PRODUCT_NAME} ${PRODUCT_VERSION} Setup"
BrandingText "${PRODUCT_NAME} ${PRODUCT_VERSION}, an unofficial build based on Fritchii 6.5"
OutFile "Ember-v${PRODUCT_VERSION}-Setup.exe"
SetCompressor /SOLID lzma
SetCompressorDictSize 64
InstallDir "$LOCALAPPDATA\Programs\${PRODUCT_NAME}"
InstallDirRegKey HKCU "${PRODUCT_UNINST_KEY}" "InstallLocation"
ShowInstDetails hide
ShowUninstDetails hide

VIProductVersion "${EMBER_FILE_VERSION}"
VIAddVersionKey "ProductName" "${PRODUCT_NAME}"
VIAddVersionKey "ProductVersion" "${PRODUCT_VERSION}"
VIAddVersionKey "FileVersion" "${EMBER_FILE_VERSION}"
VIAddVersionKey "FileDescription" "${PRODUCT_NAME} Setup"
VIAddVersionKey "LegalCopyright" "GPL-3.0-or-later"

!include "MUI2.nsh"
!include "nsDialogs.nsh"
!include "LogicLib.nsh"
!include "FileFunc.nsh"
!include "WinVer.nsh"
!include "x64.nsh"

Var DesktopShortcut
Var DesktopCheckbox
Var Portable
Var PortableRadio
Var NormalRadio
Var DeleteData
Var DeleteDataCheckbox
Var DataFolder
Var FolderProblem

!define MUI_ICON "ember.ico"
!define MUI_UNICON "ember.ico"
!define MUI_ABORTWARNING
; Drawn by tools/ember/make_icon.py at twice the size. The light ground keeps the check box readable:
; Windows draws its text black whatever colour is asked for.
!define MUI_BGCOLOR "FFF8F1"
!define MUI_HEADERIMAGE
!define MUI_HEADERIMAGE_RIGHT
!define MUI_HEADERIMAGE_BITMAP "installer-header.bmp"
!define MUI_HEADERIMAGE_UNBITMAP "installer-header.bmp"
!define MUI_WELCOMEFINISHPAGE_BITMAP "installer-side.bmp"

; Installer pages: where, how, done. The GPL needs no agreement to use the program; the licenses are
; installed with it.
!define MUI_DIRECTORYPAGE_TEXT_TOP "Setup installs Ember ${PRODUCT_VERSION} for you only. An Ember that is already in the folder is updated and keeps its settings and saves."
!define MUI_PAGE_CUSTOMFUNCTION_LEAVE DirectoryLeave
!insertmacro MUI_PAGE_DIRECTORY
Page custom OptionsCreate OptionsLeave
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_TITLE "Ember is ready"
!define MUI_FINISHPAGE_TEXT "Ember comes without games, keys or firmware. You need the ones from your own console."
!define MUI_FINISHPAGE_RUN "$INSTDIR\${PRODUCT_EXE}"
!define MUI_FINISHPAGE_RUN_TEXT "Start Ember and set it up for this PC automatically"
!define MUI_FINISHPAGE_NOREBOOTSUPPORT
!insertmacro MUI_PAGE_FINISH

UninstPage custom un.DataCreate un.DataLeave
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"

; ---------------------------------------------------------------- shared by setup and uninstaller

!macro EMBER_SHARED_FUNCTIONS UN
; Waits until Ember in $INSTDIR is closed. Windows doesn't let a running program's file be written.
Function ${UN}CheckNotRunning
  Push $0
  ${Do}
    ${IfNot} ${FileExists} "$INSTDIR\${PRODUCT_EXE}"
      ${ExitDo}
    ${EndIf}
    ClearErrors
    FileOpen $0 "$INSTDIR\${PRODUCT_EXE}" a
    ${IfNot} ${Errors}
      FileClose $0
      ${ExitDo}
    ${EndIf}
    MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "Ember is running. Close it, then choose Retry." /SD IDCANCEL IDRETRY retry
    SetErrorLevel 2
    Quit
    retry:
  ${Loop}
  ClearErrors
  Pop $0
FunctionEnd
!macroend
!insertmacro EMBER_SHARED_FUNCTIONS ""
!insertmacro EMBER_SHARED_FUNCTIONS "un."

; ---------------------------------------------------------------- setup

Function .onInit
  ${IfNot} ${RunningX64}
  ${OrIfNot} ${AtLeastWin10}
    MessageBox MB_OK|MB_ICONSTOP "Ember needs 64-bit Windows 11." /SD IDOK
    SetErrorLevel 3
    Quit
  ${EndIf}
!if "${VARIANT}" != "v2"
  ; 40 is PF_AVX2_INSTRUCTIONS_AVAILABLE. Windows before build 19041 doesn't know it and says no;
  ; there Ember itself checks when it starts.
  ${If} ${AtLeastBuild} 19041
    System::Call 'kernel32::IsProcessorFeaturePresent(i 40) i .r0'
    ${If} $0 = 0
      MessageBox MB_OK|MB_ICONSTOP "Ember can't run on this PC: its processor has no AVX2.$\r$\n$\r$\nEmber is built for AMD Ryzen 5000 and newer. Nothing was installed." /SD IDOK
      SetErrorLevel 3
      Quit
    ${EndIf}
  ${EndIf}
!endif

  StrCpy $DesktopShortcut ${BST_CHECKED}
  StrCpy $Portable 0
  ; An update doesn't bring back a shortcut the player removed.
  ReadRegStr $0 HKCU "${PRODUCT_UNINST_KEY}" "InstallLocation"
  ${If} $0 != ""
  ${AndIf} ${FileExists} "$0\${PRODUCT_EXE}"
  ${AndIfNot} ${FileExists} "$DESKTOP\${PRODUCT_NAME}.lnk"
    StrCpy $DesktopShortcut ${BST_UNCHECKED}
  ${EndIf}
  ${GetParameters} $0
  ClearErrors
  ${GetOptions} $0 "/NODESKTOP" $1
  ${IfNot} ${Errors}
    StrCpy $DesktopShortcut ${BST_UNCHECKED}
  ${EndIf}
  ClearErrors
  ${GetOptions} $0 "/PORTABLE" $1
  ${IfNot} ${Errors}
    StrCpy $Portable 1
  ${EndIf}
  ClearErrors
FunctionEnd

; $FolderProblem: why Ember can't go into $INSTDIR, or empty. Fine are a folder that doesn't exist
; yet, an empty one, one with only an earlier portable Ember's data (user), and an Ember.
Function CheckFolder
  Push $0
  Push $1
  StrCpy $FolderProblem ""
  ${IfNot} ${FileExists} "$INSTDIR\${PRODUCT_EXE}"
  ${OrIfNot} ${FileExists} "$INSTDIR\${MARKER}"
    FindFirst $0 $1 "$INSTDIR\*.*"
    ${DoWhile} $1 != ""
      ${If} $1 != "."
      ${AndIf} $1 != ".."
      ${AndIf} $1 != "user"
      ${AndIf} $1 != "user.migration"
        StrCpy $FolderProblem "This folder already has other files in it:$\r$\n$INSTDIR$\r$\n$\r$\nChoose a new or empty folder, so Ember doesn't mix with another program."
        ${ExitDo}
      ${EndIf}
      FindNext $0 $1
    ${Loop}
    FindClose $0
  ${EndIf}
  ${If} $FolderProblem == ""
    ClearErrors
    CreateDirectory "$INSTDIR"
    FileOpen $0 "$INSTDIR\ember-setup.tmp" w
    ${If} ${Errors}
      StrCpy $FolderProblem "Setup can't write to this folder:$\r$\n$INSTDIR$\r$\n$\r$\nChoose a folder of your own, such as the suggested one."
    ${Else}
      FileClose $0
      Delete "$INSTDIR\ember-setup.tmp"
    ${EndIf}
    RMDir "$INSTDIR" ; only when it is empty
  ${EndIf}
  ClearErrors
  Pop $1
  Pop $0
FunctionEnd

Function DirectoryLeave
  Call CheckFolder
  ${If} $FolderProblem != ""
    MessageBox MB_OK|MB_ICONEXCLAMATION "$FolderProblem"
    Abort
  ${EndIf}
FunctionEnd

Function OptionsCreate
  !insertmacro MUI_HEADER_TEXT "Options" "Choose how Ember is set up."
  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == error
    Abort
  ${EndIf}

  ${NSD_CreateCheckBox} 0u 0u 100% 12u "Create a &desktop shortcut"
  Pop $DesktopCheckbox
  ${NSD_SetState} $DesktopCheckbox $DesktopShortcut

  ${If} ${FileExists} "$INSTDIR\user\*.*"
    ${NSD_CreateLabel} 0u 26u 100% 24u "The Ember in this folder is portable: its settings and saves are in the user folder beside it, and stay there."
    Pop $0
  ${Else}
    ${NSD_CreateLabel} 0u 26u 100% 12u "Settings and saves:"
    Pop $0
    ${NSD_CreateFirstRadioButton} 0u 40u 100% 12u "In my &Windows profile (recommended)"
    Pop $NormalRadio
    ${NSD_CreateAdditionalRadioButton} 0u 54u 100% 12u "&Portable: beside the program, to carry on a USB drive"
    Pop $PortableRadio
    ${If} $Portable = 1
      ${NSD_Check} $PortableRadio
    ${Else}
      ${NSD_Check} $NormalRadio
    ${EndIf}
  ${EndIf}
  nsDialogs::Show
FunctionEnd

Function OptionsLeave
  ${NSD_GetState} $DesktopCheckbox $DesktopShortcut
  ${IfNot} ${FileExists} "$INSTDIR\user\*.*"
    StrCpy $Portable 0
    ${NSD_GetState} $PortableRadio $0
    ${If} $0 = ${BST_CHECKED}
      StrCpy $Portable 1
    ${EndIf}
  ${EndIf}
FunctionEnd

Section "Ember" SectionEmber
  SectionIn RO

  ; A silent setup shows no pages, so the folder is checked here too.
  Call CheckFolder
  ${If} $FolderProblem != ""
    MessageBox MB_OK|MB_ICONSTOP "$FolderProblem" /SD IDOK
    SetErrorLevel 2
    Quit
  ${EndIf}
  Call CheckNotRunning

  SetOverwrite on
  SetOutPath "$INSTDIR"
  File /r /x "nx2_switches.txt" "${BINARY_SOURCE_DIR}\*"
!ifdef EMBER_SWITCHES_SIZE
  ; Like the updater: a switch file that is there may have the player's changes.
  ${IfNot} ${FileExists} "$INSTDIR\nx2_switches.txt"
    File "${BINARY_SOURCE_DIR}\nx2_switches.txt"
  ${EndIf}
!endif
  ${If} $Portable = 1
    CreateDirectory "$INSTDIR\user" ; what makes Ember portable
  ${EndIf}

  ; $OUTDIR is the folder the shortcuts start Ember in.
  CreateShortcut "$SMPROGRAMS\${PRODUCT_NAME}.lnk" "$INSTDIR\${PRODUCT_EXE}"
  ${If} $DesktopShortcut = ${BST_CHECKED}
    CreateShortcut "$DESKTOP\${PRODUCT_NAME}.lnk" "$INSTDIR\${PRODUCT_EXE}"
  ${EndIf}

  WriteUninstaller "$INSTDIR\${UNINSTALLER}"
  WriteRegStr HKCU "${PRODUCT_APPPATH_KEY}" "" "$INSTDIR\${PRODUCT_EXE}"
  WriteRegStr HKCU "${PRODUCT_UNINST_KEY}" "DisplayName" "${PRODUCT_NAME}"
  WriteRegStr HKCU "${PRODUCT_UNINST_KEY}" "DisplayVersion" "${PRODUCT_VERSION}"
  WriteRegStr HKCU "${PRODUCT_UNINST_KEY}" "DisplayIcon" "$INSTDIR\${PRODUCT_EXE}"
  WriteRegStr HKCU "${PRODUCT_UNINST_KEY}" "Publisher" "${PRODUCT_PUBLISHER}"
  WriteRegStr HKCU "${PRODUCT_UNINST_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${PRODUCT_UNINST_KEY}" "UninstallString" '"$INSTDIR\${UNINSTALLER}"'
  WriteRegStr HKCU "${PRODUCT_UNINST_KEY}" "QuietUninstallString" '"$INSTDIR\${UNINSTALLER}" /S'
  WriteRegStr HKCU "${PRODUCT_UNINST_KEY}" "URLInfoAbout" "${PRODUCT_WEB_SITE}"
  WriteRegStr HKCU "${PRODUCT_UNINST_KEY}" "HelpLink" "${PRODUCT_ISSUES}"
  WriteRegStr HKCU "${PRODUCT_UNINST_KEY}" "URLUpdateInfo" "${PRODUCT_RELEASES}"
  WriteRegDWORD HKCU "${PRODUCT_UNINST_KEY}" "NoModify" 1
  WriteRegDWORD HKCU "${PRODUCT_UNINST_KEY}" "NoRepair" 1
  SectionGetSize ${SectionEmber} $0
  WriteRegDWORD HKCU "${PRODUCT_UNINST_KEY}" "EstimatedSize" $0
SectionEnd

; ---------------------------------------------------------------- uninstaller

Function un.onInit
  StrCpy $DeleteData 0
  ; The uninstaller only works on the folder it was installed in.
  ReadRegStr $0 HKCU "${PRODUCT_UNINST_KEY}" "InstallLocation"
  ${If} $0 != $INSTDIR
    ${IfNot} ${FileExists} "$INSTDIR\${PRODUCT_EXE}"
    ${OrIfNot} ${FileExists} "$INSTDIR\${MARKER}"
      MessageBox MB_OK|MB_ICONSTOP "There is no Ember in this folder:$\r$\n$INSTDIR$\r$\n$\r$\nNothing was removed." /SD IDOK
      SetErrorLevel 2
      Quit
    ${EndIf}
  ${EndIf}
  ${If} ${FileExists} "$INSTDIR\user\*.*"
    StrCpy $DataFolder "$INSTDIR\user"
  ${Else}
    StrCpy $DataFolder "$APPDATA\${DATA_NAME}"
  ${EndIf}
FunctionEnd

Function un.DataCreate
  !insertmacro MUI_HEADER_TEXT "Uninstall Ember" "Ember will be removed from this PC."
  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == error
    Abort
  ${EndIf}
  ${NSD_CreateLabel} 0u 0u 100% 36u "Your settings, saves and installed updates stay in this folder, so a later Ember finds them again:$\r$\n$DataFolder"
  Pop $0
  ${NSD_CreateCheckBox} 0u 44u 100% 12u "Also &delete my settings, saves and everything else in that folder"
  Pop $DeleteDataCheckbox
  GetDlgItem $0 $HWNDPARENT 1
  SendMessage $0 ${WM_SETTEXT} 0 "STR:&Uninstall"
  nsDialogs::Show
FunctionEnd

Function un.DataLeave
  StrCpy $DeleteData 0
  ${NSD_GetState} $DeleteDataCheckbox $0
  ${If} $0 = ${BST_CHECKED}
    MessageBox MB_YESNO|MB_ICONEXCLAMATION|MB_DEFBUTTON2 "Delete your settings and saves for good?$\r$\n$\r$\n$DataFolder" IDYES yes
    Abort
    yes:
    StrCpy $DeleteData 1
  ${EndIf}
FunctionEnd

; Deletes the file or folder on the stack with everything in it. A link to a folder elsewhere (some
; players share one between emulators) is removed as a link; what it leads to is left alone.
Function un.DeleteTree
  Exch $0 ; path
  Push $1 ; attributes
  Push $2 ; search
  Push $3 ; name
  System::Call 'kernel32::GetFileAttributes(t r0) i .r1'
  ${If} $1 <> -1
    IntOp $2 $1 & 0x10 ; FILE_ATTRIBUTE_DIRECTORY
    IntOp $3 $1 & 0x400 ; FILE_ATTRIBUTE_REPARSE_POINT
    ${If} $2 = 0
      Delete "$0"
    ${ElseIf} $3 <> 0
      RMDir "$0"
    ${Else}
      FindFirst $2 $3 "$0\*.*"
      ${DoWhile} $3 != ""
        ${If} $3 != "."
        ${AndIf} $3 != ".."
          Push "$0\$3"
          Call un.DeleteTree
        ${EndIf}
        FindNext $2 $3
      ${Loop}
      FindClose $2
      RMDir "$0"
    ${EndIf}
  ${EndIf}
  Pop $3
  Pop $2
  Pop $1
  Pop $0
FunctionEnd

Section "Uninstall"
  Call un.CheckNotRunning
  SetOutPath "$TEMP" ; a folder that is in use can't be removed

  !insertmacro EMBER_DELETE_FILES "$INSTDIR"
  ; What the last in-app update replaced (UpdateInstaller::OldName and its other names).
  !insertmacro EMBER_DELETE_FILES "$INSTDIR\update-old"
  Delete "$INSTDIR\update-old\update-added.txt"
  Delete "$INSTDIR\update-old\update-version.txt"
  RMDir "$INSTDIR\update-old"
  RMDir "$INSTDIR\update-staging"
  Delete "$INSTDIR\update-journal.txt"
  Delete "$INSTDIR\update.lock"
!ifdef EMBER_SWITCHES_SIZE
  ; Only as it was installed: a changed one is the player's.
  ClearErrors
  FileOpen $0 "$INSTDIR\nx2_switches.txt" r
  ${IfNot} ${Errors}
    FileSeek $0 0 END $1
    FileClose $0
    ${If} $1 = ${EMBER_SWITCHES_SIZE}
    ${OrIf} $DeleteData = 1
      Delete "$INSTDIR\nx2_switches.txt"
    ${EndIf}
  ${EndIf}
!endif
  Delete "$INSTDIR\${UNINSTALLER}"

  ${If} $DeleteData = 1
    Push "$DataFolder"
    Call un.DeleteTree
    Push "$DataFolder.migration"
    Call un.DeleteTree
  ${EndIf}
  RMDir "$INSTDIR" ; stays when anything else is in it

  ; Shortcuts and entries of an Ember in another folder are not this one's.
  ReadRegStr $0 HKCU "${PRODUCT_UNINST_KEY}" "InstallLocation"
  ${If} $0 == $INSTDIR
    Delete "$SMPROGRAMS\${PRODUCT_NAME}.lnk"
    Delete "$DESKTOP\${PRODUCT_NAME}.lnk"
    DeleteRegKey HKCU "${PRODUCT_UNINST_KEY}"
    DeleteRegKey HKCU "${PRODUCT_APPPATH_KEY}"
  ${EndIf}
  SetAutoClose true
SectionEnd
