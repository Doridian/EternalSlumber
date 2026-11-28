/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * The persistent game state: everything ALIFE.EXE writes into an ALSV saved
 * game (.ALF saved game or .ASC scenario; docs/formats/alsv.md).
 *
 * In the original these are scattered globals (the address of each is noted
 * per field) and packed records; here they are grouped by the save block they
 * come from, with plain portable types (only the simulation cells keep the
 * original's packed layout, see SimCell). Field names follow what is known;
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

/* A map cell, as the original's byte pairs {x, y} store it (0xff, 0xff
 * marks a removed entry in some of the realm's structure lists). */
typedef struct CellXY {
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

/* One cell of the simulation grid (0x5fa670 Hell / 0x5c6680 Heaven,
 * `cells[y * 100 + x]`): an 18-byte packed record, a union keyed by the
 * tile set of the map cell (bits 27-31), one struct per set below. The
 * offsets are the record offsets. Which fields are saved per set:
 * savegame.c (sim_cell_fields, docs/formats/alsv.md).
 *
 * Byte 0 is common to every set: SIM_* flags of the realm's flood fills.
 * The parts of a building (set 0) keep the zone fields +0x01..+0x09 of
 * SimCellZone, so code that walks a zone building's footprint reads kind,
 * perm and temp of every cell through `zone`.
 *
 * The layout is the original's, packed (the emulator tests copy the grids
 * raw between the port and ALIFE.EXE): pointers to a per-set struct are
 * fine, pointers to its multi-byte fields are not (unaligned). */

/* byte 0 (flags), every set */
#define SIM_SUPPLIED 0x10  /* reached by a siphon network's supply (0x43094c sim_scan_mark) */
#define SIM_FILL_MARK 0x20 /* visited by the current flood fill (0x430d57, 0x431288) */

/* SimCellZone.kind_happiness / SimCellPart.kind_happiness */
#define SIM_ZONE_KIND(v) ((unsigned)(v) & 0x0fu) /* 0x43085d: zone kind 0..6, 7 = not decided (specials) */
#define SIM_HAPPINESS(v) ((unsigned)(v) >> 4)    /* 0x43077b: 0..15 */
/* SimCellZone.lock */
#define SIM_ZONE_LOCKED 0x80 /* 0x441aa4: the Microview's LOCKED (no growth or decay) */
/* SimCellTraining.accept */
#define SIM_TRAINING_INACTIVE 0x80 /* low 7 bits: the percent of applicants taken */
/* SimCellStation.rail (karma_station_mark) */
#define SIM_RAIL_LINKED 0x01  /* a rail flood touched it */
#define SIM_RAIL_PORTAL 0x10  /* reached from a Karma portal (set 18) */
#define SIM_RAIL_STATION 0x20 /* reached from a station already linked */
#define SIM_RAIL_ANY (SIM_RAIL_LINKED | SIM_RAIL_PORTAL | SIM_RAIL_STATION)
/* SimCellRoad.ornament */
#define SIM_ROAD_ORNAMENT 0x01 /* an ornament was placed (build tool 6) */

#pragma pack(push, 1)

/* set 0: a cell of a big building other than its origin */
typedef struct SimCellPart {
    uint8_t flags;
    uint8_t kind_happiness; /* +0x01: as SimCellZone (parts of zone buildings) */
    uint32_t perm;          /* +0x02: as SimCellZone */
    uint32_t temp;          /* +0x06: as SimCellZone */
    uint8_t origin_x;       /* +0x0a: the building's origin cell */
    uint8_t origin_y;       /* +0x0b */
} SimCellPart;

/* set 0, the part right above a port's origin (y - 1) */
typedef struct SimCellPortPart {
    uint8_t flags;
    uint8_t kind_happiness; /* +0x01 */
    /* +0x02: which cells of the port's footprint were water (bit k for
     * the k-th cell, x outer, y down from the origin); demolishing the port
     * puts the river back there (0x42c09b) */
    uint32_t water_mask;
} SimCellPortPart;

/* set 1: undeveloped land */
typedef struct SimCellLand {
    uint8_t flags;
    uint8_t unk_01;
} SimCellLand;

/* set 2: rivers (entries 0..3: burnt ground) */
typedef struct SimCellWater {
    uint8_t flags;
    /* +0x01: 0xf5..0xfe burning, one step down per 0x443c9e until 0xf4
     * (burnt out); 0 for new water. Other values in the saves are of
     * unknown meaning. */
    uint8_t fire;
    uint8_t unk_02;
} SimCellWater;

/* set 3: secret buildings */
typedef struct SimCellSecret {
    uint8_t flags;
    uint32_t unk_01;
    uint32_t unk_05;
    uint8_t unk_09;
} SimCellSecret;

/* set 4: special buildings */
typedef struct SimCellSpecial {
    uint8_t flags;
    uint8_t unk_01;
} SimCellSpecial;

/* set 5: Omnibolges (Hell) / Love Domes (Heaven). The SOULs taken go into
 * the realm's souls pool and one of three counters by their belief j
 * (0x45bac5). */
typedef struct SimCellOmnibolge {
    uint8_t flags;
    uint32_t kept;       /* +0x01: beliefs j & 7 < 5; never let out */
    uint32_t released;   /* +0x05: the rest; 1/20 let out per zone scan (0x4606cf) */
    uint32_t to_heaven;  /* +0x09: Hell only, j & 3 == 0; 1/20 per scan go on to Heaven */
    uint8_t accept;      /* +0x0d: percent of each passing category taken */
    uint16_t last_group; /* +0x0e: group that came by last (takes once per group) */
} SimCellOmnibolge;

/* set 6: guides (walkers on roads); set to fixed values when built */
typedef struct SimCellGuide {
    uint8_t flags;
    uint32_t unk_01; /* 0x1234567 */
    uint8_t unk_05;  /* 0xff */
    uint8_t unk_06[9]; /* 0xff */
    uint8_t unk_0f;
} SimCellGuide;

/* set 7: Topias (the workers' homes) */
typedef struct SimCellTopia {
    uint8_t flags;
    uint32_t workers; /* +0x01: Demons / Angels living here (share of the year's trained) */
    uint8_t unk_05;
} SimCellTopia;

/* set 8: training centres */
typedef struct SimCellTraining {
    uint8_t flags;
    uint32_t trainees;      /* +0x01: SOULs that joined this year */
    uint32_t trained_last;  /* +0x05: last year's trainees */
    uint32_t trained_total; /* +0x09 */
    uint8_t accept;         /* +0x0d: percent of applicants, | SIM_TRAINING_INACTIVE */
    uint8_t unk_0e;
} SimCellTraining;

/* set 9: ports */
typedef struct SimCellPort {
    uint8_t flags;
    uint32_t souls;      /* +0x01: SOULs that arrived this year */
    uint32_t souls_last; /* +0x05: last year's */
    uint16_t mark;       /* +0x09: group that last marked it (0x45af7e) */
    uint16_t group;      /* +0x0b: group that reached it (0x45af1b) */
    uint8_t unk_0d;      /* 3 when built */
    uint8_t unk_0e;      /* 1 when built and per SOUL flow pass */
    uint8_t river;       /* +0x0f: the +0x01 of the river it was built over */
} SimCellPort;

/* set 12: roads */
typedef struct SimCellRoad {
    uint8_t flags;
    uint16_t mark;          /* +0x01: group that walked it last in this pass (0x45860a) */
    uint16_t group;         /* +0x03: SOUL group standing here (0x458490 soul_group_get) */
    uint32_t traffic_total; /* +0x05: SOULs that ever passed */
    uint32_t traffic;       /* +0x09: SOULs that passed in this SOUL flow pass */
    uint8_t ornament;       /* +0x0d: SIM_ROAD_ORNAMENT */
    uint16_t wants;         /* +0x0e: categories the buildings around can take (0x45c038) */
} SimCellRoad;

/* set 13: gates (the realm's ports list) */
typedef struct SimCellGate {
    uint8_t flags;
    uint32_t souls;      /* +0x01: SOULs through it this year */
    uint32_t souls_last; /* +0x05: last year's (0x446829) */
    uint16_t mark;       /* +0x09: group that walked it last (0x45866a) */
    uint16_t unk_0b;
    uint8_t unk_0d;
    uint8_t unk_0e;
} SimCellGate;

/* sets 14/15: zone buildings and special structures (Hell / Heaven) */
typedef struct SimCellZone {
    uint8_t flags;
    uint8_t kind_happiness; /* +0x01: SIM_ZONE_KIND | SIM_HAPPINESS << 4 */
    /* +0x02 permanent, +0x06 temporary SOULs; their sum over all set 0/14/15
     * cells is the realm population (PlaneStats.population) */
    uint32_t perm, temp;
    uint32_t soul_years; /* +0x0a: the residents' SOUL-years (0x459fa3) */
    uint8_t lock;        /* +0x0e: SIM_ZONE_LOCKED; the low 7 bits are always set */
    uint8_t temp_focus;  /* +0x0f: funding focus on temporary SOULs, 0..255 */
    uint8_t perm_focus;  /* +0x10: the rest (-temp_focus) */
    uint8_t exit_rate;   /* +0x11: residents' departure rate (0x45f382) */
} SimCellZone;

/* set 16: Karma track anchors */
typedef struct SimCellAnchor {
    uint8_t flags;
    uint8_t rails; /* +0x01: rail pieces it holds up (<= 255) */
} SimCellAnchor;

/* set 17: Karma stations */
typedef struct SimCellStation {
    uint8_t flags;
    uint32_t souls;      /* +0x01: SOULs that boarded in this SOUL flow pass */
    uint32_t souls_last; /* +0x05: the last pass's */
    uint8_t rail;        /* +0x09: SIM_RAIL_* (0 = not functioning) */
    uint8_t spec;        /* +0x0a: BuildingSpec index (g_tables.set17) */
} SimCellStation;

/* set 18: Karma portals */
typedef struct SimCellPortal {
    uint8_t flags;
    uint32_t unk_01;
} SimCellPortal;

/* set 19: banks */
typedef struct SimCellBank {
    uint8_t flags;
    uint32_t loan;      /* +0x01: amount owed (0 = no loan) */
    int8_t years_left;  /* +0x05: instalments left; < 0 in Hell: defaulted */
    int8_t rate;        /* +0x06: interest per mille */
} SimCellBank;

/* set 29: Ad Infinitum siphons */
typedef struct SimCellSiphon {
    uint8_t flags;
    uint32_t charge;         /* +0x01: the rocks' yield around it (0x430d57) */
    uint32_t network_charge; /* +0x05: the network's total, on the cell its fill started from */
} SimCellSiphon;

/* set 30: Limbo structures, filled from the siphon pool (0x42dd50) */
typedef struct SimCellLimbo {
    uint8_t flags;
    uint32_t souls;      /* +0x01: SOULs held, put back on a road (0x460b16) */
    uint32_t souls_last; /* +0x05: last fill */
    uint32_t served;     /* +0x09: SOULs ever served; it bursts over capacity * 42 */
    int8_t road_x;       /* +0x0d: the road it releases to, -1 = none yet */
    int8_t road_y;       /* +0x0e */
} SimCellLimbo;

typedef union SimCell {
    SimCellZone zone;         /* sets 14/15, and set-0 parts' +0x01..+0x09 */
    uint8_t flags;            /* +0x00: every set */
    SimCellPart part;         /* set 0 */
    SimCellPortPart port_part; /* set 0, above a port's origin */
    SimCellLand land;         /* set 1 */
    SimCellWater water;       /* set 2 */
    SimCellSecret secret;     /* set 3 */
    SimCellSpecial special;   /* set 4 */
    SimCellOmnibolge omnibolge; /* set 5 */
    SimCellGuide guide;       /* set 6 */
    SimCellTopia topia;       /* set 7 */
    SimCellTraining training; /* set 8 */
    SimCellPort port;         /* set 9 */
    SimCellRoad road;         /* set 12 */
    SimCellGate gate;         /* set 13 */
    SimCellAnchor anchor;     /* set 16 */
    SimCellStation station;   /* set 17 */
    SimCellPortal portal;     /* set 18 */
    SimCellBank bank;         /* set 19 */
    SimCellSiphon siphon;     /* set 29 */
    SimCellLimbo limbo;       /* set 30 */
} SimCell;

#pragma pack(pop)

_Static_assert(sizeof(SimCell) == 18, "SimCell is the original's 18-byte record");
_Static_assert(offsetof(SimCellZone, soul_years) == 0x0a && offsetof(SimCellZone, exit_rate) == 0x11,
               "SimCellZone layout");
_Static_assert(offsetof(SimCellPart, origin_x) == 0x0a, "SimCellPart layout");
_Static_assert(offsetof(SimCellRoad, wants) == 0x0e, "SimCellRoad layout");
_Static_assert(offsetof(SimCellPort, river) == 0x0f, "SimCellPort layout");
_Static_assert(offsetof(SimCellGuide, unk_0f) == 0x0f, "SimCellGuide layout");
_Static_assert(offsetof(SimCellLimbo, road_y) == 0x0e, "SimCellLimbo layout");

/* ---- The per-realm statistics record ---------------------------------------
 *
 * 0x812b bytes packed in the original (Hell 0x630520, Heaven 0x5b2f70; the
 * current one is *0x630428, see realm_cur() in game/world.h). Offsets in
 * the comments are the record offsets. Part of it is copied once a year
 * into the GraphSummary records (below) for the graph views; the parts
 * both have are the shared types RealmZoneTotals, RealmLabor and
 * RealmFacilities. */

/* SOULs of one [zone kind][belief type] cell, by age bucket. */
typedef struct PlaneStatHist {
    uint32_t total;       /* +0x00: sum of v[] */
    /* +0x04: SOULs moving this pass. hist_a: the zone scan's age steps
     * (realm_age_departures moves that many one bucket down, then clears
     * it); hist_b: SOULs that arrived (souls.c ledger_take; settle_arrivals
     * moves them into hist_a) */
    uint32_t moved;
    uint32_t v[32];       /* +0x08: by age bucket */
    uint8_t unk_88;
} PlaneStatHist;          /* 0x89 bytes */

/* SOULs in transit of one category (game/souls.h), by belief type. */
typedef struct PlaneStatRow {
    uint32_t total;       /* +0x00: sum of v[] */
    uint32_t v[16];       /* +0x04: by belief type */
} PlaneStatRow;           /* 0x44 bytes */

/* SOULs and capacity per zone kind. Realm +0x7f3c (kept by realm.c and
 * economy.c), GraphSummary +0x068 (the Population Graph). The graphs add
 * temp2 to temp and perm2 to perm and label the first PERMANENT and the
 * second TEMPORARY, the opposite of the port's perm/temp naming of the sim
 * cell counts (game/realm.h: +2 perm, +6 temp). */
typedef struct RealmZoneTotals {
    /* +0x00: SOULs per zone kind of the sim +6 counts (realm_temp_add);
     * kind 7 lands in temp2[0] like the original */
    uint32_t temp[7];
    uint32_t temp2[7];         /* +0x1c: only loaded, saved and copied by the game */
    uint32_t perm[7];          /* +0x38: the sim +2 counts (realm_perm_add); kind 7 in perm2[0] */
    uint32_t perm2[7];         /* +0x54: only loaded, saved and copied by the game */
    uint32_t capacity[8];      /* +0x70: capacity per zone kind ([7] special structures) */
    uint32_t idle_capacity[8]; /* +0x90: of it in shaded (frozen / abandoned) buildings; ver > 7179 */
} RealmZoneTotals;

/* Indexes of RealmLabor.jobs: jobs per kind of structure, in the order of
 * economy.c's per-set totals. */
enum {
    JOBS_ZONES = 0, /* zone buildings (RealmTileInfo.unk_08) */
    JOBS_SET9,
    JOBS_SET17,     /* Karma stations */
    JOBS_SET16,     /* Karma rails */
    JOBS_SET29,
    JOBS_SET19,     /* banks */
    JOBS_SET8,
    JOBS_SET13,     /* ports/gates */
    JOBS_SET30,     /* siphons */
    JOBS_KINDS
};

/* The workers (Angels / Demons) of a realm's year (economy_realm_year,
 * game/economy.h). Realm +0x7ff4, GraphSummary +0x11c (the Labor Graph and
 * the ledger). */
typedef struct RealmLabor {
    uint32_t trained;     /* +0x00: homegrown (trained) workers */
    uint32_t workforce;   /* +0x04: workers employed */
    uint32_t shortfall;   /* +0x08: jobs without a worker */
    uint32_t surplus;     /* +0x0c: workers without a job */
    uint32_t lent;        /* +0x10: workers lent to / borrowed from the other realm (0x446242) */
    uint32_t jobs[9];     /* +0x14: [JOBS_*] */
    uint32_t wages;       /* +0x38: wages paid this year */
    uint32_t road_upkeep; /* +0x3c */
} RealmLabor;

/* Indexes of RealmFacilities' arrays (the Structures Graph's columns). */
enum {
    FAC_SET13 = 0, /* GATES: ports/gates */
    FAC_SET17,     /* STATIONS: Karma stations */
    FAC_SET7,      /* TOPIAS: set 7, the training capacity */
    FAC_SET9,      /* PORTS: set 9 */
    FAC_SET8,      /* T-CENTERS: set 8 */
    FAC_KINDS
};

/* Capacity and use of the realm's facilities, per FAC_* kind. Realm
 * +0x804f (economy.c), GraphSummary +0x160 (the Structures Graph). */
typedef struct RealmFacilities {
    uint32_t capacity[5];      /* +0x00 */
    uint32_t idle_capacity[5]; /* +0x14: of it in shaded or idle structures; ver > 7179 */
    uint32_t used[5];          /* +0x28 */
} RealmFacilities;

typedef struct PlaneStats {
    /* [zone kind 0..6][belief type 0..15] (index kind * 16 + j, 0x445416
     * walks it as kind * 0x890 + j * 0x89): hist_a the residents, hist_b
     * the SOULs on their way in (game/souls.h). */
    PlaneStatHist hist_a[112];        /* +0x0000 */
    PlaneStatHist hist_b[112];        /* +0x3bf0 */
    uint32_t residents_by_belief[16]; /* +0x77e0: residents per belief type */
    uint32_t residents_by_kind[16];   /* +0x7820: residents per zone kind (7 used) */
    /* +0x7860: the realm's ports/gates (tile set 13 origin cells), n_ports
     * used; walked by 0x46114f, 0x446829, 0x447e8f. */
    CellXY ports[50];
    /* +0x78c4: the realm's set-9 structures (the Structures Graph's PORTS;
     * boats sail and SOULs ride between them: karma_year, souls.c
     * take_portal). The original's list is CellXY[128] with the count in
     * the first byte: set9[i - 1] is its entry i. */
    uint8_t n_set9;
    uint8_t unk_78c5;
    CellXY set9[127];                 /* +0x78c6 */
    CellXY banks[20];                 /* +0x79c4: set-19 origin cells, n_banks used; ver > 7109 */
    uint32_t unk_79ec[7];
    PlaneStatRow ledger[16];          /* +0x7a08: SOULs in transit per category (game/souls.h) */
    /* +0x7e48: per category, the cell of the newest SOUL group (the one
     * furthest along x * 100 + y, soul_group_add) and the group */
    CellXY newest_pos[16];
    uint32_t newest_group[16];        /* +0x7e68 */
    uint32_t on_roads;                /* +0x7ea8: SOULs in groups on the roads */
    uint32_t on_roads_by_cat[16];     /* +0x7eac: per category */
    uint32_t unk_7eec;
    uint32_t siphoned_by_cat[16];     /* +0x7ef0: SOULs waiting in the siphons per category */
    /* +0x7f30, +0x7f34, +0x7f38: siphons (set 30) built, their capacity,
     * SOULs held (the siphon pool) */
    uint32_t n_siphons, siphon_capacity, siphoned;
    RealmZoneTotals zones;            /* +0x7f3c */
    uint32_t population;              /* +0x7fec: SOULs in the realm (status bar, 0x447243) */
    uint32_t imported;                /* +0x7ff0: jobs not filled by trained workers */
    RealmLabor labor;                 /* +0x7ff4 */
    /* +0x8034, +0x8038, +0x803c, +0x8040: wage rates (Macromanager
     * funding; new game 1, 4, 2, 0), see game/economy.h */
    uint32_t rate_a, rate_b, rate_c, rate_d;
    uint8_t n_ports;                  /* +0x8044: entries used in ports[] (= set-13 cells) */
    uint8_t port_cursor;              /* +0x8045: last ports[] entry souls_gate_spawn used (round robin) */
    uint8_t cost_level;               /* +0x8046: building cost level 1..100 (realm_tile_costs_update) */
    uint32_t bank_capacity;           /* +0x8047: summed capacity of the banks */
    uint32_t n_banks;                 /* +0x804b: entries used in banks[] */
    RealmFacilities facilities;       /* +0x804f */
    uint32_t advice[5];               /* +0x808b: the advisors' issue codes, ascending (ui/advisors.c) */
    uint32_t lost_by_cat[16];         /* +0x809f: SOULs lost this flow pass per category */
    uint16_t n_zones;                 /* +0x80df: zone cells (tile sets 14/15, origin cells) */
    uint16_t zones_supplied;          /* +0x80e1: zones the set-29 network reaches (realm_set29_year) */
    uint32_t rock_yield_left;         /* +0x80e3: set-29 yield left over */
    uint32_t station_unlinked;        /* +0x80e7: an active Karma station without rails (economy.c) */
    uint32_t years_per_soul_sum;      /* +0x80eb: SOUL-years per SOUL summed over the zone buildings */
    uint8_t loans;                    /* +0x80ef: bank loans taken; clamped to <= 100 on load (else 0) */
    uint32_t unk_80f0, unk_80f4;
    uint8_t avg_quotient;             /* +0x80f8: average AQ (Heaven) / DQ (Hell), percent */
    /* +0x80f9, +0x80fa, +0x80fb, +0x80fc: Hell Freezes Over / My Blue
     * Heaven (game/sim.c freeze_timer): spread so far, spread target,
     * years before it recovers; Birds of Paradise / Bats out of Hell
     * activity since the last check (flock_timer) */
    uint8_t freeze_spread, freeze_target, freeze_years, flock_activity;
    /* +0x80fd: a SOUL pool (bignum) that the status bar adds to both
     * realms' population for its "SOULs:" total; set-5 cells drain into it
     * (0x4606cf bignum_sub). */
    Bignum souls;
    /* +0x8105, +0x8107, +0x8109: unhappy zone buildings by reason (perm/temp
     * mix, vibes, neighbours; realm_score_*); ver > 6999 */
    uint16_t unhappy_mix, unhappy_vibes, unhappy_neighbours;
    /* +0x810b, +0x810f, +0x8113, +0x8117 (ver > 7010): SOULs arrived
     * through the gates this year and their pennies; SOULs lost this year
     * and their cost */
    uint32_t arrivals, arrival_income, lost, lost_cost;
    uint32_t lost_at_ports;           /* +0x811b: SOULs lost riding set-9 structures this pass; ver > 7024 */
    uint32_t variety;                 /* +0x811f: variety score of the realm's structures; ver > 7139 */
    uint32_t lost_no_road;            /* +0x8123: SOULs lost leaving zones without a road this year; ver > 7165 */
    /* +0x8127: the year's charge for zone buildings without happiness data
     * (the ledger's "Fate Locks"); ver > 7174 */
    uint32_t fate_lock_cost;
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

/* 0x6399d0 (Heaven) and 0x639480 (Hell): the realms' statistics as of the
 * last year end, read by the graph views. graph_history_record (0x40d34b,
 * ui/graphview.c) copies them from the PlaneStats fields of the same names
 * once a year; nothing else writes them but the loader. All fields
 * ver > 7160. */
typedef struct GraphSummary {
    uint32_t residents_by_belief[16]; /* +0x000 */
    CellXY banks[20];                 /* +0x040: n_banks used */
    RealmZoneTotals zones;            /* +0x068 */
    uint32_t population;              /* +0x118 */
    RealmLabor labor;                 /* +0x11c */
    uint32_t n_banks;                 /* +0x15c */
    RealmFacilities facilities;       /* +0x160 */
    uint8_t avg_quotient;             /* +0x19c */
    Bignum souls;                     /* +0x19d */
    uint32_t arrival_income, lost_cost; /* +0x1a5, +0x1a9 */
    uint32_t fate_lock_cost;          /* +0x1ad: ver > 7174 */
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
    char scenario_title[80];            /* 0x57e170: at most 0x3c bytes in the original (globals
                                         * follow at 0x57e1ac); the loader reads
                                         * unbounded, the port keeps 80 */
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
