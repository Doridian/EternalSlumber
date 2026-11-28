/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * Soulview trackers, simulation side: game/soultrack.h.
 */
#include "game/soultrack.h"

#include <stddef.h>
#include <string.h>

#include "game/build.h"
#include "game/mapobj.h"
#include "game/realm.h"
#include "game/souls.h"
#include "game/structure.h"
#include "game/util.h"
#include "game/world.h"

SoultrackHooks soultrack_hooks;

uint32_t soultrack_count;
uint32_t soultrack_cat[16];

static SoulTrackers *blk(void) { return &g_state.trackers; }

/* +0x24 of each record: the map object under the walker (not saved) */
static uint8_t g_under[SOULTRACK_MAX];

static uint8_t *under(const SoulTracker *t)
{
    ptrdiff_t i = t - blk()->rec;
    static uint8_t spare;
    return i >= 0 && i < SOULTRACK_MAX ? &g_under[i] : &spare;
}

static void changed(unsigned i)
{
    if (soultrack_hooks.changed)
        soultrack_hooks.changed(i);
}

static void refresh(void)
{
    if (soultrack_hooks.refresh)
        soultrack_hooks.refresh();
}

/* The original indexes its per-category counters (0x630444) with the
 * signed category byte; -1 lands on the total (0x630440). */
static void cat_add(int8_t cat, uint32_t d)
{
    if (cat >= 0 && cat < 16)
        soultrack_cat[cat] += d;
    else if (cat == -1)
        soultrack_count += d;
}

static int walking(const SoulTracker *t, unsigned g)
{
    return t->state == TRACK_WALKING && t->group == g && t->plane == (uint8_t)g_world.plane;
}

/* The realm statistics entry [kind][belief] (the original indexes without
 * a check; out-of-range kinds wrap here). */
static PlaneStatHist *zone_stat(unsigned kind, unsigned j) { return &realm_cur()->hist_a[(kind * 16 + j) % 112]; }

/* 0x47e165 */
uint16_t soultrack_group_mask(unsigned g)
{
    uint16_t m = 0;
    if (blk()->n_walking == 0)
        return 0;
    for (int i = 0; i < SOULTRACK_MAX; i++) {
        SoulTracker *t = &blk()->rec[i];
        if (walking(t, g)) {
            m |= (uint16_t)(1u << (t->category & 31));
            soultrack_count++;
            cat_add(t->category, 1);
        }
    }
    return m;
}

/* 0x466575: tile set of the structure covering (x, y) */
static unsigned origin_set(int x, int y)
{
    unsigned s = cell_tileset((uint8_t)x, (uint8_t)y);
    if (s == 0) {
        SimCell *c = sim_cell((uint8_t)x, (uint8_t)y);
        s = cell_tileset(c->part.origin_x, c->part.origin_y);
    }
    return s;
}

/* 0x46666d: origin of the structure covering (x, y), via sim +10/+11 */
static void origin_xy(int x, int y, int *ox, int *oy)
{
    *ox = (uint8_t)x;
    *oy = (uint8_t)y;
    if (cell_tileset((uint8_t)x, (uint8_t)y) == 0) {
        SimCell *c = sim_cell((uint8_t)x, (uint8_t)y);
        *ox = c->part.origin_x;
        *oy = c->part.origin_y;
    }
}

/* the walker's cell: the building's front corner for the view rotation */
static void walker_corner(SoulTracker *t, int n)
{
    if (g_state.view_dir_x < 1) {
        t->walker_x = t->origin_x;
        t->walker_y = g_state.view_dir_y < 1 ? (uint8_t)(t->origin_y - (n - 1)) : t->origin_y;
    } else {
        t->walker_x = (uint8_t)(t->origin_x + n - 1);
        t->walker_y = g_state.view_dir_y < 1 ? (uint8_t)(t->origin_y - (n - 1)) : t->origin_y;
    }
}

/* 0x47e875 */
void soultrack_walker(SoulTracker *t, bool show)
{
    int saved = g_world.plane;
    bool already = false;
    if (!t)
        return;
    if (t->plane != 0 && t->plane != (uint8_t)g_world.plane)
        world_select_plane(t->plane);
    int x = t->walker_x, y = t->walker_y;
    if (show) {
        /* 0x4453e1: the object under a road cell; the walker's own object
         * there means it is already drawn. The saved slot is always
         * cleared again (so the restore below never runs). */
        if (x < GS_MAP_W && y < GS_MAP_H && cell_tileset(x, y) == 12 && g_world.objmap)
            *under(t) = g_world.objmap[y * GS_MAP_W + x] >> 2;
        const MapObject *o = &g_state.objects[*under(t) % GS_MAP_OBJECTS];
        already = o->set == 10 && o->frame == 0x23;
        *under(t) = 0;
    }
    if (!show || !already) {
        mapobj_mark_cells(x, y, 1, g_build.obj_57e018, show);
        mapobj_redraw(x, y, 1, g_build.obj_57e018, 10, 0x23, 1);
    }
    if (!show && *under(t) != 0) {
        const MapObject *o = &g_state.objects[*under(t) % GS_MAP_OBJECTS];
        mapobj_mark_cells(x, y, o->size, *under(t), 1);
        mapobj_redraw(x, y, o->size, *under(t), o->set, o->frame, 1);
    }
    if (g_world.plane != saved)
        world_select_plane(saved);
}

/* 0x47eaf7 */
void soultrack_place(SoulTracker *t, int x, int y, bool redraw)
{
    if (t->tracking != 0 && redraw && t->state != TRACK_NONE)
        soultrack_walker(t, false);
    int ox, oy;
    origin_xy(x, y, &ox, &oy);
    t->origin_x = (uint8_t)ox;
    t->origin_y = (uint8_t)oy;
    t->set = (uint8_t)cell_tileset(ox, oy);
    t->index = (uint8_t)cell_index(ox, oy);
    switch (t->set) {
    case 5:
        t->state = TRACK_OMNIBOLGE;
        break;
    case 8:
        t->state = TRACK_TRAINING;
        break;
    case 13:
        t->state = TRACK_GATE;
        break;
    case 14:
    case 15:
        t->state = TRACK_RESIDENT;
        break;
    case 17:
        t->state = TRACK_REINCARNATED;
        break;
    default:
        t->state = TRACK_WALKING;
        break;
    }
    t->zone_kind = (uint8_t)sim_zone_kind(ox, oy);
    t->cell_x = (uint8_t)x;
    t->cell_y = (uint8_t)y;
    walker_corner(t, (int8_t)structure_size(ox, oy));
    if (t->tracking != 0 && redraw)
        soultrack_walker(t, true);
}

/* 0x47ed71: a resident tracker gets an age bucket (age_bucket) and the
 * years into it (time_left), drawn from the residents of its zone kind/belief. */
void soultrack_pick_age(SoulTracker *t)
{
    if (t->state == TRACK_RESIDENT && t->permanent == 0) {
        uint8_t list[32];
        unsigned n = 0;
        const PlaneStatHist *h = zone_stat(t->zone_kind, t->belief);
        for (unsigned b = 2; b < 32; b++)
            if (h->v[b] != 0)
                list[n++] = (uint8_t)b;
        if (n == 0) {
            t->time_left = 0;
        } else {
            t->age_bucket = list[rand_range(0, (int)n - 1)];
            t->time_left = (uint32_t)(t->age_bucket - 2) * 0x421;
            t->time_left += (uint32_t)(rand_range(1, 0x421) >> 1);
        }
    } else {
        t->time_left = 0;
    }
}

/* 0x47de6c */
uint16_t soultrack_arrive(int x, int y, unsigned g)
{
    uint16_t m = 0;
    if (blk()->n_walking == 0)
        return 0;
    for (unsigned i = 0; i < SOULTRACK_MAX; i++) {
        SoulTracker *t = &blk()->rec[i];
        if (!walking(t, g))
            continue;
        unsigned s = origin_set(x, y);
        int8_t cat = t->category;
        int done = 0;
        if (s == 5) {
            done = 1;
        } else if (cat < 14) {
            if (s == 14 || s == 15)
                done = (unsigned)(cat & 7) == sim_zone_kind((uint8_t)x, (uint8_t)y);
            else if (s == 8)
                done = cat > 6;
        } else if (cat == 15) {
            done = s == 13;
        } else {
            done = s == 17;
        }
        if (!done) {
            m |= (uint16_t)(1u << (t->category & 31));
            continue;
        }
        t->group = 0;
        t->road_cells = 0;
        t->changed_year = g_state.year;
        blk()->n_walking--;
        soultrack_count--;
        cat_add(cat, (uint32_t)-1);
        soultrack_place(t, x, y, true);
        soultrack_pick_age(t);
        if (t->permanent != 0) {
            int special = t->index > 0x5a;
            realm_temp_sub(t->origin_x, t->origin_y, 1, special, t->zone_kind);
            realm_perm_add(t->origin_x, t->origin_y, 1, special, t->zone_kind);
        }
        changed(i);
        return m;
    }
    return m;
}

/* 0x47e3be */
void soultrack_step(int x, int y, unsigned g)
{
    if (blk()->n_walking == 0)
        return;
    for (int i = 0; i < SOULTRACK_MAX; i++) {
        SoulTracker *t = &blk()->rec[i];
        if (walking(t, g)) {
            t->road_cells++;
            if ((t->road_cells & 1) && t->tracking != 0) {
                soultrack_walker(t, false);
                t->walker_x = (uint8_t)x;
                t->walker_y = (uint8_t)y;
                soultrack_walker(t, true);
                if (soultrack_hooks.step_wait)
                    soultrack_hooks.step_wait();
            }
        }
    }
}

/* 0x47e4be */
void soultrack_lost(int x, int y, unsigned g, unsigned kind)
{
    (void)x, (void)y;
    if (blk()->n_walking == 0)
        return;
    for (unsigned i = 0; i < SOULTRACK_MAX; i++) {
        SoulTracker *t = &blk()->rec[i];
        if (walking(t, g) && t->zone_kind == (uint8_t)kind) {
            blk()->n_walking--;
            t->state = TRACK_LOST;
            t->changed_year = g_state.year;
            t->time_left = 0;
            t->set = t->index = 0;
            t->cell_x = t->cell_y = 0;
            t->origin_x = t->origin_y = 0;
            changed(i);
        }
    }
}

/* 0x47e653 */
void soultrack_remove(SoulTracker *t)
{
    if (!t)
        return;
    if (t->state != TRACK_NONE) {
        if (t->tracking != 0)
            soultrack_walker(t, false);
        blk()->n_used--;
        if (t->state == TRACK_WALKING)
            blk()->n_walking--;
    }
    memset(t, 0, sizeof *t);
    *under(t) = 0;
}

/* 0x47e5bc, the records part */
void soultrack_reset(void)
{
    for (int i = 0; i < SOULTRACK_MAX; i++)
        soultrack_remove(&blk()->rec[i]);
    blk()->selected = 0;
    blk()->n_used = 0;
    blk()->n_walking = 0;
}

/* 0x47e229 */
void soultrack_rotated(void)
{
    for (int i = 0; i < SOULTRACK_MAX; i++) {
        SoulTracker *t = &blk()->rec[i];
        if (t->tracking == 0 || t->plane != (uint8_t)g_world.plane)
            continue;
        int ox, oy;
        origin_xy(t->origin_x, t->origin_y, &ox, &oy);
        t->origin_x = (uint8_t)ox;
        t->origin_y = (uint8_t)oy;
        int8_t n = (int8_t)structure_size(ox, oy);
        if (n > 1) {
            soultrack_walker(t, false);
            walker_corner(t, n);
            soultrack_walker(t, true);
        }
    }
}

/* the five-year wait after a tracker ended */
static bool expired(const SoulTracker *t) { return t->changed_year + 5u <= g_state.year; }

static void finish(SoulTracker *t)
{
    if (t->tracking != 0)
        soultrack_walker(t, false);
    soultrack_remove(t);
    refresh();
}

/* 0x47d6fb */
void soultrack_age(void)
{
    int saved = g_world.plane;
    /* Set when a resident's building emptied: the category it leaves as.
     * Never reset inside the loop, as in the original, so the trackers
     * after it leave as that category too. */
    int8_t leave_cat = -1;
    if (blk()->n_used == 0)
        return;
    for (int i = 0; i < SOULTRACK_MAX; i++) {
        SoulTracker *t = &blk()->rec[i];
        if (t->state == TRACK_NONE)
            continue;
        if ((uint8_t)g_world.plane != t->plane)
            world_select_plane(t->plane);
        uint8_t st = t->state;
        if (st == TRACK_TRAINING || st == TRACK_OMNIBOLGE || st == TRACK_LOST) {
            if (expired(t))
                finish(t);
            continue;
        }
        if (t->category == 14) {
            if (!expired(t))
                t->state = TRACK_REINCARNATED;
            else
                finish(t);
            continue;
        }
        if (t->category == 15) {
            if (!expired(t))
                t->state = TRACK_GATE;
            else
                finish(t);
            continue;
        }
        if (t->set == 17 || realm_building_pop(t->origin_x, t->origin_y) != 0) {
            if (t->permanent != 0)
                continue; /* permanent residents of a lived-in building stay */
        } else {
            leave_cat = (int8_t)t->zone_kind;
            if (t->permanent != 0)
                leave_cat = (int8_t)(leave_cat + 7);
        }
        soultrack_place(t, t->walker_x, t->walker_y, false);
        int x = t->origin_x, y = t->origin_y;
        if (cell_test_shade(x, y)) {
            if (t->plane != (uint8_t)saved)
                world_select_plane(saved);
            continue;
        }
        const SimCell *s =
            &g_state.plane[t->plane == GS_PLANE_HELL ? GS_PLANE_HELL : GS_PLANE_HEAVEN].sim[y * GS_MAP_W + x];
        uint32_t step = s->zone.exit_rate < t->time_left ? s->zone.exit_rate : t->time_left;
        t->time_left -= step;
        if (t->time_left != 0 && leave_cat == -1)
            continue;
        int rx, ry;
        area_search(x, y, (unsigned)tile_index_footprint(t->index), 3, &rx, &ry);
        if (rx == 0xff || ry == 0xff)
            continue;
        uint8_t entry = t->index;
        blk()->n_walking++;
        t->state = TRACK_WALKING;
        t->category = leave_cat == -1 ? (int8_t)souls_zone_exit_cat(t->zone_kind, t->belief) : leave_cat;
        PlaneStatHist *h = zone_stat(t->zone_kind, t->belief);
        unsigned b = 1;
        while (b < 32 && h->v[b] == 0)
            b++;
        if (b == 32)
            b = 0;
        if (t->category == -1) {
            t->permanent = 1;
            blk()->n_walking--;
            soultrack_pick_age(t);
            t->group = souls_reincarnate(1, (int8_t)t->belief, rx, ry, t->cell_x, t->cell_y);
            if (t->group == 0)
                t->state = TRACK_RESIDENT;
        } else {
            PlaneStats *r = realm_cur();
            int8_t c = t->category;
            h->v[b]--;
            if (c >= 0 && c < 16) {
                r->ledger[c].v[t->belief & 15]++;
                r->ledger[c].total++;
            }
            if (t->permanent == 0)
                realm_temp_sub(x, y, 1, entry > 0x5a, t->zone_kind);
            else
                realm_perm_sub(x, y, 1, entry > 0x5a, t->zone_kind);
            t->group = soul_group_add(1, (uint8_t)t->category, rx, ry);
        }
        h->total--;
    }
    changed(blk()->selected);
    /* (the original compares the plane with a byte past the records, which
     * practically always differs) */
    if (g_world.plane != saved)
        world_select_plane(saved);
}

/* 0x47f7be */
uint32_t soultrack_seed(SoulTracker *t)
{
    uint32_t pop = realm_building_pop(t->origin_x, t->origin_y);
    if (pop < 2)
        pop = 1;
    uint32_t r = (uint32_t)rand_range(1, (int)pop);
    uint32_t s = (uint32_t)t->origin_x * t->origin_y * 0x1251bu;
    if (r < 0xffff)
        s += r * 0xfde9u;
    unsigned k = r & 0x1f;
    if (k != 0) {
        r = r << k | r >> ((0x1f - k) & 31);
        s += r;
    }
    t->permanent = realm_building_perm(t->origin_x, t->origin_y) < r ? 0 : 1;
    t->seed = s ^ 0xaaaaaaabu;
    return t->seed;
}

/* 0x47ef9f */
uint8_t soultrack_pick_belief(const SoulTracker *t)
{
    uint8_t list[16];
    int n = 0;
    uint32_t total = 0;
    unsigned kind = t->zone_kind;
#define ADD(e) (total += zone_stat(kind, (e))->total, list[n++] = (e))
    ADD(t->plane == GS_PLANE_HELL ? 2 : 3);
    ADD(0);
    ADD(1);
    if (t->permanent == 0) {
        if (t->plane == GS_PLANE_HELL) {
            ADD(6);
            ADD(14);
        } else {
            ADD(7);
            ADD(15);
        }
        ADD(4);
        ADD(5);
        ADD(12);
        ADD(13);
    } else {
        ADD(t->plane == GS_PLANE_HELL ? 10 : 11);
        ADD(8);
        ADD(9);
    }
#undef ADD
    uint32_t r = (uint32_t)rand_range(1, (int)total);
    int i = 0;
    while (i < n - 1 && zone_stat(kind, list[i])->total < r) {
        r -= zone_stat(kind, list[i])->total;
        i++;
    }
    return list[i];
}

/* 0x47e7cc */
void soultrack_start(SoulTracker *t, int plane, int x, int y)
{
    if (t->state == TRACK_NONE)
        blk()->n_used++;
    soultrack_walker(t, false);
    t->plane = (uint8_t)plane;
    soultrack_place(t, x, y, true);
    soultrack_seed(t);
    t->plane = (uint8_t)plane;
    t->belief = soultrack_pick_belief(t);
    t->group = 0;
    t->road_cells = 0;
    t->changed_year = g_state.year;
    soultrack_pick_age(t);
}

/* 0x47ee8f */
int soultrack_years_left(const SoulTracker *t)
{
    const SimCell *s = &g_state.plane[t->plane == GS_PLANE_HELL ? GS_PLANE_HELL : GS_PLANE_HEAVEN]
                            .sim[(t->origin_y * GS_MAP_W + t->origin_x) % GS_MAP_CELLS];
    uint8_t steps = s->zone.exit_rate;
    uint16_t n;
    if (t->permanent != 0)
        return -1;
    if (t->state != TRACK_RESIDENT)
        return 0;
    if (steps == 0) {
        n = (uint16_t)t->time_left;
    } else {
        n = (uint16_t)(t->time_left / steps);
        if (t->time_left % steps != 0)
            n++;
    }
    return n == 0xffff ? -1 : n; /* (a 16-bit result; 0xffff reads as "permanent") */
}
