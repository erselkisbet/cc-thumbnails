$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$output = Join-Path $repo '.artifacts\app\Notices'
$packages = Join-Path $repo '.tools\nuget'
New-Item -ItemType Directory -Force $output | Out-Null
$seen = @{}
foreach ($project in @('Settings','RegistrationCli')) {
    $assets = Get-Content (Join-Path $repo "src\$project\obj\project.assets.json") -Raw | ConvertFrom-Json
    foreach ($library in $assets.libraries.PSObject.Properties) {
        if ($library.Value.type -ne 'package' -or $seen.ContainsKey($library.Name)) { continue }
        $seen[$library.Name] = $true
        $packagePath = Join-Path $packages $library.Name.ToLowerInvariant()
        $destination = Join-Path $output ($library.Name.Replace('/','-'))
        $files = @(Get-ChildItem -LiteralPath $packagePath -File | Where-Object { $_.Name -match 'license|notice|copying' })
        $nuspec = Get-ChildItem -LiteralPath $packagePath -Filter '*.nuspec' | Select-Object -First 1
        if ($nuspec) {
            [xml]$metadata = Get-Content -LiteralPath $nuspec.FullName -Raw
            $license = $metadata.SelectSingleNode("//*[local-name()='license']")
            if ($license -and $license.GetAttribute('type') -eq 'file') {
                $licensePath = Join-Path $packagePath $license.InnerText
                if (Test-Path -LiteralPath $licensePath) { $files += Get-Item -LiteralPath $licensePath }
            }
        }
        New-Item -ItemType Directory -Force $destination | Out-Null
        foreach ($file in ($files | Sort-Object FullName -Unique)) { Copy-Item -LiteralPath $file.FullName -Destination $destination -Force }
        if ($nuspec) { Copy-Item -LiteralPath $nuspec.FullName -Destination $destination -Force }
    }
}
# Self-contained framework packs are download dependencies, not entries in the
# project's libraries table. Include the exact runtime shipped with the helper.
$runtimeConfig = Get-Content (Join-Path $repo '.artifacts\app\CCThumbnails.Register.runtimeconfig.json') -Raw | ConvertFrom-Json
foreach ($framework in $runtimeConfig.runtimeOptions.includedFrameworks) {
    $identity = "$($framework.name).Runtime.win-x64/$($framework.version)"
    $packagePath = Join-Path $packages $identity.ToLowerInvariant()
    if (!(Test-Path -LiteralPath $packagePath)) { throw "Runtime license package not found: $identity" }
    $destination = Join-Path $output ($identity.Replace('/','-'))
    New-Item -ItemType Directory -Force $destination | Out-Null
    Get-ChildItem -LiteralPath $packagePath -File | Where-Object { $_.Name -match 'license|notice|\.nuspec$' } | ForEach-Object {
        Copy-Item -LiteralPath $_.FullName -Destination $destination -Force
    }
    $seen[$identity] = $true
}
$seen.Keys | Sort-Object | Set-Content (Join-Path $output 'packages.txt')
