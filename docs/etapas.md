# Etapas

| Etapa | Entrega | Aceite |
|---|---|---|
| 0. Referência | DroidCam nos apps | `compatibilidade.md` preenchido |
| 1. Câmera virtual | Imagem de teste animada, sem celular | Chega ao outro participante em WhatsApp e Teams e em 2 dos outros 3 apps; sobrevive a reiniciar o PC |
| 2. Vídeo pelo Wi-Fi | Celular → prévia no PC | 720p30 por 10 min; mediana ≤ 150 ms, p95 ≤ 250 ms; sem atraso crescente |
| 3. Integração | Celular → câmera virtual → apps | 5 de 5 apps ou exceção documentada; 15 min em cada |
| 4. Uso diário | mDNS, QR, IP manual, bandeja, reconexão | Pareia em 1 min; recusa aparelho não pareado; volta em 5 s |
| 5. Robustez | Testes longos, instalador | 2 h sem queda nem memória crescente; desinstala sem deixar câmera |

Se WhatsApp ou Teams falhar na Etapa 1, o projeto para e é reavaliado antes do app Android.

## Situação

**Etapa 1: validação parcial (27/12/2026).**

- Feito: testes automáticos; `testar` pelo Windows com NV12 e YUY2 a 30 fps; WhatsApp em chamada real.
- Pendente: Teams, mais dois entre Discord, Meet e Zoom, e reiniciar o PC com a câmera `permanente`. Os outros apps foram adiados por decisão do usuário.

**Etapa 2: aceite parcial (27/12/2026).**

- Emulador: conexão TLS com código, código errado recusado, 720p a cerca de 29 fps, troca de câmera, rotação, tela apagada, parar e retomar.
- moto g17, cerca de 50 s com trocas de câmera: 720p, mediana de 114 ms, pior p95 de 190 ms, sem atraso crescente, rede de 2,9 ms, sem delay perceptível.
- A "queda" dessa medição foi o botão Parar no celular, confirmado no log do Android. O medidor agora separa os dois casos e calcula o fps pelo tempo que rodou.
- Pendente: 10 minutos seguidos (fps e estabilidade), temperatura e bateria fora do cabo. Entram junto com os testes longos da Etapa 5.
- Observado: a câmera frontal do moto g17 sai um pouco escura. O app pede 30 fps fixos, o que limita a exposição a 1/30 s. Ajuste de brilho fica para a Etapa 4.
- O emulador não mede atraso: a câmera simulada marca a captura no futuro. O `oryon-medir` acusa isso em "atraso medido desde a captura".

**Etapa 3: escrita, falta instalar e validar.**

- Testado sem instalar: memória compartilhada, composição em pé e deitado, reabrir a câmera, celular que some, acesso negado sem usuário, ligar e desligar pelo `Oryon.exe`. A câmera soma cerca de 2 ms ao atraso.
- Falta provar no serviço do Windows, com a DLL nova instalada: `oryon-camera testar` tem de mostrar "OK vídeo do programa".
- Falta: 15 minutos no WhatsApp com o moto g17. O resumo "Sessão" do `Oryon.exe` serve também para o fps e a estabilidade pendentes da Etapa 2.
- Ponto vermelho na tela de espera: a câmera não abriu a memória ou não recebeu o usuário, e nenhum vídeo vai entrar.
