# 13 — Memória, desfazer e recuperação

- Camadas são grades esparsas de ladrilhos de 256×256 em RGBA; camada vazia não aloca pixels.
- Ladrilhos que voltam a ficar totalmente transparentes são liberados.
- **Desfazer/refazer** guarda só os ladrilhos alterados, com limite padrão de 100 passos ou 512 MiB.
- **Gravação atômica**: o arquivo original só é substituído depois que o novo está completo.
- **Salvamento automático**: ligado por padrão, a cada 3 minutos. Se a sessão for interrompida, o
  programa oferece recuperar os documentos ao reabrir.
