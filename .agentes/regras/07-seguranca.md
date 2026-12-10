# Segurança do Repositório e do Ambiente

Módulo de [`AGENTS.md`](../AGENTS.md). Leia antes de qualquer operação com git, arquivos, segredos
ou comandos que alteram estado.

---

## 1. Nunca versionar

Artefatos de build (`build/`, `dist/`, `target/`, `*.o`, `*.so`), dados de usuário (`userdata/`,
saves, caches), dumps, ROMs, assets proprietários, chaves e licenças, bancos locais, `.env`.

Regra prática: se o arquivo pode ser **regenerado** ou **é de alguém**, ele não entra no git.

---

## 2. Comandos destrutivos — proibidos sem ordem explícita

- `git reset --hard`, `git clean -fdx`, `git checkout -- .`, `git restore .`
- `git push --force` / `--force-with-lease` em branch compartilhada
- `rm -rf` fora de diretórios de build/temporários declarados
- Reescrita de histórico (`rebase` de branch publicada, `filter-branch`, `commit --amend` já enviado)
- `--no-verify`, desabilitar hooks, ignorar assinatura de commit
- Alterar configuração global da máquina do usuário, instalar pacotes de sistema, mexer em serviços

Se o comando pode perder trabalho que você não criou, **pergunte antes**.

---

## 3. Preservação do trabalho do usuário

- Não apague arquivo original/legado sem ordem explícita — pode ser trabalho em andamento.
- Não "limpe" código aparentemente morto sem confirmar que é morto.
- Mudanças não commitadas no repositório são do usuário: não reverta, não sobrescreva, não stash
  sem pedir.
- Não commite por conta própria sem pedido; se pedirem, siga o estilo de mensagem do repositório.

---

## 4. Segredos

- Sempre por variável de ambiente ou arquivo local ignorado — nunca hardcoded, nunca em log,
  nunca em mensagem de erro, nunca em commit.
- Se um segredo aparecer no código que você está lendo, **não o copie** para lugar nenhum e alerte.
- Ao criar exemplo de configuração, use valores obviamente fictícios.

---

## 5. Operações irreversíveis

Migração destrutiva, `DROP`/`DELETE` sem `WHERE`, formatação de disco, remoção de volume, rotação
de chave: exigem backup verificado + pedido explícito + caminho de volta documentado. Nunca no
mesmo passo de uma mudança de lógica.

---

## 6. Rede e dependências

- Não adicione dependência nova sem necessidade demonstrada — cada uma é superfície de ataque e
  de manutenção.
- Prefira o que já está no projeto.
- Não baixe e execute script remoto sem inspeção.
