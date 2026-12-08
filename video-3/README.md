# Um RAG em C, sem biblioteca

`rag.c` é um RAG inteiro em pouco mais de 200 linhas. Ele lê documentos em Markdown e guarda cada parágrafo como um trecho, com o nome do arquivo e o título da seção na frente. Depois pede ao Ollama o embedding (um vetor de 768 números) de cada trecho e da pergunta, calcula o cosseno entre a pergunta e cada trecho, copia os 3 trechos de nota mais alta para dentro do prompt e manda o prompt ao modelo de linguagem. A conversa com o Ollama é HTTP escrito à mão num socket TCP, como o `http.c` do vídeo 1.

A base de conhecimento em `docs/` é o manual de engenharia de uma empresa inventada para o vídeo, em oito arquivos (deploy, estilo, editores, arquitetura, Git, IA, reuniões, cultura). As regras são piada, não recomendação.

O programa roda em Linux, no WSL 2 do Windows e no macOS, porque usa sockets POSIX (`sys/socket.h`, `arpa/inet.h`, `unistd.h`). Ele não compila no Windows fora do WSL. O teste do vídeo foi feito no Ubuntu 24.04 do WSL 2, com o Ollama 0.22.0 rodando só na CPU; no macOS ele não foi testado.

## 1. Instalar o Ollama e baixar os modelos

O Ollama roda os modelos na sua máquina e atende pedidos HTTP em `localhost:11434`. No Linux e no WSL:

```sh
curl -fsSL https://ollama.com/install.sh | sh
```

No macOS, baixe o instalador em https://ollama.com/download. Para conferir se ele está no ar:

```sh
curl localhost:11434        # Ollama is running
```

Se não estiver, rode `ollama serve` em outro terminal. Depois baixe os dois modelos:

```sh
ollama pull nomic-embed-text   # 274 MB: transforma texto em vetor
ollama pull llama3.2:3b        # 2,0 GB: escreve a resposta
```

No Windows, instale o Ollama dentro do WSL, como no teste. O programa se conecta a `127.0.0.1:11434` do Linux, e por padrão o WSL 2 não enxerga o `localhost` de um Ollama instalado no Windows.

## 2. Compilar

```sh
cc -Wall -Wextra -O2 rag.c -o rag -lm
```

O `-lm` liga a biblioteca de matemática, por causa do `sqrtf` do cosseno. Não deve aparecer nenhum aviso.

## 3. Rodar

Rode de dentro desta pasta, para os trechos saírem com `docs/...` na frente, como no vídeo (o caminho entra no texto de cada trecho e, por isso, também no vetor):

```sh
./rag "Posso fazer deploy na sexta?" docs/*.md
```

No teste do vídeo, a saída foi:

```
30 trechos, 768 números cada, 92160 bytes de vetores
0.7552  trecho   9: [docs/deploy.md · Sexta-feira] Deploy na sexta é permitido...
0.6824  trecho  10: [docs/deploy.md · Quando dá errado] Se o deploy derrubar a...
0.6685  trecho   8: [docs/deploy.md · Dias e horários] Deploys em produção a...
pedido.json: 669 bytes

resposta: Não, não é permitido fazer deploy na sexta-feira após as 14h.
```

A primeira linha conta os trechos e o espaço que os vetores ocupam (30 × 768 × 4 bytes). As três seguintes são os trechos escolhidos, com a nota do cosseno (1 é a mesma direção, 0 é nada em comum). Depois vem o tamanho do pedido mandado ao modelo e, no fim, a resposta.

A primeira execução demora mais, porque o Ollama carrega os dois modelos na memória. Com eles já carregados, a execução levou cerca de 1,4 s no teste.

O programa grava dois arquivos na pasta atual, reescritos a cada execução:

- `pergunta.vec`: os 768 números da pergunta, como `float` de 32 bits, 3.072 bytes.
- `pedido.json`: o corpo exato do pedido enviado ao modelo, com os trechos colados no prompt.

O pedido usa `temperature` 0, então a resposta se repete na mesma máquina. Com outra versão do modelo, outra versão do Ollama ou outra máquina, as notas e as respostas podem mudar um pouco, e o modelo pode responder com outras palavras.

Se aparecer `ollama: Connection refused`, o Ollama não está rodando. Se aparecer `resposta inesperada:` seguido de uma mensagem dizendo que o modelo não foi encontrado, falta o `ollama pull` daquele modelo.

## 4. Experimentos do vídeo

### O que foi colado

A mesma pergunta direto ao modelo, sem RAG:

```sh
curl localhost:11434/api/generate -d '{"model":"llama3.2:3b","prompt":"Posso fazer deploy na sexta?","stream":false,"options":{"temperature":0}}'
```

A resposta vem dentro do campo `response` do JSON (com o `jq` instalado, acrescente `| jq -r .response` para ler só o texto). No vídeo, ela começou com "Claro que sim!", e o `prompt_eval_count` foi de 33 tokens.

Agora cole você mesmo a seção `## Sexta-feira` de `docs/deploy.md` antes da pergunta e compare:

```sh
curl localhost:11434/api/generate -d '{"model":"llama3.2:3b","prompt":"Responda usando só o trecho abaixo.\n\nDeploy na sexta é permitido até as 14h. Depois disso, só com um bolo para quem estiver de plantão no fim de semana.\n\nPergunta: Posso fazer deploy na sexta?","stream":false,"options":{"temperature":0}}'
```

Para mandar de novo o pedido exato que o `rag.c` montou (com os três trechos), use o `pedido.json` que ele gravou. No vídeo, o `prompt_eval_count` desse pedido foi de 188 tokens:

```sh
curl localhost:11434/api/generate -d @pedido.json
```

### Texto vira número

O embedding da pergunta, com a etiqueta que o `nomic-embed-text` pede na frente:

```sh
curl localhost:11434/api/embed -d '{"model":"nomic-embed-text","input":"search_query: Posso fazer deploy na sexta?"}'
```

Volta uma lista de 768 números no campo `embeddings`. O `rag.c` grava a mesma lista em binário no `pergunta.vec`:

```sh
ls -l pergunta.vec       # 3072 bytes
xxd -l 32 pergunta.vec   # os 8 primeiros floats; no vídeo, começou com da17 0d3d
```

Se o `xxd` não estiver instalado, no Ubuntu ele vem com `sudo apt install xxd`. Para ler os primeiros números e o comprimento do vetor (que sai perto de 1):

```sh
python3 -c 'import struct; v=struct.unpack("768f",open("pergunta.vec","rb").read()); print(v[:4]); print(sum(x*x for x in v)**.5)'
```

### A busca é um cosseno

Qualquer pergunta mostra as três notas antes da resposta:

```sh
./rag "Quanto tempo dura a daily?" docs/*.md
```

E uma em que a busca erra:

```sh
./rag "Posso usar o VS Code?" docs/*.md
```

O manual diz que o editor oficial é o Vim e que os outros são tolerados. No teste, esse parágrafo ficou fora dos três, e o modelo respondeu "Não, pois o editor oficial é o Vim." Troque a pergunta por "Posso usar outro editor além do Vim?" e compare as notas.

### Picotar os documentos

Na função `ler`, a linha que cola o arquivo e a seção na frente de cada parágrafo é esta:

```c
sprintf(t, "[%s · %s] %s", arquivo, secao, linha);
```

Troque por `strcpy(t, linha);`, à mão ou com o `sed`, que grava uma cópia sem mexer no original:

```sh
sed 's/sprintf(t, "\[%s · %s\] %s", arquivo, secao, linha);/strcpy(t, linha);/' rag.c > rag-sem-origem.c
cc -O2 rag-sem-origem.c -o rag-sem-origem -lm
./rag-sem-origem "Quantos cafés posso tomar por dia?" docs/*.md
./rag "Quantos cafés posso tomar por dia?" docs/*.md
```

No teste, as duas versões acharam o parágrafo certo em primeiro lugar. Sem o título da seção, o modelo respondeu que não havia informação sobre cafés, porque a palavra "café" só está no título `## Café`. Com o título, respondeu "Três."

### A pergunta do fim do vídeo

O manual nunca escreve a palavra MongoDB. A busca acha a regra certa?

```sh
./rag "Posso usar MongoDB?" docs/*.md
```

Veja quais trechos entram e compare com o que `docs/arquitetura.md` diz sobre bancos de dados.

## Limites

O programa é um exemplo para aprender, feito para ser lido de uma vez:

- Recalcula todos os vetores a cada execução e não guarda nada em disco. Sistemas de verdade calculam os vetores uma vez e usam um banco de vetores.
- Cada linha de texto é um trecho. Títulos `#` são ignorados e títulos `##` viram a seção; o resto (inclusive `###`) vira trecho. Cabem até 512 trechos, com linhas de até 4.095 bytes.
- Não trata erros do HTTP e usa HTTP/1.0 para o Ollama responder de uma vez, sem pedaços. Dos escapes `\uXXXX` da resposta, só desfaz os de caracteres ASCII.
