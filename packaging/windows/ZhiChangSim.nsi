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
!include "nsDialogs.nsh"
!include "x64.nsh"

Name "${PRODUCT_NAME}"
OutFile "${QDS_OUTPUT_FILE}"
InstallDir "$PROGRAMFILES64\ZhiChangSim"
InstallDirRegKey HKLM "${PRODUCT_KEY}" "InstallLocation"
RequestExecutionLevel admin
SetCompressor /SOLID lzma
SetFont "Segoe UI" 12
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

Page custom InstallerLanguagePageCreate InstallerLanguagePageLeave
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "${QDS_SOURCE_DIR}\LICENSE"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "SimpChinese"
SetFont /LANG=${LANG_ENGLISH} "Segoe UI" 12
SetFont /LANG=${LANG_SIMPCHINESE} "Microsoft YaHei UI" 12
!insertmacro MUI_RESERVEFILE_LANGDLL

Var InstallerEnglishRadio
Var InstallerChineseRadio

LangString Only64Bit ${LANG_ENGLISH} "ZhiChangSim requires 64-bit Windows."
LangString Only64Bit ${LANG_SIMPCHINESE} "知常仿真需要 64 位 Windows。"
LangString UpgradePrompt ${LANG_ENGLISH} "An existing ZhiChangSim installation will be removed before installing this version. Your models, Runs, and settings are not installation payloads. Continue?"
LangString UpgradePrompt ${LANG_SIMPCHINESE} "安装此版本前将移除已有的知常仿真程序。模型、Run 和设置不属于安装载荷。是否继续？"
LangString UpgradeFailed ${LANG_ENGLISH} "The previous installation could not be removed. Installation has been cancelled."
LangString UpgradeFailed ${LANG_SIMPCHINESE} "无法移除旧版本，安装已取消。"

Function InitializeInstallerLanguage
    ReadRegStr $0 HKLM "${PRODUCT_KEY}" "InstallerLanguage"
    ${If} $0 != ""
        StrCpy $LANGUAGE $0
        Return
    ${EndIf}

    System::Call 'kernel32::GetUserDefaultUILanguage() i .r0'
    IntOp $0 $0 & 0x3ff
    ${If} $0 == 4
        StrCpy $LANGUAGE ${LANG_SIMPCHINESE}
    ${Else}
        StrCpy $LANGUAGE ${LANG_ENGLISH}
    ${EndIf}
FunctionEnd

Function InstallerLanguagePageCreate
    ReadRegStr $0 HKLM "${PRODUCT_KEY}" "InstallerLanguage"
    ${If} $0 != ""
        Abort
    ${EndIf}

    !insertmacro MUI_HEADER_TEXT "Installer Language / 安装语言" "English / 简体中文"
    nsDialogs::Create 1018
    Pop $R9
    nsDialogs::SetRTL $(^RTL)
    CreateFont $R7 "Microsoft YaHei UI" 12

    ${NSD_CreateLabel} 0 0u 100% 12u "Please select / 请选择"
    Pop $R8
    SendMessage $R8 ${WM_SETFONT} $R7 1
    ${NSD_CreateFirstRadioButton} 16u 14u 180u 12u "English"
    Pop $InstallerEnglishRadio
    SendMessage $InstallerEnglishRadio ${WM_SETFONT} $R7 1
    ${NSD_CreateAdditionalRadioButton} 16u 28u 180u 12u "简体中文"
    Pop $InstallerChineseRadio
    SendMessage $InstallerChineseRadio ${WM_SETFONT} $R7 1
    ${If} $LANGUAGE == ${LANG_SIMPCHINESE}
        ${NSD_Check} $InstallerChineseRadio
    ${Else}
        ${NSD_Check} $InstallerEnglishRadio
    ${EndIf}

    nsDialogs::Show
    System::Call 'gdi32::DeleteObject(p$R7)'
FunctionEnd

Function InstallerLanguagePageLeave
    ${NSD_GetChecked} $InstallerEnglishRadio $0
    ${If} $0 == ${BST_CHECKED}
        StrCpy $LANGUAGE ${LANG_ENGLISH}
    ${Else}
        StrCpy $LANGUAGE ${LANG_SIMPCHINESE}
    ${EndIf}
FunctionEnd

Function .onInit
    SetRegView 64
    Call InitializeInstallerLanguage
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
