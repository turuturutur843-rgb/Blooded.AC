param(
    [string]$Ndk = $env:ANDROID_NDK_HOME,
    [string]$CMake = 'cmake',
    [string]$Ninja = 'ninja',
    [switch]$Examples
)

$ErrorActionPreference = 'Stop'

if (-not $Ndk) {
    $sdks = @($env:ANDROID_HOME, $env:ANDROID_SDK_ROOT)
    if ($env:LOCALAPPDATA) { $sdks += Join-Path $env:LOCALAPPDATA 'Android\Sdk' }
    foreach ($sdk in $sdks) {
        if (-not $sdk) { continue }
        $found = Get-ChildItem (Join-Path $sdk 'ndk') -Directory -ErrorAction SilentlyContinue | Sort-Object Name | Select-Object -Last 1
        if ($found) { $Ndk = $found.FullName; break }
    }
}
if (-not $Ndk -or -not (Test-Path (Join-Path $Ndk 'build\cmake\android.toolchain.cmake'))) {
    throw 'The Android NDK was not found. Set ANDROID_NDK_HOME or pass -Ndk with its folder.'
}
$CMake = (Get-Command $CMake).Source
$Ninja = (Get-Command $Ninja).Source
$build = Join-Path $PSScriptRoot 'build'
$extra = if ($Examples) { '-DEXAMPLES=ON' } else { '-DEXAMPLES=OFF' }

& $CMake -S $PSScriptRoot -B $build -G Ninja "-DCMAKE_MAKE_PROGRAM=$Ninja" "-DCMAKE_TOOLCHAIN_FILE=$Ndk\build\cmake\android.toolchain.cmake" '-DANDROID_ABI=arm64-v8a' '-DANDROID_PLATFORM=android-27' '-DANDROID_STL=c++_static' '-DCMAKE_BUILD_TYPE=Release' $extra
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $CMake --build $build
exit $LASTEXITCODE
