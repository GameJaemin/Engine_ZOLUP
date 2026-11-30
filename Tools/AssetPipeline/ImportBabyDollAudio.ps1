[CmdletBinding()]
param([string]$SourceDirectory, [string]$Converter, [switch]$DownloadSources)

# 기존 진입점도 새로운 전문 공포음원 파이프라인을 사용한다.
& (Join-Path $PSScriptRoot 'ImportHorrorAudio.ps1') @PSBoundParameters
