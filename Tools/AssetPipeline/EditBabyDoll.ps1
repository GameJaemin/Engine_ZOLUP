param([switch]$Build)
$ErrorActionPreference = 'Stop'
$repositoryRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$runtimeDirectory = 'Binaries/v143/x64/ContentEditor'
$executable = Join-Path $repositoryRoot "$runtimeDirectory/SeonEngine.exe"
if ($Build -or -not (Test-Path -LiteralPath $executable)) {
    & (Join-Path $PSScriptRoot 'BuildBabyDoll.ps1') -Configuration Debug -RuntimeDirectory $runtimeDirectory
}
# This script is an interactive editor launcher, invoked explicitly by the content author.
Start-Process -FilePath $executable -ArgumentList '--babydoll-editor' -WorkingDirectory $repositoryRoot -WindowStyle Normal
