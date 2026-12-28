# Oryon

Usa a câmera do celular Android como webcam no Windows 11, pela rede de casa. Uso pessoal, só vídeo, sem nuvem.

**Estado:** Etapa 1 com validação parcial (WhatsApp). Etapa 2 com aceite parcial: vídeo do celular no PC com atraso mediano de 114 ms; faltam os 10 minutos seguidos. Etapa 3 com aceite parcial: vídeo do celular em chamada do WhatsApp; faltam os 15 minutos seguidos.

1. Instale as ferramentas: [docs/ferramentas.md](docs/ferramentas.md)
2. `.\scripts\compilar.ps1` compila e testa, sem administrador
3. `.\scripts\instalar-camera.ps1` instala a câmera, como administrador
4. `& "C:\Program Files\Oryon\oryon-camera.exe" testar` confere pelo Windows

## Uso

1. `cd android; .\gradlew.bat :app:assembleDebug` gera `app\build\outputs\apk\debug\app-debug.apk`
2. No celular, abra o Oryon e toque em **Iniciar**
3. No PC, abra `windows\Oryon.App\bin\Release\net10.0-windows\Oryon.exe`, digite o endereço e o código e conecte
4. Clique em **Ligar câmera** e escolha "Oryon Camera" no app de chamada. Em pé, as laterais mostram o próprio vídeo desfocado; sem celular, a câmera mostra "Aguardando o celular"
5. Vídeo escuro: ajuste o **Brilho** no celular; cada câmera guarda o seu. No escuro, o app aumenta a sensibilidade sozinho, a 30 fps. Se ainda faltar luz, ligue **Pouca luz**, que deixa o vídeo menos fluido
6. Travou ou caiu: `%LOCALAPPDATA%\Oryon\sessao.log` guarda a hora de cada queda e perda
7. Para medir 10 minutos, desconecte o app e rode `windows\Oryon.Medir\bin\Release\net10.0-windows\oryon-medir.exe`

Só um computador recebe por vez: o mais novo toma o lugar do anterior.

Etapas e critérios: [docs/etapas.md](docs/etapas.md). Resultados por app: [docs/compatibilidade.md](docs/compatibilidade.md).
