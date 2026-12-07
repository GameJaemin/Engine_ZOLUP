param([switch]$Build, [string]$RuntimeDirectory = 'Binaries/v143/x64/LevelEditor')
$ErrorActionPreference = 'Stop'
$repositoryRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$executable = Join-Path $repositoryRoot "$RuntimeDirectory/SeonEngine.exe"
if ($Build -or -not (Test-Path -LiteralPath $executable)) {
    & (Join-Path $PSScriptRoot 'BuildBabyDoll.ps1') -Configuration Release -RuntimeDirectory $RuntimeDirectory
}
# Interactive editor launch requested by the level author.
Start-Process -FilePath $executable -ArgumentList '--editor' -WorkingDirectory $repositoryRoot -WindowStyle Normal
