# Um container do zero em C

`container.c` cria um container sem Docker, só com chamadas de sistema do Linux: `clone()` com namespaces novos de PID, montagens, nome de máquina e rede; um cgroup v2 com limite de 64 MB de memória; `pivot_root` para dentro do sistema de arquivos de uma imagem alpine; um `/proc` novo; e `execv("/bin/sh")`.

Precisa de Linux com cgroup v2 (Ubuntu 22.04 ou mais novo, ou o WSL 2 no Windows) e de root.

## 1. Preparar o rootfs

O rootfs é a árvore de arquivos da imagem alpine. Com Docker:

```sh
mkdir rootfs
id=$(docker create alpine)
docker export "$id" | tar -x -C rootfs
docker rm "$id"
```

Sem Docker, dá para usar o mesmo arquivo de que a imagem oficial é feita (o `docker history alpine` mostra `ADD alpine-minirootfs-3.24.4-x86_64.tar.gz /`):

```sh
mkdir rootfs
curl -O https://dl-cdn.alpinelinux.org/alpine/v3.24/releases/x86_64/alpine-minirootfs-3.24.4-x86_64.tar.gz
tar -xzf alpine-minirootfs-3.24.4-x86_64.tar.gz -C rootfs
```

No WSL, deixe o rootfs no sistema de arquivos do Linux (por exemplo em `~/`), não em `/mnt/c`. O teste foi feito com ele em `/root/video-2/rootfs`.

## 2. Compilar

```sh
gcc -Wall -Wextra -pedantic container.c -o container
```

## 3. Rodar

```sh
sudo ./container ./rootfs
```

Dentro do shell, experimente:

```sh
echo $$          # 1: o shell é o PID 1 do namespace novo
hostname         # container
ps               # só os processos de dentro
ip link          # só a interface lo, desligada
cat /proc/self/cgroup                     # 0::/meu-container
awk 'BEGIN{s="x"; while(1) s=s s}'        # passa de 64 MB e é morto (Killed)
exit
```

Ao sair, o programa apaga o cgroup `/sys/fs/cgroup/meu-container`.

Este é um exemplo para aprender. Ele roda como root de verdade, sem namespace de usuário, sem filtro de chamadas de sistema (seccomp) e sem restrição de capacidades, então não serve para isolar código em que você não confia.
