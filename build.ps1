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
$sourceRoot = Join-Path $env:TEMP 'Blooded.AC-emote-sources'
New-Item -ItemType Directory -Force -Path $sourceRoot | Out-Null
$sources = @(
    @{ Name = 'Colossal-Emotes'; Url = 'https://github.com/gorillatagcheater/Colossal-Emotes.git'; Sha = 'f5c093833f07bbaf3cac39987c42704a1ee23a3e' },
    @{ Name = 'FortniteEmoteWheel'; Url = 'https://github.com/DeezVrOfficial/FortniteEmoteWheel.git'; Sha = '576c33d909f66e15d3a9635b1930b50fe6235fcf' }
)
foreach ($source in $sources) {
    $folder = Join-Path $sourceRoot $source.Name
    if (-not (Test-Path (Join-Path $folder '.git'))) {
        git clone --depth 1 --no-checkout $source.Url $folder
        if ($LASTEXITCODE -ne 0) { throw "Could not clone $($source.Name)." }
    }
    git -C $folder fetch --depth 1 origin $source.Sha
    if ($LASTEXITCODE -ne 0) { throw "Could not fetch $($source.Name) revision." }
    git -C $folder checkout --detach $source.Sha
    if ($LASTEXITCODE -ne 0) { throw "Could not select $($source.Name) revision." }
}
$colossal = Join-Path $sourceRoot 'Colossal-Emotes'
$fortnite = Join-Path $sourceRoot 'FortniteEmoteWheel'
if (-not (Test-Path (Join-Path $fortnite 'Resources\fn'))) { throw 'Fortnite Emote Wheel assets are missing.' }
$generator = Join-Path $PSScriptRoot 'tools\build_emotes.py'
$soundsZip = Join-Path $PSScriptRoot 'Emote-Sounds.zip'
if (Get-Command py -ErrorAction SilentlyContinue) {
    & py -3 -m pip install --disable-pip-version-check UnityPy
    if ($LASTEXITCODE -ne 0) { throw 'UnityPy could not be installed.' }
    & py -3 $generator --source $colossal --fortnite (Join-Path $fortnite 'Resources\fn') --output (Join-Path $PSScriptRoot 'assets\emotes.pack') --sounds (Join-Path $PSScriptRoot 'Emote-Sounds') --sound-zip $soundsZip
} elseif (Get-Command python -ErrorAction SilentlyContinue) {
    & python -m pip install --disable-pip-version-check UnityPy
    if ($LASTEXITCODE -ne 0) { throw 'UnityPy could not be installed.' }
    & python $generator --source $colossal --fortnite (Join-Path $fortnite 'Resources\fn') --output (Join-Path $PSScriptRoot 'assets\emotes.pack') --sounds (Join-Path $PSScriptRoot 'Emote-Sounds') --sound-zip $soundsZip
} else {
    throw 'Python 3 is required to build the emote pack.'
}
if ($LASTEXITCODE -ne 0) { throw 'The emote pack could not be generated.' }

$CMake = (Get-Command $CMake).Source
$Ninja = (Get-Command $Ninja).Source

& $CMake -S $PSScriptRoot -B $BuildDir -G Ninja "-DCMAKE_MAKE_PROGRAM=$Ninja" "-DCMAKE_TOOLCHAIN_FILE=$Ndk\build\cmake\android.toolchain.cmake" '-DANDROID_ABI=arm64-v8a' '-DANDROID_PLATFORM=android-27' '-DANDROID_STL=c++_static' '-DCMAKE_BUILD_TYPE=Release' "-DBLOODED_BUILD=$Number" "-DBLOODED_SERVER_HOST=$ServerHost" "-DBLOODED_SERVER_PORT=$ServerPort" "-DBLOODED_SERVER_SECURE=$ServerSecure"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $CMake --build $BuildDir --target BloodedAC
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

& "$Ndk\toolchains\llvm\prebuilt\windows-x86_64\bin\llvm-strip.exe" --strip-unneeded -o (Join-Path $PSScriptRoot 'libBlooded.AC.so') (Join-Path $BuildDir 'libBlooded.AC.so')
exit $LASTEXITCODE
