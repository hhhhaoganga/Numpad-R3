#include "keymap.h"
#include <string.h>
#ifndef HOST_TEST
#include "main.h"
#endif

/* Sectors 1/2 are reserved in the linker script. Sector 0 holds the vectors,
 * 3..6 contain code/assets, and sector 7 is owned by touch calibration.
 * Append one 32-byte record per explicit save. Commit word is written last.
 * When full, erase only the OTHER bank, never the last committed copy. */
enum { SLOTS = 512, RECORD_MAGIC = 0x334d3352u, NO_BANK = 2 };

typedef struct {
    uint32_t revision;
    uint8_t keys[KEY_COUNT], reserved[3];
    uint32_t check, commit;
} Record;

_Static_assert(sizeof(Record) == 32, "keymap journal layout");
const uint8_t Map_Default[KEY_COUNT] = R3_DEFAULT_KEYS;
static const uint8_t position[KEY_COUNT] = R3_LED_TO_POSITION;
static uint8_t active[KEY_COUNT];
static uint32_t revision;
// 旧记录的保留位为零，保存“禁用”而非“启用”可让旧配置默认全开。
static uint32_t disabled_modules;
static unsigned bank = NO_BANK, next;

uint8_t Map_Code(unsigned physical) {
    return active[position[physical]];
}

bool Map_Valid(unsigned u) {
    return R3_ValidUsage(u);
}

static bool allowed(const uint8_t *map) {
    for (int i = 0; i < KEY_COUNT; i++)
        if (!Map_Valid(map[i]))
            return false;
    return true;
}

static uint32_t checksum(const Record *r) {
    const uint8_t *p = (const uint8_t *)r;
    uint32_t c = 0xffffffffu;
    for (unsigned i = 0; i < 24; i++) {
        c ^= p[i];
        for (int j = 0; j < 8; j++)
            c = (c >> 1) ^ ((c & 1u) ? 0xedb88320u : 0u);
    }
    return ~c;
}
#ifdef HOST_TEST
static uint32_t sim[2][SLOTS][8];
static int fail = -1;
static unsigned writes, erases;

void Map_TestReset(void) {
    memset(sim, 255, sizeof sim);
    fail = -1;
    writes = erases = 0;
}

void Map_TestFail(int n) {
    fail = n;
}

void Map_TestCorrupt(void) {
    sim[bank][next - 1][1] ^= 1;
}

unsigned Map_TestWrites(void) {
    return writes;
}

unsigned Map_TestErases(void) {
    return erases;
}

static const volatile uint32_t *slot(unsigned b, unsigned n) {
    return sim[b][n];
}
#else
extern const uint8_t __map_bank_a[], __map_bank_b[];

static const volatile uint32_t *slot(unsigned b, unsigned n) {
    uintptr_t addr = (uintptr_t)(b ? __map_bank_b : __map_bank_a);
    return (const volatile uint32_t *)(addr + n * sizeof(Record));
}
#endif
static bool blank(unsigned b, unsigned n) {
    const volatile uint32_t *p = slot(b, n);
    for (int j = 0; j < 8; j++)
        if (p[j] != UINT32_MAX)
            return false;
    return true;
}

static bool load(unsigned b, unsigned n, Record *r) {
    const volatile uint32_t *p = slot(b, n);
    if (p[7] != RECORD_MAGIC)
        return false;
    uint32_t words[8];
    for (int i = 0; i < 8; i++)
        words[i] = p[i];
    memcpy(r, words, sizeof *r);
    return r->revision && r->check == checksum(r) && allowed(r->keys);
}

void Map_Init(void) {
    bank = NO_BANK;
    disabled_modules = 0;
    revision = next = 0;
    memcpy(active, Map_Default, KEY_COUNT);
    for (unsigned b = 0; b < 2; b++)
        for (unsigned n = 0; n < SLOTS; n++) {
            Record r;
            if (!load(b, n, &r))
                continue;
            if (bank == NO_BANK || (int32_t)(r.revision - revision) > 0) {
                bank = b;
                next = n + 1;
                revision = r.revision;
                disabled_modules =
                    r.reserved[0] | ((uint32_t)r.reserved[1] << 8) | ((uint32_t)r.reserved[2] << 16);
                memcpy(active, r.keys, KEY_COUNT);
            }
        }
}

/* 日志记录仍为 32 B。旧版保留字节全零 = 所有功能启用；掩码也受 CRC 保护。 */
static bool store(const uint8_t *map, uint32_t disabled) {
    if (disabled == disabled_modules && !memcmp(active, map, KEY_COUNT))
        return true;
    unsigned b = bank == NO_BANK ? 0 : bank, n = next;
    while (n < SLOTS && !blank(b, n))
        n++; /* torn writes are never reused */
    bool recycle = n == SLOTS;
    if (recycle) {
        b ^= 1;
        n = 0;
    }
    Record r = {.revision = revision == UINT32_MAX ? 1 : revision + 1, .commit = RECORD_MAGIC};
    for (unsigned i = 0; i < 3; i++)
        r.reserved[i] = (uint8_t)(disabled >> (8 * i));
    memcpy(r.keys, map, KEY_COUNT);
    r.check = checksum(&r);
    uint32_t words[8];
    memcpy(words, &r, sizeof r);
    bool ok = true;
#ifdef HOST_TEST
    if (recycle) {
        memset(sim[b], 255, sizeof sim[b]);
        erases++;
    }
    for (int i = 0; i < 8; i++) {
        if (fail == i) {
            ok = false;
            break;
        }
        sim[b][n][i] &= words[i];
        writes++;
    }
#else
    if ((uintptr_t)__map_bank_a != 0x08004000u || (uintptr_t)__map_bank_b != 0x08008000u ||
        HAL_FLASH_Unlock() != HAL_OK)
        return false;
    if (recycle) {
        FLASH_EraseInitTypeDef e = {.TypeErase = FLASH_TYPEERASE_SECTORS,
                                    .Sector = b ? FLASH_SECTOR_2 : FLASH_SECTOR_1,
                                    .NbSectors = 1,
                                    .VoltageRange = FLASH_VOLTAGE_RANGE_3};
        uint32_t err = 0;
        ok = HAL_FLASHEx_Erase(&e, &err) == HAL_OK;
    }
    for (int i = 0; ok && i < 8; i++)
        ok = HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, (uint32_t)(uintptr_t)(slot(b, n) + i), words[i]) ==
             HAL_OK;
    HAL_FLASH_Lock();
    if (FLASH->ACR & FLASH_ACR_DCEN) {
        __HAL_FLASH_DATA_CACHE_DISABLE();
        __HAL_FLASH_DATA_CACHE_RESET();
        __HAL_FLASH_DATA_CACHE_ENABLE();
    }
#endif
    Record actual;
    if (!ok || !load(b, n, &actual) || memcmp(&actual, &r, sizeof r))
        return false;
    bank = b;
    next = n + 1;
    revision = r.revision;
    disabled_modules = r.reserved[0] | ((uint32_t)r.reserved[1] << 8) | ((uint32_t)r.reserved[2] << 16);
    memcpy(active, r.keys, KEY_COUNT);
    return true;
}

static void pack_ui(uint8_t *out, uint32_t physical) {
    uint32_t v = 0;
    for (unsigned i = 0; i < KEY_COUNT; i++)
        if (physical & (1u << i))
            v |= 1u << position[i];
    for (unsigned j = 0; j < 3; j++)
        out[j] = v >> (8 * j);
}

uint8_t Map_Command(const uint8_t in[26], uint8_t out[25]) {
    if (memcmp(in, R3_TAG_MAP, 6) || in[6] > MAP_POLL)
        return MAP_INVALID;
    uint8_t result = 0;
    if (in[6] == MAP_WRITE) {
        if (!allowed(in + 7))
            result = MAP_INVALID;
        else if ((uint16_t)revision != (in[24] + 256u * in[25]))
            result = MAP_STALE;
        else if (!Keys_Idle())
            result = MAP_BUSY;
        else if (!store(in + 7, disabled_modules))
            result = MAP_IO;
    }
    memcpy(out, active, KEY_COUNT);
    out[17] = revision;
    out[18] = revision >> 8;
    uint32_t held, pressed;
    uint8_t peak = Keys_Physical(&held, &pressed, in[6] == MAP_POLL);
    pack_ui(out + 19, held);
    pack_ui(out + 22, pressed);
    out[24] |= (uint8_t)(peak << 1); /* low bit is switch 17; bits 1..5 are chord peak */
    return result;
}

uint32_t Map_DisabledModules(void) {
    return disabled_modules;
}

uint16_t Map_Revision(void) {
    return (uint16_t)revision;
}

uint8_t Map_SaveModules(uint32_t disabled, uint16_t expected) {
    if (disabled > 0xffffffu)
        return MAP_INVALID;
    if (Map_Revision() != expected)
        return MAP_STALE;
    if (!Keys_Idle())
        return MAP_BUSY;
    return store(active, disabled) ? 0 : MAP_IO;
}
