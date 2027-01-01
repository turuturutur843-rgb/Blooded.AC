param(
    [string]$Ndk = $env:ANDROID_NDK_HOME,
    [string]$CMake = 'cmake',
    [string]$Ninja = 'ninja',
    [string]$BuildDir = (Join-Path $PSScriptRoot 'build'),
    [int]$Number = 1,
    [string]$ServerHost = "blooded-ac.taile72e9a.ts.net",
    [int]$ServerPort = 443,
    [bool]$ServerSecure = $true
)

$ErrorActionPreference = 'Stop'

if (-not $Ndk) {
    $sdks = @($env:ANDROID_HOME, $env:ANDROID_SDK_ROOT)
    if ($env:LOCALAPPDATA) { $sdks += Join-Path $env:LOCALAPPDATA 'Android\Sdk' }
    foreach ($sdk in $sdks) {
        if (-not $sdk) { continue }
        $found = Get-ChildItem (Join-Path $sdk 'ndk') -Directory -Filter '27.*' -ErrorAction SilentlyContinue | Sort-Object Name | Select-Object -Last 1
        if ($found) { $Ndk = $found.FullName; break }
    }
}
if (-not $Ndk -or -not (Test-Path (Join-Path $Ndk 'build\cmake\android.toolchain.cmake'))) {
    throw 'Android NDK 27 was not found. Set ANDROID_NDK_HOME or pass -Ndk with its folder.'
}
$soundsFolder = Join-Path $PSScriptRoot 'Emote-Sounds'
$soundsZip = Join-Path $PSScriptRoot 'Emote-Sounds.zip'
if (-not (Test-Path $soundsFolder)) { throw 'The bundled Emote-Sounds folder is missing.' }
if (Test-Path $soundsZip) { Remove-Item $soundsZip -Force }
$soundFiles = @(Get-ChildItem $soundsFolder -File | Where-Object { $_.Extension -in '.ogg', '.mp3', '.wav', '.m4a' })
if (-not $soundFiles) { throw 'No bundled emote sounds were found.' }
Compress-Archive -Path $soundFiles.FullName -DestinationPath $soundsZip -CompressionLevel Optimal

$CMake = (Get-Command $CMake).Source
$Ninja = (Get-Command $Ninja).Source

$compilerLauncherArgs = @()
$sccachePath = $env:SCCACHE_PATH
if (-not $sccachePath) {
    $sccacheCommand = Get-Command sccache -ErrorAction SilentlyContinue
    if ($sccacheCommand) { $sccachePath = $sccacheCommand.Source }
}
if ($sccachePath) {
    $compilerLauncherArgs = @(
        "-DCMAKE_C_COMPILER_LAUNCHER=$sccachePath",
        "-DCMAKE_CXX_COMPILER_LAUNCHER=$sccachePath"
    )
}

& $CMake -S $PSScriptRoot -B $BuildDir -G Ninja "-DCMAKE_MAKE_PROGRAM=$Ninja" "-DCMAKE_TOOLCHAIN_FILE=$Ndk\build\cmake\android.toolchain.cmake" '-DANDROID_ABI=arm64-v8a' '-DANDROID_PLATFORM=android-27' '-DANDROID_STL=c++_static' '-DCMAKE_BUILD_TYPE=Release' "-DBLOODED_BUILD=$Number" "-DBLOODED_SERVER_HOST=$ServerHost" "-DBLOODED_SERVER_PORT=$ServerPort" "-DBLOODED_SERVER_SECURE=$ServerSecure" @compilerLauncherArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $CMake --build $BuildDir --target BloodedAC
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

& "$Ndk\toolchains\llvm\prebuilt\windows-x86_64\bin\llvm-strip.exe" --strip-unneeded -o (Join-Path $PSScriptRoot 'libBlooded.AC.so') (Join-Path $BuildDir 'libBlooded.AC.so')
exit $LASTEXITCODE
