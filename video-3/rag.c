/*
 * rag.c: um RAG inteiro, sem biblioteca. Lê documentos em Markdown, guarda
 * cada parágrafo (uma linha de texto) como um trecho, com o nome do arquivo e
 * o título da seção na frente, pede ao Ollama o embedding de cada trecho e da pergunta, acha os trechos
 * mais parecidos com a pergunta pelo cosseno e cola esses trechos no prompt
 * que vai para o modelo de linguagem.
 *
 * Fala HTTP com o Ollama por um socket TCP, com o pedido escrito à mão, como
 * o http.c do vídeo 1.
 *
 * Compilar (Linux ou WSL):  cc -Wall -Wextra -O2 rag.c -o rag -lm
 * Rodar:                    ./rag "pergunta" docs/*.md
 *
 * Grava pergunta.vec (os 768 floats da pergunta, para ver no xxd) e
 * pedido.json (o corpo exato enviado ao modelo).
 */
#include <math.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define EMBED "nomic-embed-text"
#define LLM "llama3.2:3b"
#define DIM 768 /* números por vetor no nomic-embed-text */
#define MAX_TRECHOS 512
#define TOPO 3 /* quantos trechos vão para o prompt */

static char *trecho[MAX_TRECHOS];
static float vetor[MAX_TRECHOS][DIM];
static int n_trechos;

/* manda um POST ao Ollama (localhost:11434) e devolve a resposta inteira */
static char *post(const char *caminho, const char *corpo) {
    int s = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in end = {.sin_family = AF_INET, .sin_port = htons(11434)};
    inet_pton(AF_INET, "127.0.0.1", &end.sin_addr);
    if (connect(s, (struct sockaddr *)&end, sizeof end) < 0) {
        perror("ollama");
        exit(1);
    }
    char cab[256];
    int n = snprintf(cab, sizeof cab,
                     "POST %s HTTP/1.0\r\nHost: localhost\r\n"
                     "Content-Type: application/json\r\nContent-Length: %zu\r\n\r\n",
                     caminho, strlen(corpo));
    if (write(s, cab, n) != n || write(s, corpo, strlen(corpo)) != (ssize_t)strlen(corpo)) {
        perror("write");
        exit(1);
    }

    size_t cap = 1 << 16, tam = 0;
    char *r = malloc(cap);
    ssize_t lido;
    while ((lido = read(s, r + tam, cap - tam - 1)) > 0)
        if ((tam += lido) == cap - 1) r = realloc(r, cap *= 2);
    r[tam] = 0;
    close(s);
    return r;
}

/* copia o texto para dentro de aspas JSON, escapando o que precisa */
static char *json_texto(char *d, const char *t) {
    *d++ = '"';
    for (; *t; t++) {
        if (*t == '"' || *t == '\\') *d++ = '\\', *d++ = *t;
        else if (*t == '\n') *d++ = '\\', *d++ = 'n';
        else *d++ = *t;
    }
    *d++ = '"';
    *d = 0;
    return d;
}

/* pede o embedding de um texto e guarda os DIM números em v */
static void embedding(const char *texto, float *v) {
    char *corpo = malloc(strlen(texto) * 2 + 64), *p = corpo;
    p += sprintf(p, "{\"model\":\"" EMBED "\",\"input\":");
    p = json_texto(p, texto);
    strcpy(p, "}");
    char *r = post("/api/embed", corpo);
    char *c = strstr(r, "\"embeddings\":[[");
    if (!c) {
        fprintf(stderr, "resposta inesperada: %s\n", r);
        exit(1);
    }
    c += 15;
    for (int i = 0; i < DIM; i++) v[i] = strtof(c, &c), c++; /* pula a vírgula */
    free(corpo);
    free(r);
}

/* cosseno: produto escalar dividido pelos dois comprimentos */
static float cosseno(const float *a, const float *b) {
    float ab = 0, aa = 0, bb = 0;
    for (int i = 0; i < DIM; i++) ab += a[i] * b[i], aa += a[i] * a[i], bb += b[i] * b[i];
    return ab / (sqrtf(aa) * sqrtf(bb));
}

/* lê um Markdown e guarda cada parágrafo como um trecho, com o arquivo e a
 * seção na frente, para o trecho não perder o contexto quando for colado */
static void ler(const char *arquivo) {
    FILE *f = fopen(arquivo, "r");
    if (!f) {
        perror(arquivo);
        exit(1);
    }
    char linha[4096], secao[4096] = "";
    while (fgets(linha, sizeof linha, f) && n_trechos < MAX_TRECHOS) {
        linha[strcspn(linha, "\n")] = 0;
        if (linha[0] == 0 || (linha[0] == '#' && linha[1] == ' ')) continue; /* vazia ou título */
        if (strncmp(linha, "## ", 3) == 0) {
            snprintf(secao, sizeof secao, "%s", linha + 3);
            continue;
        }
        char *t = malloc(strlen(arquivo) + strlen(secao) + strlen(linha) + 8);
        sprintf(t, "[%s · %s] %s", arquivo, secao, linha);
        trecho[n_trechos++] = t;
    }
    fclose(f);
}

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "uso: %s \"pergunta\" doc.md [doc.md ...]\n", argv[0]);
        return 1;
    }
    const char *pergunta = argv[1];
    for (int i = 2; i < argc; i++) ler(argv[i]);

    /* 1. indexar: um vetor por trecho (o prefixo é exigência do modelo) */
    char buf[9000];
    for (int i = 0; i < n_trechos; i++) {
        snprintf(buf, sizeof buf, "search_document: %s", trecho[i]);
        embedding(buf, vetor[i]);
    }
    printf("%d trechos, %d números cada, %zu bytes de vetores\n", n_trechos, DIM,
           (size_t)n_trechos * DIM * sizeof(float));

    /* 2. buscar: o vetor da pergunta contra todos os outros */
    float q[DIM], nota[MAX_TRECHOS];
    snprintf(buf, sizeof buf, "search_query: %s", pergunta);
    embedding(buf, q);
    FILE *f = fopen("pergunta.vec", "wb");
    fwrite(q, sizeof(float), DIM, f);
    fclose(f);

    int ordem[MAX_TRECHOS];
    for (int i = 0; i < n_trechos; i++) nota[i] = cosseno(q, vetor[i]), ordem[i] = i;
    for (int i = 0; i < TOPO; i++) /* seleção: só os TOPO melhores */
        for (int j = i + 1; j < n_trechos; j++)
            if (nota[ordem[j]] > nota[ordem[i]]) {
                int t = ordem[i];
                ordem[i] = ordem[j], ordem[j] = t;
            }
    for (int i = 0; i < TOPO; i++)
        printf("%.4f  trecho %3d: %.60s...\n", nota[ordem[i]], ordem[i], trecho[ordem[i]]);

    /* 3. colar: Ctrl+C nos trechos, Ctrl+V no prompt */
    size_t cap = strlen(pergunta) + 512;
    for (int i = 0; i < TOPO; i++) cap += strlen(trecho[ordem[i]]) + 2;
    char *prompt = malloc(cap);
    strcpy(prompt, "Responda usando só os trechos abaixo.\n\n");
    for (int i = 0; i < TOPO; i++) {
        strcat(prompt, trecho[ordem[i]]);
        strcat(prompt, "\n\n");
    }
    strcat(prompt, "Pergunta: ");
    strcat(prompt, pergunta);

    char *corpo = malloc(cap * 2 + 128), *p = corpo;
    p += sprintf(p, "{\"model\":\"" LLM "\",\"prompt\":");
    p = json_texto(p, prompt);
    strcpy(p, ",\"stream\":false,\"options\":{\"temperature\":0}}");
    f = fopen("pedido.json", "w");
    fputs(corpo, f);
    fclose(f);
    printf("pedido.json: %zu bytes\n", strlen(corpo));

    /* 4. gerar: o modelo lê o prompt com os trechos colados */
    char *r = post("/api/generate", corpo);
    char *c = strstr(r, "\"response\":\"");
    if (!c) {
        fprintf(stderr, "resposta inesperada: %s\n", r);
        return 1;
    }
    printf("\nresposta: ");
    for (c += 12; *c && *c != '"'; c++) { /* tira os escapes do JSON */
        if (*c == '\\') {
            c++;
            if (*c == 'n') putchar('\n');
            else if (*c == 'u') { /* < e parecidos: só ASCII aqui */
                putchar((int)strtol((char[]){c[1], c[2], c[3], c[4], 0}, NULL, 16));
                c += 4;
            } else putchar(*c);
        } else putchar(*c);
    }
    putchar('\n');
    return 0;
}
