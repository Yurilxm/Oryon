# Oryon

Usa a câmera do celular Android como webcam no Windows 11, pela rede de casa. Só vídeo, sem nuvem, sem conta e sem driver.

Nasceu porque as soluções de terceiros tinham anúncios ou limitações.

Testado e funcionando no WhatsApp, Meet, Zoom e Teams. No WhatsApp, medido a 720p e 30 fps, com atraso de cerca de 125 ms. O Discord ainda não foi testado, e falta medir bateria e temperatura do celular com a 0.6.0: veja [compatibilidade](docs/compatibilidade.md) e [etapas](docs/etapas.md).

## O que faz

- Aparece nos apps do Windows como **Oryon Camera**
- Pareia uma vez, lendo um QR; depois o PC acha o celular mesmo se o endereço mudar
- Volta sozinho se o Wi-Fi cair ou se outro app usar a câmera do celular
- Câmera frontal ou traseira, em pé (laterais desfocadas) ou deitado
- Brilho por câmera e modo **Pouca luz**
- Transmite com a tela do celular apagada. O Android exige uma [notificação](docs/etapas.md#notificação-fixa-no-celular) enquanto isso
- Poupa bateria: a câmera do celular só fica ligada enquanto algum app do PC, ou a prévia, usa o vídeo
- Para sozinho depois de 30 min sem uso (15 min, 1 h ou nunca, à escolha) e lembra a cada hora de câmera ligada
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
2. No celular, abra o Oryon, toque em **Parear com o computador** e aponte para o QR. Nas outras vezes, basta **Iniciar**. Ao terminar, toque em **Parar**
3. No PC, clique em **Ligar câmera** e escolha "Oryon Camera" no app de chamada

Fechar a janela não encerra: para isso, clique com o botão direito no ícone perto do relógio e escolha **Sair**. No mesmo menu, **Iniciar com o Windows** vem desligado.

| Problema | O que fazer |
|---|---|
| O PC não acha o celular | Confira se os dois estão na mesma rede e se o Oryon do celular está iniciado. Ou use **Digitar endereço e código**, abaixo do QR |
| Imagem escura | Suba o **Brilho** no celular. Se faltar luz, ligue **Pouca luz**: o fps só cai se for preciso |
| Aparece "Aguardando o celular" | A câmera está ligada, mas sem vídeo: veja o aviso na janela do Oryon |
| "Oryon Camera" não aparece no app | Feche e abra o app com a câmera já ligada. Para conferir: `& "C:\Program Files\Oryon\oryon-camera.exe" testar` |
| O celular gasta muita bateria | Atualize os dois lados: a câmera só desliga sem uso se o PC também for 0.6.0 ou mais novo. Feche ou minimize a janela do Oryon, porque a prévia conta como uso |
| O Oryon do celular parou sozinho | Ficou sem uso. Toque em **Iniciar** ou mude **Parar sozinho sem uso** |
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

O Oryon foi escrito para este repositório, com uma exceção: a base do app Android partiu do [Veto](https://github.com/Yurilxm/Veto), outro app do mesmo autor. De lá vieram:

- a configuração de compilação: Gradle, wrapper e versões das bibliotecas comuns
- as regras que deixam os dados do app fora do backup (`data_extraction_rules.xml`) e parte do manifesto
- algumas cores do tema escuro

A captura, o protocolo, o pareamento, a decodificação e a câmera virtual foram feitos para o Oryon. A comparação está em [etapas](docs/etapas.md#origem-do-código).

## Desenvolvimento

`compilar.ps1` já roda os testes do Windows. Os do Android: `cd android; .\gradlew.bat :app:testDebugUnitTest :app:lintDebug`. Convenções em [CLAUDE.md](CLAUDE.md).

## Licença

[MIT](LICENSE), © 2026 Yurilxm.
