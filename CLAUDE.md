# CLAUDE.md

Oryon: câmera do celular Android como webcam no Windows 11. Textos, comentários e identificadores em português do Brasil.

## Comandos

```powershell
.\scripts\compilar.ps1            # CMake + Ninja + testes (sem administrador)
.\scripts\instalar.ps1            # administrador: instala o que o compilar.ps1 deixou em windows\build\pacote
& "C:\Program Files\Oryon\oryon-camera.exe" testar
cd android; .\gradlew.bat :app:testDebugUnitTest :app:lintDebug :app:assembleDebug
```

O `compilar.ps1` também compila e testa o C# (`windows/Oryon.slnx`), que depende da `OryonNativo.dll` em Release.

## Git

- Branches com o tipo da convenção (`feat`, `fix`, `docs`, `refactor`, `chore`) e a descrição em português, sem acento: `feat/fundo-desfocado-em-pe`, `fix/metricas-da-sessao`. Nada de `etapa-N`.
- Um assunto por commit, mensagem em português. Push só quando pedido.

## Regras

- Uma etapa só começa com o aceite da anterior (`docs/etapas.md`). Vídeo na prévia não basta: tem de chegar ao outro participante.
- A DLL (`windows/Oryon.CameraVirtual`) roda em serviços do Windows, com outra conta. Ela só entrega quadros: rede, decodificação e arquivos do usuário ficam no app.
- O registro é em HKLM e a DLL fica em Arquivos de Programas; na pasta do usuário os serviços não a leem.
- Em `Fluxo`, a thread de quadros nunca pega `transicao_`: quem para a thread espera por ela segurando essa trava.
- O vídeo entra na DLL só por `comum/Ponte.h`. Quem cria a memória é a DLL, com acesso só para quem ligou a câmera. Mudou o formato: troque o número no nome e o teste em C# que o confere.
- Retire a câmera com `Remove()`, sem `Shutdown()` antes.
- `comum/Imagem.*` é C++ puro, testável sem câmera.
- O PC sempre inicia a conexão: em rede "Pública" o firewall do Windows barra a entrada.
- Mudou o protocolo: atualize `protocolo/README.md` e `vetores.txt`, que os testes dos dois lados leem.
- O certificado do celular é autoassinado e aceito de propósito; quem garante a identidade é a prova do código, presa a ele. Não retire essa conferência.
- A câmera do celular só liga com um PC autenticado, e desliga quando ele avisa (`USO`) que nada usa o vídeo: é ela que gasta a bateria. Só mande `USO` a quem marcou nos quadros que aceita.
- Fila cheia descarta até o próximo quadro-chave: não aumente a fila para "resolver" perda, isso vira atraso.
- `Exposicao.kt`: só corrige depois de a câmera obedecer à última ordem (leva cerca de 0,4 s); sem isso a imagem oscila.
- `Nativo.cpp`: amostra de saída nova a cada quadro; reaproveitar dá E_FAIL.
- Scripts `.ps1` em UTF-8 com BOM (PowerShell 5.1).
- Celular: sempre `adb -s SERIAL`, e só consultas, salvo pedido.
