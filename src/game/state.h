/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * The persistent game state: everything ALIFE.EXE writes into an ALSV saved
 * game (.ALF saved game or .ASC scenario; docs/formats/alsv.md).
 *
 * In the original these are scattered globals (the address of each is noted
 * per field) and packed records; here they are grouped by the save block they
 * come from, with plain portable types. Field names follow what is known;
 * `unk_XXXX` keeps the original address (for globals) or the record offset
 * (inside records) so the field can be traced back.
 *
 * The original's wide counters (money, EMBOs, realm SOUL pools) are pairs
 * of 32-bit globals {int hi; u32 lo} handled by its own bignum routines;
 * they are kept as a Bignum (below; arithmetic in game/util.h).
 *
 * Loading and saving: src/game/savegame.c. The live game state is one
 * global GameState, see game/world.h ("State model").
 */
#ifndef GAME_STATE_H
#define GAME_STATE_H

#include <stddef.h>
#include <stdint.h>

#define GS_MAP_W 100
#define GS_MAP_H 100
#define GS_MAP_CELLS (GS_MAP_W * GS_MAP_H)

/* Plane numbers, as map_view_select_plane (0x42b102) uses them. */
enum { GS_PLANE_HELL = 1, GS_PLANE_MIDDLE = 2, GS_PLANE_HEAVEN = 3 };

/* The original's wide number, two adjacent globals {int hi; u32 lo}
 * (bignum_add 0x42a950 and friends, game/util.h). It is sign and magnitude,
 * not two's complement: hi >= 0 is the value hi * 2^32 + lo, hi = -1 is
 * -lo (hi < -1 only appears for magnitudes >= 2^32, where the original's
 * arithmetic is unreliable anyway). */
typedef struct Bignum {
    int32_t hi;
    uint32_t lo;
} Bignum;

static inline int64_t bignum_value(Bignum b)
{
    if (b.hi >= 0)
        return (int64_t)((uint64_t)(uint32_t)b.hi << 32 | b.lo);
    return -(int64_t)((uint64_t)(uint32_t)(-(b.hi + 1)) << 32 | b.lo);
}

/* A map cell, as the original's byte pairs {x, y} store it. */
typedef struct {
    uint8_t x, y;
} CellXY;

/* ---- Header ------------------------------------------------------------- */

/* Save format versions ("ALSV" + 4 ASCII digits). ALIFE.EXE writes 7300 and
 * reads anything; the shipped scenarios are 7195. */
#define ALSV_VERSION_CURRENT 7300

typedef struct SaveHeader {
    int version;            /* 0x66aee4 save_version: the 4 digits as a number */
    uint8_t kind;           /* writer's 2nd argument (0x650050 at the call); 1 in the scenarios */
    uint32_t timestamp;     /* real-world time of saving, packed (see savegame_decode_timestamp) */
    uint32_t year;          /* 0x630268 game_year at saving (the body repeats it) */
    char title[256];        /* save slot description, NUL-terminated */
    uint16_t difficulty;    /* 0x5c5c14 game_difficulty: 1 easy, 2 medium, 3 hard (ver > 7219) */
    /* Thumbnail of the map window (8-bit palette indices), ver > 7025.
     * 104 x 78 for games; scenario slots >= 200 write 1 x 1. */
    uint32_t thumb_w, thumb_h;
    uint8_t *thumb;         /* thumb_w * thumb_h bytes, row-major; owned */
} SaveHeader;

/* ---- Map planes --------------------------------------------------------- */

/* One cell of the simulation grid (18-byte packed record, 0x5fa670 Hell /
 * 0x5c6680 Heaven, `cells[y * 100 + x]`). Byte 0 is the zone/building kind;
 * the meaning of the rest depends on the tile set of the cell (map cell
 * bits 27-31) and is kept as raw little-endian bytes. Which bytes are saved
 * per set: savegame.c (sim_cell_fields). Helpers: sim_cell_u32 etc. */
typedef struct SimCell {
    uint8_t b[18];
} SimCell;

static inline uint32_t sim_cell_u32(const SimCell *c, int off)
{
    return (uint32_t)c->b[off] | (uint32_t)c->b[off + 1] << 8 | (uint32_t)c->b[off + 2] << 16 |
           (uint32_t)c->b[off + 3] << 24;
}
static inline uint16_t sim_cell_u16(const SimCell *c, int off)
{
    return (uint16_t)(c->b[off] | c->b[off + 1] << 8);
}
static inline void sim_cell_set_u32(SimCell *c, int off, uint32_t v)
{
    c->b[off] = (uint8_t)v, c->b[off + 1] = (uint8_t)(v >> 8);
    c->b[off + 2] = (uint8_t)(v >> 16), c->b[off + 3] = (uint8_t)(v >> 24);
}
static inline void sim_cell_set_u16(SimCell *c, int off, uint16_t v)
{
    c->b[off] = (uint8_t)v, c->b[off + 1] = (uint8_t)(v >> 8);
}

/* Per-realm statistics record, 0x812b bytes packed in the original
 * (Hell 0x630520, Heaven 0x5b2f70; the current one is *0x630428, see
 * realm_cur() in game/world.h). Offsets are the record offsets. */
typedef struct PlaneStatHist {
    uint32_t unk_00, unk_04;
    uint32_t v[32];       /* +0x08 */
    uint8_t unk_88;
} PlaneStatHist;          /* 0x89 bytes */

typedef struct PlaneStatRow {
    uint32_t unk_00;
    uint32_t v[16];       /* +0x04 */
} PlaneStatRow;           /* 0x44 bytes */

typedef struct PlaneStats {
    /* [zone kind 0..6][16] (index kind * 16 + j, 0x445416 walks it as
     * kind * 0x890 + j * 0x89): SOUL counts, v[] by age bucket.
     * hist_a this year, hist_b the previous one. */
    PlaneStatHist hist_a[112];   /* +0x0000 */
    PlaneStatHist hist_b[112];   /* +0x3bf0 */
    uint32_t unk_77e0[16];
    uint32_t unk_7820[16];
    /* +0x7860: the realm's ports/gates (tile set 13 origin cells), {x, y},
     * n_ports used; walked by 0x46114f, 0x446829, 0x447e8f. */
    uint8_t ports[50][2];
    uint8_t unk_78c4[128][2];
    uint8_t unk_79c4[20][2];     /* ver > 7109 */
    uint32_t unk_79ec[7];
    PlaneStatRow unk_7a08[16];
    uint8_t unk_7e48[16][2];
    uint32_t unk_7e68[16];
    uint32_t unk_7ea8;
    uint32_t unk_7eac[16];
    uint32_t unk_7eec;
    uint32_t unk_7ef0[16];
    uint32_t unk_7f30, unk_7f34, unk_7f38;
    uint32_t unk_7f3c[7], unk_7f58[7], unk_7f74[7], unk_7f90[7];
    uint32_t unk_7fac[8];
    uint32_t unk_7fcc[8];        /* ver > 7179 */
    uint32_t population;         /* +0x7fec: SOULs in the realm (status bar, 0x447243) */
    uint32_t unk_7ff0[21];       /* +0x7ff0..+0x8040 */
    uint8_t n_ports;             /* +0x8044: entries used in ports[] (= set-13 cells) */
    uint8_t unk_8045, unk_8046;
    uint32_t unk_8047, unk_804b;
    uint32_t unk_804f[5];
    uint32_t unk_8063[5];        /* ver > 7179 */
    uint32_t unk_8077[5];
    uint32_t unk_808b[5];
    uint32_t unk_809f[16];
    uint16_t n_zones;            /* +0x80df: zone cells (tile sets 14/15, origin cells) */
    uint16_t unk_80e1;
    uint32_t unk_80e3, unk_80e7, unk_80eb;
    uint8_t unk_80ef;            /* clamped to <= 100 on load (else 0) */
    uint32_t unk_80f0, unk_80f4;
    uint8_t unk_80f8, unk_80f9, unk_80fa, unk_80fb, unk_80fc;
    /* +0x80fd: a SOUL pool (bignum) that the status bar adds to both
     * realms' population for its "SOULs:" total; set-5 cells drain into it
     * (0x4606cf bignum_sub). */
    Bignum souls;
    uint16_t unk_8105, unk_8107, unk_8109; /* ver > 6999 */
    uint32_t unk_810b, unk_810f, unk_8113, unk_8117; /* ver > 7010 */
    uint32_t unk_811b;           /* ver > 7024 */
    uint32_t unk_811f;           /* ver > 7139 */
    uint32_t unk_8123;           /* ver > 7165 */
    uint32_t unk_8127;           /* ver > 7174 */
} PlaneStats;

typedef struct MapPlaneState {
    /* Map cells (u32, CELL_* bits in gfx/tile_draw.h), row-major
     * `[y * 100 + x]`: 0x593270 Hell, 0x5bb270 middle, 0x6265b0 Heaven.
     * Bit 7 (CELL_HILITE) is cleared on load, bit 4 (CELL_ALT) on save. */
    uint32_t cells[GS_MAP_CELLS];
    /* Object map (u8): 0x5f4cf0 Hell, 0x5f25c0 middle, 0x5f7ee0 Heaven. */
    uint8_t objmap[GS_MAP_CELLS];
    /* Hell and Heaven only: */
    SimCell sim[GS_MAP_CELLS];
    PlaneStats stats;
} MapPlaneState;

/* ---- Fixed tables after the planes --------------------------------------- */

/* 0x57e1c0 planet_sectors: the Planet, 64 x 32 sectors of 0x2a bytes
 * ([x * 0x540 + y * 0x2a]); simulated by game/planet.c (docs there). */
typedef struct PlanetSector {
    uint32_t pop;               /* +0x00: EMBOs living here */
    uint8_t death_rate;         /* +0x04: from the tech table (0x498dd5) */
    uint8_t birth_rate;         /* +0x05 */
    uint8_t tech;               /* +0x06: tech level 0..14 (Fire .. Advanced Golf) */
    /* +0x07: tenets 0..255: AAAA (NAAA = 255 - AAAA); the fates HAHA, HOHO,
     * OPRA, OCRA (sum ~255); ALF/RALF and SUMA/SUSA pairs (sum 255). */
    uint8_t tenet[9];
    uint8_t soul_frac[16];      /* +0x10: share of deaths per SOUL belief type (0x4aaca0) */
    int8_t sin[7];              /* +0x20: sin (< 0) / virtue (> 0) level per pair */
    uint8_t terrain;            /* +0x27: 0 land, 1 water, 2 arctic */
    uint8_t height;             /* +0x28: land elevation (mountains >= 3) */
    uint8_t flags;              /* +0x29: 1 flooded, bit 7 lowered by the flood */
} PlanetSector;

/* 0x64e5f0: map objects, the sprites moving over the map (docs/map.md;
 * game/mapobj.c moves them, gfx/map_view.c and gfx/map_objects.c draw them),
 * covering size x size cells whose objmap byte holds the slot << 2. */
typedef struct MapObject {
    uint8_t plane;              /* +0x00: 0 = free */
    int8_t x, y;                /* +0x01, +0x02: origin cell */
    int8_t dx, dy;              /* +0x03, +0x04: step */
    int8_t size;                /* +0x05: footprint (negative while hidden) */
    uint8_t set;                /* +0x06: tile set slot */
    uint8_t frame;              /* +0x07: entry - 1 */
    uint8_t first_frame;        /* +0x08 */
    uint8_t delay, delay_reset; /* +0x09, +0x0a: frame delay */
    uint32_t set_mask;          /* +0x0b */
    uint8_t fade;               /* +0x0f: 0..10, cross-fade with the building underneath */
    uint8_t unk_10, unk_11;
    uint8_t priority;           /* +0x12 */
    uint32_t flags;             /* +0x13 */
} MapObject;

#define GS_MAP_OBJECTS 63 /* slot 0 unused */

/* 0x64e500: the animated map cells (mapobj_place 0x4edf31 adds one,
 * mapobj_animate_cells 0x4ee088 steps them): the cell's tile entry runs
 * from first_entry through first_entry + entries - 1. */
#define GS_ANIM_CELLS 25
typedef struct AnimCell {
    uint8_t plane;              /* +0x0: 0 = free */
    int8_t x, y;                /* +0x1, +0x2: the cell */
    int8_t redraw_size;         /* +0x3: area redrawn around it */
    uint8_t first_entry;        /* +0x4: tile entry index of the first frame */
    uint8_t entries;            /* +0x5: frames */
    uint8_t delay, countdown;   /* +0x6, +0x7: steps per frame, steps left */
    /* +0x8: ANIM_* (1 once, 4 back and forth, 8 going back, 0x40 also
     * while stopped, 0x80 clear CELL_TINT at the end) */
    uint8_t flags;
} AnimCell;
enum {
    ANIM_ONCE = 0x01,
    ANIM_KEEP_COUNTDOWN = 0x02, /* mapobj_place: leave the countdown */
    ANIM_PINGPONG = 0x04,
    ANIM_BACK = 0x08,
    ANIM_ALWAYS = 0x40,
    ANIM_CLEAR_TINT = 0x80
};

/* A map direction: walk_dirs (0x5f25b0, SOUL road walks) and karma_dirs
 * (0x630410, Karma trains) are four of them, shuffled each year; n is the
 * direction's index in the initial order (never read). */
typedef struct MapDir {
    int8_t dx, dy;              /* +0x0, +0x1 */
    uint8_t n;                  /* +0x2 */
} MapDir;

/* A building the Handbasket (0x5bb0b0) or the Nose (0x593200) carries off
 * to the other realm (game/badthings.h). */
typedef struct Loot {
    uint8_t set;                /* +0x0: tile set, 0 = none; saved ver > 7149 */
    int8_t entry;               /* +0x1: tile entry index */
    int8_t size;                /* +0x2: footprint */
} Loot;

/* 0x5f4cd0: the bankruptcy's walkers (badthings_bankruptcy 0x444d23;
 * only walker 0 moves, badthings_doom_step 0x4442dd). */
typedef struct DoomWalker {
    uint8_t plane;              /* +0x0: 0 = no bankruptcy in progress */
    int8_t x, y;                /* +0x1, +0x2 */
    int8_t dx, dy;              /* +0x3, +0x4 */
    uint8_t steps;              /* +0x5: steps left in this direction */
} DoomWalker;

/* 0x593260: the sins' weights in the afterlife choice of dying EMBOs
 * (realm_souls_from_planet 0x445785; the status bar's bars, 0x446dc5). */
typedef struct SinWeight {
    uint8_t sin;                /* +0x0: its index (never read) */
    uint8_t weight;             /* +0x1: 0x0f..0xff, rolled by game_reset_world */
} SinWeight;

/* 0x59cf10 soul_groups: 0x2000 SOUL groups of 11 bytes. Road cells refer
 * to one by index (sim cell u32 at +1, high 16 bits: soul_group_get/set
 * 0x458490 / 0x45852f in game/world.h); a group with count 0 is free. */
#define GS_SOUL_GROUPS 0x2000
typedef struct SoulGroup {
    uint32_t count;             /* +0x0: SOULs in the group; 0 = free */
    uint16_t mask;              /* +0x4: categories held (bits 0-15, game/souls.h) */
    int32_t next;               /* +0x6: chained group (<= 0 ends the chain) */
    uint8_t age;                /* +0xa: years on the roads, capped at 0xfe */
} SoulGroup;

/* 0x5c4eb0: the History Graph's time series (ui/graphview.c), 30 records
 * of 0x72 bytes (18 before version 7130): series k * 3 + scale, scale 0
 * the last 25 years, 1 one point per 20 years, 2 one per 400 years
 * (graph_history_update 0x4154ab). */
typedef struct HistorySeries {
    int32_t v[25];              /* +0x00: samples, oldest first, >> shift */
    int32_t min, max;           /* +0x64, +0x68: range of v[0..count-1] */
    int8_t count;               /* +0x6c: samples used (<= 25) */
    uint8_t unk_6d;
    uint32_t shift;             /* +0x6e: samples are value >> shift; ver > 7124 */
} HistorySeries;

/* 0x6399d0 and 0x639480: two summary records read by the graph views
 * (0x4113ca budget graph, 0x415d87, 0x412362). All fields ver > 7160. */
typedef struct GraphSummary {
    uint32_t unk_000[16];
    uint8_t unk_040[20][2];
    uint32_t unk_068[7], unk_084[7], unk_0a0[7], unk_0bc[7];
    uint32_t unk_0d8[8];
    uint32_t unk_0f8[8];        /* ver > 7179 */
    uint32_t unk_118[18];       /* +0x118..+0x15c */
    uint32_t unk_160[5];
    uint32_t unk_174[5];        /* ver > 7179 */
    uint32_t unk_188[5];
    uint8_t unk_19c;
    uint32_t unk_19d, unk_1a1, unk_1a5, unk_1a9;
    uint32_t unk_1ad;           /* ver > 7174 */
} GraphSummary;

/* The planet (Earth) view module (block written by 0x495300). */
/* Divine influence still spreading, one list per Planetview mode (game/planet.c). */
typedef struct PlanetRecA { uint32_t x, y; int16_t v[7]; } PlanetRecA; /* 0x4f4030 / 0x5068b8: artist, per sin */
typedef struct PlanetRecB { uint32_t x, y; int16_t v[9]; } PlanetRecB; /* 0x518d50 / 0x506438: famous person, per tenet */
typedef struct PlanetRecC { uint32_t x, y; uint8_t left, initial; } PlanetRecC; /* 0x4f4238 / 0x518cf0 / 0x4f3fe8: scientist */

/* A sector's migration this year (planet_sector_step / planet_tech_step). */
typedef struct PlanetMigration {
    int32_t people;             /* +0x0: EMBOs moved in (< 0: out) */
    int32_t tech;               /* +0x4: tech levels brought in by migrants */
} PlanetMigration;

typedef struct PlanetState {
    uint32_t map_size;          /* 0x66c7e8 */
    uint8_t *map;               /* 0x66c7e4: map_size bytes, bit-packed terrain/inhabitants; owned */
    uint8_t disaster;           /* 0x66c8dc: last disaster (0..9, 100 flood), 0xff none, 0 after the flood */
    uint32_t disaster_year;     /* 0x66c8e0 */
    int16_t belief_drift;       /* 0x66c8cc: RALF drift applied last year, ver > 7011 */
    uint8_t n_a, n_b, n_c;      /* 0x66c8d0, 0x66c8d4, 0x66c8d8 */
    PlanetRecA rec_a[256];      /* used up to 64 */
    PlanetRecB rec_b[256];
    PlanetRecC rec_c[256];
    uint8_t sector_row, tech_row; /* 0x66c8c0, 0x66c8c4: incremental pass cursors, ver > 7194 */
    PlanetMigration migration[64][32]; /* 0x506c40: [x][y], ver > 7194; saved y-major */
    int32_t sin_acc[64][32][7];   /* 0x50acf0: [x][y] sin influence pending */
    int32_t tenet_acc[64][32][9]; /* 0x4f4438: [x][y] tenet influence pending */
    uint32_t tech_year;         /* 0x66c8e4: year of the last tech advance, ver > 7100 */
    uint8_t tech_best;          /* 0x66c8e8: highest tech reached (announced), ver > 7204 */
    uint32_t coastal_pop;       /* 0x66c8c8: EMBOs in coastal sectors, ver > 7166 */
    int8_t sin_avg[7];          /* 0x4f4028: planet average per sin, ver > 7219 */
    int32_t sin_sum[7];         /* 0x4f3f90: population-weighted sums for it, ver > 7219 */
    uint32_t pop_k;             /* 0x66c89c: the weight (EMBOs / 1000), ver > 7219 */
} PlanetState;

/* 0x4f33f8: the SOULs followed in the Soulview (game/soultrack.h), 10
 * records of 0x26 bytes (block written by 0x478d50). */
typedef struct SoulTracker {
    uint8_t state;              /* +0x00: TRACK_* */
    uint8_t tracking;           /* +0x01: walker shown on the map (the Soulview's Track button) */
    uint8_t cell_x, cell_y;     /* +0x02, +0x03: the cell clicked */
    uint8_t origin_x, origin_y; /* +0x04, +0x05: its building's origin */
    uint8_t walker_x, walker_y; /* +0x06, +0x07: walker position */
    uint32_t seed;              /* +0x08: name, face, life story */
    /* +0x0c: temporary resident, else permanent (the Soulview's labels say
     * the opposite, as in the original) */
    uint32_t temporary;
    uint8_t plane;              /* +0x10 */
    uint8_t zone_kind;          /* +0x11 */
    uint8_t belief;             /* +0x12: planet belief 0..15 */
    uint32_t time_left;         /* +0x13: in the building (years x the building's steps) */
    uint32_t group;             /* +0x17: SOUL group while walking */
    int8_t category;            /* +0x1b: SOUL category (game/souls.h), -1 reincarnate */
    uint32_t changed_year;      /* +0x1c: year of the last change */
    uint16_t road_cells;        /* +0x20: road cells walked */
    uint8_t set, index;         /* +0x22, +0x23: tile set / entry index of the building */
    uint8_t age_bucket;         /* +0x25 (+0x24, the map object under the walker, is not saved) */
} SoulTracker;

typedef struct SoulTrackers {
    uint8_t selected;           /* 0x664810: the record the Soulview shows */
    uint8_t n_used;             /* 0x664808: records in use */
    uint8_t n_walking;          /* 0x66480c: records walking */
    SoulTracker rec[10];
} SoulTrackers;

/* ---- The whole state ------------------------------------------------------ */

typedef struct GameState {
    SaveHeader hdr;
    MapPlaneState plane[4];         /* [1] Hell, [2] middle, [3] Heaven; [0] unused */

    PlanetSector sectors[64][32];   /* 0x57e1c0 planet_sectors, [x][y] */
    AnimCell anim_cells[GS_ANIM_CELLS]; /* 0x64e500 */
    MapObject objects[GS_MAP_OBJECTS];  /* 0x64e5f0 */
    SoulGroup soul_groups[GS_SOUL_GROUPS]; /* 0x59cf10 */
    uint32_t unk_5b2f10[16];

    /* Seven entries each (one per sin / virtue), saved interleaved. */
    uint8_t rank_kind[7];           /* 0x593240: zone kind (sin / virtue) at each rank (souls_rank_kind) */
    uint8_t kind_rank[7];           /* 0x57e060: rank of each zone kind (the inverse of rank_kind) */
    SinWeight sin_weights[7];       /* 0x593260 */
    uint32_t unk_5fa600[7];
    /* 0x6303d0: per SOUL category 0..13, SOULs of belief stat 5 arriving
     * from the planet (realm_souls_from_planet); souls_reincarnate's
     * weights */
    uint32_t reincarnation_mix[14];
    uint32_t unk_5bb210[7], unk_5bb22c[7], unk_5bb248[7];

    /* Four entries each, interleaved. */
    MapDir walk_dirs[4];            /* 0x5f25b0: SOUL road walk directions, shuffled by souls_dirs_shuffle */
    MapDir karma_dirs[4];           /* 0x630410: Karma flood/route directions, shuffled by karma_clear */
    uint32_t unk_5fa660[4];

    HistorySeries history[30];      /* 0x5c4eb0: the History Graph's series (ui/graphview.c) */

    uint32_t unk_62659c;
    uint32_t unk_5b2f54;
    uint8_t unk_5b2f58, unk_630426, unk_5fa61d, unk_57e067;
    uint32_t unk_6265a0, unk_57e020;
    uint32_t souls_temp;                /* 0x57e1b4: temporary SOULs in both realms (realm.h) */
    uint32_t souls_perm;                /* 0x5bb114: permanent SOULs in both realms */
    uint32_t unk_5f7464;
    uint32_t planet_cursor;             /* 0x630434: sector scan of phases 20/30 */
    uint8_t unk_593254, unk_5b2f60;
    /* 0x6303c0/c4: EMBOs counted during the planet pass (bignum_add in
     * 0x49704f, 0x4aa138); copied to `embos` and cleared at year start
     * (sim_update phase 0). hi ver > 7299. */
    Bignum embos_next;
    Bignum embos;                       /* 0x630490, 0x630494: EMBOs (Earth population); hi ver > 7299 */
    uint32_t soul_rate;                 /* 0x630430: 8.8 fixed point, shown as "%d.%02d" under the SOULs */
    Bignum pennies;                     /* 0x630438 (hi), 0x63043c (lo): money; hi ver > 7014 */
    uint32_t year;                      /* 0x630268 game_year */
    int8_t view_dir_x, view_dir_y;      /* 0x5fa5f8, 0x5bb118: map rotation, copied to MapView +0x39/+0x3a */
    uint32_t unk_63042c;
    uint32_t special_sites;             /* 0x638668: special structures built, bit per index (g_build.special_pos) */
    uint32_t unk_626594, unk_57e1ac, unk_5bb10c;
    /* 0x63041c, 0x630424: the set-9 building with the most room the SOUL
     * walk saw (-1: none; souls.c take_portal) */
    int8_t portal_x, portal_y;
    uint8_t boat_count;                 /* 0x63050e: boats sailing (karma_year) */
    uint8_t sim_phase;                  /* 0x5bb104: sim_update scheduler phase (0, 10, 15, 20, 30, 40..100) */
    uint32_t planet_deaths_last;        /* 0x630488: EMBO deaths (SOULs) last year */
    uint32_t planet_deaths;             /* 0x638694: EMBO deaths this year, ver > 7100 */
    uint8_t karma_pending;              /* 0x6301f4: trains dispatched and not yet arrived */
    uint8_t karma_stations;             /* 0x59ceb0: Karma stations built */
    uint32_t karma_busy;                /* 0x630508: bit n: a train runs on Karma network n */
    uint8_t bad_things_active;          /* 0x5b2f61: Bad Things in progress, bit per kind (game/badthings.h) */
    uint32_t bad_things_enabled;        /* 0x5f746c: random Bad Things the milestones enabled, bit per kind */
    uint32_t quiet_years;               /* 0x5b2f5c: years without Bad Thing activity */
    uint8_t object_count;               /* 0x6301f2: map objects alive (trains, boats, parked ones) */
    Loot handbasket_loot[20];           /* 0x5bb0b0: Hell in a Handbasket's */
    Loot nose_loot[20];                 /* 0x593200: the Heaven Nose's */
    uint8_t handbasket_tx, handbasket_ty; /* 0x57e098, 0x57e09a: the Handbasket's target cell */
    uint8_t handbasket_n;               /* 0x5bb110: handbasket_loot entries used */
    uint8_t nose_tx, nose_ty;           /* 0x638653, 0x638654: the Nose's target cell */
    uint8_t nose_n;                     /* 0x63050c: nose_loot entries used */
    uint8_t disco_dancers;              /* 0x630484: Disco Inferno dancers on the map */
    uint8_t unk_638664, unk_5f25a8, unk_5931f0, unk_5f7ed0;
    uint8_t unk_5f7400[8];
    uint32_t unk_638670[8];
    DoomWalker doom_walkers[4];         /* 0x5f4cd0: the bankruptcy's walkers */
    /* 0x593247: years in the red (the bankruptcy comes after 51); also
     * rank 7 of rank_kind (souls_rank_kind), ver > 6999 */
    int8_t red_years;
    uint16_t karma_load[16];            /* 0x5bb1e0: cells the train on network n has run so far, ver > 7009 */
    uint16_t karma_history[16];         /* 0x5931d0: recent train trips (karma.c), ver > 7009 */
    uint16_t karma_history_avg;         /* 0x5c6678: the average of karma_history (planet belief drift), ver > 7009 */
    int8_t giant_cheat;                 /* 0x630425: build tool cheat steps, -1 once the giant came; ver > 7009 */
    uint32_t lost_souls_next;           /* 0x626598: lost SOULs counted this year (-> lost_souls), ver > 7099 */
    uint32_t lost_souls;                /* 0x5c5c10, ver > 7169: status bar "Lost: %s" */
    uint8_t planet_aaaa;                /* 0x6301f3: planet average AAAA belief, ver > 7109 */
    uint32_t happiness_avg;             /* 0x638690: average zone happiness (sim_soul_rate), ver > 7129 */
    uint32_t unk_593250;                /* ver > 7129 */
    uint32_t score;                     /* 0x57e09c: the yearly score (economy_score), ver > 7139 */
    /* The Paradise Pair-o-Dice's game of craps (game/badthings.h), ver > 7159 */
    uint8_t dice_total;                 /* 0x5931c1: the throw */
    uint8_t dice_point;                 /* 0x63026c: the point, 0 none yet, 0xff over */
    int8_t dice_state;                  /* 0x59324c: dice down this throw, -1 done */
    uint8_t croupier_slot;              /* 0x63050d: the croupier's map object */
    uint32_t unk_5fa5f4, unk_5f7ed4;                         /* ver > 7159 */
    uint32_t unk_57e058, unk_630420, unk_5bb108;             /* ver > 7199 */
    /* Scenario texts (ver > 7029), entered when saving a scenario. */
    char scenario_title[80];            /* 0x57e170 */
    char scenario_description[256];     /* 0x6302c0 */
    char scenario_button[40];           /* 0x57e070 */
    char scenario_commands[80];         /* 0x5bb180 */
    int32_t scenario_pos;               /* 0x63048c: next command in scenario_commands, -1 done (ver > 7184) */
    uint32_t scenario_wait;             /* 0x57e160: years left of a 'W' command (ver > 7184) */
    uint32_t bad_things;                /* 0x593248: "Bad Things" (disasters) enabled, ver > 7249 */
    uint16_t unk_5b2f5a;                /* ver > 7279 */

    GraphSummary summary[2];            /* 0x6399d0, 0x639480 */
    PlanetState planet;
    SoulTrackers trackers;              /* the Soulview's followed SOULs (game/soultrack.h) */
} GameState;

static inline int64_t gs_pennies(const GameState *g)
{
    return bignum_value(g->pennies);
}
static inline int64_t gs_embos(const GameState *g)
{
    return bignum_value(g->embos);
}

#endif
