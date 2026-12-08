; Inno Setup script for the Windows installer.
; Package-Windows.ps1 passes the values below on the iscc command line:
;   /DProductName=...  /DDisplayName=...  /DProductVersion=...  /DAuthor=...
;   /DWebsite=...  /DSourceDir=...  /DOutputDir=...  /DOutputName=...

#ifndef ProductName
  #error ProductName must be defined
#endif

[Setup]
; Keep this AppId the same in every release so upgrades replace the old version.
AppId={{8F3C2A7E-5B1D-4C9A-9E2F-0D6B7A1C4E53}
AppName={#DisplayName}
AppVersion={#ProductVersion}
AppVerName={#DisplayName} {#ProductVersion}
AppPublisher={#Author}
AppPublisherURL={#Website}
AppSupportURL={#Website}/issues
; OBS 33 loads plugins from C:\ProgramData\obs-studio\plugins\<name>\<name>.dll
DefaultDirName={commonappdata}\obs-studio\plugins\{#ProductName}
DisableDirPage=yes
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#OutputDir}
OutputBaseFilename={#OutputName}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName={#DisplayName} for OBS Studio
CloseApplications=yes
CloseApplicationsFilter=obs64.exe

[Messages]
WelcomeLabel2=This will install [name/ver] for OBS Studio 33 or newer.%n%nPlease close OBS Studio before continuing.

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Excludes: "*.pdb"; Flags: ignoreversion recursesubdirs createallsubdirs

[UninstallDelete]
Type: filesandordirs; Name: "{app}"
