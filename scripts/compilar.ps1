# Compila a parte Windows (C++ e depois C#) e roda os testes. Não exige administrador.
# Em Release, deixa em windows\build\pacote o que o instalar.ps1 copia.
param([ValidateSet('Release', 'Debug')][string]$Config = 'Release')
$ErrorActionPreference = 'Stop'
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) { throw 'Faltam as Build Tools. Veja o README.' }
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Falta o compilador C++. Veja o README.' }

$env:PATH += ";$(Split-Path $vswhere)" # o vcvars64 procura o vswhere no PATH
# Traz para esta sessão o ambiente do compilador
cmd /c "`"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul && set" | ForEach-Object {
    if ($_ -match '^([^=]+)=(.*)$') { Set-Item -Path "env:$($Matches[1])" -Value $Matches[2] }
}
$origem = Join-Path $PSScriptRoot '..\windows'
$saida = Join-Path $origem "build\$Config"
cmake -S $origem -B $saida -G Ninja "-DCMAKE_BUILD_TYPE=$Config"
if ($LASTEXITCODE) { throw 'Falha ao configurar.' }
cmake --build $saida
if ($LASTEXITCODE) { throw 'Falha ao compilar.' }
ctest --test-dir $saida --output-on-failure
if ($LASTEXITCODE) { throw 'Testes falharam.' }

# O app em C# leva a OryonNativo.dll compilada em Release
if ($Config -eq 'Release') {
    Remove-Item env:Platform -ErrorAction SilentlyContinue # o vcvars64 a define, e ela mudaria a pasta de saída do C#
    if (-not (Get-Command dotnet -ErrorAction SilentlyContinue)) { throw 'Falta o SDK do .NET 10. Veja o README.' }
    dotnet build (Join-Path $origem 'Oryon.slnx') -c Release --nologo -v quiet
    if ($LASTEXITCODE) { throw 'Falha ao compilar o C#.' }
    dotnet test (Join-Path $origem 'Oryon.Testes') -c Release --no-build --nologo
    if ($LASTEXITCODE) { throw 'Testes em C# falharam.' }

    $pacote = Join-Path $origem 'build\pacote'
    if (Test-Path $pacote) { Remove-Item $pacote -Recurse -Force }
    dotnet publish (Join-Path $origem 'Oryon.App') -c Release --no-build --nologo -v quiet -o $pacote
    if ($LASTEXITCODE) { throw 'Falha ao montar o pacote.' }
    Get-ChildItem $pacote -Filter *.pdb | Remove-Item
    Copy-Item (Join-Path $saida 'OryonCameraVirtual.dll'), (Join-Path $saida 'oryon-camera.exe') $pacote
    Write-Host "Pronto para instalar: $((Resolve-Path $pacote).Path)"
}
