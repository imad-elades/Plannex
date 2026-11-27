#include "internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static bool ex_room_matches(const room_t *r, const exam_t *ex, bool req_pmr) {
    if (!r->active || r->is_combined) return false;
    if (req_pmr && !r->accessible_pmr) return false;
    if (ex->n_room_types == 0) return true;
    for (int i = 0; i < ex->n_room_types; i++) {
        if (strcmp(ex->room_types[i], "any") == 0 || strcmp(ex->room_types[i], "") == 0) return true;
        for (int j = 0; j < r->n_types; j++)
            if (strcmp(ex->room_types[i], r->types[j]) == 0) return true;
    }
    return false;
}

static bool ex_teacher_avail_for_period(const planc_instance *inst, int t_idx, int p_idx) {
    if (!inst || t_idx < 0 || t_idx >= inst->n_teachers || p_idx < 0 || p_idx >= inst->n_periods) return true;
    int d = planc_iso_weekday_idx(inst, inst->periods[p_idx].date);
    if (d < 0) return true; /* Weekday not in teaching days array -> no restriction recorded */
    const teacher_t *tc = &inst->teachers[t_idx];
    if (!tc->avail_days[d]) return true;

    int t0 = inst->periods[p_idx].start_tick;
    int t1 = inst->periods[p_idx].end_tick;
    if (inst->n_grids > 0 && inst->grids[0].n_slots > 0) {
        return planc_span_teacher_avail(inst, t_idx, 0, d, t0, t1, NULL);
    }
    /* Standard 4-slot partition fallback when no teaching grid is provided in exam-only instance */
    int std_bounds[4][2] = {
        { (8 * 60 + 30) / inst->tick_minutes, (10 * 60 + 15) / inst->tick_minutes },
        { (10 * 60 + 15) / inst->tick_minutes, (12 * 60 + 15) / inst->tick_minutes },
        { (14 * 60) / inst->tick_minutes, (15 * 60 + 45) / inst->tick_minutes },
        { (15 * 60 + 45) / inst->tick_minutes, (18 * 60) / inst->tick_minutes },
    };
    bool matched_any = false;
    for (int sl = 0; sl < 4; sl++) {
        if (planc_intervals_overlap(t0, t1, std_bounds[sl][0], std_bounds[sl][1])) {
            matched_any = true;
            if (!planc_teacher_avail_at(inst, t_idx, d, sl, NULL)) return false;
        }
    }
    if (!matched_any) {
        size_t len = strlen(tc->avail_days[d]);
        bool all_zero = (len > 0);
        for (size_t k = 0; k < len; k++) {
            if (tc->avail_days[d][k] != '0') { all_zero = false; break; }
        }
        if (all_zero) return false;
    }
    return true;
}

static bool ex_period_allowed(const planc_instance *inst, int ev_idx, int p_idx) {
    const exam_event_t *ev = &inst->events[ev_idx];
    const exam_t *ex = &inst->exams[ev->exam_idx];
    if (p_idx < 0 || p_idx >= inst->n_periods) return false;
    if (inst->periods[p_idx].duration_min < ev->duration_min) return false;
    if (ex->n_allowed_periods > 0) {
        bool ok = false;
        for (int i = 0; i < ex->n_allowed_periods; i++)
            if (ex->allowed_periods[i] == p_idx) { ok = true; break; }
        if (!ok) return false;
    }
    /* EH-16: responsible teacher must be available on the actual weekday & all covered slots */
    if (ex->responsible_teacher_idx >= 0 &&
        planc_constraint_mode(inst, "EH-16", C_MODE_HARD) == C_MODE_HARD) {
        if (!ex_teacher_avail_for_period(inst, ex->responsible_teacher_idx, p_idx)) return false;
    }
    return true;
}

/* Build student conflict matrix N[a * nev + b] in O(sum_s deg(s)^2) instead of O(nev^2 * m) */
static int *build_conflict_matrix(const planc_instance *inst) {
    int nev = inst->n_events;
    int ns = inst->n_students;
    int *N = (int *)calloc((size_t)(nev * nev + 1), sizeof(int));
    if (!N || nev <= 0 || ns <= 0) return N;

    int *stu_cnt = (int *)calloc((size_t)ns, sizeof(int));
    int total_enr = 0;
    for (int a = 0; a < nev; a++) {
        for (int ia = 0; ia < inst->events[a].n_students; ia++) {
            int sa = inst->events[a].students[ia];
            if (sa >= 0 && sa < ns) { stu_cnt[sa]++; total_enr++; }
        }
    }
    int *stu_off = (int *)malloc((size_t)(ns + 1) * sizeof(int));
    int *stu_evs = (int *)malloc((size_t)(total_enr + 1) * sizeof(int));
    if (!stu_cnt || !stu_off || !stu_evs) {
        free(stu_cnt); free(stu_off); free(stu_evs);
        return N;
    }
    stu_off[0] = 0;
    for (int s = 0; s < ns; s++) stu_off[s + 1] = stu_off[s] + stu_cnt[s];
    memset(stu_cnt, 0, (size_t)ns * sizeof(int));
    for (int a = 0; a < nev; a++) {
        for (int ia = 0; ia < inst->events[a].n_students; ia++) {
            int sa = inst->events[a].students[ia];
            if (sa >= 0 && sa < ns) {
                stu_evs[stu_off[sa] + stu_cnt[sa]++] = a;
            }
        }
    }
    for (int s = 0; s < ns; s++) {
        int b0 = stu_off[s], b1 = stu_off[s + 1];
        for (int i = b0; i < b1; i++) {
            int ea = stu_evs[i];
            for (int j = i + 1; j < b1; j++) {
                int eb = stu_evs[j];
                if (ea != eb) {
                    N[ea * nev + eb]++;
                    N[eb * nev + ea]++;
                }
            }
        }
    }
    free(stu_cnt); free(stu_off); free(stu_evs);
    return N;
}

/* Assign rooms & seating + invigilators given ev_period[] */
static void assign_rooms_and_invig(const planc_instance *inst, const int *ev_period,
                                   seating_entry_t **out_seat, int *out_nseat,
                                   invig_entry_t **out_invig, int *out_ninvig,
                                   long *out_room_hard, double *out_room_soft) {
    int nev = inst->n_events;
    int nr = inst->n_rooms;
    int np = inst->n_periods;
    long r_hard = 0;
    double r_soft = 0.0;

    int max_seat = 0;
    for (int e = 0; e < nev; e++) max_seat += inst->events[e].n_students;
    seating_entry_t *seating = (seating_entry_t *)calloc((size_t)(max_seat + 1), sizeof(seating_entry_t));
    int n_seat = 0;

    int max_inv = np * nr * 6 + 16;
    invig_entry_t *invig = (invig_entry_t *)calloc((size_t)max_inv, sizeof(invig_entry_t));
    int n_inv = 0;

    bool eh06 = (planc_constraint_mode(inst, "EH-06", C_MODE_HARD) == C_MODE_HARD);
    bool eh13 = (planc_constraint_mode(inst, "EH-13", C_MODE_HARD) == C_MODE_HARD);
    bool eh14 = (planc_constraint_mode(inst, "EH-14", C_MODE_HARD) == C_MODE_HARD);
    bool eh15 = (planc_constraint_mode(inst, "EH-15", C_MODE_HARD) == C_MODE_HARD);
    double w_es08 = planc_constraint_mode(inst, "ES-08", C_MODE_SOFT) != C_MODE_OFF ? planc_constraint_weight(inst, "ES-08", 3.0) : 0.0;
    double w_es09 = planc_constraint_mode(inst, "ES-09", C_MODE_SOFT) != C_MODE_OFF ? planc_constraint_weight(inst, "ES-09", 2.0) : 0.0;
    double w_es10 = planc_constraint_mode(inst, "ES-10", C_MODE_SOFT) != C_MODE_OFF ? planc_constraint_weight(inst, "ES-10", 4.0) : 0.0;
    double w_es12 = planc_constraint_mode(inst, "ES-12", C_MODE_SOFT) != C_MODE_OFF ? planc_constraint_weight(inst, "ES-12", 2.0) : 0.0;

    int *t_sess_cnt = (int *)calloc((size_t)(inst->n_teachers + 1), sizeof(int));
    int *t_day_cnt = (int *)calloc((size_t)(inst->n_teachers + 1) * (size_t)(inst->n_exam_days + 1), sizeof(int));

    for (int p = 0; p < np; p++) {
        int *room_rem = (int *)malloc((size_t)nr * sizeof(int));
        int *room_used_by_exam = (int *)malloc((size_t)nr * sizeof(int));
        int *room_occ_cnt = (int *)calloc((size_t)nr, sizeof(int));
        int *room_resp_teacher = (int *)malloc((size_t)nr * sizeof(int));
        for (int r = 0; r < nr; r++) {
            int cap = inst->rooms[r].exam_capacity > 0 ? inst->rooms[r].exam_capacity : (int)(inst->rooms[r].capacity * inst->exam_capacity_ratio);
            room_rem[r] = cap;
            room_used_by_exam[r] = -1;
            room_resp_teacher[r] = -1;
        }

        /* Process events scheduled in period p (largest first) */
        int *evs_p = (int *)malloc((size_t)(nev + 1) * sizeof(int));
        int nevs_p = 0;
        for (int e = 0; e < nev; e++) {
            if (inst->events[e].n_students > 0 && ev_period[e] == p) evs_p[nevs_p++] = e;
        }
        for (int a = 0; a < nevs_p - 1; a++) {
            for (int b = a + 1; b < nevs_p; b++) {
                if (inst->events[evs_p[b]].n_students > inst->events[evs_p[a]].n_students) {
                    int tmp = evs_p[a]; evs_p[a] = evs_p[b]; evs_p[b] = tmp;
                }
            }
        }

        for (int ei = 0; ei < nevs_p; ei++) {
            int ev_idx = evs_p[ei];
            const exam_event_t *ev = &inst->events[ev_idx];
            const exam_t *ex = &inst->exams[ev->exam_idx];
            int rem = ev->n_students;
            int stu_pos = 0;
            int rooms_used = 0;
            int bldgs_used[32], nb_u = 0;

            /* First try to fit in a single best-fit room */
            int single_r = -1, best_waste = 1000000;
            for (int r = 0; r < nr; r++) {
                if (!ex_room_matches(&inst->rooms[r], ex, ev->requires_pmr)) continue;
                if (eh06 && room_used_by_exam[r] >= 0 && room_used_by_exam[r] != ev->exam_idx) continue;
                if (room_rem[r] >= rem) {
                    int w = room_rem[r] - rem;
                    if (w < best_waste) { best_waste = w; single_r = r; }
                }
            }
            if (single_r >= 0) {
                for (int k = 0; k < rem; k++) {
                    seating[n_seat++] = (seating_entry_t){ ev->students[stu_pos++], ev_idx, single_r, room_occ_cnt[single_r] + 1 };
                    room_occ_cnt[single_r]++;
                }
                room_rem[single_r] -= rem;
                room_used_by_exam[single_r] = ev->exam_idx;
                room_resp_teacher[single_r] = ex->responsible_teacher_idx;
                rem = 0;
                rooms_used = 1;
            } else if (ex->divisible) {
                /* Split across rooms (largest remaining capacity first, prefer same building) */
                int target_bldg = -1;
                while (rem > 0) {
                    int best_r = -1;
                    double best_sc = -1e9;
                    for (int r = 0; r < nr; r++) {
                        if (room_rem[r] <= 0) continue;
                        if (!ex_room_matches(&inst->rooms[r], ex, ev->requires_pmr)) continue;
                        if (eh06 && room_used_by_exam[r] >= 0 && room_used_by_exam[r] != ev->exam_idx) continue;
                        double sc = (double)room_rem[r];
                        if (target_bldg >= 0 && inst->rooms[r].building_idx == target_bldg) sc += 500.0;
                        if (sc > best_sc) { best_sc = sc; best_r = r; }
                    }
                    if (best_r < 0) break;
                    if (target_bldg < 0) target_bldg = inst->rooms[best_r].building_idx;
                    int take = rem < room_rem[best_r] ? rem : room_rem[best_r];
                    for (int k = 0; k < take; k++) {
                        seating[n_seat++] = (seating_entry_t){ ev->students[stu_pos++], ev_idx, best_r, room_occ_cnt[best_r] + 1 };
                        room_occ_cnt[best_r]++;
                    }
                    room_rem[best_r] -= take;
                    room_used_by_exam[best_r] = ev->exam_idx;
                    room_resp_teacher[best_r] = ex->responsible_teacher_idx;
                    rem -= take;
                    rooms_used++;
                    int b = inst->rooms[best_r].building_idx;
                    bool sb_seen = false;
                    for (int z = 0; z < nb_u; z++) if (bldgs_used[z] == b) { sb_seen = true; break; }
                    if (!sb_seen && nb_u < 32) bldgs_used[nb_u++] = b;
                }
            }
            if (rem > 0) r_hard += rem;
            if (rooms_used > 1 && w_es08 > 0.0) r_soft += w_es08 * (rooms_used - 1);
            if (nb_u > 1 && w_es09 > 0.0) r_soft += w_es09 * (nb_u - 1);
        }

        /* Invigilators for active rooms in period p */
        bool *t_busy_p = (bool *)calloc((size_t)(inst->n_teachers + 1), sizeof(bool));
        /* Mark jury teachers busy in period p */
        for (int ei = 0; ei < nevs_p; ei++) {
            const exam_event_t *ev = &inst->events[evs_p[ei]];
            for (int j = 0; j < ev->n_jury; j++) {
                int jt = ev->jury_teachers[j];
                if (jt >= 0 && jt < inst->n_teachers) t_busy_p[jt] = true;
            }
        }
        int pd = inst->periods[p].day_idx;
        for (int r = 0; r < nr; r++) {
            if (room_occ_cnt[r] == 0) continue;
            int need = (room_occ_cnt[r] + inst->invig_ratio - 1) / inst->invig_ratio;
            if (need < inst->invig_min_per_room) need = inst->invig_min_per_room;
            if (inst->n_teachers == 0) continue;
            int got = 0;
            for (int k = 0; k < need; k++) {
                int best_t = -1;
                double best_sc = 1e9;
                for (int t = 0; t < inst->n_teachers; t++) {
                    const teacher_t *tc = &inst->teachers[t];
                    if (!tc->can_invigilate) continue;
                    if (eh14 && t_busy_p[t]) continue;
                    if (!ex_teacher_avail_for_period(inst, t, p)) continue;
                    if (eh15 && t_sess_cnt[t] >= tc->invig_quota_session) continue;
                    if (eh15 && pd < inst->n_exam_days && t_day_cnt[t * inst->n_exam_days + pd] >= tc->invig_quota_day) continue;
                    /* EH-16: responsible of another exam in period p cannot invigilate here */
                    bool resp_other = false;
                    for (int ei = 0; ei < nevs_p; ei++) {
                        int ex_i = inst->events[evs_p[ei]].exam_idx;
                        if (inst->exams[ex_i].responsible_teacher_idx == t && ex_i != room_used_by_exam[r]) {
                            resp_other = true; break;
                        }
                    }
                    if (resp_other) continue;
                    double sc = (double)t_sess_cnt[t] * (w_es10 > 0 ? w_es10 : 1.0);
                    if (t == room_resp_teacher[r]) sc -= (w_es12 > 0 ? w_es12 * 5.0 : 5.0);
                    if (sc < best_sc) { best_sc = sc; best_t = t; }
                }
                if (best_t >= 0) {
                    if (n_inv < max_inv) invig[n_inv++] = (invig_entry_t){ p, r, best_t };
                    t_busy_p[best_t] = true;
                    t_sess_cnt[best_t]++;
                    if (pd < inst->n_exam_days) t_day_cnt[best_t * inst->n_exam_days + pd]++;
                    got++;
                }
            }
            if (eh13 && got < need) r_hard += (need - got);
        }

        free(t_busy_p);
        free(evs_p);
        free(room_rem);
        free(room_used_by_exam);
        free(room_occ_cnt);
        free(room_resp_teacher);
    }
    free(t_sess_cnt);
    free(t_day_cnt);

    *out_seat = seating;
    *out_nseat = n_seat;
    *out_invig = invig;
    *out_ninvig = n_inv;
    *out_room_hard = r_hard;
    *out_room_soft = r_soft;
}

typedef struct {
    long hard;
    long locked_eh02;
    double soft;
    double c_es01, c_es02, c_es03, c_es04, c_es06, c_es08, c_es09, c_es10;
} exam_eval_t;

typedef struct {
    int *off;
    int *nbr;
    int *w;
} conflict_csr_t;

static void build_conflict_csr(const int *N, int nev, conflict_csr_t *csr) {
    csr->off = (int *)calloc((size_t)(nev + 1), sizeof(int));
    int m = 0;
    for (int a = 0; a < nev; a++) {
        for (int b = a + 1; b < nev; b++) {
            if (N[a * nev + b] > 0) { csr->off[a + 1]++; m++; }
        }
    }
    for (int a = 0; a < nev; a++) csr->off[a + 1] += csr->off[a];
    csr->nbr = (int *)malloc((size_t)(m + 1) * sizeof(int));
    csr->w = (int *)malloc((size_t)(m + 1) * sizeof(int));
    int pos = 0;
    for (int a = 0; a < nev; a++) {
        for (int b = a + 1; b < nev; b++) {
            int cnt = N[a * nev + b];
            if (cnt > 0) { csr->nbr[pos] = b; csr->w[pos] = cnt; pos++; }
        }
    }
}

static void free_conflict_csr(conflict_csr_t *csr) {
    free(csr->off); free(csr->nbr); free(csr->w);
    csr->off = csr->nbr = csr->w = NULL;
}

static void eval_exams_period_only_fast(const planc_instance *inst, const int *ev_period, const int *N,
                                        const conflict_csr_t *csr, int *st_day_scratch, exam_eval_t *ev) {
    memset(ev, 0, sizeof(*ev));
    int nev = inst->n_events;
    c_mode_t m_eh01 = planc_constraint_mode(inst, "EH-01", C_MODE_HARD);
    c_mode_t m_eh12 = planc_constraint_mode(inst, "EH-12", C_MODE_HARD);
    int eh12_K = planc_constraint_param_int(inst, "EH-12", "K", 2);

    double w_es01 = planc_constraint_mode(inst, "ES-01", C_MODE_SOFT) != C_MODE_OFF ? planc_constraint_weight(inst, "ES-01", 10.0) : 0.0;
    double w_es02 = planc_constraint_mode(inst, "ES-02", C_MODE_SOFT) != C_MODE_OFF ? planc_constraint_weight(inst, "ES-02", 5.0) : 0.0;
    double w_es03 = planc_constraint_mode(inst, "ES-03", C_MODE_SOFT) != C_MODE_OFF ? planc_constraint_weight(inst, "ES-03", 3.0) : 0.0;
    double w_es04 = planc_constraint_mode(inst, "ES-04", C_MODE_SOFT) != C_MODE_OFF ? planc_constraint_weight(inst, "ES-04", 5.0) : 0.0;
    double w_es06 = planc_constraint_mode(inst, "ES-06", C_MODE_SOFT) != C_MODE_OFF ? planc_constraint_weight(inst, "ES-06", 2.0) : 0.0;

    for (int e = 0; e < nev; e++) {
        if (inst->events[e].n_students == 0) continue;
        int p = ev_period[e];
        if (p < 0) {
            if (m_eh01 == C_MODE_HARD) ev->hard++;
            continue;
        }
        if (!ex_period_allowed(inst, e, p)) ev->hard++;
        if (inst->events[e].is_adjustment && inst->events[e].linked_main_event >= 0) {
            if (ev_period[inst->events[e].linked_main_event] != p) ev->hard++;
        }
        if (w_es04 > 0.0 && inst->exams[inst->events[e].exam_idx].coef >= 2.0 && p >= inst->n_periods / 2) {
            ev->c_es04 += w_es04 * inst->exams[inst->events[e].exam_idx].coef;
        }
        if (w_es06 > 0.0 && inst->periods[p].start_tick * inst->tick_minutes >= 14 * 60) {
            ev->c_es06 += w_es06;
        }
    }

    /* Pairwise EH-02 (LOCKED!), ES-01, ES-02, ES-03 */
    for (int a = 0; a < nev; a++) {
        if (inst->events[a].n_students == 0 || ev_period[a] < 0) continue;
        int pa = ev_period[a];
        int da = inst->periods[pa].day_idx;
        int ta0 = inst->periods[pa].start_tick;
        int ta1 = ta0 + (inst->events[a].duration_min + inst->tick_minutes - 1) / inst->tick_minutes;
        if (csr) {
            for (int k = csr->off[a]; k < csr->off[a + 1]; k++) {
                int b = csr->nbr[k];
                if (inst->events[b].n_students == 0 || ev_period[b] < 0) continue;
                int shared = csr->w[k];
                int pb = ev_period[b];
                int db = inst->periods[pb].day_idx;
                int tb0 = inst->periods[pb].start_tick;
                int tb1 = tb0 + (inst->events[b].duration_min + inst->tick_minutes - 1) / inst->tick_minutes;
                if (strcmp(inst->periods[pa].date, inst->periods[pb].date) == 0 &&
                    planc_intervals_overlap(ta0, ta1, tb0, tb1)) {
                    ev->locked_eh02 += shared;
                    ev->hard += shared;
                } else if (da == db) {
                    if (abs(pa - pb) == 1 && w_es01 > 0.0) ev->c_es01 += w_es01 * shared;
                    else if (w_es02 > 0.0) ev->c_es02 += w_es02 * shared;
                } else if (w_es03 > 0.0) {
                    int gap = abs(da - db);
                    if (gap <= 4) ev->c_es03 += w_es03 * shared * (double)(1 << (5 - gap)) * 0.1;
                }
            }
        } else {
            for (int b = a + 1; b < nev; b++) {
                if (inst->events[b].n_students == 0 || ev_period[b] < 0) continue;
                int shared = N[a * nev + b];
                if (shared == 0) continue;
                int pb = ev_period[b];
                int db = inst->periods[pb].day_idx;
                int tb0 = inst->periods[pb].start_tick;
                int tb1 = tb0 + (inst->events[b].duration_min + inst->tick_minutes - 1) / inst->tick_minutes;
                if (strcmp(inst->periods[pa].date, inst->periods[pb].date) == 0 &&
                    planc_intervals_overlap(ta0, ta1, tb0, tb1)) {
                    ev->locked_eh02 += shared;
                    ev->hard += shared;
                } else if (da == db) {
                    if (abs(pa - pb) == 1 && w_es01 > 0.0) ev->c_es01 += w_es01 * shared;
                    else if (w_es02 > 0.0) ev->c_es02 += w_es02 * shared;
                } else if (w_es03 > 0.0) {
                    int gap = abs(da - db);
                    if (gap <= 4) ev->c_es03 += w_es03 * shared * (double)(1 << (5 - gap)) * 0.1;
                }
            }
        }
    }

    /* Links: EH-08, EH-09, EH-10 */
    for (int l = 0; l < inst->n_exam_links; l++) {
        const exam_link_t *lk = &inst->exam_links[l];
        for (int a = 0; a < nev; a++) if (inst->events[a].exam_idx == lk->exam_a && ev_period[a] >= 0) {
            for (int b = 0; b < nev; b++) if (inst->events[b].exam_idx == lk->exam_b && ev_period[b] >= 0) {
                if (lk->kind == 0 && ev_period[a] != ev_period[b]) ev->hard++;
                else if (lk->kind == 1 && ev_period[a] == ev_period[b]) ev->hard++;
                else if (lk->kind == 2 && ev_period[a] >= ev_period[b]) ev->hard++;
            }
        }
    }

    /* EH-12: max K exams per day per student */
    if (m_eh12 != C_MODE_OFF && inst->n_students > 0 && inst->n_exam_days > 0) {
        size_t sz = (size_t)inst->n_students * (size_t)inst->n_exam_days;
        int *st_day = st_day_scratch ? st_day_scratch : (int *)calloc(sz, sizeof(int));
        if (st_day_scratch) memset(st_day, 0, sz * sizeof(int));
        for (int e = 0; e < nev; e++) {
            int p = ev_period[e];
            if (p < 0) continue;
            int d = inst->periods[p].day_idx;
            for (int k = 0; k < inst->events[e].n_students; k++) {
                int s = inst->events[e].students[k];
                st_day[s * inst->n_exam_days + d]++;
            }
        }
        for (size_t i = 0; i < sz; i++) {
            if (st_day[i] > eh12_K) {
                if (m_eh12 == C_MODE_HARD) ev->hard += (st_day[i] - eh12_K);
                else ev->soft += 1000.0 * (st_day[i] - eh12_K);
            }
        }
        if (!st_day_scratch) free(st_day);
    }

    ev->soft += ev->c_es01 + ev->c_es02 + ev->c_es03 + ev->c_es04 + ev->c_es06;
}

static void eval_exams_period_only(const planc_instance *inst, const int *ev_period, const int *N, exam_eval_t *ev) {
    eval_exams_period_only_fast(inst, ev_period, N, NULL, NULL, ev);
}

planc_status planc_evaluate_exams(const planc_instance *inst, const planc_solution *sol, planc_report *rep) {
    int *N = build_conflict_matrix(inst);
    exam_eval_t ev;
    eval_exams_period_only(inst, sol->ev_period, N, &ev);
    free(N);

    seating_entry_t *tmp_s = NULL;
    invig_entry_t *tmp_i = NULL;
    int ns = 0, ni = 0;
    long r_hard = 0;
    double r_soft = 0.0;
    if (sol->n_seating == 0 && inst->n_events > 0) {
        assign_rooms_and_invig(inst, sol->ev_period, &tmp_s, &ns, &tmp_i, &ni, &r_hard, &r_soft);
        free(tmp_s); free(tmp_i);
    }

    rep->hard_violations = ev.hard + r_hard;
    rep->locked_violations = ev.locked_eh02;
    rep->soft_cost = ev.soft + r_soft;
    rep->valid = (rep->hard_violations == 0 && rep->locked_violations == 0);
    strcpy(rep->outcome, rep->valid ? "SOLVED_FEASIBLE" : "RELAXED_INVALID");

    const char *ids[5] = {"ES-01","ES-02","ES-03","ES-04","ES-06"};
    double vals[5] = {ev.c_es01, ev.c_es02, ev.c_es03, ev.c_es04, ev.c_es06};
    rep->c_breakdown = calloc(6, sizeof(*rep->c_breakdown));
    for (int k = 0; k < 5; k++) {
        if (vals[k] > 0.0) {
            strcpy(rep->c_breakdown[rep->n_breakdown].id, ids[k]);
            rep->c_breakdown[rep->n_breakdown].engine_cost = vals[k];
            rep->c_breakdown[rep->n_breakdown].verifier_cost = vals[k];
            rep->n_breakdown++;
        }
    }
    return PLANC_OK;
}

/* ---------- Exams Solver (DSATUR + SA + Room/Invig assignment) ---------- */
static bool can_place_event_eh02(const planc_instance *inst, const int *ev_period, const int *N, int ev_idx, int p_idx) {
    if (!ex_period_allowed(inst, ev_idx, p_idx)) return false;
    int nev = inst->n_events;
    int d0 = inst->periods[p_idx].start_tick;
    int d1 = d0 + (inst->events[ev_idx].duration_min + inst->tick_minutes - 1) / inst->tick_minutes;
    for (int other = 0; other < nev; other++) {
        if (other == ev_idx || ev_period[other] < 0) continue;
        if (N[ev_idx * nev + other] == 0) continue;
        int po = ev_period[other];
        if (strcmp(inst->periods[p_idx].date, inst->periods[po].date) == 0) {
            int o0 = inst->periods[po].start_tick;
            int o1 = o0 + (inst->events[other].duration_min + inst->tick_minutes - 1) / inst->tick_minutes;
            if (planc_intervals_overlap(d0, d1, o0, o1)) return false; /* EH-02 LOCKED */
        }
    }
    return true;
}

planc_status planc_solve_exams(planc_instance *inst, const planc_params *prm,
                               const planc_solution *warm_start,
                               planc_progress_cb cb, void *user,
                               planc_solution **out) {
    *out = NULL;
    double t_start = planc_now_seconds();
    double limit_s = (prm->time_limit_s > 0.0) ? prm->time_limit_s : 15.0;

    planc_report *vrep = planc_report_new();
    planc_status vst = planc_validate_internal(inst, vrep);
    if (vst == PLANC_E_PROVEN_INFEASIBLE && !prm->relaxed) {
        planc_free_report(vrep);
        return PLANC_E_PROVEN_INFEASIBLE;
    }
    planc_free_report(vrep);

    int nev = inst->n_events;
    int np = inst->n_periods;
    int *N = build_conflict_matrix(inst);
    conflict_csr_t csr;
    build_conflict_csr(N, nev, &csr);
    int *st_day_scratch = (inst->n_students > 0 && inst->n_exam_days > 0)
        ? (int *)calloc((size_t)inst->n_students * (size_t)inst->n_exam_days, sizeof(int))
        : NULL;
    int *ev_deg = (int *)calloc((size_t)(nev + 1), sizeof(int));
    for (int e = 0; e < nev; e++) {
        for (int o = 0; o < nev; o++) if (N[e * nev + o] > 0) ev_deg[e]++;
    }
    int *ev_period = (int *)malloc((size_t)(nev + 1) * sizeof(int));
    int *best_period = (int *)malloc((size_t)(nev + 1) * sizeof(int));
    for (int e = 0; e < nev; e++) ev_period[e] = -1;

    planc_rng rng;
    planc_rng_seed(&rng, prm->seed);

    /* Phase 1: Warm start (if valid & compatible) or DSATUR Graph Coloring */
    if (cb) { planc_progress p = {"construct", 0.0, 0, 0.0, 0.0, 0}; cb(&p, user); }

    bool *done = (bool *)calloc((size_t)(nev + 1), sizeof(bool));
    if (warm_start && warm_start->ev_period) {
        for (int e = 0; e < nev; e++) {
            int wp = warm_start->ev_period[e];
            if (wp >= 0 && wp < np && can_place_event_eh02(inst, ev_period, N, e, wp)) {
                ev_period[e] = wp;
                done[e] = true;
            }
        }
    }
    for (int step = 0; step < nev; step++) {
        int pick = -1, best_sat = -1, best_deg = -1;
        for (int e = 0; e < nev; e++) {
            if (done[e] || inst->events[e].n_students == 0) continue;
            if (inst->events[e].is_adjustment) continue; /* Placed together with main event */
            int sat = 0, deg = ev_deg[e];
            for (int p = 0; p < np; p++) {
                if (!can_place_event_eh02(inst, ev_period, N, e, p)) sat++;
            }
            if (sat > best_sat || (sat == best_sat && deg > best_deg)) {
                best_sat = sat; best_deg = deg; pick = e;
            }
        }
        if (pick < 0) break;
        done[pick] = true;

        /* Pick valid period minimizing EH-12 / soft conflicts; NEVER violate EH-02 */
        int best_p = -1;
        double best_sc = 1e18;
        for (int p = 0; p < np; p++) {
            if (!can_place_event_eh02(inst, ev_period, N, pick, p)) continue;
            /* If pick has an adjustment event, check it also fits period p */
            bool adj_ok = true;
            for (int ae = 0; ae < nev; ae++) {
                if (inst->events[ae].is_adjustment && inst->events[ae].linked_main_event == pick) {
                    if (!can_place_event_eh02(inst, ev_period, N, ae, p)) { adj_ok = false; break; }
                }
            }
            if (!adj_ok) continue;
            ev_period[pick] = p;
            exam_eval_t tev;
            eval_exams_period_only_fast(inst, ev_period, N, &csr, st_day_scratch, &tev);
            double sc = (double)tev.hard * 1e6 + tev.soft + planc_rng_double(&rng) * 0.01;
            if (sc < best_sc) { best_sc = sc; best_p = p; }
        }
        ev_period[pick] = best_p;
        if (best_p >= 0) {
            for (int ae = 0; ae < nev; ae++) {
                if (inst->events[ae].is_adjustment && inst->events[ae].linked_main_event == pick) {
                    ev_period[ae] = best_p; done[ae] = true;
                }
            }
        }
    }
    free(done);
    free(ev_deg);

    exam_eval_t cur_ev, best_ev;
    eval_exams_period_only_fast(inst, ev_period, N, &csr, st_day_scratch, &cur_ev);
    best_ev = cur_ev;
    memcpy(best_period, ev_period, (size_t)nev * sizeof(int));

    /* Phase 2: Simulated Annealing over periods (NEVER accepting EH-02 violations!) */
    double temp = 25.0;
    double last_cb = t_start;
    long iter = 0;
    const char *stop_reason = "converged";

    while (nev > 0 && np > 1) {
        double now = planc_now_seconds();
        double elapsed = now - t_start;
        if (prm->max_iterations > 0 && iter >= prm->max_iterations) { stop_reason = "max_iterations"; break; }
        if (elapsed >= limit_s) { stop_reason = "time_limit"; break; }
        if (inst->cancel_requested) { stop_reason = "cancelled"; break; }
        if (prm->max_iterations <= 0 && iter > 15000 && best_ev.hard == 0 && prm->time_limit_s <= 0.0) { stop_reason = "converged"; break; }
        if (cb && now - last_cb >= 0.35) {
            last_cb = now;
            planc_progress p = { "optimize", elapsed, cur_ev.hard, cur_ev.soft, best_ev.soft, iter };
            cb(&p, user);
        }
        iter++;

        int e = (int)planc_rng_bound(&rng, (uint32_t)nev);
        if (inst->events[e].n_students == 0 || inst->events[e].is_adjustment) continue;
        int p_new = (int)planc_rng_bound(&rng, (uint32_t)np);
        int p_old = ev_period[e];
        if (p_new == p_old) continue;

        /* Strictly forbid any move violating locked EH-02 */
        if (!can_place_event_eh02(inst, ev_period, N, e, p_new)) continue;

        ev_period[e] = p_new;
        for (int ae = 0; ae < nev; ae++)
            if (inst->events[ae].is_adjustment && inst->events[ae].linked_main_event == e) ev_period[ae] = p_new;

        exam_eval_t nxt;
        eval_exams_period_only_fast(inst, ev_period, N, &csr, st_day_scratch, &nxt);

        bool accept = false;
        if (nxt.locked_eh02 == 0) {
            double c0 = (double)cur_ev.hard * 1e6 + cur_ev.soft;
            double c1 = (double)nxt.hard * 1e6 + nxt.soft;
            if (c1 <= c0 || (nxt.hard <= cur_ev.hard && planc_rng_double(&rng) < exp(-(c1 - c0) / temp))) {
                accept = true;
            }
        }
        if (accept) {
            cur_ev = nxt;
            if (nxt.hard < best_ev.hard || (nxt.hard == best_ev.hard && nxt.soft < best_ev.soft)) {
                best_ev = nxt;
                memcpy(best_period, ev_period, (size_t)nev * sizeof(int));
            }
        } else {
            ev_period[e] = p_old;
            for (int ae = 0; ae < nev; ae++)
                if (inst->events[ae].is_adjustment && inst->events[ae].linked_main_event == e) ev_period[ae] = p_old;
        }
        temp *= 0.999;
        if (temp < 0.05) temp = 10.0;
    }

    free(ev_period);
    free(st_day_scratch);
    free_conflict_csr(&csr);

    seating_entry_t *seating = NULL;
    invig_entry_t *invig = NULL;
    int n_seat = 0, n_inv = 0;
    long r_hard = 0;
    double r_soft = 0.0;
    assign_rooms_and_invig(inst, best_period, &seating, &n_seat, &invig, &n_inv, &r_hard, &r_soft);

    planc_solution *sol = (planc_solution *)calloc(1, sizeof(planc_solution));
    sol->problem = PLANC_PB_EXAMS;
    sol->seed = prm->seed;
    sol->elapsed_s = planc_now_seconds() - t_start;
    sol->time_limit_s = limit_s;
    sol->iterations = iter;
    sol->max_iterations = prm->max_iterations;
    sol->threads = 1;
    sol->ev_period = best_period;
    sol->seating = seating;
    sol->n_seating = n_seat;
    sol->invig = invig;
    sol->n_invig = n_inv;
    strcpy(sol->stop_reason, stop_reason);
    sol->hard_violations = best_ev.hard + r_hard;
    sol->locked_violations = best_ev.locked_eh02;
    sol->soft_cost = best_ev.soft + r_soft;
    sol->valid = (sol->hard_violations == 0 && sol->locked_violations == 0);
    strcpy(sol->outcome, sol->valid ? "SOLVED_FEASIBLE" : (prm->relaxed ? "RELAXED_INVALID" : "NO_SOLUTION_FOUND"));

    sol->eval_report = planc_report_new();
    planc_evaluate_exams(inst, sol, sol->eval_report);
    sol->eval_report->hard_violations = sol->hard_violations;
    sol->eval_report->soft_cost = sol->soft_cost;
    sol->eval_report->valid = sol->valid;

    free(N);

    planc_verify_independent(inst, sol, &sol->verify_report);
    if (sol->verify_report && (!sol->verify_report->valid || sol->verify_report->locked_violations > 0)) {
        sol->valid = false;
        if (strcmp(sol->outcome, "SOLVED_FEASIBLE") == 0) strcpy(sol->outcome, "RELAXED_INVALID");
    }

    *out = sol;
    if (inst->cancel_requested) return PLANC_E_CANCELLED;
    if (!sol->valid && !prm->relaxed) return PLANC_E_NO_SOLUTION;
    return PLANC_OK;
}

static int collect_linked_event_group(const planc_instance *inst, int ev_idx, int *grp, int max_grp) {
    if (!inst || ev_idx < 0 || ev_idx >= inst->n_events || max_grp <= 0) return 0;
    int main_idx = ev_idx;
    if (inst->events[ev_idx].is_adjustment && inst->events[ev_idx].linked_main_event >= 0) {
        main_idx = inst->events[ev_idx].linked_main_event;
    }
    int ng = 0;
    grp[ng++] = main_idx;
    for (int e = 0; e < inst->n_events && ng < max_grp; e++) {
        if (e != main_idx && inst->events[e].is_adjustment && inst->events[e].linked_main_event == main_idx) {
            grp[ng++] = e;
        }
    }
    return ng;
}

static bool can_place_group_eh02(const planc_instance *inst, const int *ev_period, const int *N,
                                 const int *grp, int ng, int p_idx, bool *out_allowed_fail) {
    if (out_allowed_fail) *out_allowed_fail = false;
    int nev = inst->n_events;
    for (int gi = 0; gi < ng; gi++) {
        int ev_idx = grp[gi];
        if (!ex_period_allowed(inst, ev_idx, p_idx)) {
            if (out_allowed_fail) *out_allowed_fail = true;
            return false;
        }
        int d0 = inst->periods[p_idx].start_tick;
        int d1 = d0 + (inst->events[ev_idx].duration_min + inst->tick_minutes - 1) / inst->tick_minutes;
        for (int other = 0; other < nev; other++) {
            if (ev_period[other] < 0 || N[ev_idx * nev + other] == 0) continue;
            bool in_grp = false;
            for (int k = 0; k < ng; k++) if (grp[k] == other) { in_grp = true; break; }
            if (in_grp) continue;
            int po = ev_period[other];
            if (strcmp(inst->periods[p_idx].date, inst->periods[po].date) == 0) {
                int o0 = inst->periods[po].start_tick;
                int o1 = o0 + (inst->events[other].duration_min + inst->tick_minutes - 1) / inst->tick_minutes;
                if (planc_intervals_overlap(d0, d1, o0, o1)) return false;
            }
        }
    }
    return true;
}

planc_status planc_move_options_ex(const planc_instance *inst, const planc_solution *sol, int ev_idx, planc_report *rep) {
    if (!inst || !sol || ev_idx < 0 || ev_idx >= inst->n_events) return PLANC_E_REF;
    int *N = build_conflict_matrix(inst);
    int *tmp = (int *)malloc((size_t)inst->n_events * sizeof(int));
    memcpy(tmp, sol->ev_period, (size_t)inst->n_events * sizeof(int));
    exam_eval_t base_ev;
    eval_exams_period_only(inst, sol->ev_period, N, &base_ev);
    seating_entry_t *bs = NULL; invig_entry_t *bi = NULL;
    int bns = 0, bni = 0;
    long base_r_hard = 0; double base_r_soft = 0.0;
    assign_rooms_and_invig(inst, sol->ev_period, &bs, &bns, &bi, &bni, &base_r_hard, &base_r_soft);
    free(bs); free(bi);
    long base_hard = base_ev.hard + base_r_hard;
    double base_soft = base_ev.soft + base_r_soft;

    int grp[32];
    int ng = collect_linked_event_group(inst, ev_idx, grp, 32);

    cJSON *opts = cJSON_CreateArray();
    for (int p = 0; p < inst->n_periods; p++) {
        bool allowed_fail = false;
        bool eh02_ok = can_place_group_eh02(inst, sol->ev_period, N, grp, ng, p, &allowed_fail);
        const char *status = "red";
        const char *reason = allowed_fail
            ? "Periode refusee (EH-03 duree/+33% ou EH-16 responsable indisponible)."
            : "Conflit etudiant EH-02 (verrouille).";
        double delta = 0.0;
        if (eh02_ok) {
            memcpy(tmp, sol->ev_period, (size_t)inst->n_events * sizeof(int));
            for (int k = 0; k < ng; k++) tmp[grp[k]] = p;
            exam_eval_t nev;
            eval_exams_period_only(inst, tmp, N, &nev);
            seating_entry_t *ts = NULL; invig_entry_t *ti = NULL;
            int tns = 0, tni = 0;
            long nr_hard = 0; double nr_soft = 0.0;
            assign_rooms_and_invig(inst, tmp, &ts, &tns, &ti, &tni, &nr_hard, &nr_soft);
            free(ts); free(ti);
            long total_hard = nev.hard + nr_hard;
            delta = (nev.soft + nr_soft) - base_soft;
            if (total_hard > base_hard || (base_hard == 0 && total_hard > 0)) {
                status = "red";
                reason = "Depassement EH-12, capacite salles ou surveillants (EH-13..16).";
            } else if (delta > 0.01) {
                status = "orange";
                reason = "Valide (EH-02 et contraintes dures respectees), penalite souple accrue.";
            } else {
                status = "green";
                reason = "Periode valide sans conflit etudiant.";
            }
        }
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "period", inst->periods[p].id);
        cJSON_AddStringToObject(o, "date", inst->periods[p].date);
        char sbuf[16];
        planc_format_hhmm(inst->periods[p].start_tick * inst->tick_minutes, sbuf, sizeof(sbuf));
        cJSON_AddStringToObject(o, "start", sbuf);
        cJSON_AddStringToObject(o, "status", status);
        cJSON_AddNumberToObject(o, "delta", delta);
        cJSON_AddStringToObject(o, "reason", reason);
        cJSON_AddItemToArray(opts, o);
    }
    free(tmp);
    free(N);
    rep->extra_json = cJSON_CreateObject();
    cJSON_AddItemToObject(rep->extra_json, "options", opts);
    return PLANC_OK;
}

planc_status planc_apply_move_ex(const planc_instance *inst, planc_solution *sol, const cJSON *mv) {
    const cJSON *ev_j = cJSON_GetObjectItemCaseSensitive(mv, "item_index");
    const cJSON *pr_j = cJSON_GetObjectItemCaseSensitive(mv, "period");
    if (!cJSON_IsNumber(ev_j) || !cJSON_IsString(pr_j)) return PLANC_E_SCHEMA;
    int ev_idx = ev_j->valueint;
    if (ev_idx < 0 || ev_idx >= inst->n_events) return PLANC_E_REF;
    int p_idx = -1;
    for (int p = 0; p < inst->n_periods; p++) {
        if (strcmp(inst->periods[p].id, pr_j->valuestring) == 0) { p_idx = p; break; }
    }
    if (p_idx < 0) return PLANC_E_REF;

    int grp[32];
    int ng = collect_linked_event_group(inst, ev_idx, grp, 32);

    int *N = build_conflict_matrix(inst);
    bool allowed_fail = false;
    bool ok = can_place_group_eh02(inst, sol->ev_period, N, grp, ng, p_idx, &allowed_fail);
    free(N);
    if (!ok) return PLANC_E_SCHEMA; /* Strictly refuse EH-02 / EH-03 / EH-16 before mutating */

    int *old_ev_period = (int *)malloc((size_t)inst->n_events * sizeof(int));
    if (!old_ev_period) return PLANC_E_NOMEM;
    memcpy(old_ev_period, sol->ev_period, (size_t)inst->n_events * sizeof(int));
    seating_entry_t *old_seating = sol->seating;
    int old_n_seating = sol->n_seating;
    invig_entry_t *old_invig = sol->invig;
    int old_n_invig = sol->n_invig;
    long old_hard = sol->hard_violations;
    long old_locked = sol->locked_violations;
    double old_soft = sol->soft_cost;
    bool old_valid = sol->valid;

    for (int k = 0; k < ng; k++) sol->ev_period[grp[k]] = p_idx;
    sol->seating = NULL; sol->invig = NULL;
    sol->n_seating = 0; sol->n_invig = 0;
    long r_hard = 0; double r_soft = 0.0;
    assign_rooms_and_invig(inst, sol->ev_period, &sol->seating, &sol->n_seating, &sol->invig, &sol->n_invig, &r_hard, &r_soft);

    planc_report *new_eval = planc_report_new();
    planc_evaluate_exams(inst, sol, new_eval);
    long new_hard = new_eval->hard_violations + r_hard;
    long new_locked = new_eval->locked_violations;
    double new_soft = new_eval->soft_cost + r_soft;
    sol->hard_violations = new_hard;
    sol->locked_violations = new_locked;
    sol->soft_cost = new_soft;
    sol->valid = (new_hard == 0 && new_locked == 0);
    strcpy(sol->outcome, sol->valid ? "SOLVED_FEASIBLE" : "RELAXED_INVALID");

    planc_report *new_ver = NULL;
    planc_verify_independent(inst, sol, &new_ver);

    bool reject = (!new_ver || !new_ver->valid || new_ver->locked_violations > 0 || new_hard > old_hard || (old_valid && new_hard > 0));
    if (reject) {
        /* Atomic rollback */
        memcpy(sol->ev_period, old_ev_period, (size_t)inst->n_events * sizeof(int));
        free(old_ev_period);
        free(sol->seating); free(sol->invig);
        sol->seating = old_seating; sol->n_seating = old_n_seating;
        sol->invig = old_invig; sol->n_invig = old_n_invig;
        sol->hard_violations = old_hard;
        sol->locked_violations = old_locked;
        sol->soft_cost = old_soft;
        sol->valid = old_valid;
        strcpy(sol->outcome, old_valid ? "SOLVED_FEASIBLE" : "RELAXED_INVALID");
        planc_free_report(new_eval);
        if (new_ver) planc_free_report(new_ver);
        return PLANC_E_SCHEMA;
    }

    free(old_ev_period);
    free(old_seating);
    free(old_invig);
    if (sol->eval_report) planc_free_report(sol->eval_report);
    sol->eval_report = new_eval;
    if (sol->verify_report) planc_free_report(sol->verify_report);
    sol->verify_report = new_ver;
    return PLANC_OK;
}
