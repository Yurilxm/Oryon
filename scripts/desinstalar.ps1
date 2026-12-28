# Retira o Oryon: câmera, registro, atalho e arquivos. O instalador deixa uma cópia deste script junto do programa.
# O pareamento em %LOCALAPPDATA%\Oryon fica, a menos que se use -ApagarDados.
param([switch]$ApagarDados)
$ErrorActionPreference = 'Stop'
$destino = Join-Path $env:ProgramFiles 'Oryon'
$atalho = Join-Path $env:ProgramData 'Microsoft\Windows\Start Menu\Programs\Oryon.lnk'
$programas = 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Oryon'

$eu = New-Object Security.Principal.WindowsPrincipal ([Security.Principal.WindowsIdentity]::GetCurrent())
if (-not $eu.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    # Aberto por Configurações > Aplicativos: pede a permissão do Windows
    $args2 = '-NoProfile', '-NoExit', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSCommandPath`""
    if ($ApagarDados) { $args2 += '-ApagarDados' }
    Start-Process powershell.exe -Verb RunAs -ArgumentList $args2
    return
}
if (Get-Process oryon-camera, Oryon -ErrorAction SilentlyContinue) { throw 'Feche o Oryon (ícone perto do relógio > Sair) e o oryon-camera antes.' }

$dll = Join-Path $destino 'OryonCameraVirtual.dll'
$teste = Join-Path $destino 'oryon-camera.exe'
if (Test-Path $dll) {
    # Antes do registro: sem a DLL, a câmera permanente ficaria órfã no Windows
    if (Test-Path $teste) {
        & $teste remover
        if ($LASTEXITCODE) { Write-Warning 'Não deu para conferir a câmera permanente. Se "Oryon Camera" continuar aparecendo, reinicie o PC.' }
    }
    $p = Start-Process regsvr32.exe -ArgumentList '/u', '/s', "`"$dll`"" -Wait -PassThru
    if ($p.ExitCode) { throw "Falha ao retirar o registro (código $($p.ExitCode))." }
}

# Só os arquivos que o instalador criou. A lista e este script saem por último: se algo falhar, dá para repetir
$lista = Join-Path $destino 'arquivos.txt'
$nomes = if (Test-Path $lista) { @(Get-Content $lista -Encoding UTF8) } else { 'OryonCameraVirtual.dll', 'oryon-camera.exe' }
try {
    foreach ($a in $nomes | Where-Object { $_ -ne 'desinstalar.ps1' }) {
        $em = Join-Path $destino $a
        if (Test-Path $em) { Remove-Item $em -Force }
    }
} catch {
    throw "Um arquivo está em uso. Feche os apps que usam câmera, espere um minuto e rode de novo. $_"
}
foreach ($a in $atalho, $lista, (Join-Path $destino 'desinstalar.ps1')) { if (Test-Path $a) { Remove-Item $a -Force } }
if ((Test-Path $destino) -and -not (Get-ChildItem $destino -Force)) { Remove-Item $destino }

# "Iniciar com o Windows", se estava ligado para esta instalação
$inicio = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'
$valor = (Get-ItemProperty $inicio -ErrorAction SilentlyContinue).Oryon
if ($valor -and $valor.StartsWith("`"$destino\")) { Remove-ItemProperty $inicio Oryon }
if ($ApagarDados) {
    foreach ($a in (Join-Path $env:LOCALAPPDATA 'Oryon'), 'HKCU:\Software\Oryon') { if (Test-Path $a) { Remove-Item $a -Recurse -Force } }
}
if (Test-Path $programas) { Remove-Item $programas -Recurse }
Write-Host 'Oryon removido.'
