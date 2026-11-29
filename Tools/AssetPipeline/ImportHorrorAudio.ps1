[CmdletBinding()]
param([string]$SourceDirectory, [string]$Converter, [switch]$DownloadSources)

$ErrorActionPreference = 'Stop'
$repositoryRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
if (-not $SourceDirectory) { $SourceDirectory = Join-Path $repositoryRoot 'Intermediate/HorrorAudioSources' }
New-Item -ItemType Directory -Force -Path $SourceDirectory | Out-Null
$oldSourceRoot = $env:BABYDOLL_AUDIO_SOURCE_ROOT
$env:BABYDOLL_AUDIO_SOURCE_ROOT = [IO.Path]::GetFullPath($SourceDirectory)
Push-Location -LiteralPath $repositoryRoot
try {
    if ($DownloadSources) {
        & node (Join-Path $PSScriptRoot 'FetchSonnissAudio.mjs') index 2017 2018
        if ($LASTEXITCODE -ne 0) { throw 'SONNISS archive indexing failed.' }
        & node (Join-Path $PSScriptRoot 'FetchSonnissAudio.mjs') get (Join-Path $repositoryRoot 'Game/Content/BabyDoll/Audio/Horror/SourcePlan.json')
        if ($LASTEXITCODE -ne 0) { throw 'SONNISS source download failed.' }
    }
    $sourceManifest = Join-Path $SourceDirectory 'downloaded-sources.json'
    if (-not (Test-Path -LiteralPath $sourceManifest)) { throw 'Originals are missing. Run with -DownloadSources after reading the SONNISS GameAudioGDC license.' }
    if (-not $Converter) {
        $Converter = Join-Path $SourceDirectory 'ConvertSound.exe'
        $converterSource = Join-Path $PSScriptRoot 'ConvertSound.cpp'
        if (-not (Test-Path -LiteralPath $Converter) -or (Get-Item -LiteralPath $Converter).LastWriteTimeUtc -lt (Get-Item -LiteralPath $converterSource).LastWriteTimeUtc) {
            $vsRoot = 'C:/Program Files/Microsoft Visual Studio/2022/Community'
            $include = Join-Path $repositoryRoot 'Intermediate/vcpkg_installed/v143/x64-windows-static-md/include'
            $vorbis = Get-ChildItem -LiteralPath (Join-Path $repositoryRoot 'Intermediate/vcpkg_installed/v143/vcpkg/blds/miniaudio/src') -Recurse -Filter stb_vorbis.c -File | Select-Object -First 1
            if (-not $vorbis) { throw 'Build the engine with vcpkg first; miniaudio extras/stb_vorbis.c is required.' }
            $commands = @(
                '@echo off',
                ('call "{0}\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 -vcvars_ver=14.44 >nul' -f $vsRoot),
                'if errorlevel 1 exit /b 1',
                ('cl /nologo /std:c++20 /EHsc /O2 /utf-8 /w /I "{0}" /I "{1}" "{2}" /Fe:"{3}" /Fo:"{4}\ConvertSound.obj"' -f $vorbis.DirectoryName,$include,$converterSource,$Converter,$SourceDirectory),
                'exit /b %errorlevel%'
            )
            $buildFile = Join-Path $SourceDirectory 'build-converter.cmd'
            [IO.File]::WriteAllLines($buildFile,$commands,[Text.UTF8Encoding]::new($false))
            & $env:ComSpec /d /c $buildFile
            if ($LASTEXITCODE -ne 0) { throw 'Audio converter build failed.' }
        }
    }
    New-Item -ItemType Directory -Force -Path (Join-Path $SourceDirectory 'Decoded') | Out-Null
    $sources = Get-Content -LiteralPath $sourceManifest -Raw | ConvertFrom-Json
    foreach ($source in $sources) {
        $original = Join-Path $SourceDirectory ('Originals/' + $source.local)
        if ((Get-FileHash -LiteralPath $original -Algorithm SHA256).Hash -ne $source.sourceSha256) { throw "Original hash mismatch: $($source.local)" }
        $channels = if ($source.PSObject.Properties.Name -contains 'channels') { $source.channels } else { 1 }
        & $Converter $original (Join-Path $SourceDirectory ('Decoded/' + $source.local)) 0 1000 48000 0 float $channels
        if ($LASTEXITCODE -ne 0) { throw "Decoding failed: $($source.local)" }
    }
    if ($DownloadSources) {
        & node (Join-Path $PSScriptRoot 'PrepareLampNoise.mjs') --download
        if ($LASTEXITCODE -ne 0) { throw 'Recorded lamp source download failed.' }
    }
    $lampPlan = Get-Content -LiteralPath (Join-Path $repositoryRoot 'Game/Content/BabyDoll/Audio/LampNoiseSource.json') -Raw | ConvertFrom-Json
    $lampOriginal = Join-Path $SourceDirectory ('Originals/' + $lampPlan.local)
    if ((Get-FileHash -LiteralPath $lampOriginal -Algorithm SHA256).Hash -ne $lampPlan.sourceSha256) { throw 'Lamp recording source hash mismatch.' }
    & $Converter $lampOriginal (Join-Path $SourceDirectory ('Decoded/' + $lampPlan.decoded)) 0 1000 48000 0 float
    if ($LASTEXITCODE -ne 0) { throw 'Lamp recording decoding failed.' }
    & node (Join-Path $PSScriptRoot 'PrepareLampNoise.mjs')
    if ($LASTEXITCODE -ne 0) { throw 'Lamp noise preparation failed.' }
    & node (Join-Path $PSScriptRoot 'PrepareHorrorAudio.mjs')
    if ($LASTEXITCODE -ne 0) { throw 'Horror sound bank preparation failed.' }
    & node (Join-Path $PSScriptRoot 'ReviewHorrorAudio.mjs')
    if ($LASTEXITCODE -ne 0) { throw 'Horror sound bank validation failed.' }
}
finally {
    Pop-Location
    $env:BABYDOLL_AUDIO_SOURCE_ROOT = $oldSourceRoot
}
