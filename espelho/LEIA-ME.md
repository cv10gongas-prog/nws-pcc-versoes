# nws-espelho

Programa à parte que recebe o ecrã do iPhone pela rede («Duplicar ecrã») e o entrega ao NWS - Personal Command Center.

- Licença: GPL-3.0 ou posterior, porque usa a biblioteca do UxPlay: <https://github.com/FDH2/UxPlay>,
  versão `026f9ba` (1.74). O texto da licença é o ficheiro `LICENSE` desse projeto.
- `placa.patch` muda a escolha da placa de rede: com uma VPN ligada, o anúncio saía por ela e o iPhone não o via.
  Aplica-se antes de compilar.
- O som é descodificado pelo FFmpeg 7.1.6 (<https://github.com/FFmpeg/FFmpeg>, LGPL-2.1 ou posterior), só com os
  descodificadores AAC e ALAC: `som.sh`.
- Compilar no MSYS2 UCRT64, com `mingw-w64-ucrt-x86_64-gcc`, `-libplist` e `-openssl`:
  `bash som.sh <pasta do FFmpeg>` e `bash compilar.sh <pasta do UxPlay> <pasta do FFmpeg> nws-espelho.exe`
- O protocolo é o AirPlay, sem ligação à Apple nem aprovação dela. Uma atualização do iPhone pode deixar de o aceitar.
- Não grava nem envia nada: a imagem e o som saem só para o programa que o abriu.
