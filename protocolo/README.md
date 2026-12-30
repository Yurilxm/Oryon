# Protocolo Oryon, versão 1

O celular é o servidor (TCP 47800, só TLS 1.3); o PC conecta. Números em big-endian.

Toda mensagem: `tipo u8`, `tamanho u32`, `dados`. Limites: 4 MiB vindo do celular, 1 KiB vindo do PC.

| Tipo | Sentido | Nome | Dados |
|---|---|---|---|
| 1 | celular → PC | OLA | versão u8, número único (32) |
| 64 | PC → celular | PROVA_PC | número único (32), HMAC (32) |
| 2 | celular → PC | PROVA_CELULAR | HMAC (32) |
| 3 | celular → PC | CONFIG | largura u16, altura u16, fps u8, rotação u16 (graus no sentido horário até ficar em pé), frontal u8 |
| 4 | celular → PC | QUADRO | número u32, marcas u8 (1: quadro-chave; 2: captura estimada; 4: aceita USO), captura i64, envio i64, H.264 Annex B |
| 5 | celular → PC | PONG | t0 i64 (eco), chegada i64, saída i64 |
| 6 | celular → PC | FIM | motivo u8: 1 código errado, 2 substituído por outra conexão, 3 parado pela pessoa, 4 câmera indisponível |
| 7 | celular → PC | PAUSA | vazio: outro app pegou a câmera, ou o PC disse que não precisa dela; os quadros voltam sozinhos |
| 65 | PC → celular | PING | t0 i64 |
| 66 | PC → celular | PEDIR_CHAVE | vazio |
| 67 | PC → celular | USO | u8: 1 algo no PC precisa do vídeo, 0 nada precisa |

"Captura estimada" quer dizer que a câmera não deu um horário aproveitável: vale o da saída do codificador, e o atraso medido fica menor que o real.

## Uso da câmera

Sem ninguém usando o vídeo (nem app com a "Oryon Camera" aberta, nem a prévia à vista), o PC manda USO 0. O celular desliga câmera e codificador, manda PAUSA e mantém a conexão com os PINGs. Com USO 1, liga de novo e recomeça em um quadro-chave. Toda conexão começa como se fosse USO 1.

O PC só manda USO depois de receber um quadro com a marca 4: um celular anterior à 0.6.0 derrubaria a conexão. Um PC antigo ignora a marca e recebe vídeo o tempo todo.

## Relógios

Tempos em microssegundos, no relógio monotônico de quem envia. O PC estima a diferença entre os relógios pelo PING de menor ida e volta.

## Autenticação

O código mostrado no celular são 80 bits em Base32 (16 letras). O certificado é autoassinado, então quem garante a identidade é a prova, presa ao certificado que cada lado vê:

`HMAC-SHA256(segredo, rótulo + SHA256(certificado) + número do celular + número do PC)`

Rótulos ASCII: `oryon-1-pc` e `oryon-1-celular`. Um intermediário apresenta outro certificado, e a prova não confere. Antes da prova do PC, o celular não liga a câmera nem envia nada além do OLA.

## Pareamento por QR

O PC sorteia um código novo e mostra `oryon:1:CÓDIGO` em um QR. O celular lê, passa a usar esse código e começa a transmitir. O código anterior deixa de valer: um celular fica pareado com um PC por vez.

## Procura na rede (UDP 47800)

Sem mDNS: muitos roteadores não repassam multicast entre o Wi-Fi e o cabo. O PC pergunta direto a cada endereço da rede de casa, começando pelo último usado, e só o celular que tem o mesmo código responde.

- Pergunta: `ORYP`, versão u8, número único (16), prova (16)
- Resposta: `ORYR`, versão u8, prova (16)

Prova: os 16 primeiros bytes de `HMAC-SHA256(segredo, rótulo + número)`, com os rótulos `oryon-1-procura` e `oryon-1-achado`. Pergunta errada fica sem resposta. A resposta é menor que a pergunta e só indica o endereço: quem garante a identidade continua sendo a autenticação da conexão.

O número do quadro conta também os descartados pelo celular, para o PC medir a perda.

`vetores.txt` é lido pelos testes dos dois lados.
