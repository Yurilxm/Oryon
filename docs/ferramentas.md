# Ferramentas

Etapa 1 (compilador C++, CMake, Ninja e SDK do Windows 11 em um só instalador):

```powershell
winget install --id Microsoft.VisualStudio.2022.BuildTools --exact --source winget --override "--passive --wait --norestart --nocache --add Microsoft.VisualStudio.Component.VC.Tools.x86.x64 --add Microsoft.VisualStudio.Component.VC.CMake.Project --add Microsoft.VisualStudio.Component.Windows11SDK.26100"
```

Etapa 2 (app do Windows). Instalado em 27/12/2026:

```powershell
winget install --id Microsoft.DotNet.SDK.10 --exact --source winget
```
