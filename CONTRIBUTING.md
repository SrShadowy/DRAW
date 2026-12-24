# Guia de Contribuição — DRAW

Que bom ter você por aqui! No **DRAW** a gente cuida de três coisas: boa engenharia, traço leve e previsível, e código de origem própria.

---

## 1. Política de Implementação Independente

O DRAW é um programa próprio e não usa binários de programas proprietários como referência (detalhes em [`docs/CLEANROOM_POLICY.md`](docs/CLEANROOM_POLICY.md)):

- **Nenhum código descompilado**: É terminantemente proibido enviar trechos de código assembly, pseudocódigo gerado por descompiladores (IDA Pro, Ghidra, etc.) ou binários proprietários em commits ou pull requests.
- **Nenhuma contribuição baseada em análise de binários**: comportamento novo vem de especificação e teste escritos no próprio projeto, não da observação do interior de um programa proprietário.
- **Implementações limpas**: Todas as funcionalidades do motor gráfico são escritas do zero em C++20 moderno baseadas exclusivamente em especificações matemáticas, esquemas e RFCs disponíveis na pasta [`specs/`](specs/).
- Contribuições que violarem esta política serão imediatamente rejeitadas.

---

## 2. As 7 Regras Essenciais

Ao tocar em qualquer parte do código (especialmente dentro de `Program/src/`), respeite estas regras ([`AGENTS.md`](AGENTS.md) e [`.agentes/AGENTS.md`](.agentes/AGENTS.md)):

1. **`Program/src` é o código real**: não existe outra árvore de código-fonte.
2. **Identidade de camada é `Layer::Id()`**: nunca use índice de array para identificar camadas no histórico ou na serialização.
3. **O motor não conhece o Qt**: `core/`, `brush/`, `render/` e `io/` não incluem cabeçalhos `<Q*>`, sem exceção (gate G3). As pontes para o Qt ficam em `ui/qt_bridge/`.
4. **Zero `GetTile` ou `GetPixel` em laço de pixel**: resolva o ladrilho e os ponteiros de memória fora do laço interno.
5. **Sem número antes/depois, não existe "mais rápido"**: toda alegação de desempenho vem com medição reproduzível (mesmo hardware, mesmo cenário).
6. **Refatorar sempre, condensar nunca**: arquivo grande demais se resolve dividindo responsabilidades, não compactando instruções.
7. **Número mágico é proibido**: número com significado tem nome, declarado no cabeçalho do próprio domínio.

---

## 3. Verificação em Camadas e Gates Arquiteturais

Antes de submeter uma alteração, rode os gates. A lista completa e o estado atual ficam em [`.agentes/AGENTS.md`](.agentes/AGENTS.md), seção 4.

```bash
# G1 — GetPixel em render/ (deve retornar vazio)
grep -n "GetPixel" Program/src/render/*.cpp

# G1c — Busca linear de camada no compositor (deve retornar vazio)
grep -n "FindLayerById" Program/src/render/*.cpp

# G2 — Histórico indexando por posição (deve retornar vazio)
grep -rn "GetLayer(item\.index)" Program/src/core/history_manager.cpp

# G3 — Qt no motor gráfico (deve retornar vazio; nenhum arquivo novo pode entrar aqui)
grep -rln "#include <Q" Program/src/core Program/src/brush Program/src/render Program/src/io

# G4 — Traço de pincel dependendo do relógio de parede (deve retornar vazio)
grep -n "steady_clock\|system_clock" Program/src/brush/stabilizer.* Program/src/brush/stroke_point.hpp

# G5 — Limite de tamanho de arquivo (máximo de 400 linhas; deve retornar vazio)
find Program/src -name '*.cpp' -o -name '*.hpp' | xargs wc -l | awk '$1>400 && $2!="total"'

# G6 — Um único compositor (deve retornar uma linha)
grep -rn "void Renderer::RenderCanvas\|void Renderer::CompositeRect" Program/src/render/renderer.cpp

# G7 — Literais fracionários por pasta (o número de cada pasta não pode subir em relação ao commit anterior)
for d in core brush render io tools ui; do
  printf '%-8s ' "$d"
  grep -rhoE '[^a-zA-Z_0-9.][0-9]+\.[0-9]+' Program/src/$d --include=*.cpp --include=*.hpp | wc -l
done
```

---

## 4. Convenções e Estilo de Código

- **Padrão**: C++20 moderno (`std::span`, `constexpr`, conceitos, movimentação semântica).
- **Nomenclatura**: Identificadores de código (classes, métodos, variáveis) em inglês; comentários e documentação em português ou inglês conforme o módulo.
- **Sem regressão silenciosa**: Siga o protocolo de [`.agentes/regras/05-sem-regressao.md`](.agentes/regras/05-sem-regressao.md). Registre a baseline antes de editar, teste o caminho específico, o módulo e a aplicação completa.
- **Número com semântica tem nome**: declare a constante no cabeçalho **do próprio domínio** — `brush_params.hpp` para pincel, `tile.hpp` para geometria de tile, `canvas.hpp` para viewport. `Program/src/core/types.hpp` recebe apenas primitivas compartilhadas entre camadas (ex.: `kPi`, `DegToRad()`). Note que `types.hpp` é incluído por 29 arquivos: tocar nele recompila 54 alvos.
- **O passivo de literais não cresce**: o gate G7 conta os literais fracionários de cada pasta e compara com o commit anterior. Cada entrega pode reduzir esse número, nunca aumentá-lo. Subiu → declare a constante ou justifique no relatório.
- **Refatorar sempre, condensar nunca**: estourar o teto de linhas é sinal de responsabilidades acumuladas, e a resposta exigida é **decomposição modular** (extrair classes, submódulos, handlers). É proibido compactar instruções na mesma linha, apagar separadores de bloco ou omitir constantes nomeadas para caber no limite. Fora do estouro de teto, vale o menor diff de [`01-filosofia.md`](.agentes/regras/01-filosofia.md) §2 — refatorar código não relacionado à tarefa continua proibido.
- **Marcação de atalhos e dívida técnica**: Todo atalho temporário deve ser documentado no formato:
  ```cpp
  // shortcut: <limite concreto>, <quando atualizar/remover>
  ```

---

## 5. Como Compilar e Testar

### Linux
```bash
# Configuração e compilação com Ninja
cmake -B build/Desktop_Debug -G Ninja -S .
ninja -C build/Desktop_Debug

# Execução interativa
./run.sh

# Testes (rodam sem abrir janela)
QT_QPA_PLATFORM=offscreen ctest --test-dir build/Desktop_Debug --output-on-failure

# Um teste só
QT_QPA_PLATFORM=offscreen ctest --test-dir build/Desktop_Debug -R Nome
```

Alguns testes gravam arquivos temporários em `/tmp/DRAW`; se a pasta não existir, crie com `mkdir -p /tmp/DRAW`.

### Windows
```powershell
powershell -ExecutionPolicy Bypass -File Program\scripts\build_windows.ps1
```

O script encontra o kit do Qt (MinGW ou MSVC), compila e gera o pacote portátil em `dist\`. As opções e o build manual estão no [`README.pt-BR.md`](README.pt-BR.md).
