; -- xLights_4_64bit_VS.iss --
; File used for building the xLights.exe installer.
;
; This one script serves BOTH Windows build systems:
;
;   * Visual Studio / MSBuild build (default) — individual files are pulled
;     from the per-project MSBuild output dirs (xlights\x64\Release, bin64\, ...).
;       ISCC.exe xLights_4_64bit_VS.iss
;
;   * CMake + Ninja build — pass /DCMAKEBUILD.  The single-config Ninja build
;     places everything (xLights.exe + applocal/vcpkg runtime DLLs + the
;     resource folders copied by the CMake POST_BUILD step) into bin\, so we
;     package bin\ wholesale.  This is the layout used by the OpenVINO GenAI
;     nightly (XLIGHTS_USE_OPENVINO_GENAI=ON).  xlDo.exe and fseq_convert.exe
;     are built by their own CMake projects in the same workflow and copied
;     into bin\, so they are picked up by the wholesale bin\ glob below.
;       ISCC.exe /DCMAKEBUILD xLights_4_64bit_VS.iss
;
;  SEE THE DOCUMENTATION FOR DETAILS ON CREATING .ISS SCRIPT FILES!

#include "xLights_common.iss"

#define Bits 64

[Setup]
; Authenticode signing is applied in CI via Azure Trusted Signing (see the
; "Sign ... (Trusted Signing)" steps in .github/workflows/Ubuntu_Window_Release.yml
; and win_nightly.yml): xLights.exe and the bundled DLLs that have no vendor
; signature are signed before ISCC runs. CI then compiles with /DSIGN and defines
; the "trusted" Sign Tool (sign_trusted.ps1), so ISCC signs the installer itself,
; the uninstaller, and the setup program the installer unpacks to %TEMP% while
; it runs. Signing the installer after ISCC would leave that unpacked .tmp
; unsigned, and Smart App Control blocks it.
#ifdef SIGN
SignTool=trusted
#endif
; Tell Windows Explorer to reload the environment
ChangesEnvironment=yes
; setting to DisableDirPage no makes it so users can change the installation directory
DisableDirPage=no
; "ArchitecturesAllowed=x64" specifies that Setup cannot run on
; anything but x64.
ArchitecturesAllowed=x64compatible
; "ArchitecturesInstallIn64BitMode=x64" requests that the install be
; done in "64-bit mode" on x64, meaning it should use the native
; 64-bit Program Files directory and the 64-bit view of the registry.
ArchitecturesInstallIn64BitMode=x64compatible

AppName={#MyTitleName}
AppVersion={#Year}.{#Version}{#Other}
DefaultDirName={commonpf64}\{#MyTitleName}{#Other}
DefaultGroupName={#MyTitleName}{#Other}
SetupIconFile=..\..\include\{#MyTitleName}64.ico
ChangesAssociations = yes
UninstallDisplayIcon={app}\{#MyTitleName}.exe
Compression=lzma2
SolidCompression=yes
OutputDir=output
OutputBaseFilename={#MyTitleName}{#Bits}_{#Year}_{#Version}{#Other}

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "Do you want to create desktop icon?"; Flags: checkablealone

[Files]
#ifdef CMAKEBUILD
; ── CMake + Ninja layout ──────────────────────────────────────────────────
; Everything the Ninja build placed in bin\ — exe, all runtime DLLs (incl. the
; OpenVINO runtime + device plugins + plugins.xml copied in by the workflow),
; and Vamp (POST_BUILD copies it into bin\Vamp). The resource folders that are
; shared with the VS build are excluded here and added once in the common
; section below, so both builds source them from resources\.
; xlDo.exe and fseq_convert.exe are built into bin\ by their own CMake projects
; (see the nightly workflow).
Source: "../../bin/*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs; \
    Excludes: "\dictionaries\*,\german_dictionary,\effectmetadata\*,\controllers\*,\prompts\*,\html\*,\colorcurves\*,\valuecurves\*,\meshobjects\*,\mhpresets\*,\palettes\*"
#else
; ── Visual Studio / MSBuild layout ────────────────────────────────────────
Source: "../../xlights/x64/Release/xLights.exe"; DestDir: "{app}"
Source: "../../bin64/xLights.map"; DestDir: "{app}"
Source: "../../bin/special.options"; DestDir: "{app}"; Flags: "ignoreversion"

; xlDo
Source: "../../xlDo/x64/Release/xlDo.exe"; DestDir: "{app}"
Source: "../../bin64/xlDo.map"; DestDir: "{app}"

; fseq_convert
Source: "../../fseq_convert/cmake_vs/Release/fseq_convert.exe"; DestDir: "{app}"

; TipOfDay
; Commented out until we have enough content and assuming we want to distribute that content
; Source: "../../TipOfDay/*.*"; DestDir: "{app}/TipOfDay"; Flags: ignoreversion

; wxWidgets
; Statically linkes

; avlib - video and audio (FFmpeg 8.x, from the dependency bundle)
Source: "../../bin64/avcodec-62.dll"; DestDir: "{app}";  Flags: "ignoreversion"
Source: "../../bin64/avfilter-11.dll"; DestDir: "{app}";  Flags: "ignoreversion"
Source: "../../bin64/avformat-62.dll"; DestDir: "{app}";  Flags: "ignoreversion"
Source: "../../bin64/avutil-60.dll"; DestDir: "{app}";  Flags: "ignoreversion"
Source: "../../bin64/swresample-6.dll"; DestDir: "{app}";  Flags: "ignoreversion"
Source: "../../bin64/swscale-9.dll"; DestDir: "{app}";  Flags: "ignoreversion"

; SDL - audio playing
Source: "../../bin64/SDL2.dll"; DestDir: "{app}";  Flags: "ignoreversion"

; libcurl
Source: "../../bin64/libcurl.dll"; DestDir: "{app}";  Flags: "ignoreversion"

; hidapi
Source: "../../bin64/hidapi.dll"; DestDir: "{app}";  Flags: "ignoreversion"

; ONNX Runtime  dll's
Source: "../../bin64/onnxruntime.dll"; DestDir: "{app}";  Flags: "ignoreversion"

; KLightMapper (Map-from-Lights camera scan) — required; the vcxproj's
; FetchKLightMapper target stages klightmapper.dll into bin64 at build time.
Source: "../../bin64/klightmapper.dll"; DestDir: "{app}";  Flags: "ignoreversion"

; Python for Tools > Run Script - python3XY.dll beside the exe, stdlib and
; extension modules in python\ (both staged by ci_scripts\fetch_dependencies.ps1).
Source: "../../bin64/python3*.dll"; DestDir: "{app}";  Flags: "ignoreversion"
Source: "../../bin64/python/*"; DestDir: "{app}/python"; Excludes: ".python_version"; Flags: "ignoreversion recursesubdirs createallsubdirs"

; Scripts
;Source: "../../scripts/*.*"; DestDir: "{app}/scripts"   ; Flags: ignoreversion recursesubdirs
#endif

; ── Common to both layouts ─────────────────────────────────────────────────
Source: "../../include/xlights64.ico"; DestDir: "{app}"
Source: "../../include/xLights_nutcracker.ico"; DestDir: "{app}"

; xlDo companion documentation
Source: "../../documentation/xlDo Commands.txt"; DestDir: "{app}"

; Resource folders pulled straight from resources/ — identical for both builds.
; (For the CMake build the matching folders are excluded from the bin\ glob
; above so there is a single source of truth here.)
Source: "../../resources/dictionaries/*";   DestDir: "{app}/dictionaries";   Flags: ignoreversion
Source: "../../bin/german_dictionary";      DestDir: "{app}"
Source: "../../resources/effectmetadata/*"; DestDir: "{app}/effectmetadata"; Flags: ignoreversion recursesubdirs
Source: "../../resources/controllers/*.*";  DestDir: "{app}/controllers";    Flags: ignoreversion recursesubdirs
Source: "../../resources/prompts/*.*";      DestDir: "{app}/prompts";        Flags: ignoreversion recursesubdirs
Source: "../../resources/html/*.*";         DestDir: "{app}/html";           Flags: ignoreversion recursesubdirs
Source: "../../resources/colorcurves/*.*";  DestDir: "{app}/colorcurves";    Flags: ignoreversion recursesubdirs
Source: "../../resources/valuecurves/*.*";  DestDir: "{app}/valuecurves";    Flags: ignoreversion recursesubdirs
Source: "../../resources/meshobjects/*.*";  DestDir: "{app}/meshobjects";    Flags: ignoreversion recursesubdirs
Source: "../../resources/mhpresets/*.*";    DestDir: "{app}/mhpresets";      Flags: ignoreversion recursesubdirs
Source: "../../resources/palettes/*.*";     DestDir: "{app}/palettes";       Flags: ignoreversion recursesubdirs

; readmes and licenses
Source: "../../License.txt"; DestDir: "{app}";
Source: "../../README.txt";  DestDir: "{app}"; Flags: isreadme

; VC++ Redistributable
Source: "vcredist/VC_redist.x64.exe"; DestDir: {tmp}; Flags: deleteafterinstall

[Icons]
Name: "{group}\xLights64"; Filename: "{app}\xLights.EXE"; WorkingDir: "{app}"
Name: "{commondesktop}\xLights64"; Filename: "{app}\xLights.EXE";   WorkingDir: "{app}"; Tasks: desktopicon ;   IconFilename: "{app}\xLights64.ico";

[Run]
Filename: {tmp}\VC_redist.x64.exe; \
    Parameters: "/q /passive /norestart /Q:a /c:""msiexec /q /i vcredist.msi"""; \
    StatusMsg: "Installing VC++ Redistributables..."

Filename: "{app}\xLights.exe"; Description: "Launch application"; Flags: postinstall nowait skipifsilent

[Registry]
Root: HKCU; Subkey: "Software\Xlights"; Flags: uninsdeletekey

Root: HKCR; Subkey: ".xsq";                                ValueData: "xLights.Sequence";           Flags: uninsdeletevalue; ValueType: string;  ValueName: ""
Root: HKCR; Subkey: "xLights.Sequence";                    ValueData: "xLights Sequence";           Flags: uninsdeletekey;   ValueType: string;  ValueName: ""
Root: HKCR; Subkey: "xLights.Sequence\DefaultIcon";        ValueData: "{app}\{#MyTitleName}.exe,0"; Flags: uninsdeletekey;   ValueType: string;  ValueName: ""
Root: HKCR; Subkey: "xLights.Sequence\shell\open\command"; ValueData: """{app}\{#MyTitleName}.exe"" ""%1"""; Flags: uninsdeletekey; ValueType: string; ValueName: ""

Root: HKCR; Subkey: ".xsqz";                                       ValueData: "xLights.PackagedSequence";  Flags: uninsdeletevalue; ValueType: string;  ValueName: ""
Root: HKCR; Subkey: "xLights.PackagedSequence";                    ValueData: "xLights Packaged Sequence";  Flags: uninsdeletekey;   ValueType: string;  ValueName: ""
Root: HKCR; Subkey: "xLights.PackagedSequence\DefaultIcon";        ValueData: "{app}\{#MyTitleName}.exe,11"; Flags: uninsdeletekey;   ValueType: string;  ValueName: ""
Root: HKCR; Subkey: "xLights.PackagedSequence\shell\open\command"; ValueData: """{app}\{#MyTitleName}.exe"" ""%1"""; Flags: uninsdeletekey; ValueType: string; ValueName: ""

; delete old association
Root: HKCR; Subkey: "{#MyTitleName}";                    Flags: deletekey
Root: HKCR; Subkey: "{#MyTitleName}\DefaultIcon";        Flags: deletekey
Root: HKCR; Subkey: "{#MyTitleName}\shell\open\command"; Flags: deletekey
