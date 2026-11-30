/*
 * container.c: um container do zero, só com chamadas de sistema.
 *
 * O kernel não tem um objeto "container". Este programa junta as mesmas
 * peças que o Docker junta em volta de um processo comum: namespaces (o
 * que o processo enxerga), um cgroup (quanto ele pode gastar) e outra
 * raiz de arquivos (o rootfs extraído de uma imagem).
 *
 * Compilar (Linux):  gcc -Wall -Wextra -pedantic container.c -o container
 * Rodar como root:   sudo ./container ./rootfs
 */
#define _GNU_SOURCE
#include <errno.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

/* um cgroup v2 é uma pasta: criar a pasta cria o grupo */
#define CGROUP "/sys/fs/cgroup/meu-container"

/* para na primeira chamada que falhar, dizendo qual foi */
static void ok(long r, const char *o_que) {
    if (r == -1) { perror(o_que); exit(1); }
}

/* escreve um texto num arquivo: é assim que se configura um cgroup */
static void escreve(const char *arquivo, const char *texto) {
    FILE *f = fopen(arquivo, "w");
    if (!f || fputs(texto, f) == EOF || fclose(f) == EOF) { perror(arquivo); exit(1); }
}

/* roda dentro dos namespaces novos: aqui dentro, getpid() devolve 1 */
static int filho(void *rootfs) {
    /* 1. cgroup: até 64 MB de memória e nada de swap; "0" = este processo */
    escreve(CGROUP "/memory.max", "64M");
    escreve(CGROUP "/memory.swap.max", "0");
    escreve(CGROUP "/cgroup.procs", "0");

    /* 2. UTS: um nome de máquina só dele */
    ok(sethostname("container", strlen("container")), "sethostname");

    /* 3. montagens: o que for montado aqui não volta para o host */
    ok(mount(NULL, "/", NULL, MS_REC | MS_PRIVATE, NULL), "mount /");

    /* 4. troca de raiz: o rootfs vira "/" e a raiz antiga é desmontada */
    ok(mount(rootfs, rootfs, NULL, MS_BIND | MS_REC, NULL), "mount rootfs");
    ok(chdir(rootfs), "chdir rootfs");
    ok(syscall(SYS_pivot_root, ".", "."), "pivot_root");
    ok(umount2(".", MNT_DETACH), "umount2");
    ok(chdir("/"), "chdir /");

    /* 5. um /proc novo: ps só enxerga os processos deste namespace */
    ok(mount("proc", "/proc", "proc", 0, NULL), "mount /proc");

    char *args[] = {"/bin/sh", NULL};
    execv("/bin/sh", args);
    perror("execv"); /* só chega aqui se o execv falhar */
    return 1;
}

static char pilha[1024 * 1024]; /* a pilha do filho */

int main(int argc, char *argv[]) {
    if (argc != 2) { fprintf(stderr, "uso: %s <rootfs>\n", argv[0]); return 1; }

    if (mkdir(CGROUP, 0755) == -1 && errno != EEXIST) { perror(CGROUP); return 1; }

    /* um processo comum, com namespaces novos de PID, montagens, nome e rede */
    int flags = CLONE_NEWPID | CLONE_NEWNS | CLONE_NEWUTS | CLONE_NEWNET | SIGCHLD;
    pid_t pid = clone(filho, pilha + sizeof pilha, flags, argv[1]);
    ok(pid, "clone");
    printf("no host, o container é o PID %d\n", pid);

    ok(waitpid(pid, NULL, 0), "waitpid");
    ok(rmdir(CGROUP), "rmdir " CGROUP);
    return 0;
}
