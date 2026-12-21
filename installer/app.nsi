; Installer for Play League or Play RX (NSIS 3, from MSYS2: mingw-w64-ucrt-x86_64-nsis).
; Built by scripts/package.sh, which stages the files and passes:
;   PRODUCT  "Play League" | "Play RX"     EXE      PlayLeague.exe | PlayRX.exe
;   KEY      registry / uninstall key      VERSION  x.y.z.build (VERSION file)
;   STAGE    the staged files (exe, DLLs, web\, licenses\, NOTICE.txt, driver\)
;   OUTFILE  the setup .exe to write
; Installs for all users into Program Files (64-bit), adds Start menu and desktop shortcuts and an uninstaller.
; The apps keep their data in %APPDATA%\<product>; uninstalling leaves it.

Unicode true
!include "MUI2.nsh"
!include "x64.nsh"
!include "LogicLib.nsh"

!ifndef PRODUCT | EXE | KEY | VERSION | STAGE | OUTFILE
  !error "run through scripts/package.sh"
!endif
!define UNKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\${KEY}"
!define WEBVIEW2_ID "{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}"

Name "${PRODUCT}"
OutFile "${OUTFILE}"
InstallDir "$PROGRAMFILES64\${PRODUCT}"
InstallDirRegKey HKLM "Software\${PRODUCT}" "InstallDir"
RequestExecutionLevel admin
SetCompressor /SOLID lzma
BrandingText "${PRODUCT} ${VERSION}"
VIProductVersion "${VERSION}"  ; VERSION is x.y.z.build
VIAddVersionKey "ProductName" "${PRODUCT}"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "FileDescription" "${PRODUCT} setup"
VIAddVersionKey "LegalCopyright" "GPL-2.0"

!define MUI_ABORTWARNING
!define MUI_ICON "..\web\icon.ico"
!define MUI_UNICON "..\web\icon.ico"
!define MUI_WELCOMEPAGE_TEXT "$(WelcomeText)"
!define MUI_FINISHPAGE_RUN "$INSTDIR\${EXE}"
!define MUI_FINISHPAGE_RUN_TEXT "$(StartText)"
!define MUI_LANGDLL_ALLLANGUAGES
!define MUI_LANGDLL_ALWAYSSHOW
!define MUI_LANGDLL_WINDOWTITLE "选择安装语言 / Setup language"
!define MUI_LANGDLL_INFO "请选择安装语言。 / Please select a language."
!define MUI_LANGDLL_REGISTRY_ROOT "HKCU"
!define MUI_LANGDLL_REGISTRY_KEY "Software\${PRODUCT}"
!define MUI_LANGDLL_REGISTRY_VALUENAME "InstallerLanguage"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "${STAGE}\NOTICE.txt"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "SimpChinese"
!insertmacro MUI_LANGUAGE "English"

LangString WelcomeText ${LANG_SIMPCHINESE} "即将安装 ${PRODUCT} ${VERSION}。$\r$\n$\r$\nUSB 适配器需使用 RTL8812BU 芯片，例如 TP-Link Archer T4U v3、Cudy AC1300。$(DriverText)$\r$\n$\r$\n请关闭正在运行的 ${PRODUCT}，然后点击“下一步”。"
LangString WelcomeText ${LANG_ENGLISH} "This installs ${PRODUCT} ${VERSION}.$\r$\n$\r$\nUSB adapters: RTL8812BU Wi-Fi adapters (for example TP-Link Archer T4U v3, Cudy AC1300). $(DriverText)$\r$\n$\r$\nClose ${PRODUCT} if it is running, then click Next."
LangString StartText ${LANG_SIMPCHINESE} "启动 ${PRODUCT}"
LangString StartText ${LANG_ENGLISH} "Start ${PRODUCT}"
LangString DriverSection ${LANG_SIMPCHINESE} "现在配置 USB 适配器（WinUSB 驱动）"
LangString DriverSection ${LANG_ENGLISH} "Set up the USB adapters now (WinUSB driver)"
LangString SetupAdaptersName ${LANG_SIMPCHINESE} "${PRODUCT} - 配置适配器"
LangString SetupAdaptersName ${LANG_ENGLISH} "${PRODUCT} - Set up adapters"
!ifdef DRIVER
  LangString DriverText ${LANG_SIMPCHINESE} "适配器需要 WinUSB 驱动。安装程序可为当前已插入的适配器安装驱动；以后也可在开始菜单中运行“$(SetupAdaptersName)”。"
  LangString DriverText ${LANG_ENGLISH} "They need the WinUSB driver, which setup can install for the adapters plugged in now; you can run it again later from the Start menu ($(SetupAdaptersName))."
!else
  LangString DriverText ${LANG_SIMPCHINESE} "每个适配器需要通过 Zadig（zadig.akeo.ie）安装一次 WinUSB 驱动：Options > List All Devices，选择适配器，再选择 WinUSB > Replace Driver。"
  LangString DriverText ${LANG_ENGLISH} "Each needs the WinUSB driver, set once per adapter with Zadig (zadig.akeo.ie): Options > List All Devices, pick the adapter, WinUSB, Replace Driver."
!endif
LangString MissingRuntime ${LANG_SIMPCHINESE} "${PRODUCT} 需要 Microsoft Edge WebView2 Runtime，当前电脑似乎尚未安装。$\r$\n$\r$\n现在打开微软下载页面吗？"
LangString MissingRuntime ${LANG_ENGLISH} "${PRODUCT} needs the Microsoft Edge WebView2 Runtime, which this PC does not seem to have.$\r$\n$\r$\nOpen Microsoft's download page now?"
LangString InstallingDriver ${LANG_SIMPCHINESE} "正在为已插入的适配器安装 WinUSB 驱动……"
LangString InstallingDriver ${LANG_ENGLISH} "Installing the WinUSB driver for the adapters plugged in..."
LangString NoAdapters ${LANG_SIMPCHINESE} "未配置任何适配器，可能尚未插入。请插入适配器后，在开始菜单中运行“$(SetupAdaptersName)”。"
LangString NoAdapters ${LANG_ENGLISH} "No adapter was set up (none plugged in?). Plug them in and run Start menu > $(SetupAdaptersName)."
LangString WindowsRequired ${LANG_SIMPCHINESE} "${PRODUCT} 需要 64 位 Windows 10 或 Windows 11。"
LangString WindowsRequired ${LANG_ENGLISH} "${PRODUCT} needs 64-bit Windows 10 or 11."

Section "${PRODUCT}" SecApp
  SectionIn RO
  SetOutPath "$INSTDIR"
  File "${STAGE}\${EXE}"
  File "${STAGE}\PlayRX_sim.exe"
  File "${STAGE}\HDZERO-ELRS-ZH.md"
  File "${STAGE}\*.dll"
  File "${STAGE}\NOTICE.txt"
  SetOutPath "$INSTDIR\web"
  File /r "${STAGE}\web\*.*"
  SetOutPath "$INSTDIR\licenses"
  File "${STAGE}\licenses\*.*"
  !ifdef DRIVER
    SetOutPath "$INSTDIR\driver"
    File "${STAGE}\driver\*.*"
  !endif
  SetOutPath "$INSTDIR"

  WriteUninstaller "$INSTDIR\Uninstall ${PRODUCT}.exe"
  CreateShortcut "$SMPROGRAMS\${PRODUCT}.lnk" "$INSTDIR\${EXE}"
  CreateShortcut "$SMPROGRAMS\${PRODUCT} - HDZero Demo.lnk" "$INSTDIR\PlayRX_sim.exe" "--hdzero-demo --port 18090"
  CreateShortcut "$DESKTOP\${PRODUCT}.lnk" "$INSTDIR\${EXE}"
  !ifdef DRIVER
    CreateShortcut "$SMPROGRAMS\$(SetupAdaptersName).lnk" "$INSTDIR\driver\setup-adapters.cmd" "" "$INSTDIR\${EXE}"
  !endif

  ; Windows Firewall: let other devices reach the app (phones, feed nodes on TCP 8090, their UDP 8091 announcements).
  ; Private and domain networks only, like the "allow" Windows offers; replaced on every install, removed on uninstall.
  nsExec::ExecToLog '"$SYSDIR\netsh.exe" advfirewall firewall delete rule name="${PRODUCT}"'
  nsExec::ExecToLog '"$SYSDIR\netsh.exe" advfirewall firewall add rule name="${PRODUCT}" dir=in action=allow program="$INSTDIR\${EXE}" profile=private,domain enable=yes'

  WriteRegStr HKLM "Software\${PRODUCT}" "InstallDir" "$INSTDIR"
  WriteRegStr HKLM "${UNKEY}" "DisplayName" "${PRODUCT}"
  WriteRegStr HKLM "${UNKEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "${UNKEY}" "Publisher" "${PRODUCT}"
  WriteRegStr HKLM "${UNKEY}" "DisplayIcon" "$INSTDIR\${EXE}"
  WriteRegStr HKLM "${UNKEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${UNKEY}" "UninstallString" '"$INSTDIR\Uninstall ${PRODUCT}.exe"'
  WriteRegDWORD HKLM "${UNKEY}" "NoModify" 1
  WriteRegDWORD HKLM "${UNKEY}" "NoRepair" 1
  WriteRegDWORD HKLM "${UNKEY}" "EstimatedSize" 12000

  ; the window is Microsoft Edge WebView2, part of Windows 11 (and most Windows 10 PCs)
  ReadRegStr $0 HKLM "SOFTWARE\WOW6432Node\Microsoft\EdgeUpdate\Clients\${WEBVIEW2_ID}" "pv"
  ${If} $0 == ""
    ReadRegStr $0 HKCU "Software\Microsoft\EdgeUpdate\Clients\${WEBVIEW2_ID}" "pv"
  ${EndIf}
  ${If} $0 == ""
  ${OrIf} $0 == "0.0.0.0"
    MessageBox MB_YESNO|MB_ICONINFORMATION "$(MissingRuntime)" /SD IDNO IDNO +2
      ExecShell "open" "https://developer.microsoft.com/microsoft-edge/webview2/"
  ${EndIf}
SectionEnd

!ifdef DRIVER
Section "$(DriverSection)" SecDriver
  ; libwdi's wdi-simple: WinUSB for every RTL8812BU adapter plugged in now (needs admin: setup has it)
  DetailPrint "$(InstallingDriver)"
  nsExec::ExecToLog '"$SYSDIR\cmd.exe" /c ""$INSTDIR\driver\setup-adapters.cmd" /quiet"'
  Pop $0
  ${If} $0 != 0
    MessageBox MB_ICONINFORMATION "$(NoAdapters)" /SD IDOK
  ${EndIf}
SectionEnd
!endif

; (after the sections: .onInit refers to them by name)
Function .onInit
  StrCpy $LANGUAGE ${LANG_SIMPCHINESE}
  !insertmacro MUI_LANGDLL_DISPLAY
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "$(WindowsRequired)" /SD IDOK
    Abort
  ${EndIf}
  SetRegView 64
  SetShellVarContext all
  !ifdef DRIVER
    ; an update (already installed): the adapters already have their driver, so the driver step starts unticked
    ; (tick it to set up a new adapter; or Start menu > ${PRODUCT} - Set up adapters at any time)
    ReadRegStr $0 HKLM "Software\${PRODUCT}" "InstallDir"
    ${If} $0 != ""
      SectionSetFlags ${SecDriver} 0
    ${EndIf}
  !endif
FunctionEnd

Function un.onInit
  !insertmacro MUI_UNGETLANGUAGE
FunctionEnd

Section "Uninstall"
  SetRegView 64
  SetShellVarContext all
  ; the virtual cameras (registered for the user by the app at every start): unregister before the DLL goes
  ExecWait '"$SYSDIR\regsvr32.exe" /s /u /n /i "$INSTDIR\PlayLeagueCam.dll"'
  Delete "$INSTDIR\${EXE}"
  Delete "$INSTDIR\PlayRX_sim.exe"
  Delete "$INSTDIR\HDZERO-ELRS-ZH.md"
  Delete "$INSTDIR\*.dll"
  Delete "$INSTDIR\NOTICE.txt"
  RMDir /r "$INSTDIR\web"
  RMDir /r "$INSTDIR\licenses"
  RMDir /r "$INSTDIR\driver"
  Delete "$INSTDIR\Uninstall ${PRODUCT}.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\${PRODUCT}.lnk"
  Delete "$SMPROGRAMS\${PRODUCT} - HDZero Demo.lnk"
  Delete "$SMPROGRAMS\${PRODUCT} - Set up adapters.lnk"
  Delete "$SMPROGRAMS\${PRODUCT} - 配置适配器.lnk"
  Delete "$DESKTOP\${PRODUCT}.lnk"
  nsExec::ExecToLog '"$SYSDIR\netsh.exe" advfirewall firewall delete rule name="${PRODUCT}"'
  DeleteRegKey HKLM "${UNKEY}"
  DeleteRegKey HKLM "Software\${PRODUCT}"
SectionEnd
