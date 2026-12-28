# Etapas

| Etapa | Entrega | Aceite |
|---|---|---|
| 0. Referência | DroidCam nos apps | `compatibilidade.md` preenchido |
| 1. Câmera virtual | Imagem de teste animada, sem celular | Chega ao outro participante em WhatsApp e Teams e em 2 dos outros 3 apps; sobrevive a reiniciar o PC |
| 2. Vídeo pelo Wi-Fi | Celular → prévia no PC | 720p30 por 10 min; mediana ≤ 150 ms, p95 ≤ 250 ms; sem atraso crescente |
| 3. Integração | Celular → câmera virtual → apps | 5 de 5 apps ou exceção documentada; 15 min em cada |
| 4. Uso diário | Procura na rede, QR, IP manual, bandeja, reconexão | Pareia em 1 min; recusa aparelho não pareado; volta em 5 s |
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
- Observado: a câmera frontal do moto g17 sai um pouco escura. Causa medida na Etapa 3, abaixo.
- O emulador não mede atraso: a câmera simulada marca a captura no futuro. O `oryon-medir` acusa isso em "atraso medido desde a captura".

**Etapa 3: aceita no WhatsApp (27/12/2026); demais apps são exceção registrada.**

- Aceite: texto legível do outro lado nas duas câmeras (não espelha), fundo desfocado em pé, Parar → Iniciar volta sozinho, sem engasgos relevantes.
- Sessão da chamada: 15 min 56 s, 29,6 fps, atraso de 127 ms, p95 de 193 ms, nenhum quadro perdido, 1 queda. Atende também ao fps e ao atraso da Etapa 2.
- Exceção: Teams, Discord, Meet e Zoom, o reinício do PC com a câmera permanente e a bateria fora do cabo ficam para depois, por decisão do usuário.

Histórico da etapa:


- DLL nova instalada. `testar` no serviço do Windows: vídeo do programa chegou em 82 de 90 quadros, 29,8 fps em NV12 e YUY2.
- O `testar` acusou FALHA em NV12 e YUY2 por erro do próprio critério: a tela de espera se repete em ciclo. Corrigido para comparar cada quadro com o anterior.
- WhatsApp: vídeo do moto g17 na chamada. Câmera traseira boa; frontal bem escura.
- Frontal escura, lido no Android com ela ligada: exposição de 30 ms, no teto para 30 fps; ISO 914, de até 3200 sem ganho digital; compensação 0; medição já estabilizada. O teste do brilho pôs em dúvida a leitura de que havia folga (abaixo). O sensor aceita compensação de -2 a +2 EV, em passos de 0,5.
- App 0.3.0: brilho de -2 a +2 EV por câmera (frontal começa em +1), sem parar o vídeo, e "Pouca luz", que no moto g17 deve usar a faixa de 15 a 20 fps. Testado no emulador; falta ver o resultado no moto g17. Com "Pouca luz" ligado, o critério de 28 fps não se aplica.
- Outro app que use a câmera no celular, como o WhatsApp dele, toma a câmera do Oryon, e a transmissão para. Retomar sozinho fica para a Etapa 4.
- Chamada de 15 minutos no WhatsApp com outra pessoa (0.3.0, "Pouca luz"): aprovada no geral, com leve engasgo em movimento rápido. Cerca de 17 fps, atraso de 162 ms, p95 de 188 a 239 ms.
- Brilho sem "Pouca luz", medido no moto g17: a 30 fps o automático trava em 30 ms com ISO 914 na frontal e 3706 na traseira, e ignora qualquer brilho de -2 a +2. Com "Pouca luz", vai a 50 ms/ISO 2145 e 60 ms/ISO 8450.
- App 0.4.0: quando o automático trava com a imagem escura, o app assume o sensor (33 ms, ISO até 3200 na frontal e 6400 na traseira; mais com brilho positivo) e devolve quando a luz volta. No emulador a câmera obedeceu e o fps ficou em cerca de 29. No moto g17 obedeceu (33 ms, ISO 3200) e o brilho foi aprovado nas duas câmeras. Se um aparelho não obedecer, o app volta ao automático. Diagnóstico: `adb -s SERIAL logcat -d -s OryonExposicao`.
- App 0.4.1: "Pouca luz" não clareava mais porque dava a mesma luz do controle novo (50 ms/ISO 2145). Agora mantém 30 fps e só alonga o tempo quando o ISO chega ao limite, até 66 ms (15 fps), sem religar a câmera. No moto g17: frontal com luz suficiente seguiu a 30 fps; traseira no escuro dobrou a luz, a 15 fps.
- Sessão no moto g17 com o controle novo, 10 minutos: média de 27,9 fps (com trocas de câmera), atraso de 125 ms, p95 de 201 ms, nenhum quadro perdido.
- "Pouca luz" no moto g17: 50 ms por quadro, ISO 2175 a 2325, 20 fps no máximo. É a causa do fps baixo e de parte do atraso.
- Queda longa: das 20:09 às 20:44 o celular saiu do alcance do Wi-Fi (sinal de -70 dBm antes de cair) e o vídeo voltou sozinho. A segunda queda e a hora dos 720 quadros perdidos não ficaram registradas; o `sessao.log` passa a guardar isso.
- Em pé, as laterais agora mostram o próprio vídeo desfocado, no lugar do preto.
- Ponto vermelho na tela de espera: a câmera não abriu a memória ou não recebeu o usuário, e nenhum vídeo vai entrar.

**Etapa 4: aceita (27/12/2026).**

- mDNS trocado por pergunta direta a cada endereço da rede: neste PC, nenhum aparelho respondeu ao mDNS. No g17, achado em cerca de 1 s com o endereço guardado errado.
- Outro app tomou a câmera do g17 e saiu: o vídeo voltou em 2 s, na mesma conexão. Isto resolve a pendência da Etapa 3.
- Parar e Iniciar no g17: conectado de novo em cerca de 1 s. Código errado fica sem resposta.
- Pareamento por QR com o g17: conectado 25 s depois da primeira tentativa do PC ao abrir.
- Wi-Fi desligado e ligado: 34 s fora do ar, porque o celular entrou antes em outra rede da casa. De volta à rede certa, cerca de 5 s ou menos, pela contagem do usuário; o registro não separa os dois trechos.
- Fechar no X mantém a câmera; Sair encerra.
