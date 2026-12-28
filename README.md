# Oryon

Usa a câmera do celular Android como webcam no Windows 11, pela rede de casa. Só vídeo, sem nuvem, sem conta e sem driver.

Funciona no WhatsApp Desktop a 720p e 30 fps, com atraso de cerca de 125 ms. Teams, Discord, Meet e Zoom ainda não foram testados: veja [compatibilidade](docs/compatibilidade.md) e [etapas](docs/etapas.md).

## O que faz

- Aparece nos apps do Windows como **Oryon Camera**
- Pareia uma vez, lendo um QR; depois o PC acha o celular mesmo se o endereço mudar
- Volta sozinho se o Wi-Fi cair ou se outro app usar a câmera do celular
- Câmera frontal ou traseira, em pé (laterais desfocadas) ou deitado
- Brilho por câmera e modo **Pouca luz**
- Transmite com a tela do celular apagada, sempre com notificação
- No PC, fica perto do relógio com a janela fechada
- Vídeo cifrado (TLS 1.3); a câmera só liga para o PC pareado

## Requisitos

- Windows 11 de 64 bits. O Windows 10 não tem câmera virtual nativa
- Android 10 ou mais novo
- PC e celular na mesma rede de casa. Redes de visitantes costumam isolar os aparelhos

## Instalação

Não há instalador pronto para baixar: você compila no seu PC. Use o PowerShell.

**1. Ferramentas** (pule as que já tiver; ocupam alguns GB):

```powershell
winget install --id Git.Git --exact --source winget
winget install --id Microsoft.VisualStudio.2022.BuildTools --exact --source winget --override "--passive --wait --norestart --nocache --add Microsoft.VisualStudio.Component.VC.Tools.x86.x64 --add Microsoft.VisualStudio.Component.VC.CMake.Project --add Microsoft.VisualStudio.Component.Windows11SDK.26100"
winget install --id Microsoft.DotNet.SDK.10 --exact --source winget
winget install --id Microsoft.OpenJDK.17 --exact --source winget
winget install --id Google.AndroidStudio --exact --source winget
```

Abra o Android Studio uma vez e conclua o assistente: ele baixa o SDK do Android e pede para aceitar as licenças. Depois abra um PowerShell novo, para ele enxergar as ferramentas.

**2. Código e compilação** (sem administrador):

```powershell
git clone https://github.com/Yurilxm/Oryon.git
cd Oryon
powershell -ExecutionPolicy Bypass -File .\scripts\compilar.ps1
```

**3. Instalar no Windows.** Feche os apps que usam câmera, abra o PowerShell **como administrador** na pasta do projeto e rode:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\instalar.ps1
```

Instala em `C:\Program Files\Oryon` e cria o atalho no menu Iniciar. Para atualizar, compile e rode de novo.

**4. App do celular:**

```powershell
$env:ANDROID_HOME = "$env:LOCALAPPDATA\Android\Sdk"   # onde o Android Studio instala
cd android
.\gradlew.bat :app:assembleDebug
```

Copie `android\app\build\outputs\apk\debug\app-debug.apk` para o celular e abra-o, permitindo a instalação. Com depuração USB ligada, também dá para usar `& "$env:ANDROID_HOME\platform-tools\adb.exe" install -r app\build\outputs\apk\debug\app-debug.apk`.

**Desinstalar:** Configurações > Aplicativos > Oryon. O pareamento guardado fica; para apagá-lo também, rode `scripts\desinstalar.ps1 -ApagarDados`.

## Como usar

1. No PC, abra o **Oryon**. Na primeira vez ele mostra um QR (depois, em **Parear celular**)
2. No celular, abra o Oryon, toque em **Parear com o computador** e aponte para o QR. Nas outras vezes, basta **Iniciar**
3. No PC, clique em **Ligar câmera** e escolha "Oryon Camera" no app de chamada

Fechar a janela não encerra: para isso, clique com o botão direito no ícone perto do relógio e escolha **Sair**. No mesmo menu, **Iniciar com o Windows** vem desligado.

| Problema | O que fazer |
|---|---|
| O PC não acha o celular | Confira se os dois estão na mesma rede e se o Oryon do celular está iniciado. Ou use **Digitar endereço e código**, abaixo do QR |
| Imagem escura | Suba o **Brilho** no celular. Se faltar luz, ligue **Pouca luz**: o fps só cai se for preciso |
| Aparece "Aguardando o celular" | A câmera está ligada, mas sem vídeo: veja o aviso na janela do Oryon |
| "Oryon Camera" não aparece no app | Feche e abra o app com a câmera já ligada. Para conferir: `& "C:\Program Files\Oryon\oryon-camera.exe" testar` |
| Travou ou caiu | `%LOCALAPPDATA%\Oryon\sessao.log` guarda a hora de cada queda e perda |

Só um PC recebe por vez: o mais novo toma o lugar do anterior.

## Arquitetura

```text
CELULAR (Kotlin, Compose)               PC
CameraX → H.264 (MediaCodec)            Oryon.exe (C#, WPF): prévia, pareamento, bandeja
  → fila curta → servidor TLS  ◄──────    conecta, decodifica e gira a imagem
                                            │ memória compartilhada
                                            ▼
                                        DLL (C++, Media Foundation), nos serviços do Windows
                                            ▼
                                        WhatsApp e outros apps
```

| Pasta | Conteúdo |
|---|---|
| `android/` | App do celular: `camera`, `rede`, `servico` e `ui` |
| `windows/Oryon.App` | Janela e bandeja |
| `windows/Oryon.Core` | Rede, protocolo, procura e medidas |
| `windows/Oryon.CameraVirtual` | A DLL da câmera |
| `windows/Oryon.Nativo` | Decodificador e ligação do C# com a câmera |
| `windows/Oryon.Camera`, `windows/Oryon.Medir` | Ferramentas para testar a câmera e medir atraso e fps |
| `protocolo/` | [Formato das mensagens](protocolo/README.md) e valores que os testes dos dois lados conferem |

Escolhas que explicam o resto:

- **O PC inicia a conexão**, então o firewall do Windows não precisa ser aberto.
- **Atraso antes de perfeição:** com a rede lenta, quadros velhos são descartados em vez de enfileirados.
- **O código do QR prova a identidade** dos dois lados. O certificado do celular é autoassinado, e a prova é presa a ele.
- **A DLL só entrega imagens.** Ela roda em um serviço do sistema; rede e arquivos ficam no programa.

## De onde veio

O Oryon reúne, em módulos separados, o que funcionou melhor em quatro projetos mobile anteriores do autor:

| Projeto anterior | O que veio dele | Onde está no Oryon |
|---|---|---|
| App nativo de segurança (Kotlin, Compose) | Base de compilação, serviço em primeiro plano, permissões, tema, e nunca mostrar "ativo" sem estar | `servico`, `ui`, Gradle |
| Assistente pessoal com app Android | Parear uma vez só e reencontrar o PC sozinho | `rede` |
| App de contas da casa (React Native) | Ler um convite por QR, com aviso claro quando o QR é de outra coisa | `ui/LeitorDeQr.kt` |
| App de treino (React Native) | Regras puras, separadas da tela, com o tempo recebido de fora para testar sem aparelho | `camera/Exposicao.kt`, `Oryon.Core/Medidor.cs` |

Do primeiro veio também código de configuração; dos outros, as ideias, reescritas em Kotlin e C#. A captura, o protocolo, a decodificação e a câmera virtual foram feitos para o Oryon.

## Desenvolvimento

`compilar.ps1` já roda os testes do Windows. Os do Android: `cd android; .\gradlew.bat :app:testDebugUnitTest :app:lintDebug`. Convenções em [CLAUDE.md](CLAUDE.md).
