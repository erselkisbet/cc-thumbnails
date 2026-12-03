param([switch]$NativeOnly, [switch]$SkipInstaller, [switch]$SkipPortable, [switch]$SkipTests, [switch]$ShellSmokeTest)
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $repo
$env:DOTNET_CLI_HOME = Join-Path $repo '.tools\dotnet-home'
$env:NUGET_PACKAGES = Join-Path $repo '.tools\nuget'
$env:DOTNET_SKIP_FIRST_TIME_EXPERIENCE = '1'
$env:DOTNET_CLI_TELEMETRY_OPTOUT = '1'
$env:DOTNET_GENERATE_ASPNET_CERTIFICATE = 'false'
$dotnet = Join-Path $repo '.tools\dotnet\dotnet.exe'
if (!(Test-Path $dotnet)) { $dotnet = (Get-Command dotnet -ErrorAction Stop).Source }
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = (& $vswhere -all -products '*' -format json | ConvertFrom-Json | Select-Object -First 1).installationPath
if (!$vs) { throw 'Install Visual Studio C++ Build Tools first.' }
$msvc = (Get-ChildItem "$vs\VC\Tools\MSVC" -Directory | Sort-Object Name -Descending | Select-Object -First 1).FullName
$kits = "${env:ProgramFiles(x86)}\Windows Kits\10"
$sdk = (Get-ChildItem "$kits\Include" -Directory | Where-Object { Test-Path "$($_.FullName)\cppwinrt" } | Sort-Object Name -Descending | Select-Object -First 1).Name
$compiler = "$msvc\bin\Hostx64\x64\cl.exe"
$env:PATH = "$msvc\bin\Hostx64\x64;$kits\bin\$sdk\x64;" + $env:PATH
$env:INCLUDE = "$msvc\include;$kits\Include\$sdk\ucrt;$kits\Include\$sdk\shared;$kits\Include\$sdk\um;$kits\Include\$sdk\winrt;$kits\Include\$sdk\cppwinrt"
$env:LIB = "$msvc\lib\x64;$kits\Lib\$sdk\ucrt\x64;$kits\Lib\$sdk\um\x64"
$native = Join-Path $repo '.artifacts\native'
$payload = Join-Path $repo '.artifacts\app'
New-Item -ItemType Directory -Force $native,$payload | Out-Null
& "$PSScriptRoot\make-assets.ps1"
& "$PSScriptRoot\make-app-icon.ps1"
& "$kits\bin\$sdk\x64\rc.exe" /nologo "/fo$native\Provider.res" 'src\Native\Provider.rc'
if ($LASTEXITCODE) { throw 'Resource build failed.' }
& "$kits\bin\$sdk\x64\rc.exe" /nologo "/fo$native\Launcher.res" 'src\Launcher\Launcher.rc'
if ($LASTEXITCODE) { throw 'Launcher resource build failed.' }
$flags = @('/nologo','/std:c++20','/EHsc','/O2','/MT','/W4','/permissive-','/Zc:__cplusplus','/DUNICODE','/D_UNICODE','/DNOMINMAX',"/Fo$native\")
$libs = @('ole32.lib','windowscodecs.lib','shlwapi.lib','shcore.lib','runtimeobject.lib','windowsapp.lib','gdi32.lib','crypt32.lib')
& $compiler @flags /LD src\Native\Extract.cpp src\Native\Render.cpp src\Native\Provider.cpp "$native\Provider.res" /link /DEF:src\Native\Provider.def "/OUT:$payload\CCThumbnails.Provider.dll" "/IMPLIB:$native\Provider.lib" @libs
if ($LASTEXITCODE) { throw 'Native provider build failed.' }
& $compiler @flags src\Native\Extract.cpp src\Native\Render.cpp src\Native\Inspect.cpp /link "/OUT:$payload\CCThumbnails.Inspect.exe" @libs
if ($LASTEXITCODE) { throw 'Preview checker build failed.' }
& $compiler @flags src\Launcher\Launcher.cpp "$native\Launcher.res" /link /SUBSYSTEM:WINDOWS "/OUT:$native\Launcher.exe" shlwapi.lib user32.lib
if ($LASTEXITCODE) { throw 'Portable launcher build failed.' }
if (!$SkipTests) {
    & $compiler @flags tests\NativeTests.cpp src\Native\Extract.cpp src\Native\Render.cpp /link "/OUT:$native\NativeTests.exe" @libs
    if ($LASTEXITCODE) { throw 'Native tests build failed.' }
    & "$native\NativeTests.exe" "$repo\.artifacts\fixtures" "$payload\CCThumbnails.Provider.dll"
    if ($LASTEXITCODE) { throw 'Native tests failed.' }
}
if ($ShellSmokeTest) {
    & $compiler @flags tests\ShellSmoke.cpp /link "/OUT:$native\ShellSmoke.exe" @libs shell32.lib advapi32.lib
    if ($LASTEXITCODE) { throw 'Shell smoke test build failed.' }
    & "$native\ShellSmoke.exe" "$repo\.artifacts\fixtures" "$payload\CCThumbnails.Provider.dll"
    if ($LASTEXITCODE) { throw 'Shell smoke test failed.' }
}
if ($NativeOnly) { return }
& $dotnet publish src\Settings\CCThumbnails.Settings.csproj -c Release -p:Platform=x64 -o $payload --nologo
if ($LASTEXITCODE) { throw 'WinUI settings build failed.' }
& $dotnet publish src\RegistrationCli\CCThumbnails.Register.csproj -c Release -o "$repo\.artifacts\register" --nologo
if ($LASTEXITCODE) { throw 'Registration helper build failed.' }
Copy-Item '.artifacts\register\*' $payload -Recurse -Force
Copy-Item LICENSE,README.md,THIRD-PARTY-NOTICES.md $payload -Force
& "$PSScriptRoot\collect-notices.ps1"
if (!$SkipTests) {
    & $dotnet run --project tests\RegistrationTests\RegistrationTests.csproj -c Release -- "$repo\.artifacts\registration-tests"
    if ($LASTEXITCODE) { throw 'Registration tests failed.' }
}
$version = [regex]::Match((Get-Content 'installer\setup.iss' -Raw), '#define AppVersion "([^"]+)"').Groups[1].Value
if (!$version) { throw 'AppVersion not found in installer\setup.iss.' }
$dist = Join-Path $repo 'dist'
New-Item -ItemType Directory -Force $dist | Out-Null
if (!$SkipPortable) {
    # The installer payload goes to app\ (runtime DLLs and WinUI language folders must stay
    # together); the top level holds only the launcher and documents.
    $stage = Join-Path $repo '.artifacts\portable'
    $folder = Join-Path $stage "CCThumbnails-$version-x64"
    if (Test-Path $stage) { Remove-Item -LiteralPath $stage -Recurse -Force }
    New-Item -ItemType Directory -Force "$folder\app" | Out-Null
    Copy-Item "$payload\*" "$folder\app" -Recurse -Force
    Copy-Item "$native\Launcher.exe" (Join-Path $folder 'CC Thumbnails.exe') -Force
    Move-Item (Join-Path $folder 'app\LICENSE'),(Join-Path $folder 'app\README.md'),(Join-Path $folder 'app\THIRD-PARTY-NOTICES.md') $folder -Force
    @(
        'CC Thumbnails - portable',
        '',
        '1. Keep this folder in a permanent location (for example, Documents\Apps\CC Thumbnails).',
        '2. Run "CC Thumbnails.exe", turn on the applications you want and choose Apply changes.',
        '   Nothing is installed; registrations are written for your Windows account only (HKCU).',
        '3. If you move the folder, open the settings app from the new location and choose Apply changes again.',
        '4. To stop using it: Settings > Remove from Windows > Remove registrations,',
        '   then close Explorer windows (or sign out) and delete the folder.'
    ) | Set-Content (Join-Path $folder 'PORTABLE.txt') -Encoding utf8
    $zip = Join-Path $dist "CCThumbnails-$version-x64-Portable.zip"
    if (Test-Path $zip) { Remove-Item -LiteralPath $zip -Force }
    Compress-Archive -Path $folder -DestinationPath $zip -CompressionLevel Optimal
    "$((Get-FileHash $zip -Algorithm SHA256).Hash.ToLower())  $(Split-Path $zip -Leaf)" | Set-Content "$zip.sha256" -Encoding ascii
}
if (!$SkipInstaller) {
    $iscc = Join-Path $repo '.tools\inno\ISCC.exe'
    if (!(Test-Path $iscc)) { $iscc = (Get-Command ISCC.exe -ErrorAction Stop).Source }
    & $iscc /Qp installer\setup.iss
    if ($LASTEXITCODE) { throw 'Installer build failed.' }
    $setup = Join-Path $dist "CCThumbnails-$version-x64-Setup.exe"
    "$((Get-FileHash $setup -Algorithm SHA256).Hash.ToLower())  $(Split-Path $setup -Leaf)" | Set-Content "$setup.sha256" -Encoding ascii
}
