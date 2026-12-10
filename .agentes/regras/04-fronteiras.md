# Fronteiras de Linguagem e ABI

Módulo de [`AGENTS.md`](../AGENTS.md). Leia quando o projeto mistura linguagens (C/C++, Rust, Zig,
FFI, bindings, wrappers, chamadas entre processos).

Se o projeto usa uma linguagem só, este módulo é `n/a` — pule.

---

## 1. Princípio

A fronteira entre linguagens é o lugar onde correção morre silenciosamente. Ela deve ser
**pequena, explícita e chata** — sem esperteza, sem conveniência, sem tipos exóticos atravessando.

---

## 2. Regras de ABI

- **Vinculação explícita**: toda função exposta ao outro lado é declarada com `extern "C"` (C++),
  `#[no_mangle]` + `extern "C"` (Rust), `export fn` (Zig), etc. Nunca dependa de nome mangled.
- **Só tipos da fronteira**: `int`, `size_t`, ponteiros opacos, structs `#[repr(C)]`/planas.
  Nunca `std::string`, `Vec`, `std::vector`, trait objects, exceções ou tipos com Destructor
  implícito — a outra linguagem não sabe liberá-los.
- **Ownership declarado na assinatura**: quem aloca, quem libera, quando. Se não cabe no nome da
  função, cabe no comentário imediatamente acima — e é contrato, não sugestão.
- **Exceções não cruzam a fronteira**: capture no lado que as entende e converta em código de
  status/erro. `panic`/`abort` atravessando FFI é UB ou crash imediato.
- **Nunca vaze estado entre camadas**: sem globals compartilhados implícitos, sem cache escondido,
  sem "lista de callbacks" que uma camada não sabe que existe.
- **Versione a fronteira** quando ela muda: um `struct` de configuração cresce melhor com campo
  novo + versão do que com reordenação silenciosa.

---

## 3. Regras de camada

- A camada de baixo nível (núcleo, runtime, código gerado) permanece na linguagem base do núcleo.
- A camada alta (UI, launcher, tooling) usa a linguagem moderna do projeto.
- Código gerado por ferramenta **não é editado à mão**: ajuste o gerador (ver `02-organizacao.md`).
- Não introduza uma terceira linguagem sem pedido explícito — cada fronteira custa build, debug e
  documentação.

---

## 4. Qualidade na camada alta

- Tipagem forte e uso do sistema de tipos em vez de checagens em runtime repetidas.
- RAII/smart pointers em C++; ausência de `new`/`delete` crus; nenhum `malloc` sem dono claro.
- Nada de `void*` circular pela aplicação: ponteiro opaco só na fronteira, tipado logo depois.
- Erros como valor (result/status), não como exceção oculta ou flag global "última falha".

---

## 5. Checklist de fronteira

- [ ] Toda função exportada tem vinculação explícita.
- [ ] Nenhum tipo não-plano cruza a fronteira.
- [ ] Ownership (aloca/libera) documentado em cada função de fronteira.
- [ ] Exceções/panics contidos no lado que os entende.
- [ ] Nenhum global compartilhado implícito entre camadas.
- [ ] Código gerado vem do gerador, nunca de edição manual.
