#pragma once

#include <cstdint>

namespace Draw {

// Assinatura mágica do formato DRAW nativo
constexpr char DRAW_MAGIC[16] = "DRAW_CANVAS_V01";
constexpr uint32_t DRAW_VERSION = 1;

// Apêndice opcional de camadas vetoriais (F8d). Fica DEPOIS de todos os layer records: o leitor
// da v1 para ao ler layer_count registros e ignora estes bytes, então um arquivo novo abre num
// build antigo como raster achatado (visualmente idêntico, sem edição vetorial). A v1 sem apêndice
// continua abrindo normalmente na v2. Não confundir com um chunk intercalado: isso quebraria o
// leitor sequencial antigo.
constexpr char DRAW_LINEWORK_MAGIC[16] = "DRAW_LINEWORK_1";  // 15 chars + '\0'
constexpr uint32_t DRAW_LINEWORK_VERSION = 1;
// Limites de robustez do leitor/escritor. 10k traços por camada mantém o custo de InsertStroke
// (busca linear de id) em ~5x10^7 comparações no pior caso; 2M nós POR ARQUIVO ~= 56 MB de payload.
// Se um documento real precisar de mais, troque IndexOf por um mapa id->indice ANTES de subir.
constexpr uint32_t DRAW_LINEWORK_MAX_STROKES = 10000;
constexpr uint32_t DRAW_LINEWORK_MAX_NODES = 100000;
constexpr uint32_t DRAW_LINEWORK_MAX_TOTAL_NODES = 2000000;
constexpr uint32_t DRAW_LINEWORK_MAX_CHUNK_BYTES = 200u * 1024u * 1024u;
constexpr uint8_t DRAW_LINEWORK_FLAG_CLOSED = 0x01;
constexpr uint8_t DRAW_LINEWORK_FLAG_LINEAR = 0x02;

// Apêndice opcional de tinta molhada (F21h, ADR 002). Vem DEPOIS de um apêndice Linework (vazio se
// o documento não tem Linework): o leitor de antes tolera bytes depois de um apêndice Linework
// válido, então o arquivo abre nele, só que seco. Sem nada molhado, o apêndice não é gravado e o
// arquivo fica byte a byte o de antes. Ladrilhos já secos não são gravados.
constexpr char DRAW_WET_MAGIC[16] = "DRAW_WET_1";   // 10 chars + zeros
constexpr uint32_t DRAW_WET_VERSION = 1;
constexpr uint32_t DRAW_WET_MAX_TILES_PER_LAYER = 1u << 20;

// Apêndice opcional do efeito de contorno de grupo. Vem DEPOIS do apêndice de umidade (com um
// apêndice vazio de Linework/umidade quando o documento não tem nenhum dos dois): um build antigo
// abre o arquivo sem o efeito, mas com os pixels idênticos. Nenhum bit de flags de camada foi
// gasto: as configurações do efeito são todas deste chunk.
constexpr char DRAW_BORDER_MAGIC[16] = "DRAW_BORDER_1";
constexpr uint32_t DRAW_BORDER_VERSION = 1;
constexpr uint32_t DRAW_BORDER_MAX_LAYERS = 100000;

// Apêndice opcional das máscaras desativadas (F25). Vem DEPOIS do de contorno (vazio, se o documento
// não tiver nenhum). Só existe quando há máscara desativada; um build antigo a abre ativa.
constexpr char DRAW_MASK_OFF_MAGIC[16] = "DRAW_MASKOFF_1";
constexpr uint32_t DRAW_MASK_OFF_VERSION = 1;

// Apêndice opcional das pastas isoladas. Vem DEPOIS do das máscaras desativadas (vazio, se não
// houver nenhuma). Um build antigo abre a pasta como "passar através", com os pixels idênticos. O
// modo da pasta já vai no registro da camada; sem o id dela aqui, ele não vale.
constexpr char DRAW_ISOLATED_MAGIC[16] = "DRAW_ISOLATED_1";
constexpr uint32_t DRAW_ISOLATED_VERSION = 1;

// Apêndice opcional das direções fixas dos nós de Linework (traço cortado, nó posto no meio da linha).
// Vem DEPOIS do das pastas isoladas (vazio, se não houver nenhuma). Um build antigo abre o traço com as
// direções automáticas: a curva muda um pouco perto do corte.
constexpr char DRAW_LINEWORK_TANGENT_MAGIC[16] = "DRAW_LWTANG_1";
constexpr uint32_t DRAW_LINEWORK_TANGENT_VERSION = 1;
constexpr uint8_t DRAW_LINEWORK_TANGENT_IN = 0x01;
constexpr uint8_t DRAW_LINEWORK_TANGENT_OUT = 0x02;

#pragma pack(push, 1)

// Cabeçalho principal do arquivo de projeto .draw
struct DrawFileHeader {
    char magic[16];           // "DRAW_CANVAS_V01\0"
    uint32_t version;         // Versão da especificação (1)
    uint32_t width;           // Largura do Canvas em pixels
    uint32_t height;          // Altura do Canvas em pixels
    double dpi;               // Resolução física em DPI
    uint8_t paper_r;          // Cor de fundo do papel (R)
    uint8_t paper_g;          // Cor de fundo do papel (G)
    uint8_t paper_b;          // Cor de fundo do papel (B)
    uint8_t paper_a;          // Cor de fundo do papel (A)
    uint32_t layer_count;     // Quantidade total de camadas no documento
    uint32_t active_layer;    // Índice da camada atualmente selecionada
};

// Metadados de cada camada serializada
struct DrawLayerHeader {
    int32_t id;               // Identificador único da camada
    int32_t parent_folder_id; // ID da pasta pai (0 se raiz)
    uint8_t layer_type;       // 0 = Raster, 1 = VectorLinework, 2 = Folder
    uint8_t blend_mode;       // Modo de mesclagem (Normal, Multiply, Screen, etc.)
    float opacity;            // Opacidade (0.0f a 1.0f)
    uint8_t flags;            // bit0=visível, bit1=bloqueado, bit2=clipping, bit3=lock_transparency, bit4=máscara, bit5=recolhido,
                              // bit6=cor da camada, bit7=referência do balde (F23c)
    uint32_t color_tag;       // Etiqueta de cor para organização visual
    uint16_t name_length;     // Tamanho da string de nome em bytes UTF-8
    uint32_t tile_count;      // Quantidade de ladrilhos esparsos salvos
    uint32_t mask_tile_count; // Quantidade de ladrilhos de máscara salvos. Desde a F25 o alfa da
                              // máscara é QUANTO ESCONDE (0 = nada, 255 = tudo; sem ladrilho =
                              // tudo à mostra). Antes da F25 o programa não criava máscara, então
                              // nenhum arquivo gravado por ele traz o significado antigo.
};

// Cabeçalho de bloco de ladrilho comprimido (Tile 256x256)
struct DrawTileHeader {
    int32_t tx;               // Coordenada do ladrilho no eixo X
    int32_t ty;               // Coordenada do ladrilho no eixo Y
    uint32_t raw_size;        // Tamanho original descompactado (Tile::BYTE_SIZE = 262144)
    uint32_t compressed_size; // Tamanho dos dados comprimidos via zlib
};

// Apêndice Linework: um cabeçalho por chunk, um por camada, um por traço, um por nó.
// Todos os campos são escalares POD gravados com pack(1), sem ponteiros nem padding implícito.
struct DrawLineworkChunkHeader {
    char magic[16];           // DRAW_LINEWORK_MAGIC
    uint32_t version;
    uint32_t layer_count;      // camadas Linework com dados
    uint32_t total_bytes;      // tamanho do apêndice INTEIRO, incluindo este cabeçalho
};

struct DrawWetChunkHeader {
    char magic[16];           // DRAW_WET_MAGIC
    uint32_t version;
    uint32_t wet_clock;        // relógio de secagem do documento (Canvas::WetClock)
    uint32_t layer_count;      // camadas com umidade gravada
    uint32_t reserved;
};

struct DrawWetLayerHeader {
    int32_t layer_id;         // identidade da camada (I1), não índice
    uint32_t tile_count;       // ladrilhos de umidade (DrawTileHeader + zlib, como a cor)
};

struct DrawLineworkLayerHeader {
    int32_t layer_id;         // identidade imutável da camada (I1), não índice
    uint32_t stroke_count;
    uint32_t next_id;          // restaura o contador monotônico mesmo após apagar o último traço
    uint32_t reserved;
};

struct DrawLineworkStrokeHeader {
    uint32_t id;
    uint8_t flags;             // bit0 = is_closed, bit1 = interpolação Linear
    uint8_t reserved[3];
    uint32_t node_count;
};

struct DrawLineworkNode {
    double x;
    double y;
    float pressure;
    float weight;
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t a;
};

struct DrawBorderChunkHeader {
    char magic[16];           // DRAW_BORDER_MAGIC
    uint32_t version;
    uint32_t layer_count;     // camadas com efeito de contorno
    uint32_t reserved;
};

struct DrawBorderLayerHeader {
    int32_t layer_id;         // identidade da camada (I1), não índice
    uint8_t enabled;
    uint8_t reserved[3];
    uint8_t color_r;
    uint8_t color_g;
    uint8_t color_b;
    uint8_t color_a;
    double width_px;
    double hardness;
    double opacity;
};

struct DrawMaskOffChunkHeader {
    char magic[16];           // DRAW_MASK_OFF_MAGIC
    uint32_t version;
    uint32_t layer_count;     // seguido de um int32_t (id da camada, I1) por máscara desativada
    uint32_t reserved;
};

struct DrawIsolatedChunkHeader {
    char magic[16];           // DRAW_ISOLATED_MAGIC
    uint32_t version;
    uint32_t folder_count;    // seguido de um int32_t (id da pasta, I1) por pasta isolada
    uint32_t reserved;
};

struct DrawLineworkTangentChunkHeader {
    char magic[16];           // DRAW_LINEWORK_TANGENT_MAGIC
    uint32_t version;
    uint32_t node_count;      // nós com alguma direção fixa
    uint32_t reserved;
};

struct DrawLineworkTangent {
    int32_t layer_id;         // identidade da camada (I1), não índice
    uint32_t stroke_id;
    uint32_t node;            // índice do nó no traço
    uint8_t sides;            // bit0 = chegada, bit1 = saída
    uint8_t reserved[3];
    double in_x;
    double in_y;
    double out_x;
    double out_y;
};

#pragma pack(pop)

} // namespace Draw
