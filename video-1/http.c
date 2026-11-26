/*
 * http.c: abre uma conexão TCP na porta 80, envia um pedido HTTP/1.1 escrito
 * à mão e imprime a resposta, mostrando cada \r\n.
 *
 * É HTTP sem criptografia, de propósito: assim dá para ler o pedido.
 * Sites de verdade usam HTTPS (porta 443), que embrulha este mesmo texto no TLS.
 *
 * Compilar:
 *   Windows (MSYS2/MinGW): gcc http.c -o http.exe -lws2_32
 *   Linux / macOS:         cc http.c -o http
 *
 * Rodar:
 *   ./http               (example.com)
 */
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET sock_t;
#else
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int sock_t;
#define closesocket close
#endif

/* imprime o texto trocando \r e \n por algo visível */
static void print_visivel(const char *b, int n) {
    for (int i = 0; i < n; i++) {
        if (b[i] == '\r') printf("\\r");
        else if (b[i] == '\n') printf("\\n\n");
        else putchar(b[i]);
    }
}

int main(int argc, char **argv) {
    const char *host = argc > 1 ? argv[1] : "example.com";

#ifdef _WIN32
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif

    /* o endereço vem do resolvedor do sistema (no dns.c fizemos isso na mão) */
    struct addrinfo dica = {0}, *end;
    dica.ai_family = AF_INET;
    dica.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, "80", &dica, &end) != 0) {
        printf("não achei %s\n", host);
        return 1;
    }

    /* connect() é onde acontece o aperto de mãos: SYN, SYN-ACK, ACK */
    sock_t s = socket(AF_INET, SOCK_STREAM, 0);
    if (connect(s, end->ai_addr, (int)end->ai_addrlen) != 0) {
        printf("não conectou\n");
        return 1;
    }
    freeaddrinfo(end);

    char pedido[512];
    int pn = snprintf(pedido, sizeof pedido,
                      "GET / HTTP/1.1\r\n"
                      "Host: %s\r\n"
                      "User-Agent: open-system\r\n"
                      "Accept: text/html\r\n"
                      "Connection: close\r\n"
                      "\r\n",
                      host);
    send(s, pedido, pn, 0);
    printf("--- pedido (%d bytes) ---\n", pn);
    print_visivel(pedido, pn);

    /* a resposta chega em pedaços; lemos até o servidor fechar */
    char buf[4096];
    int n, total = 0, leituras = 0;
    printf("--- resposta ---\n");
    while ((n = recv(s, buf, sizeof buf, 0)) > 0) {
        print_visivel(buf, n);
        total += n;
        leituras++;
    }
    closesocket(s);
    printf("\n--- %d bytes de resposta, em %d leituras ---\n", total, leituras);
    return 0;
}
