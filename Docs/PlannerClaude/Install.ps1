# 기획자 PC에서 한 번 실행: 기획자용 Claude 규칙을 저장소 루트에 설치한다.
# 사용법(저장소 루트에서): powershell -ExecutionPolicy Bypass -File Docs\PlannerClaude\Install.ps1

$ErrorActionPreference = 'Stop'
$src  = $PSScriptRoot
$root = Resolve-Path (Join-Path $src '..\..')

New-Item -ItemType Directory -Force (Join-Path $root '.claude') | Out-Null
Copy-Item (Join-Path $src 'CLAUDE.local.md')     (Join-Path $root 'CLAUDE.local.md') -Force
Copy-Item (Join-Path $src 'settings.local.json') (Join-Path $root '.claude\settings.local.json') -Force

Write-Host "설치 완료: $root\CLAUDE.local.md, $root\.claude\settings.local.json"
Write-Host "Claude Code는 반드시 저장소 루트($root)를 작업 폴더로 열어야 수정 금지 규칙이 적용됩니다."
