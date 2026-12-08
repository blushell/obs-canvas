[CmdletBinding()]
param(
    [ValidateSet('x64')]
    [string] $Target = 'x64',
    [ValidateSet('Debug', 'RelWithDebInfo', 'Release', 'MinSizeRel')]
    [string] $Configuration = 'RelWithDebInfo',
    [switch] $BuildInstaller
)

$ErrorActionPreference = 'Stop'

if ( $DebugPreference -eq 'Continue' ) {
    $VerbosePreference = 'Continue'
    $InformationPreference = 'Continue'
}

if ( $env:CI -eq $null ) {
    throw "Package-Windows.ps1 requires CI environment"
}

if ( ! ( [System.Environment]::Is64BitOperatingSystem ) ) {
    throw "Packaging script requires a 64-bit system to build and run."
}

if ( $PSVersionTable.PSVersion -lt '7.2.0' ) {
    Write-Warning 'The packaging script requires PowerShell Core 7. Install or upgrade your PowerShell version: https://aka.ms/pscore6'
    exit 2
}

function Package {
    trap {
        Write-Error $_
        exit 2
    }

    $ScriptHome = $PSScriptRoot
    $ProjectRoot = Resolve-Path -Path "$PSScriptRoot/../.."
    $BuildSpecFile = "${ProjectRoot}/buildspec.json"

    $UtilityFunctions = Get-ChildItem -Path $PSScriptRoot/utils.pwsh/*.ps1 -Recurse

    foreach( $Utility in $UtilityFunctions ) {
        Write-Debug "Loading $($Utility.FullName)"
        . $Utility.FullName
    }

    $BuildSpec = Get-Content -Path ${BuildSpecFile} -Raw | ConvertFrom-Json
    $ProductName = $BuildSpec.name
    $ProductVersion = $BuildSpec.version

    $OutputName = "${ProductName}-${ProductVersion}-windows-${Target}"

    $RemoveArgs = @{
        ErrorAction = 'SilentlyContinue'
        Path = @(
            "${ProjectRoot}/release/${ProductName}-*-windows-*.zip"
            "${ProjectRoot}/release/${ProductName}-*-windows-*.exe"
        )
    }

    Remove-Item @RemoveArgs

    Log-Group "Archiving ${ProductName}..."
    $CompressArgs = @{
        Path = (Get-ChildItem -Path "${ProjectRoot}/release/${Configuration}" -Exclude "${OutputName}*.*")
        CompressionLevel = 'Optimal'
        DestinationPath = "${ProjectRoot}/release/${OutputName}.zip"
        Verbose = ($Env:CI -ne $null)
    }
    Compress-Archive -Force @CompressArgs
    Log-Group

    if ( $BuildInstaller ) {
        Log-Group "Building installer for ${ProductName}..."

        # Inno Setup ships with GitHub's Windows runners; install it if it's missing.
        $Iscc = (Get-Command 'iscc.exe' -ErrorAction SilentlyContinue).Source
        $IsccCandidates = @(
            "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe"
            "${env:ProgramFiles}\Inno Setup 6\ISCC.exe"
        )
        if ( ! $Iscc ) {
            $Iscc = $IsccCandidates | Where-Object { Test-Path $_ } | Select-Object -First 1
        }
        if ( ! $Iscc ) {
            choco install innosetup --yes --no-progress
            $Iscc = $IsccCandidates | Where-Object { Test-Path $_ } | Select-Object -First 1
        }
        if ( ! $Iscc ) {
            throw 'Inno Setup (ISCC.exe) not found.'
        }

        $DisplayName = if ( $BuildSpec.displayName ) { $BuildSpec.displayName } else { $ProductName }
        $IsccArgs = @(
            "/DProductName=${ProductName}"
            "/DDisplayName=${DisplayName}"
            "/DProductVersion=${ProductVersion}"
            "/DAuthor=$($BuildSpec.author)"
            "/DWebsite=$($BuildSpec.website)"
            "/DSourceDir=$((Resolve-Path "${ProjectRoot}/release/${Configuration}/${ProductName}").Path)"
            "/DOutputDir=$((Resolve-Path "${ProjectRoot}/release").Path)"
            "/DOutputName=${OutputName}-Installer"
            "${ProjectRoot}/cmake/windows/resources/installer-Windows.iss"
        )
        & $Iscc @IsccArgs
        if ( $LASTEXITCODE -ne 0 ) {
            throw "Inno Setup failed with exit code ${LASTEXITCODE}."
        }
        Log-Group
    }
}

Package
