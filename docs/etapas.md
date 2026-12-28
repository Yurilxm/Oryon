# Etapas

| Etapa | Entrega | Aceite | Situação |
|---|---|---|---|
| 0. Referência | DroidCam nos apps | `compatibilidade.md` preenchido | Não feita |
| 1. Câmera virtual | Imagem de teste animada, sem celular | Chega ao outro participante em WhatsApp e Teams e em 2 dos outros 3 apps; sobrevive a reiniciar o PC | Parcial: só WhatsApp |
| 2. Vídeo pelo Wi-Fi | Celular → prévia no PC | 720p30 por 10 min; mediana ≤ 150 ms, p95 ≤ 250 ms; sem atraso crescente | Aceita; falta medir bateria e temperatura |
| 3. Integração | Celular → câmera virtual → apps | 5 de 5 apps ou exceção documentada; 15 min em cada | Aceita no WhatsApp, com exceção |
| 4. Uso diário | Procura na rede, QR, IP manual, bandeja, reconexão | Pareia em 1 min; recusa aparelho não pareado; volta em 5 s | Aceita |
| 5. Robustez | Testes longos, instalador | 2 h sem queda nem memória crescente; desinstala sem deixar câmera | Em andamento |

## O que falta

- Teams, Discord, Meet e Zoom em chamada real (Etapas 1 e 3)
- Reiniciar o PC com a câmera `permanente` (Etapa 1)
- 2 horas seguidas, com memória do PC, bateria e temperatura do celular fora do cabo (Etapas 2 e 5)
- Instalar, usar e desinstalar de verdade, conferindo que a câmera some (Etapa 5)
- Opcional: comparar com o DroidCam (Etapa 0)

## Resultados

Medidos em um moto g17 (Android 15) no Wi-Fi de 2,4 GHz, com o PC no cabo.

**Etapa 3, WhatsApp:** 15 min 56 s de vídeo, 29,6 fps, atraso de 127 ms, p95 de 193 ms, nenhum quadro perdido, 1 queda. O outro lado vê sem espelhar.

**Etapa 4:**

- Pareamento por QR: conectado 25 s depois da primeira tentativa do PC.
- Celular achado em cerca de 1 s com o endereço guardado errado.
- Outro app tomou a câmera e saiu: o vídeo voltou em 2 s, na mesma conexão.
- Parar e Iniciar: conectado de novo em cerca de 1 s. Wi-Fi desligado e ligado: 5 s ou menos depois de voltar à rede, contados à mão.
- Código errado fica sem resposta.

## O que aprendemos

- **mDNS:** nenhum aparelho respondeu na rede de teste. A procura pergunta direto a cada endereço.
- **Exposição:** a 30 fps, o automático deste celular trava em 30 ms e ignora o brilho. O app assume o sensor (33 ms, ISO até o limite analógico) e, com "Pouca luz", alonga até 66 ms (15 fps). Se um aparelho não obedecer, volta ao automático. Diagnóstico: `adb -s SERIAL logcat -d -s OryonExposicao`.
- **Emulador:** não mede atraso, porque a câmera simulada marca a captura no futuro. O `oryon-medir` acusa isso.
- **Ponto vermelho na tela de espera:** a câmera não abriu a memória ou não recebeu o usuário, e nenhum vídeo vai entrar.
- **PC sobrecarregado:** compilar a toda carga durante a transmissão levou o atraso a 5 s e perdeu quadros. Voltou ao normal sozinho.
