Unicode True
ManifestDPIAware true

!ifndef QDS_VERSION
    !error "QDS_VERSION is required"
!endif
!ifndef QDS_WINDOWS_VERSION
    !error "QDS_WINDOWS_VERSION is required"
!endif
!ifndef QDS_SOURCE_DIR
    !error "QDS_SOURCE_DIR is required"
!endif
!ifndef QDS_STAGE_DIR
    !error "QDS_STAGE_DIR is required"
!endif
!ifndef QDS_UNINSTALL_MANIFEST
    !error "QDS_UNINSTALL_MANIFEST is required"
!endif
!ifndef QDS_OUTPUT_FILE
    !error "QDS_OUTPUT_FILE is required"
!endif

!define PRODUCT_NAME "ZhiChangSim"
!define PRODUCT_KEY "Software\ZhiChangSim"
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\ZhiChangSim"

!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "x64.nsh"

Name "${PRODUCT_NAME}"
OutFile "${QDS_OUTPUT_FILE}"
InstallDir "$PROGRAMFILES64\ZhiChangSim"
InstallDirRegKey HKLM "${PRODUCT_KEY}" "InstallLocation"
RequestExecutionLevel admin
SetCompressor /SOLID lzma
SetFont "Segoe UI" 10
BrandingText "ZhiChangSim ${QDS_VERSION}"
ShowInstDetails show
ShowUnInstDetails show

VIProductVersion "${QDS_WINDOWS_VERSION}"
VIAddVersionKey /LANG=1033 "ProductName" "ZhiChangSim"
VIAddVersionKey /LANG=1033 "FileDescription" "ZhiChangSim installer"
VIAddVersionKey /LANG=1033 "FileVersion" "${QDS_VERSION}"
VIAddVersionKey /LANG=1033 "ProductVersion" "${QDS_VERSION}"
VIAddVersionKey /LANG=1033 "LegalCopyright" "GPL v3"

!define MUI_ICON "${QDS_SOURCE_DIR}\src\app\resources\ZhiChangSim.ico"
!define MUI_UNICON "${QDS_SOURCE_DIR}\src\app\resources\ZhiChangSim.ico"
!define MUI_ABORTWARNING
!define MUI_LANGDLL_REGISTRY_ROOT HKLM
!define MUI_LANGDLL_REGISTRY_KEY "${PRODUCT_KEY}"
!define MUI_LANGDLL_REGISTRY_VALUENAME "InstallerLanguage"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "${QDS_SOURCE_DIR}\LICENSE"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "SimpChinese"
!insertmacro MUI_RESERVEFILE_LANGDLL

LangString Only64Bit ${LANG_ENGLISH} "ZhiChangSim requires 64-bit Windows."
LangString Only64Bit ${LANG_SIMPCHINESE} "知常仿真需要 64 位 Windows。"
LangString UpgradePrompt ${LANG_ENGLISH} "An existing ZhiChangSim installation will be removed before installing this version. Your models, Runs, and settings are not installation payloads. Continue?"
LangString UpgradePrompt ${LANG_SIMPCHINESE} "安装此版本前将移除已有的知常仿真程序。模型、Run 和设置不属于安装载荷。是否继续？"
LangString UpgradeFailed ${LANG_ENGLISH} "The previous installation could not be removed. Installation has been cancelled."
LangString UpgradeFailed ${LANG_SIMPCHINESE} "无法移除旧版本，安装已取消。"

Function .onInit
    SetRegView 64
    !insertmacro MUI_LANGDLL_DISPLAY
    ${IfNot} ${RunningX64}
        MessageBox MB_OK|MB_ICONSTOP "$(Only64Bit)"
        Abort
    ${EndIf}
    ReadRegStr $0 HKLM "${UNINSTALL_KEY}" "UninstallString"
    StrCmp $0 "" upgrade_done
    IfFileExists "$INSTDIR\Uninstall.exe" 0 upgrade_done
    MessageBox MB_YESNO|MB_ICONQUESTION "$(UpgradePrompt)" IDYES +2
    Abort
    ExecWait '$0 /S _?=$INSTDIR' $1
    IntCmp $1 0 upgrade_done
    MessageBox MB_OK|MB_ICONSTOP "$(UpgradeFailed)"
    Abort
    upgrade_done:
FunctionEnd

Section "Install ZhiChangSim" SEC_INSTALL
    SetRegView 64
    SetOutPath "$INSTDIR"
    File /r "${QDS_STAGE_DIR}\*"
    WriteUninstaller "$INSTDIR\Uninstall.exe"

    WriteRegStr HKLM "${PRODUCT_KEY}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKLM "${UNINSTALL_KEY}" "DisplayName" "ZhiChangSim"
    WriteRegStr HKLM "${UNINSTALL_KEY}" "DisplayVersion" "${QDS_VERSION}"
    WriteRegStr HKLM "${UNINSTALL_KEY}" "Publisher" "ZhiChangSim"
    WriteRegStr HKLM "${UNINSTALL_KEY}" "DisplayIcon" "$INSTDIR\ZhiChangSim.exe"
    WriteRegStr HKLM "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKLM "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
    WriteRegStr HKLM "${UNINSTALL_KEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
    WriteRegDWORD HKLM "${UNINSTALL_KEY}" "NoModify" 1
    WriteRegDWORD HKLM "${UNINSTALL_KEY}" "NoRepair" 1

    CreateDirectory "$SMPROGRAMS\ZhiChangSim"
    CreateShortcut "$SMPROGRAMS\ZhiChangSim\ZhiChangSim.lnk" "$INSTDIR\ZhiChangSim.exe"
    CreateShortcut "$SMPROGRAMS\ZhiChangSim\Uninstall ZhiChangSim.lnk" "$INSTDIR\Uninstall.exe"
SectionEnd

Section "Uninstall"
    SetRegView 64
    SetOutPath "$TEMP"
    !include "${QDS_UNINSTALL_MANIFEST}"
    Delete "$INSTDIR\Uninstall.exe"
    Delete "$SMPROGRAMS\ZhiChangSim\ZhiChangSim.lnk"
    Delete "$SMPROGRAMS\ZhiChangSim\Uninstall ZhiChangSim.lnk"
    RMDir "$SMPROGRAMS\ZhiChangSim"
    RMDir "$INSTDIR"
    DeleteRegKey HKLM "${UNINSTALL_KEY}"
    DeleteRegKey HKLM "${PRODUCT_KEY}"
SectionEnd
