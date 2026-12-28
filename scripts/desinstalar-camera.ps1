# Desfaz o instalar-camera.ps1. Se usou a câmera permanente, rode antes: oryon-camera remover
#Requires -RunAsAdministrator
$ErrorActionPreference = 'Stop'
$destino = Join-Path $env:ProgramFiles 'Oryon'
$dll = Join-Path $destino 'OryonCameraVirtual.dll'
if (Get-Process oryon-camera, Oryon -ErrorAction SilentlyContinue) { throw 'Feche o Oryon e o oryon-camera (Ctrl+C) antes.' }
if (Test-Path $dll) {
    $p = Start-Process regsvr32.exe -ArgumentList '/u', '/s', "`"$dll`"" -Wait -PassThru
    if ($p.ExitCode) { throw "Falha ao retirar o registro (código $($p.ExitCode))." }
}
# Só os arquivos que o instalador criou
foreach ($a in $dll, (Join-Path $destino 'oryon-camera.exe')) { if (Test-Path $a) { Remove-Item $a -Force } }
if ((Test-Path $destino) -and -not (Get-ChildItem $destino -Force)) { Remove-Item $destino }
Write-Host 'Oryon removido.'
