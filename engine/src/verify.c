#include "internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

/* Completely independent verifier:
 * Parses raw JSON directly for both instance and solution without reusing
 * solver's domains, conflict matrices, or normalized representations.
 */

static int v_parse_hhmm(const char *s) {
    return planc_parse_hhmm(s);
}

static bool v_overlap(int a0, int a1, int b0, int b1) {
    return (a0 < b1) && (b0 < a1);
}

static const cJSON *v_find_obj_by_str(const cJSON *arr, const char *key, const char *val) {
    if (!cJSON_IsArray(arr) || !val) return NULL;
    const cJSON *it = NULL;
    cJSON_ArrayForEach(it, arr) {
        const cJSON *v = cJSON_GetObjectItemCaseSensitive(it, key);
        if (cJSON_IsString(v) && strcmp(v->valuestring, val) == 0) return it;
    }
    return NULL;
}

static bool v_constraint_is_hard(const cJSON *cons, const char *id, bool def_hard) {
    if (!cJSON_IsArray(cons) || !id) return def_hard;
    const cJSON *c = NULL;
    cJSON_ArrayForEach(c, cons) {
        const cJSON *tp = cJSON_GetObjectItemCaseSensitive(c, "type");
        if (cJSON_IsString(tp) && strcmp(tp->valuestring, id) == 0) {
            const cJSON *md = cJSON_GetObjectItemCaseSensitive(c, "mode");
            if (cJSON_IsString(md)) return strcmp(md->valuestring, "hard") == 0;
            return def_hard;
        }
    }
    return def_hard;
}

static double v_constraint_param_num(const cJSON *cons, const char *id, const char *pkey, double def_val) {
    if (!cJSON_IsArray(cons)) return def_val;
    const cJSON *c = NULL;
    cJSON_ArrayForEach(c, cons) {
        const cJSON *tp = cJSON_GetObjectItemCaseSensitive(c, "type");
        if (cJSON_IsString(tp) && strcmp(tp->valuestring, id) == 0) {
            const cJSON *prms = cJSON_GetObjectItemCaseSensitive(c, "params");
            const cJSON *pv = prms ? cJSON_GetObjectItemCaseSensitive(prms, pkey) : NULL;
            return cJSON_IsNumber(pv) ? pv->valuedouble : def_val;
        }
    }
    return def_val;
}

static bool v_room_has_type(const cJSON *rm, const cJSON *req_types) {
    if (!cJSON_IsArray(req_types) || cJSON_GetArraySize(req_types) == 0) return true;
    const cJSON *r_types = cJSON_GetObjectItemCaseSensitive(rm, "types");
    const cJSON *rt = NULL;
    cJSON_ArrayForEach(rt, req_types) {
        const char *rs = cJSON_GetStringValue(rt);
        if (!rs || strcmp(rs, "any") == 0 || strcmp(rs, "") == 0) return true;
        const cJSON *it = NULL;
        cJSON_ArrayForEach(it, r_types) {
            const char *is = cJSON_GetStringValue(it);
            if (is && strcmp(rs, is) == 0) return true;
        }
    }
    return false;
}

static bool v_room_has_equip(const cJSON *rm, const cJSON *req_eq) {
    if (!cJSON_IsObject(req_eq)) return true;
    const cJSON *rm_eq = cJSON_GetObjectItemCaseSensitive(rm, "equipment");
    const cJSON *rq = NULL;
    cJSON_ArrayForEach(rq, req_eq) {
        if (!rq->string || !cJSON_IsNumber(rq) || rq->valueint <= 0) continue;
        const cJSON *have = rm_eq ? cJSON_GetObjectItemCaseSensitive(rm_eq, rq->string) : NULL;
        int have_qty = 0;
        if (cJSON_IsNumber(have)) have_qty = have->valueint;
        else if (cJSON_IsBool(have) && cJSON_IsTrue(have)) have_qty = 1;
        if (have_qty < rq->valueint) return false;
    }
    return true;
}

static bool v_avail_span_ok(const cJSON *avail_obj, const cJSON *grid_obj, const char *day, int s_min, int e_min) {
    if (!cJSON_IsObject(avail_obj) || !day) return true;
    const cJSON *dv = cJSON_GetObjectItemCaseSensitive(avail_obj, day);
    const char *av = cJSON_IsString(dv) ? dv->valuestring : NULL;
    if (!av) return true;
    size_t av_len = strlen(av);
    const cJSON *slots = grid_obj ? cJSON_GetObjectItemCaseSensitive(grid_obj, "slots") : NULL;
    if (!cJSON_IsArray(slots)) return true;
    int sl_idx = 0;
    const cJSON *sl = NULL;
    cJSON_ArrayForEach(sl, slots) {
        if (cJSON_IsArray(sl) && cJSON_GetArraySize(sl) >= 2) {
            int m0 = v_parse_hhmm(cJSON_GetStringValue(cJSON_GetArrayItem(sl, 0)));
            int m1 = v_parse_hhmm(cJSON_GetStringValue(cJSON_GetArrayItem(sl, 1)));
            if (m0 >= 0 && m1 > m0 && v_overlap(s_min, e_min, m0, m1)) {
                if ((size_t)sl_idx < av_len && av[sl_idx] == '0') return false;
            }
        }
        sl_idx++;
    }
    return true;
}

static bool v_day_in_instance(const cJSON *tm, const char *day) {
    if (!day || !day[0]) return false;
    const cJSON *days = tm ? cJSON_GetObjectItemCaseSensitive(tm, "days") : NULL;
    if (cJSON_IsArray(days) && cJSON_GetArraySize(days) > 0) {
        const cJSON *it = NULL;
        cJSON_ArrayForEach(it, days) {
            const char *s = cJSON_GetStringValue(it);
            if (s && strcmp(s, day) == 0) return true;
        }
        return false;
    }
    static const char *def_days[6] = {"MON", "TUE", "WED", "THU", "FRI", "SAT"};
    for (int i = 0; i < 6; i++) if (strcmp(def_days[i], day) == 0) return true;
    return false;
}

static const char *v_iso_weekday(const char *date_str) {
    if (!date_str || strlen(date_str) < 10) return NULL;
    int y = 0, m = 0, d = 0;
    if (sscanf(date_str, "%d-%d-%d", &y, &m, &d) != 3) return NULL;
    if (m < 1 || m > 12 || d < 1 || d > 31) return NULL;
    static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    int yy = y - (m < 3 ? 1 : 0);
    int dow = (yy + yy / 4 - yy / 100 + yy / 400 + t[m - 1] + d) % 7;
    if (dow < 0) dow += 7;
    static const char *names[7] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
    return names[dow];
}

static bool v_avail_span_ok_with_default(const cJSON *avail_obj, const cJSON *grid_obj, const char *day, int s_min, int e_min) {
    if (!cJSON_IsObject(avail_obj) || !day) return true;
    const cJSON *dv = cJSON_GetObjectItemCaseSensitive(avail_obj, day);
    const char *av = cJSON_IsString(dv) ? dv->valuestring : NULL;
    if (!av) return true;
    size_t av_len = strlen(av);
    const cJSON *slots = grid_obj ? cJSON_GetObjectItemCaseSensitive(grid_obj, "slots") : NULL;
    if (cJSON_IsArray(slots) && cJSON_GetArraySize(slots) > 0) {
        return v_avail_span_ok(avail_obj, grid_obj, day, s_min, e_min);
    }
    static const int std_b[4][2] = {
        { 8 * 60 + 30, 10 * 60 + 15 },
        { 10 * 60 + 15, 12 * 60 + 15 },
        { 14 * 60, 15 * 60 + 45 },
        { 15 * 60 + 45, 18 * 60 }
    };
    bool matched = false;
    for (int sl = 0; sl < 4; sl++) {
        if (v_overlap(s_min, e_min, std_b[sl][0], std_b[sl][1])) {
            matched = true;
            if ((size_t)sl < av_len && av[sl] == '0') return false;
        }
    }
    if (!matched && av_len > 0) {
        bool all_zero = true;
        for (size_t k = 0; k < av_len; k++) if (av[k] != '0') { all_zero = false; break; }
        if (all_zero) return false;
    }
    return true;
}

static int v_event_passage_from_id(const char *ev_id) {
    if (!ev_id) return 1;
    const char *hash = strrchr(ev_id, '#');
    if (!hash) return 1;
    int p = 0;
    const char *q = hash + 1;
    while (*q >= '0' && *q <= '9') { p = p * 10 + (*q - '0'); q++; }
    return (p > 0) ? p : 1;
}

static void v_verify_timetable(const cJSON *inst_j, const cJSON *sol_j, planc_report *rep) {
    const cJSON *svcs = cJSON_GetObjectItemCaseSensitive(inst_j, "services");
    const cJSON *rooms = cJSON_GetObjectItemCaseSensitive(inst_j, "rooms");
    const cJSON *rcmb = cJSON_GetObjectItemCaseSensitive(inst_j, "room_combinations");
    const cJSON *classes = cJSON_GetObjectItemCaseSensitive(inst_j, "classes");
    const cJSON *teachers = cJSON_GetObjectItemCaseSensitive(inst_j, "teachers");
    const cJSON *cohorts = cJSON_GetObjectItemCaseSensitive(inst_j, "cohorts");
    const cJSON *locks = cJSON_GetObjectItemCaseSensitive(inst_j, "locks");
    const cJSON *cons = cJSON_GetObjectItemCaseSensitive(inst_j, "constraints");
    const cJSON *xarr = cJSON_GetObjectItemCaseSensitive(sol_j, "x");
    const cJSON *tm = cJSON_GetObjectItemCaseSensitive(inst_j, "time");
    const cJSON *grids = tm ? cJSON_GetObjectItemCaseSensitive(tm, "grids") : NULL;
    const cJSON *forb = tm ? cJSON_GetObjectItemCaseSensitive(tm, "forbidden") : NULL;

    bool c_h01 = v_constraint_is_hard(cons, "H-01", true);
    bool c_h02 = v_constraint_is_hard(cons, "H-02", true);
    bool c_h03 = v_constraint_is_hard(cons, "H-03", true);
    bool c_h04 = v_constraint_is_hard(cons, "H-04", true);
    bool c_h05 = v_constraint_is_hard(cons, "H-05", true);
    bool c_h06 = v_constraint_is_hard(cons, "H-06", true);
    bool c_h07 = v_constraint_is_hard(cons, "H-07", true);
    bool c_h08 = v_constraint_is_hard(cons, "H-08", true);
    bool c_h09 = v_constraint_is_hard(cons, "H-09", true);
    bool c_h10 = v_constraint_is_hard(cons, "H-10", true);
    bool c_h11 = v_constraint_is_hard(cons, "H-11", true);
    bool c_h12 = v_constraint_is_hard(cons, "H-12", true);
    bool c_h13 = v_constraint_is_hard(cons, "H-13", true);
    bool c_h16 = v_constraint_is_hard(cons, "H-16", true);
    bool c_h24 = v_constraint_is_hard(cons, "H-24", true);
    bool c_h28 = v_constraint_is_hard(cons, "H-28", true);
    double h06_eps = v_constraint_param_num(cons, "H-06", "epsilon", 0.0);
    int h24_max_min = (int)v_constraint_param_num(cons, "H-24", "max_min", 480.0);

    int nx = cJSON_IsArray(xarr) ? cJSON_GetArraySize(xarr) : 0;
    typedef struct {
        const char *room;
        const char *j;
        const char *k;
        const char *l;
        const char *m;
        const char *svc;
        int q;
        const char *day;
        int start_min;
        int end_min;
        const cJSON *n_arr;
    } v_x_t;

    v_x_t *xs = (v_x_t *)calloc((size_t)(nx + 1), sizeof(v_x_t));
    for (int idx = 0; idx < nx; idx++) {
        const cJSON *xo = cJSON_GetArrayItem(xarr, idx);
        xs[idx].room = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(xo, "i"));
        xs[idx].j = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(xo, "j"));
        xs[idx].k = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(xo, "k"));
        xs[idx].l = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(xo, "l"));
        xs[idx].m = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(xo, "m"));
        xs[idx].svc = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(xo, "service"));
        const cJSON *qv = cJSON_GetObjectItemCaseSensitive(xo, "q");
        xs[idx].q = cJSON_IsNumber(qv) ? qv->valueint : 1;
        const cJSON *to = cJSON_GetObjectItemCaseSensitive(xo, "t");
        xs[idx].day = to ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(to, "day")) : NULL;
        xs[idx].start_min = to ? v_parse_hhmm(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(to, "start"))) : -1;
        xs[idx].end_min = to ? v_parse_hhmm(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(to, "end"))) : -1;
        xs[idx].n_arr = cJSON_GetObjectItemCaseSensitive(xo, "n");
    }

    /* H-01: Every service has H unique occurrences 1..H placed */
    if (c_h01) {
        const cJSON *sv = NULL;
        cJSON_ArrayForEach(sv, svcs) {
            const char *sid = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(sv, "id"));
            const cJSON *hv = cJSON_GetObjectItemCaseSensitive(sv, "H");
            int H = cJSON_IsNumber(hv) ? hv->valueint : 1;
            int placed = 0;
            bool *seen_q = (bool *)calloc((size_t)(H + 2), sizeof(bool));
            bool bad_q = false;
            for (int idx = 0; idx < nx; idx++) {
                if (xs[idx].svc && sid && strcmp(xs[idx].svc, sid) == 0) {
                    placed++;
                    int qv = xs[idx].q;
                    if (qv < 1 || qv > H || seen_q[qv]) bad_q = true;
                    else seen_q[qv] = true;
                }
            }
            free(seen_q);
            if (placed != H || bad_q) {
                char msg[256];
                snprintf(msg, sizeof(msg), "Verify H-01 : service %.64s a %d/%d seances ou doublon q.", sid ? sid : "?", placed, H);
                planc_report_add(rep, "error", "H01_UNSCHEDULED", "H-01", 0, sid ? sid : "", "", msg);
                rep->hard_violations += (placed != H) ? abs(H - placed) : 1;
            }
        }
    }

    /* Per-placement checks: structural validity + H-06..H-13, H-28 */
    for (int idx = 0; idx < nx; idx++) {
        const cJSON *rm = v_find_obj_by_str(rooms, "id", xs[idx].room);
        if (!rm) rm = v_find_obj_by_str(rcmb, "id", xs[idx].room);
        const cJSON *sv_o = v_find_obj_by_str(svcs, "id", xs[idx].svc);
        const cJSON *cl_o = v_find_obj_by_str(classes, "j", xs[idx].j);
        const char *grid_id = cl_o ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cl_o, "grid")) : NULL;
        const cJSON *grid_o = grid_id ? v_find_obj_by_str(grids, "id", grid_id) : (cJSON_IsArray(grids) ? cJSON_GetArrayItem(grids, 0) : NULL);

        if (xs[idx].start_min < 0 || xs[idx].end_min <= xs[idx].start_min) {
            planc_report_add(rep, "error", "INVALID_DURATION", "H-01", 0, xs[idx].svc ? xs[idx].svc : "", xs[idx].day ? xs[idx].day : "",
                             "Verify : heure ou duree nulle/negative dans un evenement EDT.");
            rep->hard_violations++;
        }
        if (!v_day_in_instance(tm, xs[idx].day)) {
            planc_report_add(rep, "error", "UNKNOWN_DAY", "H-01", 0, xs[idx].svc ? xs[idx].svc : "", xs[idx].day ? xs[idx].day : "?",
                             "Verify : jour inconnu absent du calendrier de l'instance.");
            rep->hard_violations++;
        }
        if (!sv_o) {
            planc_report_add(rep, "error", "UNKNOWN_SERVICE", "H-01", 0, xs[idx].svc ? xs[idx].svc : "?", "",
                             "Verify : evenement reference un service inconnu.");
            rep->hard_violations++;
        } else if (xs[idx].end_min > xs[idx].start_min) {
            const cJSON *dmv = cJSON_GetObjectItemCaseSensitive(sv_o, "duration_min");
            int exp_dur = cJSON_IsNumber(dmv) ? dmv->valueint : 105;
            if ((xs[idx].end_min - xs[idx].start_min) != exp_dur) {
                char msg[192];
                snprintf(msg, sizeof(msg), "Verify H-01 : duree placee (%d min) != duree du service (%d min).",
                         xs[idx].end_min - xs[idx].start_min, exp_dur);
                planc_report_add(rep, "error", "H01_DURATION_MISMATCH", "H-01", 0, xs[idx].svc ? xs[idx].svc : "", "", msg);
                rep->hard_violations++;
            }
        }
        if (!rm) {
            planc_report_add(rep, "error", "UNKNOWN_ROOM", "H-03", 0, xs[idx].room ? xs[idx].room : "?", xs[idx].svc ? xs[idx].svc : "",
                             "Verify : salle inconnue dans un placement EDT.");
            rep->hard_violations++;
        }
        if (!cl_o) {
            planc_report_add(rep, "error", "UNKNOWN_CLASS", "H-01", 0, xs[idx].j ? xs[idx].j : "?", xs[idx].svc ? xs[idx].svc : "",
                             "Verify : classe inconnue dans un placement EDT.");
            rep->hard_violations++;
        }
        if (cJSON_IsArray(xs[idx].n_arr)) {
            const cJSON *ta = NULL;
            cJSON_ArrayForEach(ta, xs[idx].n_arr) {
                const char *tid = cJSON_GetStringValue(ta);
                if (!tid || !v_find_obj_by_str(teachers, "id", tid)) {
                    planc_report_add(rep, "error", "UNKNOWN_TEACHER", "H-02", 0, tid ? tid : "?", xs[idx].svc ? xs[idx].svc : "",
                                     "Verify : enseignant inconnu dans un placement EDT.");
                    rep->hard_violations++;
                }
            }
        }

        if (c_h06 && rm && cl_o) {
            int cap = 0;
            if (cJSON_GetObjectItemCaseSensitive(rm, "capacity")) {
                cap = cJSON_GetObjectItemCaseSensitive(rm, "capacity")->valueint;
            } else if (cJSON_GetObjectItemCaseSensitive(rm, "rooms")) {
                const cJSON *cr = NULL;
                cJSON_ArrayForEach(cr, cJSON_GetObjectItemCaseSensitive(rm, "rooms")) {
                    const cJSON *pr = v_find_obj_by_str(rooms, "id", cJSON_GetStringValue(cr));
                    if (pr) cap += cJSON_GetObjectItemCaseSensitive(pr, "capacity")->valueint;
                }
            }
            int eff = cJSON_GetObjectItemCaseSensitive(cl_o, "size")->valueint;
            if (xs[idx].k && strcmp(xs[idx].k, "*") != 0) {
                const cJSON *sec = v_find_obj_by_str(cJSON_GetObjectItemCaseSensitive(cl_o, "sections"), "k", xs[idx].k);
                if (sec) {
                    eff = cJSON_GetObjectItemCaseSensitive(sec, "size")->valueint;
                    if (xs[idx].l && strcmp(xs[idx].l, "*") != 0) {
                        const cJSON *tpg = v_find_obj_by_str(cJSON_GetObjectItemCaseSensitive(sec, "tp_groups"), "l", xs[idx].l);
                        if (tpg) eff = cJSON_GetObjectItemCaseSensitive(tpg, "size")->valueint;
                    }
                }
            }
            if ((double)eff > (1.0 + h06_eps) * (double)cap) {
                planc_report_add(rep, "error", "H06_CAPACITY", "H-06", 0, xs[idx].svc ? xs[idx].svc : "", xs[idx].room ? xs[idx].room : "", "Verify H-06 : capacite depassee.");
                rep->hard_violations++;
            }
        }
        if (c_h07 && rm && sv_o) {
            const cJSON *rts = cJSON_GetObjectItemCaseSensitive(sv_o, "room_types");
            const cJSON *type_rm = rm;
            const cJSON *cmb_rms = cJSON_GetObjectItemCaseSensitive(rm, "rooms");
            if (cmb_rms && cJSON_GetArraySize(cmb_rms) > 0) {
                const cJSON *first_pr = v_find_obj_by_str(rooms, "id", cJSON_GetStringValue(cJSON_GetArrayItem(cmb_rms, 0)));
                if (first_pr) type_rm = first_pr;
            }
            if (!v_room_has_type(type_rm, rts)) {
                planc_report_add(rep, "error", "H07_ROOM_TYPE", "H-07", 0, xs[idx].svc ? xs[idx].svc : "", xs[idx].room ? xs[idx].room : "", "Verify H-07 : type de salle incompatible.");
                rep->hard_violations++;
            }
        }
        if (c_h08 && rm && sv_o) {
            const cJSON *req_eq = cJSON_GetObjectItemCaseSensitive(sv_o, "equipment");
            const cJSON *eq_rm = rm;
            const cJSON *cmb_rms = cJSON_GetObjectItemCaseSensitive(rm, "rooms");
            if (cmb_rms && cJSON_GetArraySize(cmb_rms) > 0) {
                const cJSON *first_pr = v_find_obj_by_str(rooms, "id", cJSON_GetStringValue(cJSON_GetArrayItem(cmb_rms, 0)));
                if (first_pr) eq_rm = first_pr;
            }
            if (!v_room_has_equip(eq_rm, req_eq)) {
                planc_report_add(rep, "error", "H08_EQUIP", "H-08", 0, xs[idx].svc ? xs[idx].svc : "", xs[idx].room ? xs[idx].room : "", "Verify H-08 : equipement manquant.");
                rep->hard_violations++;
            }
        }
        if (c_h09) {
            const cJSON *ta = NULL;
            cJSON_ArrayForEach(ta, xs[idx].n_arr) {
                const cJSON *to = v_find_obj_by_str(teachers, "id", cJSON_GetStringValue(ta));
                const cJSON *av = to ? cJSON_GetObjectItemCaseSensitive(to, "availability") : NULL;
                if (av && !v_avail_span_ok(av, grid_o, xs[idx].day, xs[idx].start_min, xs[idx].end_min)) {
                    planc_report_add(rep, "error", "H09_TEACHER_AVAIL", "H-09", 0, cJSON_GetStringValue(ta) ? cJSON_GetStringValue(ta) : "", xs[idx].day ? xs[idx].day : "", "Verify H-09 : enseignant indisponible.");
                    rep->hard_violations++;
                }
            }
        }
        if (c_h10 && rm) {
            const cJSON *rav = cJSON_GetObjectItemCaseSensitive(rm, "availability");
            if (rav && !v_avail_span_ok(rav, grid_o, xs[idx].day, xs[idx].start_min, xs[idx].end_min)) {
                planc_report_add(rep, "error", "H10_ROOM_AVAIL", "H-10", 0, xs[idx].room ? xs[idx].room : "", xs[idx].day ? xs[idx].day : "", "Verify H-10 : salle indisponible.");
                rep->hard_violations++;
            }
        }
        if (c_h11 && cl_o) {
            const cJSON *cav = cJSON_GetObjectItemCaseSensitive(cl_o, "availability");
            if (cav && !v_avail_span_ok(cav, grid_o, xs[idx].day, xs[idx].start_min, xs[idx].end_min)) {
                planc_report_add(rep, "error", "H11_GROUP_AVAIL", "H-11", 0, xs[idx].j ? xs[idx].j : "", xs[idx].day ? xs[idx].day : "", "Verify H-11 : public indisponible.");
                rep->hard_violations++;
            }
        }
        if (c_h12) {
            const cJSON *f = NULL;
            cJSON_ArrayForEach(f, forb) {
                const char *fd = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(f, "day"));
                int f0 = v_parse_hhmm(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(f, "from")));
                int f1 = v_parse_hhmm(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(f, "to")));
                const char *fsc = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(f, "scope"));
                if (fd && xs[idx].day && strcmp(fd, xs[idx].day) == 0 && v_overlap(xs[idx].start_min, xs[idx].end_min, f0, f1)) {
                    if (!fsc || strcmp(fsc, "all") == 0 || (xs[idx].j && strcmp(fsc, xs[idx].j) == 0)) {
                        planc_report_add(rep, "error", "H12_FORBIDDEN", "H-12", 0, xs[idx].svc ? xs[idx].svc : "", fd, "Verify H-12 : creneau interdit.");
                        rep->hard_violations++;
                    }
                }
            }
        }
        if (c_h13 && grid_o) {
            const cJSON *brks = cJSON_GetObjectItemCaseSensitive(grid_o, "breaks_not_crossable");
            const cJSON *bi = NULL;
            cJSON_ArrayForEach(bi, brks) {
                if (cJSON_IsArray(bi) && cJSON_GetArraySize(bi) >= 2) {
                    int b0 = v_parse_hhmm(cJSON_GetStringValue(cJSON_GetArrayItem(bi, 0)));
                    int b1 = v_parse_hhmm(cJSON_GetStringValue(cJSON_GetArrayItem(bi, 1)));
                    if (b0 >= 0 && b1 > b0 && v_overlap(xs[idx].start_min, xs[idx].end_min, b0, b1)) {
                        planc_report_add(rep, "error", "H13_BREAK_CROSS", "H-13", 0, xs[idx].svc ? xs[idx].svc : "", xs[idx].day ? xs[idx].day : "", "Verify H-13 : coupe une pause non franchissable.");
                        rep->hard_violations++;
                    }
                }
            }
        }
        if (c_h28 && cl_o && rm) {
            const char *ded = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cl_o, "dedicated_room"));
            const char *resv = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(rm, "reserved_for"));
            if (resv && resv[0] && xs[idx].j && strcmp(resv, xs[idx].j) != 0) {
                planc_report_add(rep, "error", "H28_RESERVED", "H-28", 0, xs[idx].j, xs[idx].room ? xs[idx].room : "", "Verify H-28 : salle reservee a une autre classe.");
                rep->hard_violations++;
            }
            if (ded && ded[0] && (!xs[idx].k || strcmp(xs[idx].k, "*") == 0) && xs[idx].room && strcmp(xs[idx].room, ded) != 0) {
                planc_report_add(rep, "error", "H28_DEDICATED", "H-28", 0, xs[idx].j ? xs[idx].j : "", xs[idx].room, "Verify H-28 : salle attitree non respectee.");
                rep->hard_violations++;
            }
        }
    }

    /* H-24: Max minutes per day per pedagogical leaf (class / section / tp_group) */
    if (c_h24) {
        const cJSON *days_j = tm ? cJSON_GetObjectItemCaseSensitive(tm, "days") : NULL;
        const cJSON *cl = NULL;
        cJSON_ArrayForEach(cl, classes) {
            const char *cj = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cl, "j"));
            if (!cj) continue;
            const cJSON *secs = cJSON_GetObjectItemCaseSensitive(cl, "sections");
            int n_sec = cJSON_IsArray(secs) ? cJSON_GetArraySize(secs) : 0;
            const cJSON *dy = NULL;
            cJSON_ArrayForEach(dy, days_j) {
                const char *dstr = cJSON_GetStringValue(dy);
                if (!dstr) continue;
                int max_leaf_mins = 0;
                if (n_sec == 0) {
                    int mins = 0;
                    for (int idx = 0; idx < nx; idx++) {
                        if (xs[idx].j && strcmp(xs[idx].j, cj) == 0 && xs[idx].day && strcmp(xs[idx].day, dstr) == 0 && xs[idx].end_min > xs[idx].start_min)
                            mins += (xs[idx].end_min - xs[idx].start_min);
                    }
                    max_leaf_mins = mins;
                } else {
                    const cJSON *sec = NULL;
                    cJSON_ArrayForEach(sec, secs) {
                        const char *sk = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(sec, "k"));
                        const cJSON *tpgs = cJSON_GetObjectItemCaseSensitive(sec, "tp_groups");
                        int n_tp = cJSON_IsArray(tpgs) ? cJSON_GetArraySize(tpgs) : 0;
                        if (n_tp == 0) {
                            int mins = 0;
                            for (int idx = 0; idx < nx; idx++) {
                                if (xs[idx].j && strcmp(xs[idx].j, cj) == 0 && xs[idx].day && strcmp(xs[idx].day, dstr) == 0 &&
                                    (!xs[idx].k || strcmp(xs[idx].k, "*") == 0 || (sk && strcmp(xs[idx].k, sk) == 0)) && xs[idx].end_min > xs[idx].start_min)
                                    mins += (xs[idx].end_min - xs[idx].start_min);
                            }
                            if (mins > max_leaf_mins) max_leaf_mins = mins;
                        } else {
                            const cJSON *tpg = NULL;
                            cJSON_ArrayForEach(tpg, tpgs) {
                                const char *tl = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(tpg, "l"));
                                int mins = 0;
                                for (int idx = 0; idx < nx; idx++) {
                                    if (xs[idx].j && strcmp(xs[idx].j, cj) == 0 && xs[idx].day && strcmp(xs[idx].day, dstr) == 0 &&
                                        (!xs[idx].k || strcmp(xs[idx].k, "*") == 0 || (sk && strcmp(xs[idx].k, sk) == 0)) &&
                                        (!xs[idx].l || strcmp(xs[idx].l, "*") == 0 || (tl && strcmp(xs[idx].l, tl) == 0)) && xs[idx].end_min > xs[idx].start_min)
                                        mins += (xs[idx].end_min - xs[idx].start_min);
                                }
                                if (mins > max_leaf_mins) max_leaf_mins = mins;
                            }
                        }
                    }
                }
                if (max_leaf_mins > h24_max_min) {
                    planc_report_add(rep, "error", "H24_DAILY_MAX", "H-24", 0, cj, dstr, "Verify H-24 : plafond journalier etudiant depasse.");
                    rep->hard_violations++;
                }
            }
        }
    }

    /* Locks H-16 */
    if (c_h16) {
        const cJSON *lk = NULL;
        cJSON_ArrayForEach(lk, locks) {
            const char *ls = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(lk, "service"));
            int lq = cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(lk, "occurrence")) ? cJSON_GetObjectItemCaseSensitive(lk, "occurrence")->valueint : 1;
            const char *ld = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(lk, "day"));
            const char *lst = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(lk, "start"));
            const char *lrm = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(lk, "room"));
            int lm0 = v_parse_hhmm(lst);
            for (int idx = 0; idx < nx; idx++) {
                if (xs[idx].svc && ls && strcmp(xs[idx].svc, ls) == 0 && xs[idx].q == lq) {
                    if ((ld && (!xs[idx].day || strcmp(xs[idx].day, ld) != 0)) ||
                        (lm0 >= 0 && xs[idx].start_min != lm0) ||
                        (lrm && (!xs[idx].room || strcmp(xs[idx].room, lrm) != 0))) {
                        planc_report_add(rep, "error", "H16_LOCK", "H-16", 0, ls, "", "Verify H-16 : verrou non respecte.");
                        rep->hard_violations++;
                    }
                }
            }
        }
    }

    /* Pairwise H-02, H-03, H-04, H-05 */
    for (int a = 0; a < nx; a++) {
        for (int b = a + 1; b < nx; b++) {
            if (!xs[a].day || !xs[b].day || strcmp(xs[a].day, xs[b].day) != 0) continue;
            if (!v_overlap(xs[a].start_min, xs[a].end_min, xs[b].start_min, xs[b].end_min)) continue;

            if (c_h02) {
                const cJSON *ta = NULL;
                cJSON_ArrayForEach(ta, xs[a].n_arr) {
                    const char *tida = cJSON_GetStringValue(ta);
                    const cJSON *tb = NULL;
                    cJSON_ArrayForEach(tb, xs[b].n_arr) {
                        const char *tidb = cJSON_GetStringValue(tb);
                        if (tida && tidb && strcmp(tida, tidb) == 0) {
                            planc_report_add(rep, "error", "H02_TEACHER", "H-02", 0, tida, xs[a].day, "Verify H-02 : enseignant en double affectation.");
                            rep->hard_violations++;
                        }
                    }
                }
            }
            if (c_h03 && xs[a].room && xs[b].room && strcmp(xs[a].room, xs[b].room) == 0) {
                planc_report_add(rep, "error", "H03_ROOM", "H-03", 0, xs[a].room, xs[a].day, "Verify H-03 : salle en double occupation.");
                rep->hard_violations++;
            }
            if (c_h04 && xs[a].j && xs[b].j && strcmp(xs[a].j, xs[b].j) == 0) {
                bool k_ov = (!xs[a].k || !xs[b].k || strcmp(xs[a].k, "*") == 0 || strcmp(xs[b].k, "*") == 0 || strcmp(xs[a].k, xs[b].k) == 0);
                bool l_ov = (!xs[a].l || !xs[b].l || strcmp(xs[a].l, "*") == 0 || strcmp(xs[b].l, "*") == 0 || strcmp(xs[a].l, xs[b].l) == 0);
                if (k_ov && l_ov) {
                    planc_report_add(rep, "error", "H04_GROUP", "H-04", 0, xs[a].j, xs[a].day, "Verify H-04 : chevauchement de public.");
                    rep->hard_violations++;
                }
            }
            if (c_h05) {
                const cJSON *co = NULL;
                cJSON_ArrayForEach(co, cohorts) {
                    const cJSON *fl = cJSON_GetObjectItemCaseSensitive(co, "follows");
                    bool ha = false, hb = false;
                    const cJSON *fi = NULL;
                    cJSON_ArrayForEach(fi, fl) {
                        const char *fj = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(fi, "j"));
                        const char *fm = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(fi, "m"));
                        if (fj && xs[a].j && strcmp(fj, xs[a].j) == 0 && (!fm || (xs[a].m && strcmp(fm, xs[a].m) == 0))) ha = true;
                        if (fj && xs[b].j && strcmp(fj, xs[b].j) == 0 && (!fm || (xs[b].m && strcmp(fm, xs[b].m) == 0))) hb = true;
                    }
                    if (ha && hb) {
                        const char *cid = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(co, "id"));
                        planc_report_add(rep, "error", "H05_COHORT", "H-05", 0, cid ? cid : "", xs[a].day, "Verify H-05 : conflit cohorte AJAC.");
                        rep->hard_violations++;
                    }
                }
            }
        }
    }

    free(xs);
}

static void v_verify_exams(const cJSON *inst_j, const cJSON *sol_j, planc_report *rep) {
    const cJSON *students = cJSON_GetObjectItemCaseSensitive(inst_j, "students");
    const cJSON *exams = cJSON_GetObjectItemCaseSensitive(inst_j, "exams");
    const cJSON *enrollments = cJSON_GetObjectItemCaseSensitive(inst_j, "enrollments");
    const cJSON *rooms = cJSON_GetObjectItemCaseSensitive(inst_j, "rooms");
    const cJSON *events = cJSON_GetObjectItemCaseSensitive(sol_j, "events");
    const cJSON *seating = cJSON_GetObjectItemCaseSensitive(sol_j, "seating");
    const cJSON *sess_arr = cJSON_GetObjectItemCaseSensitive(inst_j, "sessions");
    const cJSON *tchs = cJSON_GetObjectItemCaseSensitive(inst_j, "teachers");
    const cJSON *cons = cJSON_GetObjectItemCaseSensitive(inst_j, "constraints");

    int invig_ratio = 25;
    int min_invig = 2;
    if (cJSON_IsArray(sess_arr) && cJSON_GetArraySize(sess_arr) > 0) {
        const cJSON *s0 = cJSON_GetArrayItem(sess_arr, 0);
        const cJSON *imr = cJSON_GetObjectItemCaseSensitive(s0, "invig_min_per_room");
        const cJSON *ir = cJSON_GetObjectItemCaseSensitive(s0, "invig_ratio");
        if (cJSON_IsNumber(imr)) min_invig = imr->valueint;
        if (cJSON_IsNumber(ir) && ir->valueint > 0) invig_ratio = ir->valueint;
    }
    bool has_teachers = (cJSON_IsArray(tchs) && cJSON_GetArraySize(tchs) > 0);
    bool c_eh13 = v_constraint_is_hard(cons, "EH-13", true);
    bool c_eh14 = v_constraint_is_hard(cons, "EH-14", true);
    bool c_eh16 = v_constraint_is_hard(cons, "EH-16", true);

    const cJSON *periods_arr = cJSON_GetObjectItemCaseSensitive(inst_j, "periods");
    if (!cJSON_IsArray(periods_arr) && cJSON_IsArray(sess_arr) && cJSON_GetArraySize(sess_arr) > 0) {
        periods_arr = cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(sess_arr, 0), "periods");
    }
    const cJSON *tm_ex = cJSON_GetObjectItemCaseSensitive(inst_j, "time");
    const cJSON *grids_ex = tm_ex ? cJSON_GetObjectItemCaseSensitive(tm_ex, "grids") : NULL;
    const cJSON *grid0_ex = cJSON_IsArray(grids_ex) ? cJSON_GetArrayItem(grids_ex, 0) : NULL;

    int nev = cJSON_IsArray(events) ? cJSON_GetArraySize(events) : 0;
    typedef struct {
        const char *ev_id;
        const char *exam_id;
        const char *p_id;
        const char *date;
        int start_min;
        int end_min;
        int passage;
        const cJSON *rooms_arr;
    } v_ev_t;
    v_ev_t *evs = (v_ev_t *)calloc((size_t)(nev + 1), sizeof(v_ev_t));
    {
        int i = 0;
        const cJSON *eo = NULL;
        cJSON_ArrayForEach(eo, events) {
            evs[i].ev_id = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(eo, "event"));
            evs[i].exam_id = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(eo, "exam"));
            const cJSON *po = cJSON_GetObjectItemCaseSensitive(eo, "period");
            evs[i].p_id = po ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(po, "id")) : NULL;
            evs[i].date = po ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(po, "date")) : NULL;
            evs[i].start_min = po ? v_parse_hhmm(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(po, "start"))) : -1;
            evs[i].end_min = po ? v_parse_hhmm(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(po, "end"))) : -1;
            evs[i].passage = v_event_passage_from_id(evs[i].ev_id);
            evs[i].rooms_arr = cJSON_GetObjectItemCaseSensitive(eo, "rooms");

            /* Independent period & duration & EH-16 verification against raw instance */
            const cJSON *exo = v_find_obj_by_str(exams, "id", evs[i].exam_id);
            if (!exo) {
                planc_report_add(rep, "error", "UNKNOWN_EXAM", "EH-01", 0, evs[i].exam_id ? evs[i].exam_id : "?", "",
                                 "Verify : evenement reference une epreuve inconnue.");
                rep->hard_violations++;
            }
            const cJSON *matched_p = NULL;
            if (cJSON_IsArray(periods_arr) && evs[i].date && evs[i].start_min >= 0) {
                const cJSON *cand_p = NULL;
                cJSON_ArrayForEach(cand_p, periods_arr) {
                    const char *cp_id = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cand_p, "id"));
                    const char *cp_dt = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cand_p, "date"));
                    int cp_st = v_parse_hhmm(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cand_p, "start")));
                    int cp_en = v_parse_hhmm(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(cand_p, "end")));
                    if (cp_dt && strcmp(cp_dt, evs[i].date) == 0 && cp_st == evs[i].start_min && cp_en > cp_st) {
                        if (!evs[i].p_id || !cp_id || strcmp(evs[i].p_id, cp_id) == 0) {
                            matched_p = cand_p;
                            break;
                        }
                    }
                }
            }
            if (!matched_p || evs[i].end_min <= evs[i].start_min) {
                planc_report_add(rep, "error", "EH03_INVALID_PERIOD", "EH-03", 0, evs[i].ev_id ? evs[i].ev_id : "?",
                                 evs[i].date ? evs[i].date : "?",
                                 "Verify EH-03 : periode d'examen absente de la session ou plage invalide.");
                rep->hard_violations++;
            } else {
                int p_end = v_parse_hhmm(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(matched_p, "end")));
                if (evs[i].end_min > p_end) {
                    planc_report_add(rep, "error", "EH03_EXCEEDS_PERIOD", "EH-03", 0, evs[i].ev_id ? evs[i].ev_id : "", evs[i].date,
                                     "Verify EH-03 : fin de l'epreuve depasse la periode autorisee.");
                    rep->hard_violations++;
                }
            }
            if (c_eh16 && exo && evs[i].date && evs[i].start_min >= 0 && evs[i].end_min > evs[i].start_min) {
                const char *resp_id = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(exo, "responsible"));
                if (resp_id && resp_id[0]) {
                    const cJSON *resp_t = v_find_obj_by_str(tchs, "id", resp_id);
                    const cJSON *rav = resp_t ? cJSON_GetObjectItemCaseSensitive(resp_t, "availability") : NULL;
                    const char *wd = v_iso_weekday(evs[i].date);
                    if (rav && wd && !v_avail_span_ok_with_default(rav, grid0_ex, wd, evs[i].start_min, evs[i].end_min)) {
                        planc_report_add(rep, "error", "EH16_RESP_UNAVAIL", "EH-16", 0, resp_id, evs[i].date,
                                         "Verify EH-16 : enseignant responsable indisponible ce jour/creneau.");
                        rep->hard_violations++;
                    }
                }
            }
            i++;
        }
    }

    int nstu = cJSON_IsArray(students) ? cJSON_GetArraySize(students) : 0;
    const char **stu_ids = (const char **)calloc((size_t)(nstu + 1), sizeof(const char *));
    {
        int i = 0;
        const cJSON *st = NULL;
        cJSON_ArrayForEach(st, students) {
            stu_ids[i++] = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(st, "id"));
        }
    }

    int nseat = cJSON_IsArray(seating) ? cJSON_GetArraySize(seating) : 0;
    typedef struct {
        const char *stu;
        const char *ev;
        const char *room;
        int ev_idx;
        int stu_idx;
    } v_seat_t;
    v_seat_t *seats = (v_seat_t *)calloc((size_t)(nseat + 1), sizeof(v_seat_t));
    {
        int s = 0;
        const cJSON *so = NULL;
        cJSON_ArrayForEach(so, seating) {
            seats[s].stu = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(so, "student"));
            seats[s].ev = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(so, "event"));
            seats[s].room = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(so, "i"));
            seats[s].ev_idx = -1;
            seats[s].stu_idx = -1;
            if (seats[s].ev) {
                for (int e = 0; e < nev; e++) {
                    if (evs[e].ev_id && strcmp(evs[e].ev_id, seats[s].ev) == 0) { seats[s].ev_idx = e; break; }
                }
            }
            s++;
        }
    }

    int hcap = 1;
    while (hcap < (nstu + 16) * 2) hcap <<= 1;
    int *ht_idx = (int *)malloc((size_t)hcap * sizeof(int));
    for (int i = 0; i < hcap; i++) ht_idx[i] = -1;
    for (int i = 0; i < nstu; i++) {
        if (!stu_ids[i]) continue;
        uint32_t h = 2166136261u;
        for (const char *p = stu_ids[i]; *p; p++) h = (h ^ (uint8_t)*p) * 16777619u;
        int slot = (int)(h & (uint32_t)(hcap - 1));
        while (ht_idx[slot] >= 0) slot = (slot + 1) & (hcap - 1);
        ht_idx[slot] = i;
    }

    int *stu_head = (int *)malloc((size_t)(nstu + 1) * sizeof(int));
    int *seat_next = (int *)malloc((size_t)(nseat + 1) * sizeof(int));
    for (int i = 0; i <= nstu; i++) stu_head[i] = -1;
    for (int s = 0; s < nseat; s++) {
        seat_next[s] = -1;
        if (!seats[s].stu) continue;
        uint32_t h = 2166136261u;
        for (const char *p = seats[s].stu; *p; p++) h = (h ^ (uint8_t)*p) * 16777619u;
        int slot = (int)(h & (uint32_t)(hcap - 1));
        while (ht_idx[slot] >= 0) {
            int si = ht_idx[slot];
            if (strcmp(stu_ids[si], seats[s].stu) == 0) {
                seats[s].stu_idx = si;
                seat_next[s] = stu_head[si];
                stu_head[si] = s;
                break;
            }
            slot = (slot + 1) & (hcap - 1);
        }
    }

    /* 1. Verify seating completeness, passage consistency & uniqueness per enrollment (EH-01 & EH-04) */
    const cJSON *enr = NULL;
    cJSON_ArrayForEach(enr, enrollments) {
        const cJSON *se = cJSON_GetObjectItemCaseSensitive(enr, "sits_exam");
        if (cJSON_IsBool(se) && !cJSON_IsTrue(se)) continue;
        const char *stu = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(enr, "student"));
        const char *item = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(enr, "item"));
        const cJSON *pv = cJSON_GetObjectItemCaseSensitive(enr, "passage");
        int exp_pass = cJSON_IsNumber(pv) ? pv->valueint : 1;
        if (!stu || !item) continue;

        int si = -1;
        uint32_t h = 2166136261u;
        for (const char *p = stu; *p; p++) h = (h ^ (uint8_t)*p) * 16777619u;
        int slot = (int)(h & (uint32_t)(hcap - 1));
        while (ht_idx[slot] >= 0) {
            if (strcmp(stu_ids[ht_idx[slot]], stu) == 0) { si = ht_idx[slot]; break; }
            slot = (slot + 1) & (hcap - 1);
        }
        int hits = 0, wrong_pass = 0;
        if (si >= 0) {
            for (int s = stu_head[si]; s >= 0; s = seat_next[s]) {
                int e = seats[s].ev_idx;
                if (e >= 0 && evs[e].exam_id && strcmp(evs[e].exam_id, item) == 0) {
                    hits++;
                    if (evs[e].passage != exp_pass) wrong_pass++;
                }
            }
        }
        if (hits == 0) {
            rep->students_without_room++;
            rep->hard_violations++;
        } else if (hits > 1) {
            rep->students_in_several_rooms++;
            rep->hard_violations++;
        }
        if (wrong_pass > 0) {
            planc_report_add(rep, "error", "EH01_WRONG_PASSAGE", "EH-01", 0, stu, item, "Etudiant affecte au mauvais passage d'epreuve.");
            rep->hard_violations += wrong_pass;
        }
    }

    /* 2. Check room counts, capacity (EH-05), room types (EH-07) & EH-13 invigilator ratio */
    for (int e = 0; e < nev; e++) {
        const cJSON *exo = v_find_obj_by_str(exams, "id", evs[e].exam_id);
        const cJSON *ex_rts = exo ? cJSON_GetObjectItemCaseSensitive(exo, "room_types") : NULL;
        const cJSON *ro = NULL;
        cJSON_ArrayForEach(ro, evs[e].rooms_arr) {
            const char *rid = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(ro, "i"));
            int reported_cnt = cJSON_GetObjectItemCaseSensitive(ro, "count")->valueint;
            int actual_cnt = 0;
            for (int s = 0; s < nseat; s++) {
                if (seats[s].ev_idx == e && seats[s].room && rid && strcmp(seats[s].room, rid) == 0) actual_cnt++;
            }
            if (actual_cnt != reported_cnt) {
                rep->count_mismatches++;
                rep->hard_violations++;
            }
            const cJSON *rm = v_find_obj_by_str(rooms, "id", rid);
            if (!rm) {
                planc_report_add(rep, "error", "UNKNOWN_ROOM", "EH-05", 0, rid ? rid : "?", evs[e].ev_id ? evs[e].ev_id : "",
                                 "Verify : salle inconnue dans la repartition d'examen.");
                rep->hard_violations++;
            } else {
                const cJSON *ec = cJSON_GetObjectItemCaseSensitive(rm, "exam_capacity");
                int cap = cJSON_IsNumber(ec) ? ec->valueint : (cJSON_GetObjectItemCaseSensitive(rm, "capacity")->valueint / 2);
                if (actual_cnt > cap) {
                    rep->rooms_over_capacity++;
                    rep->hard_violations++;
                }
                if (ex_rts && !v_room_has_type(rm, ex_rts)) {
                    planc_report_add(rep, "error", "EH07_ROOM_TYPE", "EH-07", 0, rid ? rid : "", evs[e].ev_id ? evs[e].ev_id : "", "Salle incompatible avec l'epreuve.");
                    rep->hard_violations++;
                }
            }
            if (c_eh13 && has_teachers && actual_cnt > 0) {
                const cJSON *inv_arr = cJSON_GetObjectItemCaseSensitive(ro, "invigilators");
                int n_inv_r = cJSON_IsArray(inv_arr) ? cJSON_GetArraySize(inv_arr) : 0;
                int need_ratio = (actual_cnt + invig_ratio - 1) / invig_ratio;
                int need = (need_ratio > min_invig) ? need_ratio : min_invig;
                if (n_inv_r < need) {
                    char msg[160];
                    snprintf(msg, sizeof(msg), "Nombre insuffisant de surveillants (%d/%d requis pour %d etudiants).", n_inv_r, need, actual_cnt);
                    planc_report_add(rep, "error", "EH13_INVIGILATORS", "EH-13", 0, rid ? rid : "", "", msg);
                    rep->hard_violations++;
                }
            }
        }
    }

    /* 2b. Check EH-14 invigilator uniqueness across overlapping events */
    if (c_eh14) {
        for (int e1 = 0; e1 < nev; e1++) {
            for (int e2 = e1; e2 < nev; e2++) {
                if (!evs[e1].date || !evs[e2].date || strcmp(evs[e1].date, evs[e2].date) != 0) continue;
                if (e1 != e2 && !v_overlap(evs[e1].start_min, evs[e1].end_min, evs[e2].start_min, evs[e2].end_min)) continue;
                const cJSON *r1 = NULL;
                int idx1 = 0;
                cJSON_ArrayForEach(r1, evs[e1].rooms_arr) {
                    const cJSON *r2 = NULL;
                    int idx2 = 0;
                    cJSON_ArrayForEach(r2, evs[e2].rooms_arr) {
                        if (e1 == e2 && idx2 <= idx1) { idx2++; continue; }
                        const char *rid1 = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(r1, "i"));
                        const char *rid2 = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(r2, "i"));
                        if (rid1 && rid2 && strcmp(rid1, rid2) == 0 && e1 != e2) { idx2++; continue; }
                        const cJSON *i1 = cJSON_GetObjectItemCaseSensitive(r1, "invigilators");
                        const cJSON *i2 = cJSON_GetObjectItemCaseSensitive(r2, "invigilators");
                        const cJSON *t1 = NULL;
                        cJSON_ArrayForEach(t1, i1) {
                            const char *s1 = cJSON_GetStringValue(t1);
                            const cJSON *t2 = NULL;
                            cJSON_ArrayForEach(t2, i2) {
                                const char *s2 = cJSON_GetStringValue(t2);
                                if (s1 && s2 && strcmp(s1, s2) == 0) {
                                    planc_report_add(rep, "error", "EH14_INVIG_OVERLAP", "EH-14", 0, s1, evs[e1].date, "Surveillant affecte simultanement dans deux salles.");
                                    rep->hard_violations++;
                                }
                            }
                        }
                        idx2++;
                    }
                    idx1++;
                }
            }
        }
    }

    /* 3. EH-02 (LOCKED) per student without fixed 128 cap */
    for (int si = 0; si < nstu; si++) {
        typedef struct { const char *ev; const char *date; int s; int e; } st_ev_t;
        int cap = 16, cnt = 0;
        st_ev_t *list = (st_ev_t *)malloc((size_t)cap * sizeof(st_ev_t));
        for (int s = stu_head[si]; s >= 0; s = seat_next[s]) {
            int e = seats[s].ev_idx;
            if (e >= 0) {
                if (cnt >= cap) {
                    cap *= 2;
                    list = (st_ev_t *)realloc(list, (size_t)cap * sizeof(st_ev_t));
                }
                list[cnt++] = (st_ev_t){ evs[e].ev_id, evs[e].date, evs[e].start_min, evs[e].end_min };
            }
        }
        for (int a = 0; a < cnt; a++) {
            for (int b = a + 1; b < cnt; b++) {
                if (list[a].date && list[b].date && strcmp(list[a].date, list[b].date) == 0 &&
                    v_overlap(list[a].s, list[a].e, list[b].s, list[b].e)) {
                    char msg[256];
                    snprintf(msg, sizeof(msg), "Verify EH-02 : etudiant %.64s a deux epreuves simultanees (%.48s et %.48s) le %.16s.",
                             stu_ids[si], list[a].ev, list[b].ev, list[a].date);
                    planc_report_add(rep, "error", "EH02_STUDENT_OVERLAP", "EH-02", 0, stu_ids[si], list[a].date, msg);
                    rep->locked_violations++;
                    rep->hard_violations++;
                }
            }
        }
        free(list);
    }

    free(stu_head);
    free(seat_next);
    free(ht_idx);
    free(seats);
    free(stu_ids);
    free(evs);
}

static planc_status v_run_verify_json(const planc_instance *inst, cJSON *sol_j, const planc_solution *sol, planc_report **out) {
    planc_report *rep = planc_report_new();
    if (!rep) { cJSON_Delete(sol_j); return PLANC_E_NOMEM; }

    cJSON *inst_j = (inst->raw_json) ? cJSON_ParseWithLength(inst->raw_json, inst->raw_json_len) : NULL;
    if (!inst_j) {
        cJSON_Delete(sol_j);
        rep->valid = false;
        rep->engine_agrees = false;
        if (out) *out = rep; else planc_free_report(rep);
        return PLANC_E_INTERNAL;
    }

    if (inst->problem == PLANC_PB_TIMETABLE)
        v_verify_timetable(inst_j, sol_j, rep);
    else
        v_verify_exams(inst_j, sol_j, rep);

    if (sol) {
        rep->engine_reported_hard = sol->hard_violations;
        rep->engine_reported_soft = sol->soft_cost;
        rep->soft_cost = sol->soft_cost;
        rep->valid = (rep->hard_violations == 0 && rep->locked_violations == 0);
        bool eng_hard_zero = (sol->hard_violations == 0 && sol->locked_violations == 0);
        rep->engine_agrees = (eng_hard_zero == rep->valid);
    } else {
        const cJSON *sc = cJSON_GetObjectItemCaseSensitive(sol_j, "score");
        const cJSON *hv = sc ? cJSON_GetObjectItemCaseSensitive(sc, "hard") : NULL;
        const cJSON *sv = sc ? cJSON_GetObjectItemCaseSensitive(sc, "soft") : NULL;
        long r_h = cJSON_IsNumber(hv) ? hv->valueint : 0;
        rep->engine_reported_hard = r_h;
        rep->engine_reported_soft = cJSON_IsNumber(sv) ? sv->valuedouble : 0.0;
        rep->soft_cost = rep->engine_reported_soft;
        rep->valid = (rep->hard_violations == 0 && rep->locked_violations == 0);
        rep->engine_agrees = ((r_h == 0) == rep->valid);
    }
    strcpy(rep->outcome, rep->valid ? "VERIFIED_OK" : "VERIFIED_INVALID");
    rep->extra_json = cJSON_CreateObject();
    if (inst->problem == PLANC_PB_EXAMS) {
        cJSON_AddStringToObject(rep->extra_json, "verification_scope",
                                "EH-01, EH-02 (par etudiant), EH-03 (periodes/durees), EH-04, EH-05, EH-07, EH-13, EH-14, EH-16 (dispo responsable)");
    } else {
        cJSON_AddStringToObject(rep->extra_json, "verification_scope",
                                "H-01..H-05, H-06..H-13, H-16, H-24, H-28 (durees, jours, salles, dispos, pauses, AJAC)");
    }

    cJSON_Delete(inst_j);
    cJSON_Delete(sol_j);

    if (out) *out = rep; else planc_free_report(rep);
    return (rep->valid && rep->engine_agrees) ? PLANC_OK : PLANC_E_VERIFY_FAILED;
}

planc_status planc_verify_independent(const planc_instance *inst, const planc_solution *sol, planc_report **out) {
    if (!inst || !sol) return PLANC_E_REF;
    char *sol_str = planc_solution_to_json(inst, sol);
    cJSON *sol_j = sol_str ? cJSON_Parse(sol_str) : NULL;
    planc_free_string(sol_str);
    if (!sol_j) return PLANC_E_PARSE;
    return v_run_verify_json(inst, sol_j, sol, out);
}

planc_status planc_verify_raw(const planc_instance *inst, const char *sol_json, size_t len, planc_report **out) {
    if (!inst || !sol_json) return PLANC_E_REF;
    cJSON *sol_j = cJSON_ParseWithLength(sol_json, len);
    if (!sol_j) return PLANC_E_PARSE;
    return v_run_verify_json(inst, sol_j, NULL, out);
}

/* ---------- Public Dispatchers ---------- */
planc_status planc_solve(planc_instance *inst, const planc_params *prm,
                         const planc_solution *warm_start,
                         planc_progress_cb cb, void *user,
                         planc_solution **out) {
    if (!inst || !out) return PLANC_E_REF;
    inst->cancel_requested = 0;
    planc_params eff = inst->default_params;
    if (prm) eff = *prm;
    if (inst->problem == PLANC_PB_EXAMS)
        return planc_solve_exams(inst, &eff, warm_start, cb, user, out);
    return planc_solve_timetable(inst, &eff, warm_start, cb, user, out);
}

planc_status planc_evaluate(const planc_instance *inst, const planc_solution *sol, planc_report **out) {
    if (!inst || !sol) return PLANC_E_REF;
    planc_report *rep = planc_report_new();
    if (!rep) return PLANC_E_NOMEM;
    planc_status st = (inst->problem == PLANC_PB_EXAMS)
        ? planc_evaluate_exams(inst, sol, rep)
        : planc_evaluate_timetable(inst, sol, rep);
    if (out) *out = rep; else planc_free_report(rep);
    return st;
}

planc_status planc_verify(const planc_instance *inst, const planc_solution *sol, planc_report **out) {
    if (!inst || !sol) return PLANC_E_REF;
    return planc_verify_independent(inst, sol, out);
}

planc_status planc_move_options(const planc_instance *inst, const planc_solution *sol,
                                int item_index, planc_report **out) {
    if (!inst || !sol) return PLANC_E_REF;
    planc_report *rep = planc_report_new();
    if (!rep) return PLANC_E_NOMEM;
    planc_status st = (inst->problem == PLANC_PB_EXAMS)
        ? planc_move_options_ex(inst, sol, item_index, rep)
        : planc_move_options_tt(inst, sol, item_index, rep);
    if (out) *out = rep; else planc_free_report(rep);
    return st;
}

planc_status planc_apply_move(planc_instance *inst, planc_solution *sol, const char *move_json) {
    if (!inst || !sol || !move_json) return PLANC_E_REF;
    cJSON *mv = cJSON_Parse(move_json);
    if (!mv) return PLANC_E_PARSE;
    planc_status st = (inst->problem == PLANC_PB_EXAMS)
        ? planc_apply_move_ex(inst, sol, mv)
        : planc_apply_move_tt(inst, sol, mv);
    cJSON_Delete(mv);
    return st;
}
