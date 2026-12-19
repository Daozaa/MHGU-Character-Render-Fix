#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint16_t major, minor, patch;
    char name[64];
} ForgeInfo;

typedef struct {
    uint32_t words[6];
} ForgeHook;

typedef int (*LoadMaterial)(uint32_t *, uintptr_t);
typedef void (*Recording)(uintptr_t);
typedef void (*State)(uintptr_t, const uint8_t *);
typedef void (*VertexFormat)(uintptr_t, unsigned, const uint32_t *);
typedef void (*VertexBuffer)(uintptr_t, unsigned, uint64_t, unsigned);
typedef void (*VertexBuffers)(uintptr_t, unsigned, unsigned, const uint64_t *);
typedef void (*Viewport)(uintptr_t, int, int, int, int);
typedef void (*RenderTargets)(uintptr_t, int, const uint32_t *, const uint32_t *, uintptr_t, uintptr_t);
typedef void (*Texture)(uintptr_t, int, int, uint64_t);
typedef void (*RegisterTexture)(uintptr_t, unsigned, uintptr_t, uintptr_t);
typedef void (*Uniform)(uintptr_t, int, int, uint64_t, unsigned);
typedef void (*Arrays)(uintptr_t, int, int, int);
typedef void (*Elements)(uintptr_t, int, int, int, uint64_t);
typedef void (*ElementsBase)(uintptr_t, int, int, int, uint64_t, int);
typedef void (*Present)(uintptr_t, uintptr_t, int);
typedef int (*SetShaders)(uintptr_t, int, const uint64_t *);
typedef int (*InitProgram)(uintptr_t, uintptr_t);
typedef void (*BindProgram)(uintptr_t, uintptr_t, unsigned);

extern uintptr_t forge_mem_getMainTextAddr(void);
extern ForgeHook forge_hook_create(void *, LoadMaterial, LoadMaterial *);
extern void forge_log_trace(const char *, ...);

enum {
    REGISTER_SLOTS = 8192,
    VERTEX_STREAMS = 4,
    COMMAND_BUFFERS = 16,
    HUNTER_DRAWS = 128,
    EXPOSURE_PROGRAMS = 128,
    SHADOW_PROGRAMS = 128,
    SHADER_BYTES = 0x300,
    STOCK_CONSTANT_OFFSET = 0x200,
    CORRECTED_CONSTANT_OFFSET = 0xc00,
    CURVE_BINDING = 7, // CB10 is unused by the three matched stock fragments.
    EFFECT_PROGRAMS = 256,
    LUT_SAMPLES = 16,
    SCRATCH_COUNT = 2048,
    MATERIAL_BYTES = 256,
    UNIFORM_BYTES = 768,
    MATERIAL_CONSTANT = 0x23823D1B,
    MRL_FLAT_ALPHA_BLEND = 0xD3B1D18E,
    MRL_STRAIGHT_ALPHA_BLEND = 0x23BAF188,
    MRL_TEXTURE = 0x241F5DEB,
    MRL_ALBEDO = 0xCD06F371,
    MRL_TRANSPARENCY = 0x171DD572,
    ALPHA_FROM_ALBEDO = 0x8E54A573,
    PLAYER_ALBEDO = 1,
    PLAYER_CUTOUT = 2,
    PLAYER_FLAT_BLEND = 4,
    PALICO_ALBEDO = 8,
    WEAPON_ALBEDO = 16,
    TWO_SIDED_OWNERS = PLAYER_ALBEDO | WEAPON_ALBEDO,
    DEPTH_LESS = 2,
    DEPTH_EQUAL = 3,
    DEPTH_LEQUAL = 4,
    CULL_BACK = 2,
    POST_GRADE = 1,
    POST_QUAD = 2,
    POST_BLOOM = 3,
    POST_BLOOM_EXTRACT = 4,
    ALPHA_DEPTH = 5,
    FLAT_BLEND_COLOR = 6,
    FLAT_BLEND_SHADOW_COLOR = 7,
    FLAT_MATERIAL_BINDING = 6,
    FLAT_SHADOW_WEIGHT = 56,
    BLEND_ONE = 2,
    BLEND_SRC_ALPHA = 5,
    BLEND_ONE_MINUS_SRC_ALPHA = 6,
};

typedef struct {
    const uint8_t *data;
    unsigned size;
} BufferRange;

typedef struct {
    uintptr_t command;
    uintptr_t program;
    unsigned program_stages;
    uint32_t position_format, color_format, next_format;
    unsigned stride[VERTEX_STREAMS];
    BufferRange vertices[VERTEX_STREAMS], uniforms[5];
    BufferRange flat_material, curve_binding;
    unsigned color_slot, secondary_color_slot;
    uint64_t color_handle;
    unsigned width, height;
    uintptr_t color_target, depth_target, depth_view;
    uint8_t depth[8];
    uint8_t polygon[4], polygon_bound, blend_state[8];
    uint8_t color_targets, channel_mask, color_blend, blend_source, blend_destination, blend_add;
} RenderState;

typedef struct {
    uint64_t indices;
    const uint8_t *vertices;
    int mode, type, count, base_vertex;
} DrawGeometry;

typedef struct {
    DrawGeometry geometry;
    uint64_t albedo;
    uintptr_t depth_target, depth_view;
    unsigned width, height;
} CutoutDraw;

typedef struct {
    DrawGeometry geometry;
    unsigned color_slot;
} HunterDraw;

typedef struct {
    float x, y;
    uint32_t rgba;
} GradientVertex;

static uintptr_t main_text;
static LoadMaterial game_load_material;
static Recording game_begin;
static State game_blend, game_channels, game_color, game_depth, game_polygon;
static VertexFormat game_attrib, game_stream;
static VertexBuffer game_vertex;
static VertexBuffers game_vertices;
static Viewport game_viewport;
static RenderTargets game_targets;
static Texture game_texture;
static RegisterTexture game_register_texture, game_register_image;
static Uniform game_uniform;
static Arrays game_arrays;
static Elements game_elements;
static ElementsBase game_elements_base;
static Present game_present;
static SetShaders game_set_shaders;
static InitProgram game_init_program;
static BindProgram game_bind_program;

static RenderState states[COMMAND_BUFFERS];
static RenderState *last_state;
static CutoutDraw cutouts[2][HUNTER_DRAWS];
static HunterDraw hunter_draws[2][HUNTER_DRAWS];
static unsigned cutout_count[2], hunter_draw_count[2], draw_frame, draw_scene;
static volatile uint8_t player_texture[REGISTER_SLOTS];
typedef struct {
    float gain[4], offset[4];
} ColorRow;

typedef struct {
    float height_inverse, shoulder, shoulder_start, output_limit;
    float gamma_inverse[3], reserved;
    float grade_inverse[3][4];
    float bloom_start, bloom_compensation, composite_limit;
    float padding;
    ColorRow rows[LUT_SAMPLES + 1];
} ExposureCurve;

static uint32_t scratch[SCRATCH_COUNT][UNIFORM_BYTES / 4] __attribute__((aligned(256)));
static unsigned scratch_index;
static ColorRow post_rows[LUT_SAMPLES];
static ExposureCurve curve;
static uintptr_t grading_target;
static unsigned fallback_layers;
static unsigned active_scene;
static float inverse_grade[3][4], inverse_gamma[3], bloom, bloom_threshold = -1.0f;
static uint8_t has_correction, logged_material, logged_draw, logged_cutout;
typedef struct {
    uint64_t code[(CORRECTED_CONSTANT_OFFSET + 1536) / 8] __attribute__((aligned(256)));
    uint32_t control[0x704 / 4];
} ExposureShader;
static ExposureShader exposure_shaders[3];
static uint8_t exposure_layout[EXPOSURE_PROGRAMS];
static uintptr_t original_programs[EXPOSURE_PROGRAMS];
static uint8_t exposure_programs[EXPOSURE_PROGRAMS][192] __attribute__((aligned(16)));
static unsigned program_count;
static struct { uintptr_t program; unsigned effect; } effect_programs[EFFECT_PROGRAMS];
static unsigned effect_count;
static unsigned flat_shadow_slot, flat_shadow_width, flat_shadow_height;
static uintptr_t flat_shadow_depth;
static struct { uintptr_t solid, alpha; } shadow_programs[SHADOW_PROGRAMS];
static unsigned shadow_program_count;
static uint8_t logged_alpha_shadow, logged_two_sided, logged_flat_blend;
static uint8_t logged_translucent_sides;

// Fragment constants for the stock alpha shadow shader: a texture cutoff,
// an alpha scale of one and no additional material rejection.
static const float shadow_alpha_params[8] __attribute__((aligned(256))) =
    {0.5f, 0, 0, 0, 1.0f};
static const float shadow_no_reject[4] __attribute__((aligned(256))) = {0};
static const float shadow_alpha_scale[4] __attribute__((aligned(256))) = {0, 0, 0, 1.0f};

static uint64_t hash_code(const void *source, unsigned size)
{
    const uint8_t *bytes = source;
    uint64_t hash = UINT64_C(0xCBF29CE484222325);
    for (unsigned i = 0; i < size; i++)
        hash = (hash ^ bytes[i]) * UINT64_C(0x100000001B3);
    return hash;
}

static unsigned instruction_word(unsigned index)
{
    // Maxwell has one scheduling word for each group of three instructions.
    return 16 + 4 * (index / 3) + 1 + index % 3;
}

static int stock_base_color(const uint32_t *shader)
{
    if (!shader || shader[0] != main_text + 0x1837710 || !shader[27] || !shader[22])
        return 0;
    const uint32_t *wrapper = (const uint32_t *)(uintptr_t)shader[27];
    if (wrapper[6] != SHADER_BYTES)
        return 0;
    const uint32_t *code = (const uint32_t *)(uintptr_t)shader[22];
    if (code[0] != 0x12345678 || code[0x30 / 4] != 0x0006D462)
        return 0;

    // Match the stock GU 1.4.0 Base Color fragment shader before changing it.
    return hash_code(code, SHADER_BYTES) == UINT64_C(0x96F18A048B1BCADB);
}

static unsigned shader_effect(const uint32_t *shader)
{
    if (!shader || !shader[22] || !shader[27] || ((const uint32_t *)(uintptr_t)shader[27])[6] < 256)
        return 0;
    const uint64_t *code = (const uint64_t *)(uintptr_t)shader[22];
    const uint32_t *wrapper = (const uint32_t *)(uintptr_t)shader[27];
    // This unlit color program uses the atlas at t0 and outputs straight alpha.
    if (wrapper[6] == 512 && hash_code(code, 512) == UINT64_C(0x6D4C3C10BCCEDEF4))
        return FLAT_BLEND_COLOR;
    // The corresponding quest color variant has its albedo at t1.
    if (wrapper[6] == 1536 && hash_code(code, 1536) == UINT64_C(0xE6B554E5C0F46920))
        return FLAT_BLEND_SHADOW_COLOR;
    switch (code[0x88 / 8]) {
    case UINT64_C(0x5C9807800FF70001):
        return hash_code(code, 256) == UINT64_C(0x5488FE13A76118A6) ? ALPHA_DEPTH : 0;
    case UINT64_C(0xE003FF87CFF7FF08):
        return hash_code(code, 256) == UINT64_C(0x71E46E9128AC565F) ? POST_GRADE : 0;
    case UINT64_C(0xE003FF87CFF7FF04):
        return hash_code(code, 256) == UINT64_C(0xE560AE5487CE2FE2) ? POST_QUAD : 0;
    case UINT64_C(0x0103F8000007F003):
        return hash_code(code, 256) == UINT64_C(0xBE361320A2BF7032) ? POST_BLOOM : 0;
    case UINT64_C(0xE003FF87CFF7FF06):
        return hash_code(code, 256) == UINT64_C(0x0C0715650B8821DF) ? POST_BLOOM_EXTRACT : 0;
    default:
        return 0;
    }
}

static uint64_t reg_op(uint64_t opcode, unsigned dst, unsigned a, unsigned b)
{
    return opcode | dst | (a << 8) | (b << 20);
}

static uint64_t constant_op(uint64_t opcode, unsigned dst, unsigned a, unsigned offset)
{
    return opcode | dst | (a << 8) | ((offset / 4) << 20) | (UINT64_C(10) << 34);
}

static int build_exposure_code(const uint32_t *fragment, unsigned layout)
{
    enum { ZERO = 255, PARAMS = 0 };
    const unsigned size = layout == 0 ? SHADER_BYTES : layout == 1 ? 512 : 1536;
    const unsigned first_exit = layout == 0 ? 17 : layout == 1 ? 15 : 93;
    ExposureShader *shader = &exposure_shaders[layout];
    uint64_t *exposure_code = shader->code;
    uint32_t *exposure_control = shader->control;
    const uint64_t *stock = (const uint64_t *)(uintptr_t)fragment[22];
    const uint32_t *control = (const uint32_t *)(uintptr_t)fragment[24];
    unsigned end = control[0x700 / 4];
    if (end > size || end < 8 * (instruction_word(first_exit) + 1) || (end & 7) ||
        control[0x6fc / 4] > size - end || stock[instruction_word(first_exit)] != UINT64_C(0xE30000000007000F))
        return 0;
    for (unsigned i = 0; i < end / 8; i++)
        exposure_code[i] = stock[i];
    for (unsigned i = 0; i < (size - end) / 8; i++)
        exposure_code[CORRECTED_CONSTANT_OFFSET / 8 + i] = stock[end / 8 + i];
    for (unsigned i = 0; i < sizeof(shader->control) / sizeof(shader->control[0]); i++)
        exposure_control[i] = control[i];

    const uint64_t multiply = UINT64_C(0x5C68000000070000);
    const uint64_t add = UINT64_C(0x4C58000000070000);
    const uint64_t subtract = UINT64_C(0x5C58200000070000);
    const uint64_t maximum = UINT64_C(0x5C60178000070000);
    const uint64_t multiply_constant = UINT64_C(0x4C68000000070000);
    unsigned pc = first_exit;
#define EMIT(word) (exposure_code[instruction_word(pc++)] = (word))

    // r4 = fractional row, r5 = byte offset of the current row.
    EMIT(UINT64_C(0xE003FF874FF7FF04)); // IPA fragment y
    EMIT(constant_op(UINT64_C(0x4C6C000000070000), 4, 4, PARAMS)); // FMUL.SAT y / viewport height
    EMIT(UINT64_C(0x1E04170000070404)); // FMUL32I r4, r4, 15
    EMIT(UINT64_C(0x5CB0018000470A05)); // F2I.FLOOR r5, r4
    EMIT(UINT64_C(0x5CB8000000570A06)); // I2F r6, r5
    EMIT(reg_op(subtract, 4, 4, 6));
    EMIT(UINT64_C(0x3848000000570505)); // SHL r5, r5, 5 (32 bytes per row)

    // Preserve midtones, then roll off the highlights with the monotonic
    // curve knee + excess / (1 + strength * excess).
    EMIT(reg_op(maximum, 8, 0, 1));
    EMIT(reg_op(maximum, 8, 8, 2));
    EMIT(constant_op(UINT64_C(0x4C60178000070000), 8, 8, PARAMS + 8));
    EMIT(constant_op(UINT64_C(0x4C58200000070000), 9, 8, PARAMS + 8));
    EMIT(UINT64_C(0x0103F8000007F00A)); // MOV32I r10, 1.0
    EMIT(constant_op(UINT64_C(0x49A0000000070000) | (UINT64_C(10) << 39), 10, 9, PARAMS + 4));
    EMIT(UINT64_C(0x5080000000470A0A)); // MUFU.RCP r10
    EMIT(reg_op(multiply, 9, 9, 10));
    EMIT(constant_op(add, 9, 9, PARAMS + 8));
    EMIT(UINT64_C(0x5080000000470808)); // MUFU.RCP r8
    EMIT(reg_op(multiply, 8, 8, 9));

    // Undo the screen-space layers per RGB channel.
    for (unsigned c = 0; c < 3; c++) {
        EMIT(reg_op(multiply, c, c, 8));
        for (unsigned part = 0; part < 2; part++) {
            unsigned offset = PARAMS + offsetof(ExposureCurve, rows) + 4 * (c + 4 * part);
            const uint64_t load = UINT64_C(0xEF9400A000070500); // LDC c[10][r5 + offset]
            EMIT(load | ((uint64_t)offset << 20) | 6);
            EMIT(load | ((uint64_t)(offset + sizeof(ColorRow)) << 20) | 7);
            EMIT(reg_op(subtract, 7, 7, 6));
            EMIT(reg_op(UINT64_C(0x5980030000070000), 6, 4, 7)); // FMA r6, r4, r7, r6
            EMIT(reg_op(part ? UINT64_C(0x5C58000000070000) : multiply, c, c, 6));
        }
        EMIT(reg_op(maximum, c, ZERO, c));
    }
    // A later overlay can make clipped highlights look dimmer. Keep the
    // intermediate graded color in range before inverting gamma and bloom.
    unsigned composite_limit = PARAMS + offsetof(ExposureCurve, composite_limit);
    EMIT(reg_op(maximum, 7, 0, 1));
    EMIT(reg_op(maximum, 7, 7, 2));
    EMIT(constant_op(UINT64_C(0x4C60178000070000), 7, 7, composite_limit));
    EMIT(UINT64_C(0x5080000000470707)); // MUFU.RCP r7
    EMIT(constant_op(multiply_constant, 7, 7, composite_limit));
    for (unsigned c = 0; c < 3; c++) {
        EMIT(reg_op(multiply, c, c, 7));
        EMIT(UINT64_C(0x5080400000370000) | (c << 8) | c); // MUFU.LG2
        EMIT(constant_op(multiply_constant, c, c, PARAMS + 16 + 4 * c));
        EMIT(UINT64_C(0x5080000000270000) | (c << 8) | c); // MUFU.EX2
    }

    // Invert the scene's color grading matrix and tint. Preserve r3 (alpha).
    for (unsigned c = 0; c < 3; c++) {
        unsigned row = PARAMS + offsetof(ExposureCurve, grade_inverse) + 16 * c;
        unsigned dst = 4 + c;
        EMIT(constant_op(UINT64_C(0x4C98000000070000), dst, 0, row + 12));
        for (unsigned i = 0; i < 3; i++)
            EMIT(constant_op(UINT64_C(0x49A0000000070000) | ((uint64_t)dst << 39), dst, i, row + 4 * i));
    }
    // The game extracts bloom from the ungraded scene. Solve for a lower
    // input peak when the corrected RGB itself would feed that bloom.
    EMIT(reg_op(maximum, 7, 4, 5));
    EMIT(reg_op(maximum, 7, 7, 6));
    unsigned bloom_start = PARAMS + offsetof(ExposureCurve, bloom_start);
    EMIT(constant_op(UINT64_C(0x4C60178000070000), 7, 7, bloom_start));
    EMIT(constant_op(UINT64_C(0x4C58200000070000), 8, 7, bloom_start));
    EMIT(constant_op(UINT64_C(0x49A0000000070000) | (UINT64_C(7) << 39), 8, 8,
        PARAMS + offsetof(ExposureCurve, bloom_compensation)));
    // Keep all channels in range for the scene resolve using one RGB scale.
    EMIT(constant_op(UINT64_C(0x4C60138000070000), 8, 8, PARAMS + 12));
    EMIT(UINT64_C(0x5080000000470707)); // MUFU.RCP r7
    EMIT(reg_op(multiply, 7, 7, 8));
    for (unsigned c = 0; c < 3; c++)
        EMIT(reg_op(multiply, c, 4 + c, 7));
    EMIT(UINT64_C(0xE30000000007000F));
    EMIT(UINT64_C(0xE2400FFFFF07000F));
    if (instruction_word(pc) * 8 > CORRECTED_CONSTANT_OFFSET)
        return 0;
    for (unsigned i = first_exit / 3; 16 + 4 * i < instruction_word(pc); i++)
        exposure_code[16 + 4 * i] = UINT64_C(0x001F8000FC0007E0);
    exposure_control[0x700 / 4] = CORRECTED_CONSTANT_OFFSET;
    return 1;
#undef EMIT
}

static uint64_t caster_vertex_hash(const uint32_t *pair, uint64_t first_instruction, uint64_t signature)
{
    const uint32_t *vertex = (const uint32_t *)(uintptr_t)pair[8];
    const uint32_t *fragment = (const uint32_t *)(uintptr_t)pair[9];
    const uint32_t *program = (const uint32_t *)(uintptr_t)pair[14];
    if (!vertex || !fragment || !program || program[50] != 3 ||
        !vertex[22] || !vertex[27] || !fragment[22] || !fragment[27])
        return 0;
    const uint64_t *code = (const uint64_t *)(uintptr_t)fragment[22];
    if (((const uint32_t *)(uintptr_t)fragment[27])[6] < 256 ||
        code[0x88 / 8] != first_instruction || hash_code(code, 256) != signature)
        return 0;
    unsigned bytes = ((const uint32_t *)(uintptr_t)vertex[27])[6];
    return bytes >= 256 && bytes <= 0x10000 ? hash_code((const void *)(uintptr_t)vertex[22], bytes) : 0;
}

static void prepare_shadow_programs(const uint32_t *table, unsigned count, unsigned stride)
{
    struct { uint64_t hash; uintptr_t program; } alpha[SHADOW_PROGRAMS];
    unsigned alpha_count = 0;
    const uint32_t *pair = table;
    for (unsigned i = 0; i < count && alpha_count < SHADOW_PROGRAMS; i++, pair += stride) {
        uint64_t hash = caster_vertex_hash(pair, UINT64_C(0xE003FF87CFF7FF01), UINT64_C(0xBDA8B088FE1BD870));
        if (hash) {
            alpha[alpha_count].hash = hash;
            alpha[alpha_count++].program = pair[14] + 8;
        }
    }
    // An identical vertex program preserves skinning, UVs and light projection.
    pair = table;
    for (unsigned i = 0; i < count && shadow_program_count < SHADOW_PROGRAMS; i++, pair += stride) {
        uint64_t hash = caster_vertex_hash(pair, UINT64_C(0x5C9807800FF70000), UINT64_C(0x969F1592D43F5994));
        if (!hash)
            continue;
        for (unsigned j = 0; j < alpha_count; j++) {
            if (hash == alpha[j].hash) {
                shadow_programs[shadow_program_count].solid = pair[14] + 8;
                shadow_programs[shadow_program_count++].alpha = alpha[j].program;
                break;
            }
        }
    }
    forge_log_trace("[Character Render Fix] Matched %u alpha shadow caster programs", shadow_program_count);
}

static void prepare_exposure_programs(void)
{
    enum { PROGRAM_TABLE_WORD = 4106, PAIR_WORDS = 18, SPK_HEADER_SIZE = 44 };
    const uint32_t *manager = *(const uint32_t **)(main_text + 0x2126AFC);
    const uint32_t *graphics = *(const uint32_t **)(main_text + 0x2126998);
    if (!manager || !graphics || !graphics[36])
        return;

    // The resident rShaderPackage has already registered these NVN programs
    // by the time Forge initializes.
    // Clone only the matching NVN programs so prewarm and other draws keep
    // using the original code addresses and program objects.
    const uint32_t *package = (const uint32_t *)(uintptr_t)manager[274748 / 4];
    if (!package || package[25] != 0x004B5053 || !package[36])
        return;
    unsigned count = package[27] >> 16;
    if (!count || count > 16384 || package[35] < SPK_HEADER_SIZE + (PROGRAM_TABLE_WORD + count * PAIR_WORDS) * 4)
        return;
    const uint32_t *pair = (const uint32_t *)(uintptr_t)package[36] + PROGRAM_TABLE_WORD;
    prepare_shadow_programs(pair, count, PAIR_WORDS);
    for (unsigned i = 0; i < count; i++, pair += PAIR_WORDS) {
        const uint32_t *vertex = (const uint32_t *)(uintptr_t)pair[8];
        const uint32_t *fragment = (const uint32_t *)(uintptr_t)pair[9];
        const uint32_t *original = (const uint32_t *)(uintptr_t)pair[14];
        if (!vertex || !original || original[50] != 3)
            continue;
        unsigned effect = shader_effect(fragment);
        if (effect && effect_count < EFFECT_PROGRAMS) {
            effect_programs[effect_count].program = (uintptr_t)(original + 2);
            effect_programs[effect_count++].effect = effect;
        }
        unsigned layout = effect == FLAT_BLEND_COLOR ? 1 : effect == FLAT_BLEND_SHADOW_COLOR ? 2 : 0;
        if (program_count == EXPOSURE_PROGRAMS || (!layout && !stock_base_color(fragment)) ||
            !fragment[24] || (!layout && ((const uint32_t *)(uintptr_t)fragment[24])[0x700 / 4] != STOCK_CONSTANT_OFFSET))
            continue;
        ExposureShader *shader = &exposure_shaders[layout];
        if (shader->control[0x700 / 4] != CORRECTED_CONSTANT_OFFSET && !build_exposure_code(fragment, layout))
            continue;
        uint64_t stages[4] = {vertex[22], vertex[24], (uintptr_t)shader->code, (uintptr_t)shader->control};
        exposure_layout[program_count] = layout;
        uintptr_t replacement = (uintptr_t)exposure_programs[program_count];
        if (game_init_program(replacement, graphics[36]) && game_set_shaders(replacement, 2, stages))
            original_programs[program_count++] = (uintptr_t)(original + 2);
    }
    if (program_count)
        forge_log_trace("[Character Render Fix] Prepared %u flat material programs and recognized %u scene programs", program_count, effect_count);
    else
        forge_log_trace("[Character Render Fix] No matching Base Color programs in the game shader cache");
}

static float clamp(float x, float lo, float hi)
{
    return x < lo ? lo : x > hi ? hi : x;
}

static RenderState *state_for(uintptr_t command)
{
    if (last_state && last_state->command == command)
        return last_state;
    for (unsigned i = 0; i < COMMAND_BUFFERS; i++) {
        if (states[i].command == command) {
            last_state = &states[i];
            return last_state;
        }
    }
    for (unsigned i = 0; i < COMMAND_BUFFERS; i++) {
        if (!states[i].command) {
            states[i].command = command;
            last_state = &states[i];
            return last_state;
        }
    }
    return 0;
}

static void begin(uintptr_t command)
{
    RenderState *s = state_for(command);
    if (s) {
        // A command buffer starts with its game state bound again.
        for (unsigned i = 0; i < sizeof(*s); i++)
            ((uint8_t *)s)[i] = 0;
        s->command = command;
    }
    game_begin(command);
}

static void blend_state(uintptr_t command, const uint8_t *state)
{
    RenderState *s = state_for(command);
    if (s && state[0] == 0) {
        for (unsigned i = 0; i < sizeof(s->blend_state); ++i)
            s->blend_state[i] = state[i];
        s->blend_source = state[1];
        s->blend_destination = state[2];
        s->blend_add = state[5] == 1 && !state[7];
    }
    game_blend(command, state);
}

static void color_state(uintptr_t command, const uint8_t *state)
{
    RenderState *s = state_for(command);
    if (s)
        s->color_blend = state[0] & 1;
    game_color(command, state);
}

static void bind_program(uintptr_t command, uintptr_t program, unsigned stages)
{
    RenderState *s = state_for(command);
    if (s) {
        s->program = program;
        s->program_stages = stages;
    }
    game_bind_program(command, program, stages);
}

static void channel_state(uintptr_t command, const uint8_t *state)
{
    RenderState *s = state_for(command);
    if (s)
        s->channel_mask = state[0] & 15;
    game_channels(command, state);
}

static void depth_state(uintptr_t command, const uint8_t *state)
{
    RenderState *s = state_for(command);
    if (s)
        for (unsigned i = 0; i < sizeof(s->depth); i++)
            s->depth[i] = state[i];
    game_depth(command, state);
}

static void polygon_state(uintptr_t command, const uint8_t *state)
{
    RenderState *s = state_for(command);
    if (s) {
        for (unsigned i = 0; i < sizeof(s->polygon); i++)
            s->polygon[i] = state[i];
        s->polygon_bound = 1;
    }
    game_polygon(command, state);
}

static void render_targets(uintptr_t command, int count, const uint32_t *colors,
                           const uint32_t *views, uintptr_t depth, uintptr_t depth_view)
{
    RenderState *s = state_for(command);
    if (s) {
        s->color_targets = count;
        s->color_target = count == 1 && colors ? colors[0] : 0;
        s->depth_target = depth;
        s->depth_view = depth_view;
    }
    game_targets(command, count, colors, views, depth, depth_view);
}

static void attrib(uintptr_t command, unsigned count, const uint32_t *formats)
{
    RenderState *s = state_for(command);
    if (s) {
        s->position_format = count > 0 ? formats[0] : 0;
        s->color_format = count > 1 ? formats[1] : 0;
        s->next_format = count > 2 ? formats[2] : 0;
    }
    game_attrib(command, count, formats);
}

static void stream(uintptr_t command, unsigned count, const uint32_t *formats)
{
    RenderState *s = state_for(command);
    if (s)
        for (unsigned i = 0; i < VERTEX_STREAMS; i++)
            s->stride[i] = i < count ? formats[2 * i] : 0;
    game_stream(command, count, formats);
}

static BufferRange range_from(uint64_t address, uint64_t size)
{
    if (!address || address > UINT32_MAX || size > UINT32_MAX || address + size > UINT32_MAX)
        return (BufferRange){0, 0};
    return (BufferRange){(const uint8_t *)(uintptr_t)address, (unsigned)size};
}

static void vertex_buffer(uintptr_t command, unsigned index, uint64_t address, unsigned size)
{
    RenderState *s = state_for(command);
    if (s && index < VERTEX_STREAMS)
        s->vertices[index] = range_from(address, size);
    game_vertex(command, index, address, size);
}

static void vertex_buffers(uintptr_t command, unsigned first, unsigned count, const uint64_t *ranges)
{
    RenderState *s = state_for(command);
    if (s && first < VERTEX_STREAMS)
        for (unsigned i = 0; i < count && first + i < VERTEX_STREAMS; i++)
            s->vertices[first + i] = range_from(ranges[2 * i], ranges[2 * i + 1]);
    game_vertices(command, first, count, ranges);
}

static void viewport(uintptr_t command, int x, int y, int width, int height)
{
    RenderState *s = state_for(command);
    if (s) {
        s->width = x == 0 && width > 0 ? (unsigned)width : 0;
        s->height = y == 0 && height > 0 ? (unsigned)height : 0;
    }
    game_viewport(command, x, y, width, height);
}

static void bind_texture(uintptr_t command, int stage, int index, uint64_t handle)
{
    RenderState *s = state_for(command);
    if (s && stage == 1) {
        unsigned slot = (uint32_t)handle & 0xFFFFF;
        if (index == 0) {
            s->color_slot = slot;
            s->color_handle = handle;
        } else if (index == 1) {
            s->secondary_color_slot = slot;
        }
    }
    game_texture(command, stage, index, handle);
}

static void register_texture(uintptr_t pool, unsigned index, uintptr_t texture, uintptr_t view)
{
    if (index < REGISTER_SLOTS)
        player_texture[index] = 0;
    game_register_texture(pool, index, texture, view);
}

static void register_image(uintptr_t pool, unsigned index, uintptr_t texture, uintptr_t view)
{
    if (index < REGISTER_SLOTS)
        player_texture[index] = 0;
    game_register_image(pool, index, texture, view);
}

static void bind_uniform(uintptr_t command, int stage, int index, uint64_t address, unsigned size)
{
    RenderState *s = state_for(command);
    if (s && stage == 1 && index == CURVE_BINDING)
        s->curve_binding = range_from(address, size);
    if (s && stage == 1 && index == FLAT_MATERIAL_BINDING)
        s->flat_material = range_from(address, size);
    if (s && stage == 1 && index >= 0 && index < (int)(sizeof(s->uniforms) / sizeof(s->uniforms[0])))
        s->uniforms[index] = range_from(address, size);
    game_uniform(command, stage, index, address, size);
}

static int path_prefix(const char *path, const char *prefix)
{
    while (*prefix)
        if (*path++ != *prefix++)
            return 0;
    return 1;
}

static int armor_slot_path(const char *slot, char owner)
{
    for (unsigned i = 0; i < 3; ++i)
        if (slot[i] < '0' || slot[i] > '9')
            return 0;
    return slot[3] == '\\' && slot[4] == owner && slot[5] == '_';
}

// Equipment-local Base Color, e.g. weapon\w00\two003\two003_atlas_BM.
// The weapon category's common maps and effects are shared with other draws.
static int weapon_texture_path(const char *path)
{
    if (!path_prefix(path, "weapon\\w") || path[8] < '0' || path[8] > '9' ||
        path[9] < '0' || path[9] > '9' || path[10] != '\\')
        return 0;
    unsigned i = 11;
    while (i < 60 && path[i] >= 'a' && path[i] <= 'z') ++i;
    if (i == 11 || i > 58) return 0;
    for (unsigned j = 0; j < 3; ++j, ++i)
        if (path[i] < '0' || path[i] > '9') return 0;
    return path[i] == '\\' && path[i + 1] && path[i + 1] != '\\';
}

static const char *owner_name(unsigned owner)
{
    if (owner & WEAPON_ALBEDO) return "weapon";
    return owner & PALICO_ALBEDO ? "Palico" : "hunter";
}

static unsigned owner_texture_path(const char *path)
{
    if (weapon_texture_path(path)) return WEAPON_ALBEDO;
    if (path_prefix(path, "otomo\\mod\\ot"))
        return armor_slot_path(path + 12, 'o') ? PALICO_ALBEDO : 0;
    if (!path_prefix(path, "player\\mod\\") || (path[11] != 'f' && path[11] != 'm') ||
        !path_prefix(path + 12, "\\pl"))
        return 0;
    return armor_slot_path(path + 15, path[11]) ? PLAYER_ALBEDO : 0;
}

static void register_player_materials(const uint32_t *mrl)
{
    if (!mrl || mrl[0] != 0x004C524D || mrl[1] != 0x22 || mrl[4] != 0xB2D34C60 ||
        !mrl[2] || mrl[2] > 128 || !mrl[3] || mrl[3] > 128)
        return;
    const uint8_t *raw = (const uint8_t *)mrl;
    const uint8_t *textures = (const uint8_t *)(uintptr_t)mrl[5];
    const uint32_t *materials = (const uint32_t *)(uintptr_t)mrl[6];
    if (textures != raw + 0x1C || (const uint8_t *)materials != textures + mrl[3] * 76)
        return;
    for (unsigned i = 0; i < mrl[2]; i++) {
        const uint32_t *material = materials + i * 15;
        unsigned n = material[6] & 0xFFF;
        if (material[0] != MATERIAL_CONSTANT || n > 96 || n * 12 > material[2] ||
            material[13] < 0x1C + mrl[3] * 76 + mrl[2] * 60 || material[13] > 0x100000)
            continue;
        const uint32_t *param = (const uint32_t *)(raw + material[13]);
        unsigned flags = material[3] == MRL_FLAT_ALPHA_BLEND || material[3] == MRL_STRAIGHT_ALPHA_BLEND
            ? PLAYER_FLAT_BLEND : 0;
        for (unsigned p = 0; p < n && !flags; p++) {
            if (param[p * 3 + 2] == MRL_TRANSPARENCY && param[p * 3 + 1] == ALPHA_FROM_ALBEDO)
                flags |= PLAYER_CUTOUT;
        }
        for (unsigned p = 0; p < n; p++, param += 3) {
            unsigned reference = param[1];
            if (param[2] != MRL_ALBEDO || (param[0] & 0xF) != 3 || !reference || reference > mrl[3])
                continue;
            const uint32_t *slot = (const uint32_t *)(textures + (reference - 1) * 76);
            const char *path = (const char *)(slot + 3);
            unsigned owner = owner_texture_path(path);
            if (slot[0] != MRL_TEXTURE || !owner || !slot[1])
                continue;
            const uint32_t *texture = (const uint32_t *)(uintptr_t)slot[1];
            const uint32_t *native = (const uint32_t *)(uintptr_t)texture[52];
            if (native && native[13] > 0 && native[13] < REGISTER_SLOTS) {
                unsigned tags = owner | (owner & TWO_SIDED_OWNERS ? flags : 0);
                player_texture[native[13]] |= tags;
                unsigned new_tags = tags & ~logged_material;
                if (new_tags) {
                    logged_material |= new_tags;
                    forge_log_trace("[Character Render Fix] Eligible %s albedo %s (flags %u)",
                        owner_name(owner), path, tags);
                }
            }
        }
    }
}

static int load_material(uint32_t *resource, uintptr_t input)
{
    int result = game_load_material(resource, input);
    if (result)
        register_player_materials((const uint32_t *)(uintptr_t)resource[25]);
    return result;
}

static unsigned scene_id(void)
{
    const uint8_t *control = *(const uint8_t **)(main_text + 0x188CA48);
    if (!control || (control[0x48] == 255 && control[0x4C] == 255))
        return 0;
    return 1u + control[0x48] + ((unsigned)control[0x49] << 8) + ((unsigned)control[0x4C] << 16) +
        ((unsigned)control[0x4D] << 24);
}

static void reset_post_rows(void)
{
    for (unsigned y = 0; y < LUT_SAMPLES; y++) {
        for (unsigned c = 0; c < 3; c++) {
            post_rows[y].gain[c] = 1.0f;
            post_rows[y].offset[c] = 0.0f;
        }
    }
}

static void observe_grade(const RenderState *s)
{
    BufferRange matrix = s->uniforms[1], weight = s->uniforms[2], gamma = s->uniforms[3];
    if (matrix.size < 64 || weight.size < 16 || gamma.size < 12)
        return;
    const float *m = (const float *)matrix.data;
    float w = ((const float *)weight.data)[3];
    const float *g = (const float *)gamma.data;
    if (!(w >= 0.0f && w <= 1.01f))
        return;
    float mix[3][3], adj[3][3];
    for (unsigned r = 0; r < 3; r++) {
        if (!(g[r] >= 0.4f && g[r] <= 2.5f && m[12 + r] >= -0.5f && m[12 + r] <= 0.5f))
            return;
        for (unsigned c = 0; c < 3; c++) {
            float value = m[c * 4 + r];
            if (!(value >= -3.0f && value <= 3.0f))
                return;
            mix[r][c] = w * value + (r == c ? 1.0f - w : 0.0f);
        }
    }
    for (unsigned r = 0; r < 3; r++) {
        unsigned a = (r + 1) % 3, b = (r + 2) % 3;
        for (unsigned c = 0; c < 3; c++) {
            unsigned x = (c + 1) % 3, y = (c + 2) % 3;
            adj[r][c] = mix[x][a] * mix[y][b] - mix[x][b] * mix[y][a];
        }
    }
    float determinant = mix[0][0] * adj[0][0] + mix[0][1] * adj[1][0] + mix[0][2] * adj[2][0];
    if (!(determinant > 0.18f && determinant < 8.0f))
        return;
    for (unsigned r = 0; r < 3; r++) {
        inverse_gamma[r] = 1.0f / g[r];
        inverse_grade[r][3] = 0.0f;
        for (unsigned c = 0; c < 3; c++) {
            // The upstream scene resolve doubles RGB. Store half the inverse.
            inverse_grade[r][c] = (0.5f / determinant) * adj[r][c];
            inverse_grade[r][3] -= inverse_grade[r][c] * w * m[12 + c];
        }
    }
    reset_post_rows();
    grading_target = s->color_target;
    bloom = 0.0f;
}

static int observe_gradient(const RenderState *s, int first, int fallback)
{
    enum { ONE = 2, SRC_ALPHA = 5, ONE_MINUS_SRC_ALPHA = 6, DST_COLOR = 9 };
    int multiply = s->blend_source == DST_COLOR && s->blend_destination == ONE_MINUS_SRC_ALPHA;
    int alpha = s->blend_source == SRC_ALPHA && s->blend_destination == ONE_MINUS_SRC_ALPHA;
    int add = s->blend_source == SRC_ALPHA && s->blend_destination == ONE;
    if (!(multiply || alpha || add) || (fallback && !multiply))
        return 0;
    BufferRange source = s->vertices[0];
    if (!source.data || source.size < 48 || first < 0 || (unsigned)first > (source.size - 48) / 12)
        return 0;
    const GradientVertex *v = (const GradientVertex *)(source.data + first * 12);
    if (!(v[0].x == -1.0f && v[1].x == 1.0f && v[2].x == -1.0f && v[3].x == 1.0f &&
          v[0].y == v[1].y && v[2].y == v[3].y &&
          v[0].y <= 16.0f && v[2].y >= -16.0f && v[0].y - v[2].y > 0.01f))
        return 0;
    // A solid black or white alpha overlay is a fade, not scene lighting.
    if (alpha && v[0].rgba == v[1].rgba && v[0].rgba == v[2].rgba && v[0].rgba == v[3].rgba &&
        (!(v[0].rgba & 0xFFFFFF) || (v[0].rgba & 0xFFFFFF) == 0xFFFFFF))
        return 0;
    for (unsigned row = 0; row < LUT_SAMPLES; row++) {
        float y = 1.0f - (2.0f / (LUT_SAMPLES - 1)) * (float)row;
        if (y > v[0].y || y < v[2].y)
            continue;
        float t = (v[0].y - y) / (v[0].y - v[2].y);
        float color[4];
        for (unsigned channel = 0; channel < 4; channel++) {
            unsigned shift = 8 * channel;
            unsigned top = ((v[0].rgba >> shift) & 255) + ((v[1].rgba >> shift) & 255);
            unsigned bottom = ((v[2].rgba >> shift) & 255) + ((v[3].rgba >> shift) & 255);
            color[channel] = ((float)top + t * ((float)bottom - (float)top)) / 510.0f;
        }
        for (unsigned channel = 0; channel < 3; channel++) {
            float factor = add ? 1.0f : 1.0f - color[3];
            if (multiply)
                factor += color[channel];
            post_rows[row].gain[channel] *= factor;
            post_rows[row].offset[channel] = post_rows[row].offset[channel] * factor +
                (multiply ? 0.0f : color[channel] * color[3]);
        }
    }
    return 1;
}

static unsigned program_effect(uintptr_t program)
{
    for (unsigned i = 0; i < effect_count; i++)
        if (effect_programs[i].program == program)
            return effect_programs[i].effect;
    return 0;
}

static void arrays(uintptr_t command, int mode, int first, int count)
{
    RenderState *s = state_for(command);
    if (s && mode == 5 && count == 4 && s->color_target && !s->depth[0] && s->width && s->height) {
        unsigned effect = program_effect(s->program);
        if (effect == POST_BLOOM_EXTRACT && !s->color_blend && s->uniforms[1].size >= 16) {
            float threshold = ((const float *)s->uniforms[1].data)[3];
            if (threshold >= 0.0f && threshold <= 1.0f)
                bloom_threshold = threshold;
        } else if (s->width >= 320 && s->height >= 180) {
            if (effect == POST_GRADE && !s->color_blend) {
                observe_grade(s);
            } else if (s->color_blend && s->blend_add && s->color_target == grading_target && effect == POST_BLOOM &&
                s->blend_source == 2 && s->blend_destination == 2 && s->uniforms[0].size >= 12) {
                const float *color = (const float *)s->uniforms[0].data;
                bloom = clamp(0.2126f * color[0] + 0.7152f * color[1] + 0.0722f * color[2], 0.0f, 1.0f);
            } else if (s->color_blend && s->blend_add && effect == POST_QUAD &&
                s->position_format == 0x16 && s->color_format == 0x10025 && s->next_format == 0 && s->stride[0] == 12) {
                if (s->color_target == grading_target)
                    observe_gradient(s, first, 0);
                else if (!grading_target)
                    fallback_layers += observe_gradient(s, first, 1);
            }
        }
    }
    game_arrays(command, mode, first, count);
}

static unsigned flags_for_slot(unsigned slot)
{
    return slot && slot < REGISTER_SLOTS ? player_texture[slot] : 0;
}

static unsigned texture_flags(const RenderState *s)
{
    return flags_for_slot(s->color_slot);
}

static unsigned exposure_index(uintptr_t program)
{
    unsigned i = 0;
    while (i < program_count && original_programs[i] != program)
        i++;
    return i;
}

static int is_alpha_depth(const RenderState *s)
{
    // Some flat hunter materials leave the MRL transparency command at its
    // default but still select this alpha-rejecting camera depth program.
    // Classify the actual draw so its screen mask follows the same coverage.
    return !s->color_targets && s->depth[1] && s->width && s->height &&
        (texture_flags(s) & TWO_SIDED_OWNERS) && program_effect(s->program) == ALPHA_DEPTH;
}

// Only replace the three original game programs. A Toon replacement already
// encodes the scene curve and must never be processed a second time.
static unsigned flat_blend_variant(const RenderState *s);
static int bind_exposure(uintptr_t command, const RenderState *s)
{
    if (!s || !program_count || !has_correction || !active_scene || scene_id() != active_scene ||
        !s->depth[0] || s->height < 180 || s->width < 320 || s->color_targets != 1)
        return 0;
    unsigned flags = texture_flags(s);
    if (!((flags | flags_for_slot(s->secondary_color_slot)) & (TWO_SIDED_OWNERS | PALICO_ALBEDO)))
        return 0;
    unsigned program = exposure_index(s->program);
    if (program == program_count)
        return 0;
    unsigned layout = exposure_layout[program];
    BufferRange scene = s->uniforms[0], material = s->uniforms[1];
    if (scene.size < 16)
        return 0;
    const uint32_t *environment = (const uint32_t *)scene.data;
    if (environment[0] != 0x3F000000 || environment[1] != 0x40000000)
        return 0;
    if (layout) {
        if (layout != (unsigned)flat_blend_variant(s) || s->channel_mask != 15)
            return 0;
        if (layout == 2)
            flags = flags_for_slot(s->secondary_color_slot);
    } else {
        if (material.size < 64 || material.size > MATERIAL_BYTES)
            return 0;
        const uint32_t *c = (const uint32_t *)material.data;
        if (c[8] != 0x3F800000 || c[9] != 0x3F800000 || c[10] != 0x3F800000 ||
            c[12] != 0x3F800000 || c[13] != 0x3F800000 || c[14] != 0x3F800000 || c[15] != 0x3F800000)
            return 0;
    }
    unsigned owner = flags & (TWO_SIDED_OWNERS | PALICO_ALBEDO);
    if (!owner)
        return 0;
    game_bind_program(command, (uintptr_t)exposure_programs[program], s->program_stages);
    uint32_t *copy = scratch[scratch_index++ & (SCRATCH_COUNT - 1)];
    _Static_assert(sizeof(ExposureCurve) <= UNIFORM_BYTES, "curve fits in CB10");
    const uint32_t *words = (const uint32_t *)&curve;
    for (unsigned i = 0; i < sizeof(curve) / 4; i++)
        copy[i] = words[i];
    ((float *)copy)[0] = 1.0f / (float)s->height;
    game_uniform(command, 1, CURVE_BINDING, (uintptr_t)copy, UNIFORM_BYTES);
    static unsigned logged_layouts;
    if (!(logged_draw & owner) || !(logged_layouts & (1u << layout))) {
        logged_draw |= owner;
        logged_layouts |= 1u << layout;
        forge_log_trace("[Character Render Fix] Applied the scene curve to a %s draw (layout %u)",
                        owner_name(owner), layout);
    }
    return 1;
}

static void restore_exposure(const RenderState *s, int changed)
{
    if (changed) {
        game_uniform(s->command, 1, CURVE_BINDING, (uintptr_t)s->curve_binding.data, s->curve_binding.size);
        game_bind_program(s->command, s->program, s->program_stages);
    }
}

static int same_geometry(const DrawGeometry *draw, const RenderState *s,
                         int mode, int type, int count, uint64_t address, int base_vertex)
{
    return draw->indices == address && draw->vertices == s->vertices[0].data &&
        draw->mode == mode && draw->type == type && draw->count == count && draw->base_vertex == base_vertex;
}

static int bind_cutout(const RenderState *s, int mode, int type, int count, uint64_t address, int base_vertex)
{
    if (!s || !s->depth_target || !s->depth[0] || !s->depth[1] || s->depth[2] != DEPTH_LEQUAL ||
        s->depth[3] || !s->width || !s->height || !s->vertices[0].data)
        return 0;

    if (is_alpha_depth(s)) {
        // The camera's depth prepass samples albedo alpha. Keep the geometry
        // and target needed to identify its later screen-space shadow draw.
        if (cutout_count[draw_frame] < HUNTER_DRAWS) {
            cutouts[draw_frame][cutout_count[draw_frame]++] = (CutoutDraw){
                {address, s->vertices[0].data, mode, type, count, base_vertex},
                s->color_handle, s->depth_target, s->depth_view, s->width, s->height};
        }
        return 0;
    }
    if (s->color_targets != 1 || s->channel_mask != 4 || s->color_blend)
        return 0;

    // Remember the full-resolution screen-mask attachment so a replacement
    // shader selecting it on t0 and the translucent atlas on t1 can share
    // the stock quest color fix.
    if (s->color_target && !(s->color_target & 3)) {
        const uint32_t *native = (const void *)s->color_target;
        if (native[-1] == s->color_target && native[-4] == 0x25 &&
            native[-3] && native[-3] < REGISTER_SLOTS) {
            flat_shadow_slot = native[-3];
            flat_shadow_width = s->width;
            flat_shadow_height = s->height;
            flat_shadow_depth = s->depth_target;
        }
    }

    for (unsigned i = 0; i < cutout_count[draw_frame]; i++) {
        const CutoutDraw *draw = &cutouts[draw_frame][i];
        if (!same_geometry(&draw->geometry, s, mode, type, count, address, base_vertex) ||
            draw->depth_target != s->depth_target || draw->depth_view != s->depth_view ||
            draw->width != s->width || draw->height != s->height)
            continue;

        // This screen-space pass does not read albedo. Only shade pixels from
        // the alpha-aware camera prepass, and preserve that pass's depth.
        uint8_t depth[8];
        for (unsigned j = 0; j < sizeof(depth); j++)
            depth[j] = s->depth[j];
        depth[1] = 0;
        depth[2] = DEPTH_EQUAL;
        game_depth(s->command, depth);
        if (!logged_cutout) {
            logged_cutout = 1;
            forge_log_trace("[Character Render Fix] Matched the alpha prepass to the screen-space shadow draw");
        }
        return 1;
    }
    return 0;
}

static int bind_alpha_shadow(const RenderState *s, int mode, int type, int count,
                             uint64_t address, int base_vertex)
{
    unsigned previous = draw_frame ^ 1;
    if (!s || s->color_targets || !s->depth_target || !s->depth[0] || !s->depth[1] ||
        !cutout_count[previous] || draw_scene != scene_id())
        return 0;
    uintptr_t program = 0;
    for (unsigned i = 0; i < shadow_program_count; i++) {
        if (shadow_programs[i].solid == s->program) {
            program = shadow_programs[i].alpha;
            break;
        }
    }
    if (!program)
        return 0;

    for (unsigned i = 0; i < cutout_count[previous]; i++) {
        const CutoutDraw *draw = &cutouts[previous][i];
        unsigned slot = (uint32_t)draw->albedo & 0xFFFFF;
        if (!same_geometry(&draw->geometry, s, mode, type, count, address, base_vertex) ||
            draw->depth_target == s->depth_target || slot >= REGISTER_SLOTS ||
            !(player_texture[slot] & PLAYER_CUTOUT))
            continue;
        game_bind_program(s->command, program, s->program_stages);
        game_texture(s->command, 1, 0, draw->albedo);
        game_uniform(s->command, 1, 1, (uintptr_t)shadow_alpha_params, sizeof(shadow_alpha_params));
        game_uniform(s->command, 1, 2, (uintptr_t)shadow_no_reject, sizeof(shadow_no_reject));
        game_uniform(s->command, 1, 4, (uintptr_t)shadow_alpha_scale, sizeof(shadow_alpha_scale));
        if (!logged_alpha_shadow) {
            logged_alpha_shadow = 1;
            forge_log_trace("[Character Render Fix] Applied albedo alpha to a shadow caster (%d indices)", count);
        }
        return 1;
    }
    return 0;
}

static void restore_alpha_shadow(const RenderState *s)
{
    const int bindings[] = {1, 2, 4};
    for (unsigned i = 0; i < sizeof(bindings) / sizeof(bindings[0]); i++) {
        int binding = bindings[i];
        BufferRange saved = s->uniforms[binding];
        game_uniform(s->command, 1, binding, (uintptr_t)saved.data, saved.size);
    }
    game_texture(s->command, 1, 0, s->color_handle);
    game_bind_program(s->command, s->program, s->program_stages);
}

static int is_hunter_draw(const RenderState *s, int mode, int type, int count,
                          uint64_t address, int base_vertex)
{
    if (!s || !s->depth[0] || !s->vertices[0].data)
        return 0;
    if (!s->color_blend && s->color_targets == 1 && s->channel_mask == 15 && (texture_flags(s) & TWO_SIDED_OWNERS) &&
        exposure_index(s->program) < program_count) {
        if (hunter_draw_count[draw_frame] < HUNTER_DRAWS)
            hunter_draws[draw_frame][hunter_draw_count[draw_frame]++] = (HunterDraw){
                {address, s->vertices[0].data, mode, type, count, base_vertex}, s->color_slot};
        return 1;
    }

    // Opaque depth and shadow passes can have no albedo bound. Match the
    // exact geometry seen in the previous color pass within this scene.
    unsigned previous = draw_frame ^ 1;
    if (!s->depth_target || s->depth[3] || !hunter_draw_count[previous] ||
        (s->color_targets && (s->color_targets != 1 || s->channel_mask != 4 || s->color_blend)) ||
        draw_scene != scene_id())
        return 0;
    for (unsigned i = 0; i < hunter_draw_count[previous]; i++) {
        const HunterDraw *draw = &hunter_draws[previous][i];
        if ((player_texture[draw->color_slot] & TWO_SIDED_OWNERS) &&
            same_geometry(&draw->geometry, s, mode, type, count, address, base_vertex))
            return 1;
    }
    return 0;
}

static int bind_two_sided(const RenderState *s, int eligible, int count)
{
    if (!eligible || !s->polygon_bound || s->polygon[0] != CULL_BACK || !s->depth[0])
        return 0;
    uint8_t polygon[4] = {0, s->polygon[1], s->polygon[2], s->polygon[3]};
    game_polygon(s->command, polygon);
    if (!logged_two_sided) {
        logged_two_sided = 1;
        forge_log_trace("[Character Render Fix] Disabled back-face culling for an equipment draw (%d indices)", count);
    }
    return 1;
}

static unsigned flat_blend_variant(const RenderState *s)
{
    if (!s || s->color_targets != 1 || !s->depth[0] || !s->color_blend || !s->blend_add ||
        s->blend_source != BLEND_SRC_ALPHA ||
        (s->blend_destination != BLEND_ONE && s->blend_destination != BLEND_ONE_MINUS_SRC_ALPHA))
        return 0;
    if (!((texture_flags(s) | flags_for_slot(s->secondary_color_slot)) & PLAYER_FLAT_BLEND))
        return 0;
    unsigned effect = program_effect(s->program);
    if (effect == FLAT_BLEND_COLOR && (texture_flags(s) & PLAYER_FLAT_BLEND))
        return 1;
    int replacement = s->program >= 0x03200000 && flat_shadow_slot &&
        s->color_slot == flat_shadow_slot && s->depth_target == flat_shadow_depth &&
        s->width == flat_shadow_width && s->height == flat_shadow_height;
    if ((effect == FLAT_BLEND_SHADOW_COLOR || replacement) &&
        (flags_for_slot(s->secondary_color_slot) & PLAYER_FLAT_BLEND))
        return 2;
    return 0;
}

static int bind_translucent_sides(const RenderState *s, unsigned variant, int count)
{
    if (!bind_two_sided(s, variant != 0, count))
        return 0;
    if (!(logged_translucent_sides & variant)) {
        logged_translucent_sides |= variant;
        forge_log_trace("[Character Render Fix] Disabled back-face culling for a translucent equipment draw (t%u, %d indices)",
                        variant - 1, count);
    }
    return 1;
}

static int bind_translucent_depth(const RenderState *s, unsigned variant)
{
    if (!variant || !s->depth_target || s->depth[2] != DEPTH_LEQUAL)
        return 0;

    // Thin layers can quantize to the same camera depth as their opaque
    // cover at a distance. Keep the depth already drawn when the values tie.
    uint8_t depth[8];
    for (unsigned i = 0; i < sizeof(depth); i++)
        depth[i] = s->depth[i];
    depth[2] = DEPTH_LESS;
    game_depth(s->command, depth);
    static unsigned logged;
    if (!(logged & variant)) {
        logged |= variant;
        forge_log_trace("[Character Render Fix] Preserved opaque depth on translucent depth ties (t%u)", variant - 1);
    }
    return 1;
}

static int bind_flat_blend(const RenderState *s, unsigned variant)
{
    if (!variant || s->blend_destination != BLEND_ONE)
        return 0;
    uint8_t state[8];
    for (unsigned i = 0; i < sizeof(state); ++i)
        state[i] = s->blend_state[i];
    // Alpha stays in the original shader. Replace the additive RGB compositing.
    state[2] = BLEND_ONE_MINUS_SRC_ALPHA;
    game_blend(s->command, state);
    if (!(logged_flat_blend & variant)) {
        logged_flat_blend |= variant;
        forge_log_trace("[Character Render Fix] Corrected flat translucent color blending (t%u)", variant - 1);
    }
    return 1;
}

static int bind_flat_shadow_weight(const RenderState *s, unsigned variant)
{
    if (variant != 2 || !s->flat_material.data || s->flat_material.size < 4 * (FLAT_SHADOW_WEIGHT + 1) ||
        s->flat_material.size > UNIFORM_BYTES || (s->flat_material.size & 15))
        return 0;
    const uint32_t *original = (const void *)s->flat_material.data;
    if (!original[FLAT_SHADOW_WEIGHT])
        return 0;
    uint32_t *copy = scratch[scratch_index++ & (SCRATCH_COUNT - 1)];
    for (unsigned i = 0; i < s->flat_material.size / 4; i++)
        copy[i] = original[i];
    // The quest fragment subtracts the screen-shadow term before blending.
    // Zero its weight in CB9 and leave the atlas, RGB scale and alpha intact.
    copy[FLAT_SHADOW_WEIGHT] = 0;
    game_uniform(s->command, 1, FLAT_MATERIAL_BINDING, (uintptr_t)copy, s->flat_material.size);
    static int logged;
    if (!logged) {
        logged = 1;
        forge_log_trace("[Character Render Fix] Removed quest shadow subtraction from flat translucent color");
    }
    return 1;
}

static void elements(uintptr_t command, int mode, int type, int count, uint64_t address)
{
    const RenderState *s = state_for(command);
    int cutout = bind_cutout(s, mode, type, count, address, 0);
    int caster = bind_alpha_shadow(s, mode, type, count, address, 0);
    int original = caster ? 0 : bind_exposure(command, s);
    int hunter = is_hunter_draw(s, mode, type, count, address, 0);
    unsigned variant = flat_blend_variant(s);
    int two_sided = variant ? bind_translucent_sides(s, variant, count)
        : bind_two_sided(s, hunter || cutout || caster || (s && is_alpha_depth(s)), count);
    int blended = bind_flat_blend(s, variant);
    int flat_shadow = bind_flat_shadow_weight(s, variant);
    int translucent_depth = bind_translucent_depth(s, variant);
    game_elements(command, mode, type, count, address);
    if (flat_shadow)
        game_uniform(command, 1, FLAT_MATERIAL_BINDING, (uintptr_t)s->flat_material.data, s->flat_material.size);
    if (blended)
        game_blend(command, s->blend_state);
    restore_exposure(s, original);
    if (caster)
        restore_alpha_shadow(s);
    if (two_sided)
        game_polygon(command, s->polygon);
    if (cutout || translucent_depth)
        game_depth(command, s->depth);
}

static void elements_base(uintptr_t command, int mode, int type, int count, uint64_t address, int base_vertex)
{
    const RenderState *s = state_for(command);
    int cutout = bind_cutout(s, mode, type, count, address, base_vertex);
    int caster = bind_alpha_shadow(s, mode, type, count, address, base_vertex);
    int original = caster ? 0 : bind_exposure(command, s);
    int hunter = is_hunter_draw(s, mode, type, count, address, base_vertex);
    unsigned variant = flat_blend_variant(s);
    int two_sided = variant ? bind_translucent_sides(s, variant, count)
        : bind_two_sided(s, hunter || cutout || caster || (s && is_alpha_depth(s)), count);
    int blended = bind_flat_blend(s, variant);
    int flat_shadow = bind_flat_shadow_weight(s, variant);
    int translucent_depth = bind_translucent_depth(s, variant);
    game_elements_base(command, mode, type, count, address, base_vertex);
    if (flat_shadow)
        game_uniform(command, 1, FLAT_MATERIAL_BINDING, (uintptr_t)s->flat_material.data, s->flat_material.size);
    if (blended)
        game_blend(command, s->blend_state);
    restore_exposure(s, original);
    if (caster)
        restore_alpha_shadow(s);
    if (two_sided)
        game_polygon(command, s->polygon);
    if (cutout || translucent_depth)
        game_depth(command, s->depth);
}

static void present(uintptr_t queue, uintptr_t window, int texture_index)
{
    unsigned scene = scene_id();
    float response = scene != active_scene || !has_correction ? 1.0f : 0.35f;
    active_scene = scene;
    has_correction = grading_target || fallback_layers;
    if (has_correction) {
        // Low cutoffs can fill the blur buffer with light from the map.
        // Reserve space for that light separately from the hunter's bloom.
        float cutoff = bloom_threshold >= 0.0f ? bloom_threshold : 0.75f;
        float ambient = clamp((0.55f - cutoff) / 0.45f, 0.0f, 1.0f);
        // The flat program already outputs half of the authored RGB. A 1.24
        // boost cost about 35 gray levels at mid-gray before the original
        // shoulder. Keep unit gain and a wider, scene-dependent shoulder.
        float mapped_white = 0.50f * (0.935f - ambient * clamp(bloom, 0.0f, 0.15f));
        const float shoulder_range = 0.10f;
        curve.shoulder_start = mapped_white - shoulder_range;
        float excess = 0.50f - curve.shoulder_start;
        curve.shoulder = grading_target ? 1.0f / shoulder_range - 1.0f / excess : 0.0f;
        curve.output_limit = grading_target ? 0.50f : 1.0f;
        // Approximate the blur's spread over a hunter. Invert peak + gain *
        // max(peak - cutoff, 0) in scene space. At low cutoffs, ambient
        // bloom dominates and the white budget already accounts for it.
        float bloom_gain = grading_target && bloom_threshold >= 0.0f
            ? 2.3f * bloom * clamp((cutoff - 0.25f) / 0.30f, 0.0f, 1.0f) : 0.0f;
        curve.bloom_start = 0.50f * clamp(cutoff, 0.10f, 1.0f);
        curve.bloom_compensation = -bloom_gain / (1.0f + bloom_gain);
        curve.composite_limit = grading_target ? 0.95f : 4.0f;
        for (unsigned c = 0; c < 3; c++) {
            curve.gamma_inverse[c] = grading_target ? inverse_gamma[c] : 1.0f;
            for (unsigned i = 0; i < 4; i++)
                curve.grade_inverse[c][i] = grading_target ? inverse_grade[c][i] : (i == c ? 0.5f : 0.0f);
        }
        for (unsigned row = 0; row < LUT_SAMPLES; row++) {
            float luma = 0.2126f * post_rows[row].gain[0] + 0.7152f * post_rows[row].gain[1] +
                0.0722f * post_rows[row].gain[2];
            for (unsigned c = 0; c < 3; c++) {
                float inv = 1.0f / clamp(post_rows[row].gain[c], 0.22f, 2.5f);
                float gain = grading_target ? 2.0f * inv : 2.0f * clamp(1.0f / clamp(luma, 0.35f, 2.50f), 0.58f, 1.24f);
                float offset = grading_target ? -post_rows[row].offset[c] * inv : 0.0f;
                curve.rows[row].gain[c] += response * (gain - curve.rows[row].gain[c]);
                curve.rows[row].offset[c] += response * (offset - curve.rows[row].offset[c]);
                if (row == LUT_SAMPLES - 1) {
                    curve.rows[LUT_SAMPLES].gain[c] = curve.rows[row].gain[c];
                    curve.rows[LUT_SAMPLES].offset[c] = curve.rows[row].offset[c];
                }
            }
        }
    }
    grading_target = 0;
    bloom_threshold = -1.0f;
    fallback_layers = 0;
    reset_post_rows();
    draw_scene = scene;
    draw_frame ^= 1;
    cutout_count[draw_frame] = 0;
    hunter_draw_count[draw_frame] = 0;
    flat_shadow_slot = 0;
    game_present(queue, window, texture_index);
}

void forge_onLoad(ForgeInfo *info)
{
    static const char name[] = "Character Render Fix";
    info->major = 2;
    info->minor = 0;
    info->patch = 0;
    for (unsigned i = 0; i < sizeof(name); i++)
        info->name[i] = name[i];
}

// Switch NVN entry slots in the GU 1.4.0 main module. Recomp supplies
// their HLE implementations. Check every slot before installing any hook.
#define NVN_SLOTS(X) \
    X(0x191F870, game_register_texture, register_texture) \
    X(0x191F874, game_register_image, register_image) \
    X(0x191F7C8, game_present, present) \
    X(0x191FC48, game_begin, begin) \
    X(0x191FC58, game_blend, blend_state) \
    X(0x191FC5C, game_channels, channel_state) \
    X(0x191FC60, game_color, color_state) \
    X(0x191FC68, game_polygon, polygon_state) \
    X(0x191FC6C, game_depth, depth_state) \
    X(0x191FC70, game_attrib, attrib) \
    X(0x191FC74, game_stream, stream) \
    X(0x191FC78, game_bind_program, bind_program) \
    X(0x191FC7C, game_vertex, vertex_buffer) \
    X(0x191FC80, game_vertices, vertex_buffers) \
    X(0x191FC84, game_uniform, bind_uniform) \
    X(0x191FC9C, game_texture, bind_texture) \
    X(0x191FCD0, game_arrays, arrays) \
    X(0x191FCD4, game_elements, elements) \
    X(0x191FCD8, game_elements_base, elements_base) \
    X(0x191FD0C, game_viewport, viewport) \
    X(0x191FDB4, game_targets, render_targets)

void forge_onInit(void)
{
    main_text = forge_mem_getMainTextAddr();
    uint32_t *loader = (uint32_t *)(main_text + 0xB4570C);
    if (loader[0] != 0xE92D4FF0 || loader[1] != 0xE24DD024 ||
        loader[2] != 0xE24DDB02 || loader[3] != 0xE1A05001)
        return;
#define VALIDATE(offset, original, replacement) \
    if (*(uintptr_t *)(main_text + offset) < 0x03000000 || *(uintptr_t *)(main_text + offset) >= 0x03200000) { \
        forge_log_trace("[Character Render Fix] Incompatible NVN table or another graphics hook"); \
        return; \
    }
    NVN_SLOTS(VALIDATE)
#undef VALIDATE
    game_init_program = *(InitProgram *)(main_text + 0x191F810);
    game_set_shaders = *(SetShaders *)(main_text + 0x191F81C);
    if ((uintptr_t)game_init_program >= 0x03000000 && (uintptr_t)game_init_program < 0x03200000 &&
        (uintptr_t)game_set_shaders >= 0x03000000 && (uintptr_t)game_set_shaders < 0x03200000)
        prepare_exposure_programs();
    forge_hook_create(loader, load_material, &game_load_material);
    if (!game_load_material)
        return;
#define INSTALL(offset, original, replacement) \
    original = (__typeof__(original))*(uintptr_t *)(main_text + offset); \
    *(uintptr_t *)(main_text + offset) = (uintptr_t)(replacement);
    NVN_SLOTS(INSTALL)
#undef INSTALL
    forge_log_trace("[Character Render Fix] Material and scene hooks installed (v2)");
}


