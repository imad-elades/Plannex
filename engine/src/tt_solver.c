#include "internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

/* ---------- Domain Building ---------- */
static bool tt_room_matches_types(const room_t *r, const char types[][32], int n_types) {
    if (n_types == 0) return true;
    for (int i = 0; i < n_types; i++) {
        if (strcmp(types[i], "any") == 0 || strcmp(types[i], "") == 0) return true;
        for (int j = 0; j < r->n_types; j++)
            if (strcmp(types[i], r->types[j]) == 0) return true;
    }
    return false;
}

static bool tt_room_has_equip(const room_t *r, const int req[PLANC_MAX_EQUIP]) {
    for (int e = 0; e < PLANC_MAX_EQUIP; e++)
        if (req[e] > 0 && r->equip_qty[e] < req[e]) return false;
    return true;
}

static bool tt_span_forbidden(const planc_instance *inst, int day, int t0, int t1, const class_t *cl) {
    for (int i = 0; i < inst->n_forbidden; i++) {
        const forbidden_span_t *f = &inst->forbidden[i];
        if (f->day != day) continue;
        if (!planc_intervals_overlap(t0, t1, f->start_tick, f->end_tick)) continue;
        if (strcmp(f->scope, "all") == 0 || strcmp(f->scope, cl->j) == 0 || strcmp(f->scope, cl->filiere) == 0)
            return true;
    }
    return false;
}

static bool tt_crosses_break(const time_grid_t *g, int t0, int t1) {
    for (int b = 0; b < g->n_breaks; b++) {
        if (planc_intervals_overlap(t0, t1, g->breaks[b][0], g->breaks[b][1])) return true;
    }
    return false;
}

static void build_tt_domains(planc_instance *inst) {
    double eps = planc_constraint_param_dbl(inst, "H-06", "epsilon", 0.0);
    bool h06 = (planc_constraint_mode(inst, "H-06", C_MODE_HARD) == C_MODE_HARD);
    bool h07 = (planc_constraint_mode(inst, "H-07", C_MODE_HARD) == C_MODE_HARD);
    bool h08 = (planc_constraint_mode(inst, "H-08", C_MODE_HARD) == C_MODE_HARD);
    bool h09 = (planc_constraint_mode(inst, "H-09", C_MODE_HARD) == C_MODE_HARD);
    bool h10 = (planc_constraint_mode(inst, "H-10", C_MODE_HARD) == C_MODE_HARD);
    bool h11 = (planc_constraint_mode(inst, "H-11", C_MODE_HARD) == C_MODE_HARD);
    bool h12 = (planc_constraint_mode(inst, "H-12", C_MODE_HARD) == C_MODE_HARD);
    bool h28 = (planc_constraint_mode(inst, "H-28", C_MODE_HARD) == C_MODE_HARD);

    for (int it = 0; it < inst->n_tt_items; it++) {
        tt_item_t *item = &inst->tt_items[it];
        free(item->dom);
        item->dom = NULL;
        item->n_dom = 0;

        const service_t *sv = &inst->services[item->service_idx];
        const class_t *cl = &inst->classes[sv->j_idx];
        if (item->grid_idx < 0 || item->grid_idx >= inst->n_grids) continue;
        const time_grid_t *g = &inst->grids[item->grid_idx];

        int cap = inst->n_days * g->n_slots * inst->n_rooms + 16;
        item->dom = (tt_domain_opt_t *)malloc((size_t)cap * sizeof(tt_domain_opt_t));

        for (int r = 0; r < inst->n_rooms; r++) {
            const room_t *rm = &inst->rooms[r];
            if (!rm->active) continue;
            if (item->lock_room >= 0 && r != item->lock_room) continue;
            if (h28 && rm->reserved_for[0] && strcmp(rm->reserved_for, cl->j) != 0) continue;
            if (h28 && sv->k_idx < 0 && cl->dedicated_room[0] && strcmp(rm->id, cl->dedicated_room) != 0) continue;
            if (h07 && !tt_room_matches_types(rm, sv->room_types, sv->n_room_types)) continue;
            if (h06 && (double)sv->size > (1.0 + eps) * (double)rm->capacity) continue;
            if (h08 && !tt_room_has_equip(rm, sv->equip_req)) continue;

            for (int d = 0; d < inst->n_days; d++) {
                if (item->lock_day >= 0 && d != item->lock_day) continue;
                for (int sl = 0; sl < g->n_slots; sl++) {
                    int t0 = g->slots[sl].start_tick;
                    int t1 = t0 + item->duration_ticks;
                    if (item->lock_tick >= 0 && t0 != item->lock_tick) continue;
                    if (g->n_slots > 0 && t1 > g->slots[g->n_slots - 1].end_tick) continue;
                    if (tt_crosses_break(g, t0, t1)) continue;
                    if (h12 && tt_span_forbidden(inst, d, t0, t1, cl)) continue;
                    if (h10 && !planc_span_room_avail(inst, r, item->grid_idx, d, t0, t1)) continue;

                    bool ok = true;
                    if (h09) {
                        for (int k = 0; k < sv->n_teachers; k++) {
                            if (!planc_span_teacher_avail(inst, sv->teachers[k], item->grid_idx, d, t0, t1, NULL)) { ok = false; break; }
                        }
                    }
                    if (!ok) continue;
                    if (h11) {
                        for (int li = 0; li < item->n_leaves; li++) {
                            if (!planc_span_leaf_avail(inst, item->leaves[li], item->grid_idx, d, t0, t1)) { ok = false; break; }
                        }
                    }
                    if (!ok) continue;

                    double bcost = rm->cost;
                    item->dom[item->n_dom++] = (tt_domain_opt_t){ d, sl, t0, t1, r, bcost };
                }
            }
        }
    }
}

/* ---------- Full Timetable Evaluation (used by solver & reports) ---------- */
typedef struct {
    long hard;
    double soft;
    double c_h06, c_h07, c_h08, c_h09, c_h10, c_h11, c_h12, c_h13, c_h28;
    double c_s01, c_s02, c_s03, c_s04, c_s05, c_s06, c_s07, c_s08, c_s09, c_s10;
    double c_s11, c_s12, c_s15, c_s16, c_s18, c_s21, c_s22, c_s23;
} tt_eval_t;

static bool rooms_conflict(const planc_instance *inst, int r1, int r2) {
    if (r1 < 0 || r2 < 0) return false;
    if (r1 == r2) return true;
    const room_t *a = &inst->rooms[r1];
    const room_t *b = &inst->rooms[r2];
    for (int i = 0; i < a->n_phys_rooms; i++)
        for (int j = 0; j < b->n_phys_rooms; j++)
            if (a->phys_rooms[i] == b->phys_rooms[j]) return true;
    return false;
}

static bool items_share_teacher(const service_t *sa, const service_t *sb) {
    for (int i = 0; i < sa->n_teachers; i++)
        for (int j = 0; j < sb->n_teachers; j++)
            if (sa->teachers[i] == sb->teachers[j]) return true;
    return false;
}

static bool items_share_leaf(const tt_item_t *ia, const tt_item_t *ib) {
    for (int i = 0; i < ia->n_leaves; i++)
        for (int j = 0; j < ib->n_leaves; j++)
            if (ia->leaves[i] == ib->leaves[j]) return true;
    return false;
}

static bool items_share_cohort(const tt_item_t *ia, const tt_item_t *ib) {
    for (int i = 0; i < ia->n_cohorts; i++)
        for (int j = 0; j < ib->n_cohorts; j++)
            if (ia->cohorts[i] == ib->cohorts[j]) return true;
    return false;
}

static void eval_tt_core(const planc_instance *inst, const tt_assign_t *assign,
                         const planc_solution *warm_start, tt_eval_t *ev, planc_report *rep) {
    memset(ev, 0, sizeof(*ev));
    int n = inst->n_tt_items;

    c_mode_t m_h01 = planc_constraint_mode(inst, "H-01", C_MODE_HARD);
    c_mode_t m_h02 = planc_constraint_mode(inst, "H-02", C_MODE_HARD);
    c_mode_t m_h03 = planc_constraint_mode(inst, "H-03", C_MODE_HARD);
    c_mode_t m_h04 = planc_constraint_mode(inst, "H-04", C_MODE_HARD);
    c_mode_t m_h05 = planc_constraint_mode(inst, "H-05", C_MODE_HARD);
    int h05_thresh = planc_constraint_param_int(inst, "H-05", "seuil_effectif", 0);
    c_mode_t m_h06 = planc_constraint_mode(inst, "H-06", C_MODE_HARD);
    double h06_eps = planc_constraint_param_dbl(inst, "H-06", "epsilon", 0.0);
    c_mode_t m_h07 = planc_constraint_mode(inst, "H-07", C_MODE_HARD);
    c_mode_t m_h08 = planc_constraint_mode(inst, "H-08", C_MODE_HARD);
    c_mode_t m_h09 = planc_constraint_mode(inst, "H-09", C_MODE_HARD);
    c_mode_t m_h10 = planc_constraint_mode(inst, "H-10", C_MODE_HARD);
    c_mode_t m_h11 = planc_constraint_mode(inst, "H-11", C_MODE_HARD);
    c_mode_t m_h12 = planc_constraint_mode(inst, "H-12", C_MODE_HARD);
    c_mode_t m_h13 = planc_constraint_mode(inst, "H-13", C_MODE_HARD);
    c_mode_t m_h14 = planc_constraint_mode(inst, "H-14", C_MODE_HARD);
    c_mode_t m_h17 = planc_constraint_mode(inst, "H-17", C_MODE_HARD);
    c_mode_t m_h18 = planc_constraint_mode(inst, "H-18", C_MODE_HARD);
    c_mode_t m_h19 = planc_constraint_mode(inst, "H-19", C_MODE_OFF);
    c_mode_t m_h20 = planc_constraint_mode(inst, "H-20", C_MODE_HARD);
    int h20_kmax = planc_constraint_param_int(inst, "H-20", "kmax", 2);
    c_mode_t m_h21 = planc_constraint_mode(inst, "H-21", C_MODE_SOFT);
    c_mode_t m_h22 = planc_constraint_mode(inst, "H-22", C_MODE_OFF);
    c_mode_t m_h24 = planc_constraint_mode(inst, "H-24", C_MODE_HARD);
    int h24_max_min = planc_constraint_param_int(inst, "H-24", "max_min", 480);
    c_mode_t m_h28 = planc_constraint_mode(inst, "H-28", C_MODE_HARD);
    c_mode_t m_h29 = planc_constraint_mode(inst, "H-29", C_MODE_HARD);
    c_mode_t m_h31 = planc_constraint_mode(inst, "H-31", C_MODE_OFF);

    double w_h06 = (m_h06 == C_MODE_SOFT) ? planc_constraint_weight(inst, "H-06", 10.0) : 0.0;
    double w_h07 = (m_h07 == C_MODE_SOFT) ? planc_constraint_weight(inst, "H-07", 10.0) : 0.0;
    double w_h08 = (m_h08 == C_MODE_SOFT) ? planc_constraint_weight(inst, "H-08", 10.0) : 0.0;
    double w_h09 = (m_h09 == C_MODE_SOFT) ? planc_constraint_weight(inst, "H-09", 10.0) : 0.0;
    double w_h10 = (m_h10 == C_MODE_SOFT) ? planc_constraint_weight(inst, "H-10", 10.0) : 0.0;
    double w_h11 = (m_h11 == C_MODE_SOFT) ? planc_constraint_weight(inst, "H-11", 10.0) : 0.0;
    double w_h12 = (m_h12 == C_MODE_SOFT) ? planc_constraint_weight(inst, "H-12", 10.0) : 0.0;
    double w_h13 = (m_h13 == C_MODE_SOFT) ? planc_constraint_weight(inst, "H-13", 10.0) : 0.0;
    double w_h28 = (m_h28 == C_MODE_SOFT) ? planc_constraint_weight(inst, "H-28", 10.0) : 0.0;

    double w_s01 = planc_constraint_mode(inst, "S-01", C_MODE_SOFT) != C_MODE_OFF ? planc_constraint_weight(inst, "S-01", 10.0) : 0.0;
    double w_s02 = planc_constraint_mode(inst, "S-02", C_MODE_SOFT) != C_MODE_OFF ? planc_constraint_weight(inst, "S-02", 8.0) : 0.0;
    double w_s03 = planc_constraint_mode(inst, "S-03", C_MODE_SOFT) != C_MODE_OFF ? planc_constraint_weight(inst, "S-03", 3.0) : 0.0;
    double w_s04 = planc_constraint_mode(inst, "S-04", C_MODE_SOFT) != C_MODE_OFF ? planc_constraint_weight(inst, "S-04", 4.0) : 0.0;
    double w_s05 = planc_constraint_mode(inst, "S-05", C_MODE_SOFT) != C_MODE_OFF ? planc_constraint_weight(inst, "S-05", 5.0) : 0.0;
    double w_s06 = planc_constraint_mode(inst, "S-06", C_MODE_SOFT) != C_MODE_OFF ? planc_constraint_weight(inst, "S-06", 2.0) : 0.0;
    double w_s07 = planc_constraint_mode(inst, "S-07", C_MODE_SOFT) != C_MODE_OFF ? planc_constraint_weight(inst, "S-07", 3.0) : 0.0;
    double w_s08 = planc_constraint_mode(inst, "S-08", C_MODE_SOFT) != C_MODE_OFF ? planc_constraint_weight(inst, "S-08", 4.0) : 0.0;
    double w_s09 = planc_constraint_mode(inst, "S-09", C_MODE_SOFT) != C_MODE_OFF ? planc_constraint_weight(inst, "S-09", 2.0) : 0.0;
    double w_s10 = planc_constraint_mode(inst, "S-10", C_MODE_SOFT) != C_MODE_OFF ? planc_constraint_weight(inst, "S-10", 2.0) : 0.0;
    double w_s11 = planc_constraint_mode(inst, "S-11", C_MODE_SOFT) != C_MODE_OFF ? planc_constraint_weight(inst, "S-11", 2.0) : 0.0;
    double w_s12 = planc_constraint_mode(inst, "S-12", C_MODE_SOFT) != C_MODE_OFF ? planc_constraint_weight(inst, "S-12", 3.0) : 0.0;
    double w_s15 = planc_constraint_mode(inst, "S-15", C_MODE_SOFT) != C_MODE_OFF ? planc_constraint_weight(inst, "S-15", 4.0) : 0.0;
    double w_s16 = planc_constraint_mode(inst, "S-16", C_MODE_SOFT) != C_MODE_OFF ? planc_constraint_weight(inst, "S-16", 1.0) : 0.0;
    double w_s18 = (warm_start && planc_constraint_mode(inst, "S-18", C_MODE_OFF) != C_MODE_OFF) ? planc_constraint_weight(inst, "S-18", 50.0) : 0.0;
    double w_s21 = planc_constraint_mode(inst, "S-21", C_MODE_SOFT) != C_MODE_OFF ? planc_constraint_weight(inst, "S-21", 4.0) : 0.0;
    double w_s22 = planc_constraint_mode(inst, "S-22", C_MODE_OFF) != C_MODE_OFF ? planc_constraint_weight(inst, "S-22", 1.0) : 0.0;
    double w_s23 = planc_constraint_mode(inst, "S-23", C_MODE_OFF) != C_MODE_OFF ? planc_constraint_weight(inst, "S-23", 1.0) : 0.0;

    /* H-01: unscheduled */
    for (int i = 0; i < n; i++) {
        if (assign[i].day < 0 || assign[i].room_idx < 0) {
            if (m_h01 == C_MODE_HARD) ev->hard++;
            if (rep) {
                planc_report_add(rep, m_h01 == C_MODE_HARD ? "error" : "warning", "UNSCHEDULED", "H-01",
                                 1e6, inst->services[inst->tt_items[i].service_idx].id, "",
                                 "Seance non placee.");
            }
        }
    }

    /* Pairwise conflicts: H-02, H-03, H-04, H-05, H-22 */
    for (int i = 0; i < n; i++) {
        if (assign[i].day < 0) continue;
        const tt_item_t *ia = &inst->tt_items[i];
        const service_t *sa = &inst->services[ia->service_idx];
        for (int j = i + 1; j < n; j++) {
            if (assign[j].day != assign[i].day) continue;
            const tt_item_t *ib = &inst->tt_items[j];
            const service_t *sb = &inst->services[ib->service_idx];
            bool ov = planc_intervals_overlap(assign[i].start_tick, assign[i].end_tick,
                                              assign[j].start_tick, assign[j].end_tick);
            if (!ov) {
                /* Check travel time H-22 */
                if (m_h22 != C_MODE_OFF && inst->travel_matrix && assign[i].room_idx >= 0 && assign[j].room_idx >= 0) {
                    int b1 = inst->rooms[assign[i].room_idx].building_idx;
                    int b2 = inst->rooms[assign[j].room_idx].building_idx;
                    if (b1 >= 0 && b2 >= 0 && b1 != b2) {
                        int trav = inst->travel_matrix[b1 * inst->n_buildings + b2];
                        int gap_ticks = (assign[i].end_tick <= assign[j].start_tick)
                            ? (assign[j].start_tick - assign[i].end_tick)
                            : (assign[i].start_tick - assign[j].end_tick);
                        if (gap_ticks * inst->tick_minutes < trav && (items_share_teacher(sa, sb) || items_share_leaf(ia, ib))) {
                            if (m_h22 == C_MODE_HARD) ev->hard++;
                            else ev->soft += planc_constraint_weight(inst, "H-22", 1000.0);
                        }
                    }
                }
                continue;
            }
            /* H-02 teacher overlap */
            if (m_h02 != C_MODE_OFF && items_share_teacher(sa, sb)) {
                if (m_h02 == C_MODE_HARD) ev->hard++;
                else ev->soft += planc_constraint_weight(inst, "H-02", 1e4);
                if (rep) planc_report_add(rep, "error", "TEACHER_OVERLAP", "H-02", 0, sa->id, inst->days[assign[i].day], "Double affectation d'un enseignant.");
            }
            /* H-03 room overlap */
            if (m_h03 != C_MODE_OFF && rooms_conflict(inst, assign[i].room_idx, assign[j].room_idx)) {
                if (m_h03 == C_MODE_HARD) ev->hard++;
                else ev->soft += planc_constraint_weight(inst, "H-03", 1e4);
                if (rep) planc_report_add(rep, "error", "ROOM_OVERLAP", "H-03", 0, inst->rooms[assign[i].room_idx].id, inst->days[assign[i].day], "Double occupation d'une salle.");
            }
            /* H-04 leaf overlap */
            if (m_h04 != C_MODE_OFF && items_share_leaf(ia, ib)) {
                if (m_h04 == C_MODE_HARD) ev->hard++;
                else ev->soft += planc_constraint_weight(inst, "H-04", 1e4);
                if (rep) planc_report_add(rep, "error", "LEAF_OVERLAP", "H-04", 0, sa->id, inst->days[assign[i].day], "Chevauchement pour un groupe/section/classe.");
            }
            /* H-05 cohort overlap */
            if (m_h05 != C_MODE_OFF && items_share_cohort(ia, ib)) {
                int max_sz = 0;
                for (int ca = 0; ca < ia->n_cohorts; ca++)
                    for (int cb = 0; cb < ib->n_cohorts; cb++)
                        if (ia->cohorts[ca] == ib->cohorts[cb] && inst->cohorts[ia->cohorts[ca]].size > max_sz)
                            max_sz = inst->cohorts[ia->cohorts[ca]].size;
                if (m_h05 == C_MODE_HARD && max_sz >= h05_thresh) ev->hard++;
                else ev->soft += planc_constraint_weight(inst, "H-05", 1e4);
                if (rep) planc_report_add(rep, "error", "COHORT_OVERLAP", "H-05", 0, sa->id, inst->days[assign[i].day], "Conflit pour une cohorte AJAC.");
            }
        }
    }

    /* Links: H-17, H-18, H-19 */
    for (int l = 0; l < inst->n_links; l++) {
        const service_link_t *lk = &inst->links[l];
        for (int a = 0; a < n; a++) {
            if (inst->tt_items[a].service_idx != lk->svc_a) continue;
            if (lk->occ_a > 0 && inst->tt_items[a].occurrence != lk->occ_a) continue;
            for (int b = 0; b < n; b++) {
                if (inst->tt_items[b].service_idx != lk->svc_b) continue;
                if (lk->occ_b > 0 && inst->tt_items[b].occurrence != lk->occ_b) continue;
                if (assign[a].day < 0 || assign[b].day < 0) continue;
                if (lk->kind == LINK_SIMULTANEOUS && m_h17 != C_MODE_OFF) {
                    if (assign[a].day != assign[b].day || assign[a].start_tick != assign[b].start_tick) {
                        if (m_h17 == C_MODE_HARD) ev->hard++; else ev->soft += 1000.0;
                    }
                } else if (lk->kind == LINK_NEVER_SIMULTANEOUS && m_h18 != C_MODE_OFF) {
                    if (assign[a].day == assign[b].day &&
                        planc_intervals_overlap(assign[a].start_tick, assign[a].end_tick, assign[b].start_tick, assign[b].end_tick)) {
                        if (m_h18 == C_MODE_HARD) ev->hard++; else ev->soft += 1000.0;
                    }
                } else if (lk->kind == LINK_PRECEDENCE && m_h19 != C_MODE_OFF) {
                    if (assign[a].day > assign[b].day ||
                        (assign[a].day == assign[b].day && assign[a].end_tick > assign[b].start_tick)) {
                        if (m_h19 == C_MODE_HARD) ev->hard++; else ev->soft += 100.0;
                    }
                }
            }
        }
    }

    /* Per-item hard/soft room, availability & calendar checks + S-01, S-07, S-09, S-10, S-18, S-23 */
    for (int i = 0; i < n; i++) {
        if (assign[i].day < 0 || assign[i].room_idx < 0) continue;
        const tt_item_t *it = &inst->tt_items[i];
        const service_t *sv = &inst->services[it->service_idx];
        const class_t *cl = &inst->classes[sv->j_idx];
        const room_t *rm = &inst->rooms[assign[i].room_idx];
        int d = assign[i].day;
        int t0 = assign[i].start_tick;
        int t1 = assign[i].end_tick;

        if (m_h06 != C_MODE_OFF && (double)sv->size > (1.0 + h06_eps) * (double)rm->capacity) {
            if (m_h06 == C_MODE_HARD) ev->hard++;
            else ev->c_h06 += w_h06;
            if (rep) planc_report_add(rep, m_h06 == C_MODE_HARD ? "error" : "warning", "H06_CAPACITY", "H-06", 0, sv->id, rm->id, "Capacite de salle depassee.");
        }
        if (m_h07 != C_MODE_OFF && !tt_room_matches_types(rm, sv->room_types, sv->n_room_types)) {
            if (m_h07 == C_MODE_HARD) ev->hard++;
            else ev->c_h07 += w_h07;
            if (rep) planc_report_add(rep, m_h07 == C_MODE_HARD ? "error" : "warning", "H07_ROOM_TYPE", "H-07", 0, sv->id, rm->id, "Type de salle incompatible.");
        }
        if (m_h08 != C_MODE_OFF && !tt_room_has_equip(rm, sv->equip_req)) {
            if (m_h08 == C_MODE_HARD) ev->hard++;
            else ev->c_h08 += w_h08;
            if (rep) planc_report_add(rep, m_h08 == C_MODE_HARD ? "error" : "warning", "H08_EQUIP", "H-08", 0, sv->id, rm->id, "Equipement requis absent dans la salle.");
        }
        if (m_h09 != C_MODE_OFF) {
            for (int k = 0; k < sv->n_teachers; k++) {
                if (!planc_span_teacher_avail(inst, sv->teachers[k], it->grid_idx, d, t0, t1, NULL)) {
                    if (m_h09 == C_MODE_HARD) ev->hard++;
                    else ev->c_h09 += w_h09;
                    if (rep) planc_report_add(rep, m_h09 == C_MODE_HARD ? "error" : "warning", "H09_TEACHER_AVAIL", "H-09", 0, inst->teachers[sv->teachers[k]].id, inst->days[d], "Enseignant indisponible sur ce creneau.");
                }
            }
        }
        if (m_h10 != C_MODE_OFF && !planc_span_room_avail(inst, assign[i].room_idx, it->grid_idx, d, t0, t1)) {
            if (m_h10 == C_MODE_HARD) ev->hard++;
            else ev->c_h10 += w_h10;
            if (rep) planc_report_add(rep, m_h10 == C_MODE_HARD ? "error" : "warning", "H10_ROOM_AVAIL", "H-10", 0, rm->id, inst->days[d], "Salle indisponible.");
        }
        if (m_h11 != C_MODE_OFF) {
            for (int li = 0; li < it->n_leaves; li++) {
                if (!planc_span_leaf_avail(inst, it->leaves[li], it->grid_idx, d, t0, t1)) {
                    if (m_h11 == C_MODE_HARD) ev->hard++;
                    else ev->c_h11 += w_h11;
                    if (rep) planc_report_add(rep, m_h11 == C_MODE_HARD ? "error" : "warning", "H11_GROUP_AVAIL", "H-11", 0, cl->j, inst->days[d], "Public indisponible.");
                    break;
                }
            }
        }
        if (m_h12 != C_MODE_OFF && tt_span_forbidden(inst, d, t0, t1, cl)) {
            if (m_h12 == C_MODE_HARD) ev->hard++;
            else ev->c_h12 += w_h12;
            if (rep) planc_report_add(rep, m_h12 == C_MODE_HARD ? "error" : "warning", "H12_FORBIDDEN", "H-12", 0, sv->id, inst->days[d], "Creneau interdit.");
        }
        if (m_h13 != C_MODE_OFF && it->grid_idx >= 0 && it->grid_idx < inst->n_grids) {
            const time_grid_t *g = &inst->grids[it->grid_idx];
            if ((g->n_slots > 0 && t1 > g->slots[g->n_slots - 1].end_tick) || tt_crosses_break(g, t0, t1)) {
                if (m_h13 == C_MODE_HARD) ev->hard++;
                else ev->c_h13 += w_h13;
                if (rep) planc_report_add(rep, m_h13 == C_MODE_HARD ? "error" : "warning", "H13_BREAK_CROSS", "H-13", 0, sv->id, inst->days[d], "Seance hors grille ou coupe une pause.");
            }
        }
        if (m_h28 != C_MODE_OFF) {
            bool h28_bad = false;
            if (rm->reserved_for[0] && strcmp(rm->reserved_for, cl->j) != 0) h28_bad = true;
            if (sv->k_idx < 0 && cl->dedicated_room[0] && strcmp(rm->id, cl->dedicated_room) != 0) h28_bad = true;
            if (h28_bad) {
                if (m_h28 == C_MODE_HARD) ev->hard++;
                else ev->c_h28 += w_h28;
                if (rep) planc_report_add(rep, m_h28 == C_MODE_HARD ? "error" : "warning", "H28_DEDICATED_ROOM", "H-28", 0, cl->j, rm->id, "Salle attitree ou reservee non respectee.");
            }
        }

        if (w_s01 > 0.0) {
            int wp = 0;
            for (int k = 0; k < sv->n_teachers; k++) {
                int p0 = 0;
                planc_span_teacher_avail(inst, sv->teachers[k], it->grid_idx, d, t0, t1, &p0);
                wp += p0;
            }
            ev->c_s01 += w_s01 * wp;
        }
        if (w_s07 > 0.0) {
            double slot_pen = 0.0;
            if (d == inst->n_days - 1 && inst->n_days >= 6) slot_pen += 2.0; /* Saturday */
            if (assign[i].start_tick * inst->tick_minutes >= 15 * 60 + 30) slot_pen += 1.0; /* Late afternoon */
            ev->c_s07 += w_s07 * slot_pen * (sv->size > 0 ? sv->size / 20.0 : 1.0);
        }
        if (w_s23 > 0.0 && d >= inst->n_days - 2 && assign[i].start_tick * inst->tick_minutes >= 14 * 60) {
            ev->c_s23 += w_s23;
        }
        if (w_s09 > 0.0) {
            for (int k = 0; k < sv->n_teachers; k++) {
                const teacher_t *tc = &inst->teachers[sv->teachers[k]];
                if (tc->preferred_room[0] && strcmp(rm->id, tc->preferred_room) != 0) ev->c_s09 += w_s09;
                else if (tc->preferred_building[0] && rm->building_idx >= 0 &&
                         strcmp(inst->buildings[rm->building_idx].id, tc->preferred_building) != 0) ev->c_s09 += w_s09 * 0.5;
            }
        }
        if (w_s10 > 0.0 && rm->capacity > 0) {
            double excess = (double)rm->capacity - 1.5 * (double)sv->size;
            if (excess > 0.0) ev->c_s10 += w_s10 * (excess / (double)rm->capacity);
        }
        if (w_s18 > 0.0 && warm_start && i < warm_start->n_tt_assign) {
            const tt_assign_t *wa = &warm_start->tt_assign[i];
            if (wa->day >= 0 && (wa->day != d || wa->start_tick != assign[i].start_tick)) ev->c_s18 += w_s18;
            else if (wa->room_idx >= 0 && wa->room_idx != assign[i].room_idx) ev->c_s18 += w_s18 * 0.3;
        }
    }

    /* Per-service spread & room stability: H-20, H-21, H-31, S-05, S-06 */
    for (int s = 0; s < inst->n_services; s++) {
        if (inst->services[s].H <= 1) continue;
        int day_cnt[PLANC_MAX_DAYS] = {0};
        int rooms_used[16], n_ru = 0;
        int distinct_days = 0;
        for (int i = 0; i < n; i++) {
            if (inst->tt_items[i].service_idx != s || assign[i].day < 0) continue;
            int d = assign[i].day;
            if (day_cnt[d] == 0) distinct_days++;
            day_cnt[d]++;
            bool seen_r = false;
            for (int r = 0; r < n_ru; r++) if (rooms_used[r] == assign[i].room_idx) { seen_r = true; break; }
            if (!seen_r && n_ru < 16) rooms_used[n_ru++] = assign[i].room_idx;
        }
        for (int d = 0; d < inst->n_days; d++) {
            if (m_h20 != C_MODE_OFF && day_cnt[d] > h20_kmax) {
                if (m_h20 == C_MODE_HARD) ev->hard += (day_cnt[d] - h20_kmax);
                else ev->soft += 1000.0 * (day_cnt[d] - h20_kmax);
            }
            if (m_h21 == C_MODE_HARD && day_cnt[d] > 1) ev->hard += (day_cnt[d] - 1);
        }
        int target_days = inst->services[s].H < inst->n_days ? inst->services[s].H : inst->n_days;
        if (w_s05 > 0.0 && distinct_days < target_days) {
            ev->c_s05 += w_s05 * (double)(target_days - distinct_days);
        }
        if (n_ru > 1) {
            if (m_h31 == C_MODE_HARD) ev->hard += (n_ru - 1);
            else if (w_s06 > 0.0) ev->c_s06 += w_s06 * (double)(n_ru - 1);
        }
    }

    /* Per-leaf daily metrics: H-24, S-02, S-04, S-11, S-12, S-15, S-22 */
    for (int lf = 0; lf < inst->n_leaves; lf++) {
        int day_mins[PLANC_MAX_DAYS] = {0};
        int total_mins = 0, morn_cnt = 0, aft_cnt = 0;
        for (int d = 0; d < inst->n_days; d++) {
            int starts[32], ends[32], bldgs[32], cnt = 0;
            int morn = 0, aft = 0;
            for (int i = 0; i < n; i++) {
                if (assign[i].day != d) continue;
                bool has_lf = false;
                for (int k = 0; k < inst->tt_items[i].n_leaves; k++) {
                    if (inst->tt_items[i].leaves[k] == lf) { has_lf = true; break; }
                }
                if (!has_lf) continue;
                int dur_m = (assign[i].end_tick - assign[i].start_tick) * inst->tick_minutes;
                day_mins[d] += dur_m;
                total_mins += dur_m;
                if (assign[i].start_tick * inst->tick_minutes < 13 * 60) { morn++; morn_cnt++; }
                else { aft++; aft_cnt++; }
                if (cnt < 32) {
                    starts[cnt] = assign[i].start_tick;
                    ends[cnt] = assign[i].end_tick;
                    bldgs[cnt] = assign[i].room_idx >= 0 ? inst->rooms[assign[i].room_idx].building_idx : -1;
                    cnt++;
                }
            }
            if (m_h24 != C_MODE_OFF && day_mins[d] > h24_max_min) {
                if (m_h24 == C_MODE_HARD) ev->hard++;
                else ev->soft += 1000.0;
            }
            if (w_s15 > 0.0 && day_mins[d] > 360) ev->c_s15 += w_s15 * ((day_mins[d] - 360) / 60.0);
            if (w_s12 > 0.0) {
                if (morn == 1) ev->c_s12 += w_s12;
                if (aft == 1) ev->c_s12 += w_s12;
            }
            if (cnt > 1) {
                /* Sort intervals by start_tick */
                for (int a = 0; a < cnt - 1; a++) {
                    for (int b = a + 1; b < cnt; b++) {
                        if (starts[b] < starts[a]) {
                            int ts = starts[a]; starts[a] = starts[b]; starts[b] = ts;
                            int te = ends[a]; ends[a] = ends[b]; ends[b] = te;
                            int tb = bldgs[a]; bldgs[a] = bldgs[b]; bldgs[b] = tb;
                        }
                    }
                }
                for (int a = 0; a < cnt - 1; a++) {
                    int gap_min = (starts[a + 1] - ends[a]) * inst->tick_minutes;
                    if (w_s02 > 0.0 && gap_min > 45 && !(ends[a] * inst->tick_minutes <= 12 * 60 + 30 && starts[a + 1] * inst->tick_minutes >= 13 * 60 + 45)) {
                        ev->c_s02 += w_s02 * (inst->leaves[lf].size > 0 ? inst->leaves[lf].size / 20.0 : 1.0);
                    }
                    if (w_s11 > 0.0 && gap_min <= 45 && bldgs[a] >= 0 && bldgs[a + 1] >= 0 && bldgs[a] != bldgs[a + 1]) {
                        ev->c_s11 += w_s11;
                    }
                }
            }
        }
        if (w_s04 > 0.0 && inst->n_days > 0) {
            double avg = (double)total_mins / (double)inst->n_days;
            for (int d = 0; d < inst->n_days; d++)
                ev->c_s04 += w_s04 * fabs((double)day_mins[d] - avg) / 60.0;
        }
        if (w_s22 > 0.0) ev->c_s22 += w_s22 * abs(morn_cnt - aft_cnt);
    }

    /* Per-teacher metrics: H-14, H-29, S-03, S-08, S-16, S-21 */
    for (int t = 0; t < inst->n_teachers; t++) {
        const teacher_t *tc = &inst->teachers[t];
        int week_min = 0, pres_days = 0;
        int day_mins[PLANC_MAX_DAYS] = {0};
        for (int d = 0; d < inst->n_days; d++) {
            int starts[32], ends[32], cnt = 0;
            for (int i = 0; i < n; i++) {
                if (assign[i].day != d) continue;
                const service_t *sv = &inst->services[inst->tt_items[i].service_idx];
                bool has_t = false;
                for (int k = 0; k < sv->n_teachers; k++) if (sv->teachers[k] == t) { has_t = true; break; }
                if (!has_t) continue;
                int dur_m = (assign[i].end_tick - assign[i].start_tick) * inst->tick_minutes;
                day_mins[d] += dur_m;
                week_min += dur_m;
                if (cnt < 32) { starts[cnt] = assign[i].start_tick; ends[cnt] = assign[i].end_tick; cnt++; }
            }
            if (cnt > 0) pres_days++;
            if (m_h14 != C_MODE_OFF && day_mins[d] > tc->max_day_min) {
                if (m_h14 == C_MODE_HARD) ev->hard++;
                else ev->soft += 1000.0;
            }
            if (cnt > 1 && (w_s03 > 0.0 || w_s21 > 0.0)) {
                for (int a = 0; a < cnt - 1; a++) {
                    for (int b = a + 1; b < cnt; b++) {
                        if (starts[b] < starts[a]) {
                            int ts = starts[a]; starts[a] = starts[b]; starts[b] = ts;
                            int te = ends[a]; ends[a] = ends[b]; ends[b] = te;
                        }
                    }
                }
                for (int a = 0; a < cnt - 1; a++) {
                    int gap_min = (starts[a + 1] - ends[a]) * inst->tick_minutes;
                    if (gap_min > 45 && !(ends[a] * inst->tick_minutes <= 12 * 60 + 30 && starts[a + 1] * inst->tick_minutes >= 13 * 60 + 45)) {
                        double mult = tc->is_vacataire ? 2.0 : 1.0;
                        ev->c_s03 += w_s03 * mult;
                        if (tc->is_vacataire) ev->c_s21 += w_s21;
                    }
                }
            }
        }
        if (m_h14 != C_MODE_OFF && week_min > tc->max_week_min) {
            if (m_h14 == C_MODE_HARD) ev->hard++; else ev->soft += 1000.0;
        }
        if (m_h29 != C_MODE_OFF && tc->is_vacataire && pres_days > tc->max_days) {
            if (m_h29 == C_MODE_HARD) ev->hard += (pres_days - tc->max_days);
            else ev->soft += 1000.0 * (pres_days - tc->max_days);
        }
        if (w_s08 > 0.0 && pres_days > 0) {
            double mult = tc->is_vacataire ? 3.0 : 1.0;
            ev->c_s08 += w_s08 * mult * pres_days;
            if (tc->is_vacataire) ev->c_s21 += w_s21 * pres_days;
        }
        if (w_s16 > 0.0 && inst->n_days > 0) {
            double avg = (double)week_min / (double)inst->n_days;
            for (int d = 0; d < inst->n_days; d++)
                ev->c_s16 += w_s16 * fabs((double)day_mins[d] - avg) / 60.0;
        }
    }

    ev->soft += ev->c_h06 + ev->c_h07 + ev->c_h08 + ev->c_h09 + ev->c_h10 +
                ev->c_h11 + ev->c_h12 + ev->c_h13 + ev->c_h28 +
                ev->c_s01 + ev->c_s02 + ev->c_s03 + ev->c_s04 + ev->c_s05 + ev->c_s06 +
                ev->c_s07 + ev->c_s08 + ev->c_s09 + ev->c_s10 + ev->c_s11 + ev->c_s12 +
                ev->c_s15 + ev->c_s16 + ev->c_s18 + ev->c_s21 + ev->c_s22 + ev->c_s23;
}

planc_status planc_evaluate_timetable(const planc_instance *inst, const planc_solution *sol, planc_report *rep) {
    tt_eval_t ev;
    eval_tt_core(inst, sol->tt_assign, NULL, &ev, rep);
    rep->hard_violations = ev.hard;
    rep->soft_cost = ev.soft;
    rep->valid = (ev.hard == 0);
    strcpy(rep->outcome, rep->valid ? "SOLVED_FEASIBLE" : "RELAXED_INVALID");

    const char *ids[27] = {
        "H-06","H-07","H-08","H-09","H-10","H-11","H-12","H-13","H-28",
        "S-01","S-02","S-03","S-04","S-05","S-06","S-07","S-08","S-09","S-10","S-11","S-12","S-15","S-16","S-18","S-21","S-22","S-23"
    };
    double vals[27] = {
        ev.c_h06,ev.c_h07,ev.c_h08,ev.c_h09,ev.c_h10,ev.c_h11,ev.c_h12,ev.c_h13,ev.c_h28,
        ev.c_s01,ev.c_s02,ev.c_s03,ev.c_s04,ev.c_s05,ev.c_s06,ev.c_s07,ev.c_s08,ev.c_s09,ev.c_s10,ev.c_s11,ev.c_s12,ev.c_s15,ev.c_s16,ev.c_s18,ev.c_s21,ev.c_s22,ev.c_s23
    };
    rep->c_breakdown = calloc(27, sizeof(*rep->c_breakdown));
    for (int k = 0; k < 27; k++) {
        if (vals[k] > 0.0) {
            strcpy(rep->c_breakdown[rep->n_breakdown].id, ids[k]);
            rep->c_breakdown[rep->n_breakdown].engine_cost = vals[k];
            rep->c_breakdown[rep->n_breakdown].verifier_cost = vals[k];
            rep->n_breakdown++;
        }
    }
    return PLANC_OK;
}

/* ---------- Timetable Solver ---------- */
static double composite_score(const tt_eval_t *e) {
    return (double)e->hard * 1e6 + e->soft;
}

planc_status planc_solve_timetable(planc_instance *inst, const planc_params *prm,
                                   const planc_solution *warm_start,
                                   planc_progress_cb cb, void *user,
                                   planc_solution **out) {
    *out = NULL;
    double t_start = planc_now_seconds();
    double limit_s = (prm->time_limit_s > 0.0) ? prm->time_limit_s : 20.0;

    build_tt_domains(inst);
    planc_report *vrep = planc_report_new();
    planc_status vst = planc_validate_internal(inst, vrep);
    if (vst == PLANC_E_PROVEN_INFEASIBLE && !prm->relaxed) {
        planc_free_report(vrep);
        return PLANC_E_PROVEN_INFEASIBLE;
    }
    planc_free_report(vrep);

    int n = inst->n_tt_items;
    tt_assign_t *cur = (tt_assign_t *)calloc((size_t)n + 1, sizeof(tt_assign_t));
    tt_assign_t *best = (tt_assign_t *)calloc((size_t)n + 1, sizeof(tt_assign_t));
    for (int i = 0; i < n; i++) {
        cur[i].item_idx = i;
        cur[i].day = -1; cur[i].slot_idx = -1; cur[i].room_idx = -1;
        const service_t *sv = &inst->services[inst->tt_items[i].service_idx];
        cur[i].n_teachers = sv->n_teachers;
        for (int k = 0; k < sv->n_teachers; k++) cur[i].teachers[k] = sv->teachers[k];
    }

    planc_rng rng;
    planc_rng_seed(&rng, prm->seed);

    /* Order items by MRV (smallest domain, locks first, largest size) */
    int *order = (int *)malloc((size_t)(n + 1) * sizeof(int));
    for (int i = 0; i < n; i++) order[i] = i;
    for (int a = 0; a < n - 1; a++) {
        for (int b = a + 1; b < n; b++) {
            const tt_item_t *ia = &inst->tt_items[order[a]];
            const tt_item_t *ib = &inst->tt_items[order[b]];
            bool la = (ia->lock_day >= 0 || ia->lock_room >= 0);
            bool lb = (ib->lock_day >= 0 || ib->lock_room >= 0);
            bool swap_it = false;
            if (lb && !la) swap_it = true;
            else if (la == lb && ib->n_dom < ia->n_dom) swap_it = true;
            else if (la == lb && ib->n_dom == ia->n_dom && inst->services[ib->service_idx].size > inst->services[ia->service_idx].size) swap_it = true;
            if (swap_it) { int tmp = order[a]; order[a] = order[b]; order[b] = tmp; }
        }
    }

    /* Phase 1: Greedy Construction */
    if (cb) {
        planc_progress p = { "construct", 0.0, 0, 0.0, 0.0, 0 };
        cb(&p, user);
    }

    if (warm_start && warm_start->n_tt_assign == n) {
        memcpy(cur, warm_start->tt_assign, (size_t)n * sizeof(tt_assign_t));
    } else {
        for (int oi = 0; oi < n; oi++) {
            int i = order[oi];
            const tt_item_t *it = &inst->tt_items[i];
            if (it->n_dom == 0) continue;
            int best_d = -1;
            double best_sc = 1e18;
            int ties = 0;
            for (int di = 0; di < it->n_dom; di++) {
                const tt_domain_opt_t *opt = &it->dom[di];
                /* Fast conflict check against already placed items */
                long h_add = 0;
                const service_t *sa = &inst->services[it->service_idx];
                for (int pi = 0; pi < oi; pi++) {
                    int j = order[pi];
                    if (cur[j].day != opt->day) continue;
                    if (!planc_intervals_overlap(opt->start_tick, opt->end_tick, cur[j].start_tick, cur[j].end_tick)) continue;
                    const tt_item_t *ib = &inst->tt_items[j];
                    const service_t *sb = &inst->services[ib->service_idx];
                    if (items_share_teacher(sa, sb)) h_add++;
                    if (rooms_conflict(inst, opt->room_idx, cur[j].room_idx)) h_add++;
                    if (items_share_leaf(it, ib)) h_add++;
                    if (items_share_cohort(it, ib)) h_add++;
                }
                double sc = (double)h_add * 1e6 + opt->base_cost + (double)(inst->rooms[opt->room_idx].capacity - sa->size) * 0.01 + opt->slot_idx * 0.1;
                if (sc < best_sc - 1e-9) {
                    best_sc = sc; best_d = di; ties = 1;
                } else if (fabs(sc - best_sc) < 1e-9) {
                    ties++;
                    if (planc_rng_bound(&rng, (uint32_t)ties) == 0) best_d = di;
                }
            }
            if (best_d >= 0) {
                cur[i].day = it->dom[best_d].day;
                cur[i].slot_idx = it->dom[best_d].slot_idx;
                cur[i].start_tick = it->dom[best_d].start_tick;
                cur[i].end_tick = it->dom[best_d].end_tick;
                cur[i].room_idx = it->dom[best_d].room_idx;
            }
        }
    }

    tt_eval_t cur_ev, best_ev;
    eval_tt_core(inst, cur, warm_start, &cur_ev, NULL);
    best_ev = cur_ev;
    memcpy(best, cur, (size_t)n * sizeof(tt_assign_t));

    /* Phase 2 & 3: Repair + SA / LAHC Optimization */
    double last_cb = t_start;
    long iter = 0;
    double temp = 40.0;
    double cooling = 0.9992;
    #define LAHC_LEN 50
    double lahc_hist[LAHC_LEN];
    for (int k = 0; k < LAHC_LEN; k++) lahc_hist[k] = composite_score(&cur_ev);
    const char *stop_reason = "converged";

    while (n > 0) {
        double now = planc_now_seconds();
        double elapsed = now - t_start;
        if (prm->max_iterations > 0 && iter >= prm->max_iterations) { stop_reason = "max_iterations"; break; }
        if (elapsed >= limit_s) { stop_reason = "time_limit"; break; }
        if (inst->cancel_requested) { stop_reason = "cancelled"; break; }
        if (prm->stop_at_feasible && best_ev.hard == 0) { stop_reason = "stop_at_feasible"; break; }
        if (prm->target_cost >= 0.0 && best_ev.hard == 0 && best_ev.soft <= prm->target_cost) { stop_reason = "target_cost"; break; }
        if (prm->max_iterations <= 0 && iter >= 20000 && best_ev.hard == 0 && prm->time_limit_s <= 0.0) { stop_reason = "converged"; break; }

        if (cb && (now - last_cb >= 0.35)) {
            last_cb = now;
            planc_progress p = {
                cur_ev.hard > 0 ? "repair" : "optimize",
                elapsed, cur_ev.hard, cur_ev.soft, best_ev.soft, iter
            };
            cb(&p, user);
        }
        iter++;

        int idx = (int)planc_rng_bound(&rng, (uint32_t)n);
        const tt_item_t *it = &inst->tt_items[idx];
        if (it->n_dom <= 1) continue;

        /* 25% Swap two items, 75% Move single item */
        bool do_swap = (n >= 2 && planc_rng_bound(&rng, 4) == 0);
        if (!do_swap) {
            int d_idx = (int)planc_rng_bound(&rng, (uint32_t)it->n_dom);
            tt_assign_t old_a = cur[idx];
            const tt_domain_opt_t *opt = &it->dom[d_idx];
            if (old_a.day == opt->day && old_a.start_tick == opt->start_tick && old_a.room_idx == opt->room_idx) continue;

            cur[idx].day = opt->day;
            cur[idx].slot_idx = opt->slot_idx;
            cur[idx].start_tick = opt->start_tick;
            cur[idx].end_tick = opt->end_tick;
            cur[idx].room_idx = opt->room_idx;

            tt_eval_t nxt;
            eval_tt_core(inst, cur, warm_start, &nxt, NULL);

            bool accept = false;
            if (cur_ev.hard > 0) {
                accept = (nxt.hard < cur_ev.hard) ||
                         (nxt.hard == cur_ev.hard && nxt.soft <= cur_ev.soft + 5.0);
            } else {
                if (nxt.hard == 0 || prm->relaxed) {
                    double d_cur = composite_score(&cur_ev);
                    double d_nxt = composite_score(&nxt);
                    if (prm->metaheuristic == 1) {
                        int v = (int)(iter % LAHC_LEN);
                        if (d_nxt <= lahc_hist[v] || d_nxt <= d_cur) {
                            accept = true;
                        }
                        if (d_cur < lahc_hist[v]) lahc_hist[v] = d_cur;
                    } else {
                        double delta = d_nxt - d_cur;
                        if (delta <= 0.0 || planc_rng_double(&rng) < exp(-delta / temp)) accept = true;
                    }
                }
            }
            if (accept) {
                cur_ev = nxt;
                if (nxt.hard < best_ev.hard || (nxt.hard == best_ev.hard && nxt.soft < best_ev.soft)) {
                    best_ev = nxt;
                    memcpy(best, cur, (size_t)n * sizeof(tt_assign_t));
                }
            } else {
                cur[idx] = old_a;
            }
        } else {
            int idx2 = (int)planc_rng_bound(&rng, (uint32_t)n);
            if (idx == idx2) continue;
            const tt_item_t *it2 = &inst->tt_items[idx2];
            if (cur[idx].day < 0 || cur[idx2].day < 0) continue;
            /* Check if cur[idx]'s (day, tick, room) is in it2's domain and vice-versa */
            int d1 = -1, d2 = -1;
            for (int k = 0; k < it->n_dom; k++) {
                if (it->dom[k].day == cur[idx2].day && it->dom[k].start_tick == cur[idx2].start_tick && it->dom[k].room_idx == cur[idx2].room_idx) { d1 = k; break; }
            }
            for (int k = 0; k < it2->n_dom; k++) {
                if (it2->dom[k].day == cur[idx].day && it2->dom[k].start_tick == cur[idx].start_tick && it2->dom[k].room_idx == cur[idx].room_idx) { d2 = k; break; }
            }
            if (d1 < 0 || d2 < 0) continue;

            tt_assign_t o1 = cur[idx], o2 = cur[idx2];
            cur[idx].day = it->dom[d1].day; cur[idx].slot_idx = it->dom[d1].slot_idx;
            cur[idx].start_tick = it->dom[d1].start_tick; cur[idx].end_tick = it->dom[d1].end_tick; cur[idx].room_idx = it->dom[d1].room_idx;
            cur[idx2].day = it2->dom[d2].day; cur[idx2].slot_idx = it2->dom[d2].slot_idx;
            cur[idx2].start_tick = it2->dom[d2].start_tick; cur[idx2].end_tick = it2->dom[d2].end_tick; cur[idx2].room_idx = it2->dom[d2].room_idx;

            tt_eval_t nxt;
            eval_tt_core(inst, cur, warm_start, &nxt, NULL);
            double d_cur = composite_score(&cur_ev);
            double d_nxt = composite_score(&nxt);
            bool accept = (nxt.hard <= cur_ev.hard) && (d_nxt <= d_cur || (cur_ev.hard == 0 && nxt.hard == 0 && planc_rng_double(&rng) < exp(-(d_nxt - d_cur) / temp)));
            if (accept) {
                cur_ev = nxt;
                if (nxt.hard < best_ev.hard || (nxt.hard == best_ev.hard && nxt.soft < best_ev.soft)) {
                    best_ev = nxt;
                    memcpy(best, cur, (size_t)n * sizeof(tt_assign_t));
                }
            } else {
                cur[idx] = o1; cur[idx2] = o2;
            }
        }
        temp *= cooling;
        if (temp < 0.05) temp = 15.0; /* Reheat */
    }

    free(order);
    free(cur);

    /* Build final solution */
    planc_solution *sol = (planc_solution *)calloc(1, sizeof(planc_solution));
    sol->problem = PLANC_PB_TIMETABLE;
    sol->seed = prm->seed;
    sol->elapsed_s = planc_now_seconds() - t_start;
    sol->time_limit_s = limit_s;
    sol->iterations = iter;
    sol->max_iterations = prm->max_iterations;
    sol->threads = 1;
    sol->n_tt_assign = n;
    sol->tt_assign = best;
    strcpy(sol->stop_reason, stop_reason);
    sol->hard_violations = best_ev.hard;
    sol->soft_cost = best_ev.soft;
    sol->valid = (best_ev.hard == 0);
    sol->optimal = false;
    strcpy(sol->outcome, sol->valid ? "SOLVED_FEASIBLE" : (prm->relaxed ? "RELAXED_INVALID" : "NO_SOLUTION_FOUND"));

    sol->eval_report = planc_report_new();
    planc_evaluate_timetable(inst, sol, sol->eval_report);

    /* Mandatory independent verification */
    planc_verify_independent(inst, sol, &sol->verify_report);
    if (sol->verify_report && !sol->verify_report->valid) {
        sol->valid = false;
        if (strcmp(sol->outcome, "SOLVED_FEASIBLE") == 0) strcpy(sol->outcome, "RELAXED_INVALID");
    }

    *out = sol;
    if (inst->cancel_requested) return PLANC_E_CANCELLED;
    if (!sol->valid && !prm->relaxed) return PLANC_E_NO_SOLUTION;
    return PLANC_OK;
}

/* ---------- Interactive Move Options & Apply Move ---------- */
planc_status planc_move_options_tt(const planc_instance *inst, const planc_solution *sol, int item_idx, planc_report *rep) {
    if (!inst || !sol || item_idx < 0 || item_idx >= inst->n_tt_items) return PLANC_E_REF;
    if (inst->n_tt_items > 0 && inst->tt_items[0].dom == NULL) {
        build_tt_domains((planc_instance *)inst);
    }
    const tt_item_t *it = &inst->tt_items[item_idx];
    tt_eval_t base_ev;
    eval_tt_core(inst, sol->tt_assign, NULL, &base_ev, NULL);

    tt_assign_t *tmp = (tt_assign_t *)malloc((size_t)inst->n_tt_items * sizeof(tt_assign_t));
    memcpy(tmp, sol->tt_assign, (size_t)inst->n_tt_items * sizeof(tt_assign_t));

    cJSON *opts = cJSON_CreateArray();
    for (int d = 0; d < inst->n_days; d++) {
        if (it->grid_idx < 0 || it->grid_idx >= inst->n_grids) continue;
        const time_grid_t *g = &inst->grids[it->grid_idx];
        for (int sl = 0; sl < g->n_slots; sl++) {
            int t0 = g->slots[sl].start_tick;
            int t1 = t0 + it->duration_ticks;
            if (g->n_slots > 0 && t1 > g->slots[g->n_slots - 1].end_tick) continue;
            for (int r = 0; r < inst->n_rooms; r++) {
                if (!inst->rooms[r].active) continue;
                /* Check if (d, t0, r) is in domain */
                bool in_dom = false;
                for (int k = 0; k < it->n_dom; k++) {
                    if (it->dom[k].day == d && it->dom[k].start_tick == t0 && it->dom[k].room_idx == r) {
                        in_dom = true; break;
                    }
                }
                const char *status = "red";
                const char *reason = "Combinaison non admissible (capacite/type/disponibilite/verrou).";
                double delta = 0.0;
                if (in_dom) {
                    tmp[item_idx].day = d;
                    tmp[item_idx].slot_idx = sl;
                    tmp[item_idx].start_tick = t0;
                    tmp[item_idx].end_tick = t1;
                    tmp[item_idx].room_idx = r;
                    tt_eval_t nev;
                    eval_tt_core(inst, tmp, NULL, &nev, NULL);
                    delta = nev.soft - base_ev.soft;
                    if (nev.hard > base_ev.hard || (base_ev.hard == 0 && nev.hard > 0)) {
                        status = "red";
                        reason = "Conflit enseignant, salle, groupe, H-28 ou cohorte AJAC.";
                    } else if (delta > 0.01) {
                        status = "orange";
                        reason = "Valide mais augmente la penalite souple.";
                    } else {
                        status = "green";
                        reason = "Position valide.";
                    }
                }
                cJSON *o = cJSON_CreateObject();
                cJSON_AddStringToObject(o, "day", inst->days[d]);
                char b0[16];
                planc_format_hhmm(t0 * inst->tick_minutes, b0, sizeof(b0));
                cJSON_AddStringToObject(o, "start", b0);
                cJSON_AddStringToObject(o, "room", inst->rooms[r].id);
                cJSON_AddStringToObject(o, "status", status);
                cJSON_AddNumberToObject(o, "delta", delta);
                cJSON_AddStringToObject(o, "reason", reason);
                cJSON_AddItemToArray(opts, o);
            }
        }
    }
    free(tmp);
    rep->extra_json = cJSON_CreateObject();
    cJSON_AddItemToObject(rep->extra_json, "options", opts);
    return PLANC_OK;
}

planc_status planc_apply_move_tt(const planc_instance *inst, planc_solution *sol, const cJSON *mv) {
    const cJSON *idx_j = cJSON_GetObjectItemCaseSensitive(mv, "item_index");
    const cJSON *dy_j = cJSON_GetObjectItemCaseSensitive(mv, "day");
    const cJSON *st_j = cJSON_GetObjectItemCaseSensitive(mv, "start");
    const cJSON *rm_j = cJSON_GetObjectItemCaseSensitive(mv, "room");
    if (!cJSON_IsNumber(idx_j) || !cJSON_IsString(dy_j) || !cJSON_IsString(st_j) || !cJSON_IsString(rm_j))
        return PLANC_E_SCHEMA;
    int idx = idx_j->valueint;
    if (idx < 0 || idx >= sol->n_tt_assign) return PLANC_E_REF;
    if (inst->n_tt_items > 0 && inst->tt_items[0].dom == NULL) {
        build_tt_domains((planc_instance *)inst);
    }
    int d = -1;
    for (int i = 0; i < inst->n_days; i++) if (strcmp(inst->days[i], dy_j->valuestring) == 0) { d = i; break; }
    int m0 = planc_parse_hhmm(st_j->valuestring);
    int r = planc_find_room(inst, rm_j->valuestring);
    if (d < 0 || m0 < 0 || r < 0) return PLANC_E_REF;

    int t0 = m0 / inst->tick_minutes;
    const tt_item_t *it = &inst->tt_items[idx];
    int sl = -1;
    if (it->grid_idx >= 0 && it->grid_idx < inst->n_grids) {
        for (int s = 0; s < inst->grids[it->grid_idx].n_slots; s++) {
            if (inst->grids[it->grid_idx].slots[s].start_tick == t0) { sl = s; break; }
        }
    }
    if (sl < 0) return PLANC_E_SCHEMA;
    bool in_dom = false;
    for (int k = 0; k < it->n_dom; k++) {
        if (it->dom[k].day == d && it->dom[k].start_tick == t0 && it->dom[k].room_idx == r) {
            in_dom = true; break;
        }
    }
    if (!in_dom) return PLANC_E_SCHEMA;

    tt_assign_t old_assign = sol->tt_assign[idx];
    long old_hard = sol->hard_violations;
    double old_soft = sol->soft_cost;
    bool old_valid = sol->valid;

    sol->tt_assign[idx].day = d;
    sol->tt_assign[idx].slot_idx = sl;
    sol->tt_assign[idx].start_tick = t0;
    sol->tt_assign[idx].end_tick = t0 + it->duration_ticks;
    sol->tt_assign[idx].room_idx = r;

    planc_report *new_eval = planc_report_new();
    planc_evaluate_timetable(inst, sol, new_eval);
    sol->hard_violations = new_eval->hard_violations;
    sol->soft_cost = new_eval->soft_cost;
    sol->valid = (sol->hard_violations == 0);
    strcpy(sol->outcome, sol->valid ? "SOLVED_FEASIBLE" : "RELAXED_INVALID");
    planc_report *new_ver = NULL;
    planc_verify_independent(inst, sol, &new_ver);

    if (!new_ver || !new_ver->valid || new_ver->locked_violations > 0 ||
        new_eval->hard_violations > old_hard || (old_valid && new_eval->hard_violations > 0)) {
        sol->tt_assign[idx] = old_assign;
        sol->hard_violations = old_hard;
        sol->soft_cost = old_soft;
        sol->valid = old_valid;
        strcpy(sol->outcome, old_valid ? "SOLVED_FEASIBLE" : "RELAXED_INVALID");
        planc_free_report(new_eval);
        if (new_ver) planc_free_report(new_ver);
        return PLANC_E_SCHEMA;
    }

    if (sol->eval_report) planc_free_report(sol->eval_report);
    sol->eval_report = new_eval;
    if (sol->verify_report) planc_free_report(sol->verify_report);
    sol->verify_report = new_ver;
    return PLANC_OK;
}
