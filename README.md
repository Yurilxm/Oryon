# Oryon

Usa a câmera do celular Android como webcam no Windows 11, pela rede de casa. Uso pessoal, só vídeo, sem nuvem.

**Estado:** funciona no WhatsApp a 30 fps, com atraso de cerca de 125 ms e pareamento por QR (Etapas 1 a 4). Próxima: robustez (Etapa 5). Outros apps ainda não foram testados.

1. Instale as ferramentas: [docs/ferramentas.md](docs/ferramentas.md)
2. `.\scripts\compilar.ps1` compila e testa, sem administrador
3. `.\scripts\instalar-camera.ps1` instala a câmera, como administrador
4. `& "C:\Program Files\Oryon\oryon-camera.exe" testar` confere pelo Windows

## Uso

1. `cd android; .\gradlew.bat :app:assembleDebug` gera `app\build\outputs\apk\debug\app-debug.apk`
2. No PC, abra `windows\Oryon.App\bin\Release\net10.0-windows\Oryon.exe`. Na primeira vez ele mostra um QR (depois, em **Parear celular**)
3. No celular, abra o Oryon, toque em **Parear com o computador** e aponte para o QR. Nas outras vezes, basta **Iniciar**: o PC acha o celular mesmo se o endereço mudar
4. Clique em **Ligar câmera** e escolha "Oryon Camera" no app de chamada. Em pé, as laterais mostram o próprio vídeo desfocado; sem celular, a câmera mostra "Aguardando o celular"
5. Vídeo escuro: ajuste o **Brilho** no celular; cada câmera guarda o seu. No escuro, o app aumenta a sensibilidade sozinho, a 30 fps. Se ainda faltar luz, ligue **Pouca luz**: o fps só cai se for preciso
6. Travou ou caiu: `%LOCALAPPDATA%\Oryon\sessao.log` guarda a hora de cada queda e perda
7. Para medir 10 minutos, desconecte o app e rode `windows\Oryon.Medir\bin\Release\net10.0-windows\oryon-medir.exe`

Fechar a janela deixa o Oryon perto do relógio; para encerrar, clique ali com o botão direito e escolha **Sair**. Ele lembra se a câmera estava ligada, e **Iniciar com o Windows** fica no mesmo menu.

Se outro app pegar a câmera do celular, o vídeo volta sozinho quando ele soltar.

Só um computador recebe por vez: o mais novo toma o lugar do anterior.

Etapas e critérios: [docs/etapas.md](docs/etapas.md). Resultados por app: [docs/compatibilidade.md](docs/compatibilidade.md).
