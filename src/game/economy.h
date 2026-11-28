/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * The realm year: jobs, workers, wages, banks and loans, upkeep (WP1,
 * docs/game-map.md: 0x43ed55, 0x43eb7c, 0x43e4e5).
 *
 * Money is g_state.pennies (a sign-and-magnitude Bignum, game/util.h).
 * Each year, per realm (Heaven in phase 70, Hell in phase 80), the realm
 * year walks the map column by column and:
 *
 *  - counts the jobs of every structure (zones: RealmTileInfo.jobs of the
 *    building; set 16 rails 120, set 29 240, the others the `jobs` of
 *    their BuildingSpec, siphons / 1000) into the realm's per-set job
 *    totals, and the capacity of training centres (set 7), ports (13),
 *    sets 8, 9 and 17;
 *  - lets zone buildings grow or shrink (realm_zone_grow / _decay), ruins
 *    some without workers, retiles roads by traffic;
 *  - banks (set 19): in Heaven a loan is repaid by its instalments
 *    (pennies -= amount / instalments left, the rest grows by interest
 *    sim +6 per mille), in Hell a loan comes due at once (a default
 *    garnishes SOULs);
 *  - charges a penalty for zone buildings without happiness data
 *    (realm fate_lock_cost).
 *
 * At the end of the pass (PlaneStats.imported and the RealmLabor fields
 * of PlaneStats.labor, game/state.h):
 *   trained = min(training capacity of active centres, jobs)
 *   workforce: if last year's workforce + surplus + set-8 workers < jobs,
 *     it all goes to work and the rest is a shortfall; else the workforce
 *     is the jobs and the surplus grows (or shrinks) by the difference.
 *   wages = trained workers at (rate D + rate A) / 255 each, other
 *     workers at (rate A + rate C) / 255, the shortfall at (D + B) / 255
 *     up to the trainees left and (B + C) / 255 beyond (all mul_div_clamp,
 *     rates A..D in realm rate_a..rate_d, Macromanager funding)
 *   road upkeep = sum over road cells of 4^(digits of traffic - 1) / 0x45
 *   pennies -= penalty + wages (not in editor mode) + road upkeep
 *
 * The incremental pass stops after 100 ms of the sim clock and resumes on
 * the next call (the original's behaviour; with a stopped clock it runs
 * the whole map).
 */
#ifndef GAME_ECONOMY_H
#define GAME_ECONOMY_H

#include <stdbool.h>
#include <stdint.h>

/* 0x43ed55: the realm year of the current realm, incremental. Returns true
 * when the pass is complete. */
bool economy_realm_year(void);

/* 0x43eb7c: the yearly score (g_state.score) from the variety of
 * both realms, SOULs, pennies, EMBOs, lost SOULs and the average
 * happiness. */
void economy_score(void);

/* 0x43e4e5: maybe starts a random Bad Thing (enabled kinds in
 * g_state.bad_things_enabled, chance by difficulty). */
void economy_random_bad_things(void);

/* Process-start state of the module (the pass cursor, the realms'
 * "Over 90% homegrown" warning switches). */
void economy_reset(void);

#endif
