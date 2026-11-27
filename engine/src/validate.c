#include "internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool room_matches_types(const room_t *r, const char types[][32], int n_types) {
    if (n_types == 0) return true;
    for (int i = 0; i < n_types; i++) {
        if (strcmp(types[i], "any") == 0 || strcmp(types[i], "") == 0) return true;
        for (int j = 0; j < r->n_types; j++) {
            if (strcmp(types[i], r->types[j]) == 0) return true;
        }
    }
    return false;
}

static bool room_has_equip(const room_t *r, const int req[PLANC_MAX_EQUIP]) {
    for (int e = 0; e < PLANC_MAX_EQUIP; e++) {
        if (req[e] > 0 && r->equip_qty[e] < req[e]) return false;
    }
    return true;
}

static bool span_is_forbidden(const planc_instance *inst, int day, int t0, int t1, const class_t *cl) {
    for (int i = 0; i < inst->n_forbidden; i++) {
        const forbidden_span_t *f = &inst->forbidden[i];
        if (f->day != day) continue;
        if (!planc_intervals_overlap(t0, t1, f->start_tick, f->end_tick)) continue;
        if (strcmp(f->scope, "all") == 0 || strcmp(f->scope, cl->j) == 0 || strcmp(f->scope, cl->filiere) == 0)
            return true;
    }
    return false;
}

static bool span_crosses_break(const time_grid_t *g, int t0, int t1) {
    for (int b = 0; b < g->n_breaks; b++) {
        if (t0 < g->breaks[b][0] && t1 > g->breaks[b][1]) return true;
        if (planc_intervals_overlap(t0, t1, g->breaks[b][0], g->breaks[b][1])) return true;
    }
    return false;
}

planc_status planc_validate_internal(const planc_instance *inst, planc_report *rep) {
    if (!inst || !rep) return PLANC_E_INTERNAL;
    rep->valid = true;
    rep->hard_violations = 0;
    bool has_warnings = false;

    if (inst->problem == PLANC_PB_TIMETABLE) {
        if (inst->n_services == 0) {
            if (inst->reject_empty_project) {
                planc_report_add(rep, "error", "EMPTY_PROJECT", "", 0, "", "",
                                 "Projet vide : aucun service d'enseignement n'est defini.");
                rep->valid = false;
                rep->hard_violations++;
                strcpy(rep->outcome, "PROVEN_INFEASIBLE");
                return PLANC_E_PROVEN_INFEASIBLE;
            }
            planc_report_add(rep, "warning", "EMPTY_PROJECT", "", 0, "", "",
                             "Projet vide : aucun service d'enseignement n'est defini (mode prudent : avertissement).");
            has_warnings = true;
        }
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
            const tt_item_t *item = &inst->tt_items[it];
            const service_t *sv = &inst->services[item->service_idx];
            const class_t *cl = &inst->classes[sv->j_idx];
            if (sv->n_teachers == 0) {
                char msg[256];
                snprintf(msg, sizeof(msg), "Le service %.60s (%.140s) n'a aucun enseignant affecte.", sv->id, inst->subjects[sv->m_idx].name);
                planc_report_add(rep, "error", "SERVICE_NO_TEACHER", "H-01", 0, sv->id, "", msg);
                rep->valid = false; rep->hard_violations++;
            }
            if (item->grid_idx < 0 || item->grid_idx >= inst->n_grids) {
                planc_report_add(rep, "error", "GRID_MISSING", "H-13", 0, cl->j, "", "Grille horaire manquante pour la classe.");
                rep->valid = false; rep->hard_violations++;
                continue;
            }
            const time_grid_t *g = &inst->grids[item->grid_idx];
            int valid_opts = 0;
            int room_cap_ok = 0, room_type_ok = 0, room_eq_ok = 0;
            int span_fit_ok = 0, break_ok = 0, forb_ok = 0, room_av_ok = 0, teach_av_ok = 0, leaf_av_ok = 0;

            for (int r = 0; r < inst->n_rooms; r++) {
                const room_t *rm = &inst->rooms[r];
                if (!rm->active) continue;
                if (item->lock_room >= 0 && r != item->lock_room) continue;
                if (h28 && rm->reserved_for[0] && strcmp(rm->reserved_for, cl->j) != 0) continue;
                if (h28 && sv->k_idx < 0 && cl->dedicated_room[0] && strcmp(rm->id, cl->dedicated_room) != 0) continue;
                if (h07 && !room_matches_types(rm, sv->room_types, sv->n_room_types)) continue;
                room_type_ok++;
                if (h06 && (double)sv->size > (1.0 + eps) * (double)rm->capacity) continue;
                room_cap_ok++;
                if (h08 && !room_has_equip(rm, sv->equip_req)) continue;
                room_eq_ok++;

                for (int d = 0; d < inst->n_days; d++) {
                    if (item->lock_day >= 0 && d != item->lock_day) continue;
                    for (int sl = 0; sl < g->n_slots; sl++) {
                        int t0 = g->slots[sl].start_tick;
                        int t1 = t0 + item->duration_ticks;
                        if (item->lock_tick >= 0 && t0 != item->lock_tick) continue;
                        if (g->n_slots > 0 && t1 > g->slots[g->n_slots - 1].end_tick) continue;
                        span_fit_ok++;
                        if (span_crosses_break(g, t0, t1)) continue;
                        break_ok++;
                        if (h12 && span_is_forbidden(inst, d, t0, t1, cl)) continue;
                        forb_ok++;
                        if (h10 && !planc_span_room_avail(inst, r, item->grid_idx, d, t0, t1)) continue;
                        room_av_ok++;
                        bool t_ok = true;
                        if (h09) {
                            for (int ti = 0; ti < sv->n_teachers; ti++) {
                                if (!planc_span_teacher_avail(inst, sv->teachers[ti], item->grid_idx, d, t0, t1, NULL)) { t_ok = false; break; }
                            }
                        }
                        if (!t_ok) continue;
                        teach_av_ok++;
                        bool l_ok = true;
                        if (h11) {
                            for (int li = 0; li < item->n_leaves; li++) {
                                if (!planc_span_leaf_avail(inst, item->leaves[li], item->grid_idx, d, t0, t1)) { l_ok = false; break; }
                            }
                        }
                        if (!l_ok) continue;
                        leaf_av_ok++;
                        valid_opts++;
                    }
                }
            }
            if (valid_opts == 0) {
                char msg[512];
                if (room_type_ok == 0)
                    snprintf(msg, sizeof(msg), "La seance %.60s (%.140s) n'a aucune salle active du type requis (ou salle attitree/reservee incompatible).", sv->id, inst->subjects[sv->m_idx].name);
                else if (room_cap_ok == 0)
                    snprintf(msg, sizeof(msg), "La seance %.60s (%.130s, %d etudiants) depasse la capacite des salles compatibles.", sv->id, inst->subjects[sv->m_idx].name, sv->size);
                else if (room_eq_ok == 0)
                    snprintf(msg, sizeof(msg), "La seance %.60s (%.140s) n'a aucune salle avec les equipements requis.", sv->id, inst->subjects[sv->m_idx].name);
                else if (span_fit_ok == 0)
                    snprintf(msg, sizeof(msg), "La seance %.50s : duree %d min (%d ticks de %d min) incompatible avec la grille '%s' (fin depassee ou verrou).",
                             sv->id, sv->duration_min, item->duration_ticks, inst->tick_minutes, g->id);
                else if (break_ok == 0)
                    snprintf(msg, sizeof(msg), "La seance %.50s (duree %d min) coupe une pause non franchissable de la grille '%s'.",
                             sv->id, sv->duration_min, g->id);
                else if (forb_ok == 0)
                    snprintf(msg, sizeof(msg), "La seance %.50s : toutes les plages de la grille '%s' tombent sur un creneau interdit (H-12).", sv->id, g->id);
                else if (room_av_ok == 0)
                    snprintf(msg, sizeof(msg), "La seance %.50s : aucune salle compatible n'est disponible aux creneaux valides (H-10).", sv->id);
                else if (teach_av_ok == 0)
                    snprintf(msg, sizeof(msg), "La seance %.50s : enseignant(s) indisponible(s) sur tous les creneaux compatibles (H-09).", sv->id);
                else
                    snprintf(msg, sizeof(msg), "La seance %.50s : indisponibilite du groupe/classe sur tous les creneaux compatibles (H-11).", sv->id);
                planc_report_add(rep, "error", "ROOM_DOMAIN_EMPTY", "H-06", 0, sv->id, "", msg);
                rep->valid = false;
                rep->hard_violations++;
            }
        }

        /* Teacher demand vs availability / max_week_min */
        for (int t = 0; t < inst->n_teachers; t++) {
            int req_min = 0;
            for (int s = 0; s < inst->n_services; s++) {
                for (int k = 0; k < inst->services[s].n_teachers; k++) {
                    if (inst->services[s].teachers[k] == t)
                        req_min += inst->services[s].H * inst->services[s].duration_min;
                }
            }
            if (req_min > inst->teachers[t].max_week_min && planc_constraint_mode(inst, "H-14", C_MODE_HARD) == C_MODE_HARD) {
                char msg[256];
                snprintf(msg, sizeof(msg), "%s doit assurer %dh%02d mais son plafond hebdomadaire est de %dh%02d.",
                         inst->teachers[t].name, req_min / 60, req_min % 60,
                         inst->teachers[t].max_week_min / 60, inst->teachers[t].max_week_min % 60);
                planc_report_add(rep, "error", "TEACHER_OVERLOADED", "H-14", 0, inst->teachers[t].id, "", msg);
                rep->valid = false;
                rep->hard_violations++;
            }
        }
        if (!rep->valid) {
            strcpy(rep->outcome, "PROVEN_INFEASIBLE");
            return PLANC_E_PROVEN_INFEASIBLE;
        }
        strcpy(rep->outcome, has_warnings ? "VALIDATED_WITH_WARNINGS" : "VALIDATED");
        return PLANC_OK;
    }

    /* ---------- Exams Diagnostics & Clique Certificate ---------- */
    int nev = inst->n_events;
    if (inst->n_exams == 0 || nev == 0) {
        if (inst->reject_empty_project) {
            planc_report_add(rep, "error", "EMPTY_PROJECT", "EH-01", 0, "", "",
                             "Projet vide : aucune epreuve d'examen definie.");
            rep->valid = false; rep->hard_violations++;
            strcpy(rep->outcome, "PROVEN_INFEASIBLE");
            return PLANC_E_PROVEN_INFEASIBLE;
        }
        planc_report_add(rep, "warning", "EMPTY_PROJECT", "EH-01", 0, "", "",
                         "Projet vide : aucune epreuve d'examen ou inscription active.");
        has_warnings = true;
    }
    if (nev == 0 || inst->n_periods == 0) {
        if (nev > 0 && inst->n_periods == 0) {
            planc_report_add(rep, "error", "NO_EXAM_PERIODS", "EH-01", 0, "", "", "Aucune periode d'examen definie.");
            rep->valid = false; rep->hard_violations++;
            strcpy(rep->outcome, "PROVEN_INFEASIBLE");
            return PLANC_E_PROVEN_INFEASIBLE;
        }
        strcpy(rep->outcome, has_warnings ? "VALIDATED_WITH_WARNINGS" : "VALIDATED");
        return PLANC_OK;
    }

    /* T-15: Check student enrollment coverage (warn or error depending on policy) */
    if (inst->n_students > 0) {
        unsigned char *stu_has_enr = (unsigned char *)calloc((size_t)inst->n_students, 1);
        for (int i = 0; i < inst->n_enrollments; i++) {
            if (inst->enrollments[i].sits_exam &&
                inst->enrollments[i].student_idx >= 0 &&
                inst->enrollments[i].student_idx < inst->n_students) {
                stu_has_enr[inst->enrollments[i].student_idx] = 1;
            }
        }
        int missing_cnt = 0;
        for (int s = 0; s < inst->n_students; s++) {
            if (!stu_has_enr[s]) {
                missing_cnt++;
                if (missing_cnt <= 10) {
                    char msg[256];
                    snprintf(msg, sizeof(msg), "L'etudiant '%s' n'a aucune inscription d'examen active.", inst->students[s].id);
                    planc_report_add(rep, inst->strict_student_enrollment ? "error" : "warning",
                                     "STUDENT_NO_ENROLLMENT", "EH-01", 0, inst->students[s].id, "", msg);
                }
                if (inst->strict_student_enrollment) {
                    rep->valid = false;
                    rep->hard_violations++;
                } else {
                    has_warnings = true;
                }
            }
        }
        if (missing_cnt > 10) {
            char msg[192];
            snprintf(msg, sizeof(msg), "... et %d autre(s) etudiant(s) sans inscription d'examen active.", missing_cnt - 10);
            planc_report_add(rep, inst->strict_student_enrollment ? "error" : "warning",
                             "STUDENT_NO_ENROLLMENT", "EH-01", 0, "", "", msg);
        }
        free(stu_has_enr);
    }

    /* Check each event has admissible room capacity */
    for (int ev = 0; ev < nev; ev++) {
        const exam_event_t *E = &inst->events[ev];
        if (E->n_students == 0) continue;
        const exam_t *ex = &inst->exams[E->exam_idx];
        int total_cap = 0, max_single = 0;
        for (int r = 0; r < inst->n_rooms; r++) {
            const room_t *rm = &inst->rooms[r];
            if (!rm->active || rm->is_combined) continue;
            if (E->requires_pmr && !rm->accessible_pmr) continue;
            if (ex->n_room_types > 0 && !room_matches_types(rm, ex->room_types, ex->n_room_types)) continue;
            int cap = rm->exam_capacity > 0 ? rm->exam_capacity : (int)(rm->capacity * inst->exam_capacity_ratio);
            total_cap += cap;
            if (cap > max_single) max_single = cap;
        }
        if ((ex->divisible && total_cap < E->n_students) || (!ex->divisible && max_single < E->n_students)) {
            char msg[256];
            snprintf(msg, sizeof(msg), "L'epreuve %s (%d inscrits) manque de places d'examen compatibles.", E->id, E->n_students);
            planc_report_add(rep, "error", "EXAM_ROOM_CAPACITY", "EH-05", 0, E->id, "", msg);
            rep->valid = false; rep->hard_violations++;
        }
    }

    /* Build student conflict matrix + shared student witness */
    unsigned char *conf = (unsigned char *)calloc((size_t)nev * (size_t)nev, 1);
    int *witness_stu = (int *)malloc((size_t)nev * (size_t)nev * sizeof(int));
    for (int i = 0; i < nev * nev; i++) witness_stu[i] = -1;

    for (int a = 0; a < nev; a++) {
        if (inst->events[a].n_students == 0) continue;
        for (int b = a + 1; b < nev; b++) {
            if (inst->events[b].n_students == 0) continue;
            int found_stu = -1;
            for (int ia = 0; ia < inst->events[a].n_students && found_stu < 0; ia++) {
                int sa = inst->events[a].students[ia];
                for (int ib = 0; ib < inst->events[b].n_students; ib++) {
                    if (sa == inst->events[b].students[ib]) { found_stu = sa; break; }
                }
            }
            if (found_stu >= 0) {
                conf[a * nev + b] = conf[b * nev + a] = 1;
                witness_stu[a * nev + b] = witness_stu[b * nev + a] = found_stu;
            }
        }
    }

    /* Check same_period links against EH-02 student conflicts */
    for (int l = 0; l < inst->n_exam_links; l++) {
        if (inst->exam_links[l].kind == 0) { /* same_period */
            int ea = inst->exam_links[l].exam_a;
            int eb = inst->exam_links[l].exam_b;
            for (int a = 0; a < nev; a++) if (inst->events[a].exam_idx == ea) {
                for (int b = 0; b < nev; b++) if (inst->events[b].exam_idx == eb) {
                    if (conf[a * nev + b]) {
                        int st = witness_stu[a * nev + b];
                        char msg[512];
                        snprintf(msg, sizeof(msg), "Conflit EH-02 prouve : %.80s et %.80s sont imposes simultanes mais partagent l'etudiant %.40s.",
                                 inst->events[a].id, inst->events[b].id, inst->students[st].id);
                        planc_report_add(rep, "error", "EH02_FORCED_OVERLAP", "EH-02", 0, inst->students[st].id, "", msg);
                        rep->valid = false; rep->hard_violations++; rep->locked_violations++;
                    }
                }
            }
        }
    }

    /* Greedy / Exact Clique check vs n_periods (and vs union of allowed periods of clique members!) */
    int *clique = (int *)malloc((size_t)nev * sizeof(int));
    int best_sz = 0;
    int *best_clique = (int *)malloc((size_t)nev * sizeof(int));
    for (int start = 0; start < nev; start++) {
        if (inst->events[start].n_students == 0) continue;
        int sz = 0;
        clique[sz++] = start;
        for (int cand = 0; cand < nev; cand++) {
            if (cand == start || inst->events[cand].n_students == 0) continue;
            bool ok = true;
            for (int k = 0; k < sz; k++) {
                if (!conf[cand * nev + clique[k]]) { ok = false; break; }
            }
            if (ok) clique[sz++] = cand;
        }
        /* Compute union of valid periods for this clique */
        int union_p = 0;
        for (int p = 0; p < inst->n_periods; p++) {
            bool any_ok = false;
            for (int k = 0; k < sz; k++) {
                const exam_event_t *ev = &inst->events[clique[k]];
                const exam_t *ex = &inst->exams[ev->exam_idx];
                if (inst->periods[p].duration_min < ev->duration_min) continue;
                bool allowed = (ex->n_allowed_periods == 0);
                for (int ap = 0; ap < ex->n_allowed_periods; ap++) {
                    if (ex->allowed_periods[ap] == p) { allowed = true; break; }
                }
                if (allowed) { any_ok = true; break; }
            }
            if (any_ok) union_p++;
        }
        if (sz > union_p && sz > best_sz) {
            best_sz = sz;
            memcpy(best_clique, clique, (size_t)sz * sizeof(int));
        }
    }
    if (best_sz > 0) {
        char ents[256] = "";
        int pos = 0;
        for (int k = 0; k < best_sz && k < 5; k++) {
            pos += snprintf(ents + pos, sizeof(ents) - (size_t)pos, "%s%s", k ? "," : "", inst->events[best_clique[k]].id);
        }
        int st = (best_sz >= 2) ? witness_stu[best_clique[0] * nev + best_clique[1]] : -1;
        char msg[512];
        snprintf(msg, sizeof(msg),
                 "%d epreuves sont deux a deux en conflit (ex. via etudiant %s) pour un nombre insuffisant de periodes disponibles (%s).",
                 best_sz, st >= 0 ? inst->students[st].id : "?", ents);
        planc_report_add(rep, "error", "EXAM_CONFLICT_CLIQUE", "EH-02", 0, st >= 0 ? inst->students[st].id : ents, "", msg);
        rep->valid = false;
        rep->hard_violations++;
    }

    free(clique);
    free(best_clique);
    free(conf);
    free(witness_stu);

    if (!rep->valid) {
        strcpy(rep->outcome, "PROVEN_INFEASIBLE");
        return PLANC_E_PROVEN_INFEASIBLE;
    }
    strcpy(rep->outcome, has_warnings ? "VALIDATED_WITH_WARNINGS" : "VALIDATED");
    return PLANC_OK;
}

planc_status planc_validate(const planc_instance *inst, planc_report **out) {
    planc_report *rep = planc_report_new();
    if (!rep) return PLANC_E_NOMEM;
    planc_status st = planc_validate_internal(inst, rep);
    if (out) *out = rep; else planc_free_report(rep);
    return st;
}
