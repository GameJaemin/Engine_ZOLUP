param([string]$Level = 'Game/Content/Maps/LV01_Exhibition.level.json', [string]$RuntimeDirectory = 'Binaries/v143/x64/LevelEditor')
$ErrorActionPreference = 'Stop'
$repositoryRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$executable = Join-Path $repositoryRoot "$RuntimeDirectory/SeonEngine.exe"
if (-not (Test-Path -LiteralPath $executable)) { throw 'Run Tools/AssetPipeline/EditLV01.ps1 -Build first.' }
# Explicit interactive game launch for inspecting the level's real dimensions.
Start-Process -FilePath $executable -ArgumentList ('--lv01-play="' + $Level + '"') -WorkingDirectory $repositoryRoot -WindowStyle Normal
