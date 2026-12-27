# Copia a câmera para Arquivos de Programas e registra a DLL.
# A pasta do usuário não serve: os serviços de câmera do Windows não a leem.
#Requires -RunAsAdministrator
param([ValidateSet('Release', 'Debug')][string]$Config = 'Release')
$ErrorActionPreference = 'Stop'
$origem = Join-Path $PSScriptRoot "..\windows\build\$Config"
$destino = Join-Path $env:ProgramFiles 'Oryon'
foreach ($a in 'OryonCameraVirtual.dll', 'oryon-camera.exe') {
    if (-not (Test-Path (Join-Path $origem $a))) { throw "Falta $a. Rode scripts\compilar.ps1 antes." }
}
if (Get-Process oryon-camera, Oryon -ErrorAction SilentlyContinue) { throw 'Feche o Oryon e o oryon-camera (Ctrl+C) antes de instalar.' }
New-Item -ItemType Directory -Force $destino | Out-Null
try {
    Copy-Item (Join-Path $origem 'OryonCameraVirtual.dll'), (Join-Path $origem 'oryon-camera.exe') $destino -Force
} catch {
    throw "Não deu para copiar. Feche os apps que usam câmera, espere um minuto e tente de novo. $_"
}
$p = Start-Process regsvr32.exe -ArgumentList '/s', "`"$destino\OryonCameraVirtual.dll`"" -Wait -PassThru
if ($p.ExitCode) { throw "O registro da DLL falhou (código $($p.ExitCode))." }
Write-Host "Instalado em $destino. Teste, sem administrador: & `"$destino\oryon-camera.exe`" testar"
