/*
 * dns.c: monta uma consulta DNS byte a byte, envia por UDP e mostra a resposta.
 *
 * Compilar:
 *   Windows (MSYS2/MinGW): gcc dns.c -o dns.exe -lws2_32
 *   Linux / macOS:         cc dns.c -o dns
 *
 * Rodar:
 *   ./dns                        (example.com no resolvedor 8.8.8.8)
 *   ./dns opensystem.dev 1.1.1.1
 */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET sock_t;
#else
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
typedef int sock_t;
#define closesocket close
#endif

/* escreve um número de 16 bits com o byte mais alto primeiro */
static int put16(uint8_t *p, uint16_t v) {
    p[0] = v >> 8;
    p[1] = v & 0xff;
    return 2;
}

static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }

static int build_query(uint8_t *q, const char *name, uint16_t id) {
    int n = 0;
    /* cabeçalho: ID, flags (RD=1), 1 pergunta, 0 respostas... */
    n += put16(q + n, id);
    n += put16(q + n, 0x0100);
    n += put16(q + n, 1);
    n += put16(q + n, 0);
    n += put16(q + n, 0);
    n += put16(q + n, 0);
    /* nome: cada pedaço com o tamanho na frente, zero no fim */
    while (*name) {
        size_t len = strcspn(name, ".");
        q[n++] = (uint8_t)len;
        memcpy(q + n, name, len);
        n += (int)len;
        name += len;
        if (*name == '.') name++;
    }
    q[n++] = 0;
    n += put16(q + n, 1); /* tipo A */
    n += put16(q + n, 1); /* classe IN */
    return n;
}

static void print_hex(const char *rotulo, const uint8_t *b, int n) {
    printf("%s (%d bytes):\n", rotulo, n);
    for (int i = 0; i < n; i++) printf("%02x%s", b[i], (i % 16 == 15 || i == n - 1) ? "\n" : " ");
}

/* pula um nome na resposta: rótulos normais ou um ponteiro (c0 xx) */
static int skip_name(const uint8_t *b, int i, int n) {
    while (i < n && b[i] != 0) {
        if ((b[i] & 0xc0) == 0xc0) return i + 2;
        i += b[i] + 1;
    }
    return i + 1;
}

int main(int argc, char **argv) {
    const char *name = argc > 1 ? argv[1] : "example.com";
    const char *resolver = argc > 2 ? argv[2] : "8.8.8.8";

#ifdef _WIN32
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif

    uint8_t q[512], r[512];
    int qn = build_query(q, name, 0x1234);
    print_hex("pergunta", q, qn);

    sock_t s = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in dst = {0};
    dst.sin_family = AF_INET;
    dst.sin_port = htons(53);
    inet_pton(AF_INET, resolver, &dst.sin_addr);

#ifdef _WIN32
    DWORD espera = 3000;
#else
    struct timeval espera = {3, 0};
#endif
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&espera, sizeof espera);

    sendto(s, (const char *)q, qn, 0, (struct sockaddr *)&dst, sizeof dst);
    int rn = recv(s, (char *)r, sizeof r, 0);
    closesocket(s);
    if (rn < 12) {
        printf("sem resposta de %s\n", resolver);
        return 1;
    }
    print_hex("resposta", r, rn);

    /* depois do cabeçalho e da pergunta repetida, vêm as respostas */
    int respostas = get16(r + 6);
    int i = skip_name(r, 12, rn) + 4;
    for (int k = 0; k < respostas && i + 10 <= rn; k++) {
        i = skip_name(r, i, rn);
        uint16_t tipo = get16(r + i);
        uint32_t ttl = (uint32_t)get16(r + i + 4) << 16 | get16(r + i + 6);
        uint16_t tam = get16(r + i + 8);
        i += 10;
        if (tipo == 1 && tam == 4)
            printf("%s -> %d.%d.%d.%d (TTL %u s)\n", name, r[i], r[i + 1], r[i + 2], r[i + 3], ttl);
        i += tam;
    }
    return 0;
}
