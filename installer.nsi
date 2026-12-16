; amd-smi-windows NSIS installer
; build:  makensis installer.nsi   ->   amd-smi-windows-setup-<ver>.exe

!include "MUI2.nsh"
!include "nsDialogs.nsh"
!include "LogicLib.nsh"

Name "amd-smi-windows"
!define /ifndef VERSION "1.0.0"
VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "amd-smi-windows"
VIAddVersionKey "FileDescription" "amd-smi for Windows (ADLX/HIP based) - installer"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "MIT License"

Unicode True
; output the installer next to the exe it packages, under dist/v<VERSION>/
OutFile "dist\v${VERSION}\amd-smi-windows-setup-${VERSION}.exe"
RequestExecutionLevel admin

; ---------------- interface ----------------
!define MUI_WELCOMEPAGE_TITLE "amd-smi-windows ${VERSION} Setup"
!define MUI_WELCOMEPAGE_TEXT "amd-smi for Windows - an nvidia-smi style GPU management tool built on AMD ADLX + HIP.$\r$\n$\r$\nWorks with just the AMD driver installed - no ROCm / HIP SDK needed.$\r$\nIf ROCm is present, amd-smi is installed next to it; otherwise into your user profile.$\r$\n$\r$\nClick Next to continue."
!insertmacro MUI_PAGE_WELCOME
Page custom UpgradePageShow UpgradePageLeave
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\amd-smi.exe"
!define MUI_FINISHPAGE_RUN_PARAMETERS "-L"
!define MUI_FINISHPAGE_RUN_TEXT "Run 'amd-smi -L' now"
!define MUI_FINISHPAGE_SHOW_README "$INSTDIR\README.md"
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Var HIPROOT
Var HIPBIN
Var OLDDIR          ; previous install folder (from HKCU\Software\amd-smi-windows)
Var OLDDIR_VER      ; previous DisplayVersion (for the notice text)

; ---------------- upgrade notice page ----------------
; Shown only when an older amd-smi lives in a different folder than the new
; install target: the old copy will be removed before installing.
Function UpgradePageShow
  StrCmp $OLDDIR "" 0 +2
    Abort                                  ; nothing to clean up - skip the page
  !insertmacro MUI_HEADER_TEXT "Upgrade: remove the previous installation" \
      "amd-smi-windows is already installed in another folder."
  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == error
    Abort
  ${EndIf}
  ${NSD_CreateLabel} 0 0 100% 24u "Setup found an existing amd-smi installation in a different folder:"
  Pop $0
  ${NSD_CreateLabel} 0 26u 100% 24u "$OLDDIR"
  Pop $0
  ${NSD_CreateLabel} 0 56u 100% 24u "$OLDDIR_VER"
  Pop $0
  ${NSD_CreateLabel} 0 84u 100% 56u "The old files, its uninstaller and its PATH entry will be deleted before the new version is installed into:$\r$\n$\r$\n$INSTDIR$\r$\n$\r$\nClick Next to continue, or Cancel to abort."
  Pop $0
  nsDialogs::Show
FunctionEnd

Function UpgradePageLeave
  ; nothing to validate
FunctionEnd

; ---------------- HIP / ROCm detection ----------------
; Finds the highest-version folder under %ProgramFiles%\AMD\ROCm that has a
; bin\ subdir. Pushes the path (or "") onto the stack.
Function FindHipRoot
  ; 1. registry hint
  ReadRegStr $0 HKLM "SOFTWARE\Advanced Micro Devices\ROCm" "InstallDir"
  StrCmp $0 "" TryKnown
  IfFileExists "$0\bin\*.*" 0 TryKnown
    Push $0
    Return
  ; 2. probe known ROCm version folders, highest first
  TryKnown:
  StrCpy $9 ""
  ; unrolled: check each known version, keep the highest that exists
  StrCpy $2 "7.2"
  Call TryVer
  StrCpy $2 "7.1"
  Call TryVer
  StrCpy $2 "7.0"
  Call TryVer
  StrCpy $2 "6.4"
  Call TryVer
  StrCpy $2 "6.3"
  Call TryVer
  StrCpy $2 "6.2"
  Call TryVer
  StrCmp $9 "" TryScan
    Push "C:\Program Files\AMD\ROCm\$9"
    Return
  ; 3. fallback: directory scan (FindFirst/FindNext)
  TryScan:
  StrCpy $1 0
  StrCpy $2 ""
  FindFirst $1 $2 "C:\Program Files\AMD\ROCm\*.*"
  StrCmp $1 0 ScanDone
  ScanLoop:
  StrCmp $2 "" ScanDone
  StrCmp $2 "." ScanNext
  StrCmp $2 ".." ScanNext
  IfFileExists "C:\Program Files\AMD\ROCm\$2\bin\*.*" 0 ScanNext
    Push $2
    Push $9
    Call VerGt
    StrCmp $R0 "1" 0 ScanNext
    StrCpy $9 $2
  ScanNext:
  FindNext $1 $2
  Goto ScanLoop
  ScanDone:
  FindClose $1
  StrCmp $9 "" RetEmpty
    Push "C:\Program Files\AMD\ROCm\$9"
    Return
  RetEmpty:
  Push ""
  Return
FunctionEnd

; TryVer: $2 = version folder name to test; if it exists and is > $9, update $9.
Function TryVer
  IfFileExists "C:\Program Files\AMD\ROCm\$2\bin\*.*" 0 TryVerDone
    Push $2
    Push $9
    Call VerGt
    StrCmp $R0 "1" 0 TryVerDone
    StrCpy $9 $2
  TryVerDone:
  Return
FunctionEnd

; VerGt: stack a, b (dotted version strings, e.g. "7.10" vs "7.2").
; $R0 = "1" if a > b, else "0". Numeric per-component compare.
Function VerGt
  Exch $R2      ; b
  Exch
  Exch $R1      ; a
  Push $0
  Push $3
  Push $4
  Push $5
  StrCpy $3 0    ; number from a
  StrCpy $4 0    ; number from b
  StrCpy $5 0    ; scan index
  CmpLoop:
  StrCpy $0 $R1 1 $5
  StrCmp $0 "" CmpFinish
  StrCmp $0 "." ADigit
    IntOp $3 $3 * 10
    IntOp $3 $3 + $0
    IntOp $3 $3 - 48
    IntOp $5 $5 + 1
    Goto CmpLoop
  ADigit:
  StrCpy $0 $R2 1 $5
  StrCmp $0 "" CmpFinish
  StrCmp $0 "." BSkip
    IntOp $4 $4 * 10
    IntOp $4 $4 + $0
    IntOp $4 $4 - 48
  BSkip:
  IntOp $5 $5 + 1
  Goto CmpLoop
  CmpFinish:
  Pop $5
  Pop $4
  Pop $3
  Pop $0
  IntCmp $3 $4 Greater 0 LessEq
  Greater:
    StrCpy $R0 "1"
    Pop $R2
    Pop $R1
    Return
  LessEq:
    StrCpy $R0 "0"
    Pop $R2
    Pop $R1
    Return
FunctionEnd

Function .onInit
  ; Always detect HIP - we need it for the DLL copy source even when the
  ; user picked a custom /DIR= install location.
  Call FindHipRoot
  Pop $HIPROOT
  StrCmp $HIPROOT "" NoHip
    StrCpy $HIPBIN "$HIPROOT\bin"
    ; only auto-set INSTDIR to ROCm bin if user didn't pass /DIR=
    StrCmp $INSTDIR "" AutoDir InitDone
    AutoDir:
    StrCpy $INSTDIR "$HIPBIN"
    Goto InitDone
  NoHip:
  ; no HIP found: fall back to a user-writable folder
  StrCpy $INSTDIR "$LOCALAPPDATA\Programs\amd-smi"
  InitDone:

  ; --- previous installation (for the upgrade notice page) ---
  StrCpy $OLDDIR ""
  StrCpy $OLDDIR_VER ""
  ReadRegStr $OLDDIR HKCU "Software\amd-smi-windows" "InstallDir"
  StrCmp $OLDDIR "" NoOld
  StrCmp $OLDDIR $INSTDIR NoOld        ; same folder: plain overwrite, no page
  ; only show the page when the old folder still has our exe
  IfFileExists "$OLDDIR\amd-smi.exe" 0 NoOld
    ReadRegStr $OLDDIR_VER HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\amd-smi-windows" "DisplayVersion"
    StrCmp $OLDDIR_VER "" 0 +2
      StrCpy $OLDDIR_VER "(previous version)"
    StrCpy $OLDDIR_VER "Previous version: $OLDDIR_VER"
    Goto OldDone
  NoOld:
  StrCpy $OLDDIR ""
  OldDone:
FunctionEnd

; RemovePathEntry: stack = directory. Removes every PATH segment equal to it
; (case-insensitive) from the HKCU user Path, then broadcasts the change.
; Leaves the directory string on the stack (caller should Pop it).
Function RemovePathEntry
  Exch $R4                    ; $R4 = dir to remove; old $R4 saved on stack
  Push $0
  Push $1
  Push $2
  Push $5
  Push $6
  Push $7
  Push $8
  Push $9
  ReadRegStr $R9 HKCU "Environment" "Path"
  StrCmp $R9 "" RPE_Write
  StrCpy $0 "$R9;$R4;"        ; sentinel so the last entry is terminated
  StrCpy $1 0                 ; read cursor
  StrCpy $8 ""                ; rebuilt path
  RPE_Loop:
  StrCpy $5 $0 1000 $1
  StrCmp $5 "" RPE_Write
  StrCpy $2 0                 ; segment length
  RPE_Seg:
  StrCpy $6 $5 1 $2
  StrCmp $6 "" RPE_SegDone
  StrCmp $6 ";" RPE_SegDone
    IntOp $2 $2 + 1
    Goto RPE_Seg
  RPE_SegDone:
  StrCpy $7 $5 $2             ; the segment itself
  IntOp $1 $1 + $2
  IntOp $1 $1 + 1
  StrCmp $7 "" RPE_Loop       ; empty segment - drop
  StrCmp $7 $R4 RPE_Loop      ; matches old dir - drop
  StrCmp $8 "" RPE_Join
    StrCpy $8 "$R8;$R7"
    Goto RPE_Loop
  RPE_Join:
  StrCpy $8 "$R7"
  Goto RPE_Loop
  RPE_Write:
  WriteRegExpandStr HKCU "Environment" "Path" "$R8"
  SendMessage ${HWND_BROADCAST} ${WM_SETTINGCHANGE} 0 "STR:Environment" /TIMEOUT=5000
  Pop $9
  Pop $8
  Pop $7
  Pop $6
  Pop $5
  Pop $2
  Pop $1
  Pop $0
  Exch $R4
  Return
FunctionEnd

; ---------------- install ----------------
Section "amd-smi" SecMain
  SectionIn RO

  ; --- upgrade cleanup: if a previous install lives in a different folder,
  ; remove its files, PATH entry and (empty) folders before installing ---
  ReadRegStr $R4 HKCU "Software\amd-smi-windows" "InstallDir"
  StrCmp $R4 "" UpgradeDone
  StrCmp $R4 $INSTDIR UpgradeDone   ; same folder: files are simply overwritten
    Delete "$R4\amd-smi.exe"
    Delete "$R4\uninstall-amd-smi.exe"
    Delete "$R4\README.md"
    Delete "$R4\README.zh-CN.md"
    Delete "$R4\LICENSE"
    ; remove the HIP DLL only if we copied it there; ROCm trees own theirs
    IfFileExists "$R4\amdhip64_7.dll" 0 UpgradeNoDll
      StrCpy $R0 "$R4"
      StrCpy $R1 0
    UpgradeDllScan:
      StrCpy $R2 $R0 5 $R1
      StrCmp $R2 "" UpgradeDelDll   ; ran out of path, not ROCm -> delete
      StrCmp $R2 "\ROCm" UpgradeNoDll ; found \ROCm -> ROCm owns it, keep
        IntOp $R1 $R1 + 1
        Goto UpgradeDllScan
    UpgradeDelDll:
      Delete "$R4\amdhip64_7.dll"
    UpgradeNoDll:
    ; drop the old folder from user PATH (the install below re-adds the new one)
    Push "$R4"
    Call RemovePathEntry
    Pop $0
    ; remove the now-empty folders (RmDir is a silent no-op if not empty)
    RmDir "$R4"
  UpgradeDone:

  SetOutPath "$INSTDIR"


  File "dist\v${VERSION}\amd-smi.exe"
  File "README.md"
  File "README.zh-CN.md"
  File "LICENSE"

  ; ensure the HIP runtime DLL is resolvable. The AMD driver puts
  ; amdhip64_7.dll in System32, so in most cases nothing needs copying.
  ; If it's missing from System32 (older drivers), copy it from the ROCm tree
  ; or from next to the installer package.
  IfFileExists "$INSTDIR\amdhip64*.dll" SkipDll
  IfFileExists "$WINDIR\System32\amdhip64_7.dll" SkipDll
  ; not in System32 - try to provide it
  StrCpy $R0 ""
  StrCmp $HIPROOT "" TryLocal
  IfFileExists "$HIPROOT\bin\amdhip64_7.dll" 0 TryLocal
    StrCpy $R0 "$HIPROOT\bin\amdhip64_7.dll"
    Goto CopyDll
  TryLocal:
  IfFileExists "$EXEDIR\amdhip64_7.dll" 0 SkipDll
    StrCpy $R0 "$EXEDIR\amdhip64_7.dll"
  CopyDll:
  CopyFiles /SILENT "$R0" "$INSTDIR\amdhip64_7.dll"
  SkipDll:

  WriteUninstaller "$INSTDIR\uninstall-amd-smi.exe"

  ; remember install location
  WriteRegStr HKCU "Software\amd-smi-windows" "" "$INSTDIR"
  WriteRegStr HKCU "Software\amd-smi-windows" "InstallDir" "$INSTDIR"

  ; Add/Remove Programs entry
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\amd-smi-windows" "DisplayName" "amd-smi-windows"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\amd-smi-windows" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\amd-smi-windows" "Publisher" "amd-smi-windows contributors"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\amd-smi-windows" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\amd-smi-windows" "UninstallString" '"$INSTDIR\uninstall-amd-smi.exe"'
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\amd-smi-windows" "DisplayIcon" "$INSTDIR\amd-smi.exe"
  WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\amd-smi-windows" "NoModify" 1
  WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\amd-smi-windows" "NoRepair" 1

  ; --- add $INSTDIR to user PATH, deduped ---
  ; Walk the PATH string one segment at a time. $R3 is the read cursor.
  ; For each segment: take the remainder from $R3, measure up to the next ';',
  ; keep it unless it equals $INSTDIR (case-insensitive) or is empty.
  ReadRegStr $R9 HKCU "Environment" "Path"       ; original PATH
  StrCpy $R0 "$R9;$INSTDIR;"                      ; sentinel so last entry is terminated
  StrCpy $R1 0                                    ; found-flag: did $INSTDIR exist?
  StrCpy $R3 0                                    ; read cursor
  StrCpy $R8 ""                                   ; rebuilt path
  CheckLoop:
  StrCpy $R5 $R0 1000 $R3                         ; remainder from cursor
  StrCmp $R5 "" CheckDone
  ; measure segment length (up to next ';' or end)
  StrCpy $R2 0
  SegLen:
  StrCpy $R6 $R5 1 $R2
  StrCmp $R6 "" SegLenDone
  StrCmp $R6 ";" SegLenDone
    IntOp $R2 $R2 + 1
    Goto SegLen
  SegLenDone:
  StrCpy $R7 $R5 $R2                               ; the segment itself
  ; advance cursor past segment + separator
  IntOp $R3 $R3 + $R2
  IntOp $R3 $R3 + 1
  ; decide keep/drop
  StrCmp $R7 "" CheckLoop                          ; empty segment - drop
  StrCmp $R7 $INSTDIR SegMatch
  ; keep segment
  StrCmp $R8 "" SegJoin
    StrCpy $R8 "$R8;$R7"
    Goto CheckLoop
  SegJoin:
  StrCpy $R8 "$R7"
  Goto CheckLoop
  SegMatch:
  StrCpy $R1 1                                     ; already present
  ; keep this segment in the rebuilt list (it's the existing entry)
  StrCmp $R8 "" SegMatchJoin
    StrCpy $R8 "$R8;$R7"
    Goto CheckLoop
  SegMatchJoin:
  StrCpy $R8 "$R7"
  Goto CheckLoop
  CheckDone:

  StrCmp $R1 1 PathWrite                           ; was already there -> keep deduped list
  ; not present: append it
  StrCmp $R8 "" AppendPlain
    StrCpy $R8 "$R8;$INSTDIR"
    Goto PathWrite
  AppendPlain:
  StrCpy $R8 "$INSTDIR"
  PathWrite:
  WriteRegExpandStr HKCU "Environment" "Path" "$R8"
  SendMessage ${HWND_BROADCAST} ${WM_SETTINGCHANGE} 0 "STR:Environment" /TIMEOUT=5000
SectionEnd

; ---------------- uninstall ----------------
Section "Uninstall"
  ReadRegStr $0 HKCU "Software\amd-smi-windows" "InstallDir"
  StrCmp $0 "" UseInstDir
  StrCpy $INSTDIR $0
  UseInstDir:

  Delete "$INSTDIR\amd-smi.exe"
  Delete "$INSTDIR\uninstall-amd-smi.exe"
  Delete "$INSTDIR\README.md"
  Delete "$INSTDIR\README.zh-CN.md"
  Delete "$INSTDIR\LICENSE"
  ; remove the DLL only if we copied it in. If INSTDIR is inside a ROCm tree
  ; (path contains \ROCm\), the DLL belongs to ROCm - keep it.
  IfFileExists "$INSTDIR\amdhip64_7.dll" 0 SkipDllDel
  StrCpy $R0 "$INSTDIR"
  StrCpy $R1 0
  RocmScan:
  StrCpy $R2 $R0 5 $R1
  StrCmp $R2 "" DeleteOurDll       ; ran out of path, not ROCm -> delete
  StrCmp $R2 "\ROCm" SkipDllDel    ; found \ROCm -> ROCm owns it, keep
    IntOp $R1 $R1 + 1
    Goto RocmScan
  DeleteOurDll:
  Delete "$INSTDIR\amdhip64_7.dll"
  SkipDllDel:

  ; --- remove $INSTDIR from user PATH (all matching segments) ---
  ReadRegStr $R9 HKCU "Environment" "Path"
  StrCmp $R9 "" UCheckDone
  StrCpy $R0 "$R9;$INSTDIR;"
  StrCpy $R3 0
  StrCpy $R8 ""
  UCheckLoop:
  StrCpy $R5 $R0 1000 $R3
  StrCmp $R5 "" UCheckDone
  StrCpy $R2 0
  USegLen:
  StrCpy $R6 $R5 1 $R2
  StrCmp $R6 "" USegLenDone
  StrCmp $R6 ";" USegLenDone
    IntOp $R2 $R2 + 1
    Goto USegLen
  USegLenDone:
  StrCpy $R7 $R5 $R2
  IntOp $R3 $R3 + $R2
  IntOp $R3 $R3 + 1
  StrCmp $R7 "" UCheckLoop
  StrCmp $R7 $INSTDIR UCheckLoop
  ; keep
  StrCmp $R8 "" UJoin
    StrCpy $R8 "$R8;$R7"
    Goto UCheckLoop
  UJoin:
  StrCpy $R8 "$R7"
  Goto UCheckLoop
  UCheckDone:
  WriteRegExpandStr HKCU "Environment" "Path" "$R8"

  SendMessage ${HWND_BROADCAST} ${WM_SETTINGCHANGE} 0 "STR:Environment" /TIMEOUT=5000

  DeleteRegKey HKCU "Software\amd-smi-windows"
  DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\amd-smi-windows"
SectionEnd