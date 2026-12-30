# Etapas

| Etapa | Entrega | Aceite | Situação |
|---|---|---|---|
| 1. Câmera virtual | Imagem de teste animada, sem celular | Chega ao outro participante em WhatsApp e Teams e em 2 dos outros 3 apps; sobrevive a reiniciar o PC | Aceita, pelo relato do autor; o que o outro lado viu só está detalhado no WhatsApp |
| 2. Vídeo pelo Wi-Fi | Celular → prévia no PC | 720p30 por 10 min; mediana ≤ 150 ms, p95 ≤ 250 ms; sem atraso crescente | Aceita; bateria medida na 0.5.0; falta a temperatura |
| 3. Integração | Celular → câmera virtual → apps | 5 de 5 apps ou exceção documentada; 15 min em cada | Aceita, com exceção: Discord não testado; 15 min medidos só no WhatsApp |
| 4. Uso diário | Procura na rede, QR, IP manual, bandeja, reconexão | Pareia em 1 min; recusa aparelho não pareado; volta em 5 s | Aceita |
| 5. Robustez | Testes longos, instalador | 2 h sem queda nem memória crescente; desinstala sem deixar câmera | Em andamento |

## O que falta

- Repetir com a 0.6.0 o teste fora do cabo: bateria com a câmera em espera e temperatura do celular (Etapas 2 e 5)
- Em chamada real, sair da espera: se o vídeo volta sozinho e em quanto tempo (Etapa 5)
- Memória do PC em 2 horas seguidas (Etapa 5)
- Discord em chamada real: não testado, por bloqueio regional no momento (Etapas 1 e 3)
- Conferir, logo depois de desinstalar, que "Oryon Camera" some dos apps (Etapa 5)

## Resultados

Medidos em um moto g17 (Android 15) no Wi-Fi de 2,4 GHz, com o PC no cabo.

**Etapa 3, WhatsApp:** 15 min 56 s de vídeo, 29,6 fps, atraso de 127 ms, p95 de 193 ms, nenhum quadro perdido, 1 queda. O outro lado vê sem espelhar.

**Etapa 4:**

- Pareamento por QR: conectado 25 s depois da primeira tentativa do PC.
- Celular achado em cerca de 1 s com o endereço guardado errado.
- Outro app tomou a câmera e saiu: o vídeo voltou em 2 s, na mesma conexão.
- Parar e Iniciar: conectado de novo em cerca de 1 s. Wi-Fi desligado e ligado: 5 s ou menos depois de voltar à rede, contados à mão.
- Código errado fica sem resposta.

**Etapa 5, instalação real da 0.5.0.0** em `C:\Program Files\Oryon`, relatada pelo autor: instalado, desinstalado, instalado de novo e PC reiniciado. A câmera virtual continuou registrada, o pareamento se manteve e o Oryon reconectou rápido.

**Etapa 5, bateria fora do cabo, 0.5.0** (29/12/2026, `dumpsys batterystats` e `sessao.log`): 3 h 05 min de vídeo, 29,5 fps, atraso de 129 ms, 1 queda. A bateria foi de 51% a 21% em 2 h 54 min, cerca de 10 pontos por hora. A câmera ficou ligada o tempo todo, com o app na tela só por 38 min. Pela estimativa do Android, câmera e codificador são 96% do gasto do app. Daí a 0.6.0 desligar os dois quando nada no PC usa o vídeo.

**Etapa 5, câmera em espera, 0.6.0** (30/12/2026, celular e PC reais): sem ninguém usando o vídeo, o PC avisou e o Android registrou a câmera desligada na mesma hora, com a conexão de pé. A volta do vídeo só foi conferida nos testes automáticos.

## O que aprendemos

- **mDNS:** nenhum aparelho respondeu na rede de teste. A procura pergunta direto a cada endereço.
- **Exposição:** a 30 fps, o automático deste celular trava em 30 ms e ignora o brilho. O app assume o sensor (33 ms, ISO até o limite analógico) e, com "Pouca luz", alonga até 66 ms (15 fps). Se um aparelho não obedecer, volta ao automático. Diagnóstico: `adb -s SERIAL logcat -d -s OryonExposicao`.
- **Emulador:** não mede atraso, porque a câmera simulada marca a captura no futuro. O `oryon-medir` acusa isso.
- **Ponto vermelho na tela de espera:** a câmera não abriu a memória ou não recebeu o usuário, e nenhum vídeo vai entrar.
- **PC sobrecarregado:** compilar a toda carga durante a transmissão levou o atraso a 5 s e perdeu quadros. Voltou ao normal sozinho.

## Notificação fixa no celular

"Oryon – Câmera ligada: transmitindo para o computador" não é falha de segundo plano. O Android exige uma notificação de todo serviço em primeiro plano, e é esse serviço que mantém a câmera ligada com a tela apagada. Qualquer app que trabalhe assim mostra uma.

- O Oryon já a cria no canal **Transmissão** com importância baixa, sem som.
- Para mudar a exibição: Configurações > Aplicativos > Oryon > Notificações > **Transmissão**. Os nomes variam com o aparelho.
- Ela sai ao tocar em **Parar**. Do Android 13 em diante pode ser dispensada com o dedo, e a transmissão continua.

## Origem do código

Em 27/12/2026, todas as versões dos arquivos de texto do histórico foram comparadas, linha a linha, com a versão atual dos outros quatro projetos mobile do autor. A comparação acha cópia de linhas, não ideias em comum.

| Projeto | O que há no Oryon |
|---|---|
| Veto | `gradlew`, `gradlew.bat`, `gradle.properties`, wrapper e `data_extraction_rules.xml` idênticos; partes do Gradle e do manifesto; algumas cores do tema |
| Os outros três | Nenhum código, comentário ou referência. Só coincidem linhas padrão do Android e do Gradle |
