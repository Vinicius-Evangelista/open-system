# Git

## Branch principal
Ninguém faz push direto na main. O push --force na main desativa o acesso da pessoa por 24 horas, automaticamente.
Toda branch é apagada depois do merge. Branches com mais de 30 dias sem commit são apagadas na segunda-feira.

## Mensagens de commit
Mensagens de commit têm no máximo 72 caracteres na primeira linha e dizem o que mudou.
Mensagens como ajustes, wip, agora vai ou corrigindo o commit anterior são recusadas pelo hook do servidor.
