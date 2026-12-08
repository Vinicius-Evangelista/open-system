# open/system

Código dos vídeos do canal open/system no YouTube: redes e sistemas explicados byte a byte, com programas pequenos que você roda na sua máquina.

## Vídeo 1: o que acontece quando você clica em um link, byte a byte

- Parte 1: o DNS, os envelopes, o cabo e a internet
- Parte 2: a conexão TCP, o TLS, o pedido HTTP e a tela

Os programas estão em [`video-1/`](video-1/):

| Programa | O que faz | Parte |
|---|---|---|
| [`dns.c`](video-1/dns.c) | Monta a consulta DNS byte a byte (29 bytes para example.com), manda por UDP e mostra a resposta e os IPs | 1 |
| [`http.c`](video-1/http.c) | Abre uma conexão TCP na porta 80, manda um pedido HTTP/1.1 escrito à mão (100 bytes) e imprime a resposta com cada `\r\n` visível | 2 |

### Compilar

```sh
# Linux e macOS
cc dns.c -o dns
cc http.c -o http

# Windows (MSYS2/MinGW)
gcc dns.c -o dns.exe -lws2_32
gcc http.c -o http.exe -lws2_32
```

### Rodar

```sh
./dns                          # example.com, perguntando ao 8.8.8.8
./dns example.com 1.1.1.1      # outro resolvedor; rode duas vezes e veja o TTL diminuir
./http                         # pedido e resposta de example.com, com os \r\n visíveis
```

O `http.c` usa HTTP sem criptografia de propósito, para o pedido ser legível. Sites de verdade usam HTTPS, que embrulha este mesmo texto no TLS.

### Rode você mesmo

Parte 1

- Windows: `Resolve-DnsName example.com`. Linux e macOS: `dig example.com +trace`.
- Windows: `ipconfig /displaydns` mostra o cache de DNS do sistema.
- `arp -a` (Windows, macOS) ou `ip neigh` (Linux): os IPs e MACs que o seu computador já conhece.
- Windows: `tracert example.com`. Linux e macOS: `traceroute example.com`.
- `ping example.com`: a ida e volta até o servidor. Repare no TTL da resposta.
- No Wireshark, o filtro `dns` mostra o pacote da consulta com os envelopes abertos.

Parte 2

- Windows: `Test-NetConnection example.com -Port 443`. Linux e macOS: `nc -vz example.com 443`.
- `openssl s_client -connect example.com:443 -servername example.com -brief`: a versão do TLS, o algoritmo e o certificado. No Windows, o `openssl` vem com o Git for Windows.
- `curl -v https://example.com`: o aperto de mãos e o pedido.
- Windows: salve um texto de duas linhas no Bloco de Notas e rode `Format-Hex arquivo.txt` (aparece `0D 0A`). Linux e macOS: `printf 'a\nb\n' | xxd` (só `0a`).
- Os tempos de cada etapa:

  ```sh
  curl -s -o /dev/null -w "dns:%{time_namelookup} tcp:%{time_connect} tls:%{time_appconnect} primeiro_byte:%{time_starttransfer}\n" https://example.com
  ```

  No Windows, use `curl.exe` e `-o NUL`.

example.com é um domínio reservado para exemplos. Rodar os programas algumas vezes não tem problema, mas não ponha nenhum deles num laço.

## Vídeo 2: containers não existem, o que o Docker faz de verdade, byte a byte

Para o kernel do Linux, um container é um processo comum com namespaces, um cgroup e outra raiz de arquivos. O programa está em [`video-2/`](video-2/):

| Programa | O que faz |
|---|---|
| [`container.c`](video-2/container.c) | Cria um container sem Docker, só com chamadas de sistema: `clone()` com namespaces novos, um cgroup v2 com limite de 64 MB, `pivot_root` para um rootfs do alpine, um `/proc` novo e `execv("/bin/sh")` |

Precisa de Linux com cgroup v2 (ou o WSL 2 no Windows) e de root. O passo a passo para preparar o rootfs, compilar e rodar está no [README da pasta](video-2/README.md).

### Rode você mesmo

- `docker run -d alpine sleep 600` e, na máquina, `ps -e` ou `pgrep sleep`: o mesmo processo, com outro PID.
- `ls -l /proc/<PID>/ns`: os namespaces do processo, um número por tipo.
- `docker run -d -m 64m alpine sleep 600` e `cat memory.max` na pasta do container em `/sys/fs/cgroup`: `67108864`.
- `docker save alpine -o alpine.tar` e `tar -tf alpine.tar`: a imagem como arquivos tar e um manifesto em JSON.
- `curl --unix-socket /var/run/docker.sock http://localhost/containers/json`: o pedido HTTP que a CLI manda ao `dockerd`.

No Docker Desktop do Windows e do Mac, os containers rodam numa máquina virtual Linux, e os comandos que olham a máquina (`ps`, `/proc`, `/sys/fs/cgroup`) precisam ser rodados dentro dela.

## Vídeo 3: RAG é só Ctrl+C, Ctrl+V: como a IA lê seus documentos, byte a byte

Vídeo: [LINK DO VÍDEO]

O modelo de linguagem não lê os seus documentos: ele lê um prompt em que um programa colou trechos deles, escolhidos por uma busca. O programa e os documentos estão em [`video-3/`](video-3/):

| Arquivo | O que é |
|---|---|
| [`rag.c`](video-3/rag.c) | Um RAG inteiro em C, sem biblioteca: guarda cada parágrafo como um trecho, pede os embeddings ao Ollama por HTTP escrito à mão, escolhe os 3 trechos de maior cosseno com a pergunta e cola esses trechos no prompt do `llama3.2:3b` |
| [`docs/`](video-3/docs/) | O manual de engenharia de uma empresa inventada para o vídeo, em oito arquivos Markdown. As regras são piada, não recomendação |

Precisa do [Ollama](https://ollama.com) com os modelos `nomic-embed-text` e `llama3.2:3b`, e de Linux, do WSL 2 no Windows ou de macOS, porque o programa usa sockets POSIX. O passo a passo para instalar, compilar e rodar, com a saída esperada, está no [README da pasta](video-3/README.md). As respostas podem variar com outra versão do modelo ou do Ollama.

### Rode você mesmo

- `curl localhost:11434/api/generate -d '{"model":"llama3.2:3b","prompt":"Posso fazer deploy na sexta?","stream":false,"options":{"temperature":0}}'`: a pergunta sem RAG, direto ao modelo.
- `./rag "Posso fazer deploy na sexta?" docs/*.md`: as três notas do cosseno, o tamanho do `pedido.json` e a resposta com os trechos colados.
- `xxd -l 32 pergunta.vec`: os primeiros bytes do vetor da pergunta, `float` de 32 bits em little-endian.
- `./rag "Posso usar o VS Code?" docs/*.md`: uma busca que erra.
- Troque o `sprintf` da função `ler` por `strcpy(t, linha);`, compile e pergunte `"Quantos cafés posso tomar por dia?"`: o trecho sem o título da seção.
- `./rag "Posso usar MongoDB?" docs/*.md`: o manual nunca escreve "MongoDB".

## Licença

MIT. Veja [LICENSE](LICENSE).
