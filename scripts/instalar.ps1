# Instala o Oryon em Arquivos de Programas, com atalho no menu Iniciar. Compile antes, sem administrador: scripts\compilar.ps1
# A pasta do usuário não serve: os serviços de câmera do Windows não leem a DLL de lá.
#Requires -RunAsAdministrator
$ErrorActionPreference = 'Stop'
$pacote = Join-Path $PSScriptRoot '..\windows\build\pacote'
$destino = Join-Path $env:ProgramFiles 'Oryon'
$atalho = Join-Path $env:ProgramData 'Microsoft\Windows\Start Menu\Programs\Oryon.lnk'
$programas = 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Oryon'

foreach ($a in 'Oryon.exe', 'OryonNativo.dll', 'OryonCameraVirtual.dll', 'oryon-camera.exe') {
    if (-not (Test-Path (Join-Path $pacote $a))) { throw "Falta $a. Rode scripts\compilar.ps1 antes." }
}
if (Get-Process oryon-camera, Oryon -ErrorAction SilentlyContinue) { throw 'Feche o Oryon (ícone perto do relógio > Sair) e o oryon-camera antes de instalar.' }

# A lista diz ao desinstalador, e à próxima instalação, quais arquivos são do Oryon
$lista = Join-Path $destino 'arquivos.txt'
$novos = @(Get-ChildItem $pacote -File | ForEach-Object Name) + 'desinstalar.ps1'
$antigos = if (Test-Path $lista) { @(Get-Content $lista -Encoding UTF8) } else { @() }
New-Item -ItemType Directory -Force $destino | Out-Null
Set-Content $lista (@($antigos) + $novos | Sort-Object -Unique) -Encoding UTF8 # se parar no meio, dá para desinstalar
try {
    foreach ($a in Get-ChildItem $pacote -File) {
        $em = Join-Path $destino $a.Name
        # A DLL igual fica onde está: o Windows pode estar com ela aberta
        if ((Test-Path $em) -and (Get-FileHash $em).Hash -eq (Get-FileHash $a.FullName).Hash) { continue }
        Copy-Item $a.FullName $em -Force
    }
    Copy-Item (Join-Path $PSScriptRoot 'desinstalar.ps1') $destino -Force
    foreach ($a in $antigos | Where-Object { $_ -notin $novos }) { Remove-Item (Join-Path $destino $a) -Force -ErrorAction SilentlyContinue }
} catch {
    throw "Não deu para copiar. Feche os apps que usam câmera, espere um minuto e tente de novo. $_"
}
Set-Content $lista $novos -Encoding UTF8

$p = Start-Process regsvr32.exe -ArgumentList '/s', "`"$destino\OryonCameraVirtual.dll`"" -Wait -PassThru
if ($p.ExitCode) { throw "O registro da DLL falhou (código $($p.ExitCode))." }

$exe = Join-Path $destino 'Oryon.exe'
$l = (New-Object -ComObject WScript.Shell).CreateShortcut($atalho)
$l.TargetPath = $exe
$l.WorkingDirectory = $destino
$l.Description = 'Celular como câmera do Windows'
$l.Save()

# Aparece em Configurações > Aplicativos
New-Item $programas -Force | Out-Null
$dados = @{
    DisplayName     = 'Oryon'
    DisplayVersion  = (Get-Item $exe).VersionInfo.FileVersion
    DisplayIcon     = $exe
    InstallLocation = $destino
    UninstallString = "powershell.exe -NoProfile -ExecutionPolicy Bypass -File `"$destino\desinstalar.ps1`""
}
foreach ($n in $dados.Keys) { Set-ItemProperty $programas $n $dados[$n] }
$kb = [int]((Get-ChildItem $destino -File | Measure-Object Length -Sum).Sum / 1KB)
foreach ($n in @{ NoModify = 1; NoRepair = 1; EstimatedSize = $kb }.GetEnumerator()) { Set-ItemProperty $programas $n.Key $n.Value -Type DWord }

Write-Host "Oryon $($dados.DisplayVersion) instalado em $destino. Abra pelo menu Iniciar."
