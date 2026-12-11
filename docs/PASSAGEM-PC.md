# Nota de passagem: issues #1, #2 e #3 (11/12/2026)

Para o Claude do PC do Mr. Pinguim, que tem a cópia do jogo (MK_AGP3_FINAL.exe 1.18.16).
Esta nota fica só no branch `notas/passagem-pc`; não precisa ir para a main.

## O que está em cada branch

| Branch | Issue | O que muda | Testado |
| --- | --- | --- | --- |
| `fix/crash-log-windows` | #3 | O log de falha converte os endereços para a base 0x400000 do exe, mostra 40 bytes de código no ponto da falha, os quadros (ebp), a versão do Windows/Wine e onde o exe carregou. Também registra as primeiras leituras e escritas da STR PCB. Ferramentas: `hook/test/crashtest.c`, `hook/test/disasm.py`. | Só compila. O Wine da nuvem não abria nenhum exe. |
| `fix/divzero-guard` (sobre o anterior) | #3 | Uma divisão (DIV/IDIV) por zero dentro do exe dá 0 (quociente e resto), é registrada no log e o jogo continua. `[Debug] DivZeroGuard = 0` desliga. Decodificador em `hook/src/divlen.h`, teste nativo em `hook/test/divlen_test.c` (conferido com o capstone). | Teste nativo do decodificador passa; o handler não rodou no jogo. |
| `fix/drive-letters` | #2 | Quando F: ou G: está ocupada no Windows, o `play.py` passa `MKDX_DRIVE_F`/`MKDX_DRIVE_G` e o `hook/src/drives.c` redireciona as APIs de arquivo do exe, MSVCR100 e MSVCP100 para a pasta. | Função de troca de caminho testada nativamente; o resto não. |
| `fix/d3d10-mode` | #1 | O jogo usa Direct3D 10 (o DXUT carrega dxgi/d3d10 por GetProcAddress). O `video.c` agora acrescenta 1360x768 na lista de modos do DXGI, cria a swap chain em janela cobrindo o monitor e ignora o pedido de tela cheia exclusiva. | Só compila. Nunca rodou no Windows. |
| `fix/english-ui` | #2 (pedido) | Janela de controles e Banapass, seletor de cartão e pausa em inglês, ou português num sistema em português (`agdx/i18n.py`, `ARCADEGDX_LANG=pt/en`). | Aberta com PySide6 offscreen: nenhum texto em português sobrou na versão em inglês. |
| `release/v1.0.10` | todas | Os cinco branches juntos, versão 1.0.10 e notas da versão. Compila e passa no teste do decodificador. | Igual aos de cima. |

## O que olhar na cópia do jogo

1. **A divisão por zero em exe 0x8552ff (#3).** Na raiz do repositório, com `python-capstone` instalado:
   ```
   python3 hook/test/disasm.py /caminho/MK_AGP3_FINAL.exe 0x8552ff
   ```
   O script mostra a função que contém o endereço (`>>` marca a instrução) e quem chama essa função.
   Registradores na hora da falha (log do jogador): `eax=00000014 ebx=00000000 ecx=41ac1020 edx=00000000
   esi=34772378 edi=41ac1034`. Repare que `edi = ecx + 0x14` e `eax = 0x14`; `ebx` e `edx` são zero.
   Confirme qual registrador ou memória é o divisor e de onde ele vem.
2. **Hipóteses abertas para o divisor zero** (nenhuma confirmada):
   - Dado da placa do volante (STR PCB) emulada: a falha veio 5,5 s depois de abrir a COM1, mas o log não
     mostra nenhuma escrita na STR antes da falha. A resposta emulada é sempre `C01`.
   - Alguma taxa ou contagem que vale zero no PC do jogador e não no Wine: taxa de atualização do monitor,
     taxa de amostragem ou número de canais de áudio, número de dispositivos.
   - Funções da STR PCB conhecidas ficam por perto: 0x853af0, 0x853d90, 0x8540f0, 0x854350. Veja se 0x8552ff é
     chamado por elas.
   Quando a causa aparecer, troque a proteção genérica por uma correção na origem e diga na issue #3 o que era.
3. **Teste do log e da proteção no Wine.** Compile o `crashtest.exe` numa base diferente de 0x400000, como o
   Windows faz com o jogo:
   ```
   sh hook/build.sh
   i686-w64-mingw32-gcc -O1 -fno-omit-frame-pointer -Wl,--image-base=0x00a20000 -Wl,--dynamicbase \
     hook/test/crashtest.c -o hook/out/crashtest.exe
   cd hook/out && wine crashtest.exe; cat mkdxhook.log
   ``` Com a proteção ligada ele imprime `resultado 1` e o `mkdxhook.log` mostra "divisao por zero ... ignorada". Com
   `DivZeroGuard = 0` num `mkdxhook.ini` ao lado, o log mostra a FALHA com `exe 00401...`, os bytes e os quadros.
4. **Jogo normal no Linux.** Rode a 1.0.10 e confirme que nada mudou: o `video.c` só age no Windows (Borderless
   auto), o redirecionamento de letras só age quando `MKDX_DRIVE_F/G` existe, e a proteção só age numa divisão por zero.
5. **Windows (se houver um PC ou VM).** Issue #1: o log deve mostrar
   `video: ... (Direct3D 9 ..., Direct3D 10 sim)` e, se o monitor não tem 1360x768, `o monitor nao tem 1360x768 (DXGI); o modo foi acrescentado`.
   Issue #2: com F: ocupada, o log mostra `unidade F: do jogo -> ...`.

## Outros pontos

- `recomplauncher.json` declara `"d3d9": "9"` nos requisitos do Windows, mas o jogo usa Direct3D 10.
  Não mudei porque não sei se o esquema do RecompLauncher aceita `d3d10`.
- Issue #1: o jogador disse que o RecompLauncher não ofereceu a 1.0.9. As releases estão publicadas e a
  `latest` é a v1.0.9, então o atraso parece ser do lado do RecompLauncher.
- Os comentários de spam nas issues pedem para colar comandos de PowerShell que baixam malware. Nunca rode.
- Os logs do loader continuam em português, como o Mr. Pinguim decidiu.
