# nws-espelho

Programa à parte que recebe o ecrã do iPhone pela rede («Duplicar ecrã») e o entrega ao NWS - Personal Command Center.

- Licença: GPL-3.0 ou posterior, porque usa a biblioteca do UxPlay: <https://github.com/FDH2/UxPlay>,
  versão `026f9ba` (1.74). O texto da licença é o ficheiro `LICENSE` desse projeto.
- `placa.patch` muda a escolha da placa de rede: com uma VPN ligada, o anúncio saía por ela e o iPhone não o via.
  Aplica-se antes de compilar.
- Compilar no MSYS2 UCRT64, com `mingw-w64-ucrt-x86_64-gcc`, `-libplist` e `-openssl`:
  `bash compilar.sh <pasta do UxPlay> nws-espelho.exe`
- O protocolo é o AirPlay, sem ligação à Apple nem aprovação dela. Uma atualização do iPhone pode deixar de o aceitar.
- Não grava nem envia nada: a imagem sai só para o programa que o abriu.
