#include "internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static char *planc_strdup(const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s) + 1;
    char *p = (char *)malloc(n);
    if (p) memcpy(p, s, n);
    return p;
}

static void safe_strcpy(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t len = strlen(src);
    if (len >= cap) len = cap - 1;
    memcpy(dst, src, len);
    dst[len] = '\0';
}

const char *planc_version(void) {
    return "0.1.0";
}

void planc_free_string(char *s) {
    free(s);
}

void planc_cancel(planc_instance *inst) {
    if (inst) {
        inst->cancel_requested = 1;
    }
}

int planc_parse_hhmm(const char *hhmm) {
    if (!hhmm || !*hhmm) return -1;
    const char *p = hhmm;
    if (*p < '0' || *p > '9') return -1;
    int h = 0, d1 = 0;
    while (*p >= '0' && *p <= '9' && d1 < 3) { h = h * 10 + (*p - '0'); p++; d1++; }
    if (d1 < 1 || d1 > 2) return -1;
    if (*p != ':' && *p != 'h' && *p != 'H') return -1;
    p++;
    if (p[0] < '0' || p[0] > '9' || p[1] < '0' || p[1] > '9' || p[2] != '\0') return -1;
    int m = (p[0] - '0') * 10 + (p[1] - '0');
    if (h < 0 || h > 23 || m < 0 || m > 59) return -1;
    return h * 60 + m;
}

void planc_format_hhmm(int minutes, char *buf, size_t cap) {
    int h = minutes / 60;
    int m = minutes % 60;
    snprintf(buf, cap, "%02d:%02d", h, m);
}

bool planc_intervals_overlap(int a1, int b1, int a2, int b2) {
    return (a1 < b2) && (a2 < b1);
}

/* ---------- Report Helpers ---------- */
planc_report *planc_report_new(void) {
    planc_report *r = (planc_report *)calloc(1, sizeof(planc_report));
    if (!r) return NULL;
    safe_strcpy(r->outcome, sizeof(r->outcome), "VALIDATED");
    r->valid = true;
    r->engine_agrees = true;
    return r;
}

void planc_report_add(planc_report *r, const char *level, const char *code,
                      const char *constraint, double cost,
                      const char *entities, const char *where, const char *msg) {
    if (!r) return;
    if (r->n_msgs >= r->cap_msgs) {
        int ncap = r->cap_msgs ? r->cap_msgs * 2 : 16;
        report_msg_t *nm = (report_msg_t *)realloc(r->msgs, (size_t)ncap * sizeof(report_msg_t));
        if (!nm) return;
        r->msgs = nm;
        r->cap_msgs = ncap;
    }
    report_msg_t *m = &r->msgs[r->n_msgs++];
    memset(m, 0, sizeof(*m));
    safe_strcpy(m->level, sizeof(m->level), level ? level : "info");
    safe_strcpy(m->code, sizeof(m->code), code ? code : "");
    safe_strcpy(m->constraint, sizeof(m->constraint), constraint ? constraint : "");
    m->cost = cost;
    safe_strcpy(m->entities, sizeof(m->entities), entities ? entities : "");
    safe_strcpy(m->where, sizeof(m->where), where ? where : "");
    safe_strcpy(m->message, sizeof(m->message), msg ? msg : "");
}

void planc_free_report(planc_report *rep) {
    if (!rep) return;
    free(rep->msgs);
    free(rep->c_breakdown);
    if (rep->extra_json) cJSON_Delete(rep->extra_json);
    free(rep);
}

char *planc_report_to_json(const planc_report *rep) {
    if (!rep) return NULL;
    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "schema_version", "1.0");
    cJSON_AddStringToObject(root, "outcome", rep->outcome);
    cJSON_AddBoolToObject(root, "valid", rep->valid);
    cJSON_AddBoolToObject(root, "optimal", rep->optimal);
    cJSON_AddBoolToObject(root, "engine_agrees", rep->engine_agrees);
    if (rep->stop_reason[0]) cJSON_AddStringToObject(root, "stop_reason", rep->stop_reason);
    cJSON_AddNumberToObject(root, "hard_violations", (double)rep->hard_violations);
    cJSON_AddNumberToObject(root, "locked_violations", (double)rep->locked_violations);
    cJSON_AddNumberToObject(root, "soft_cost", rep->soft_cost);

    cJSON *score = cJSON_CreateObject();
    cJSON_AddNumberToObject(score, "hard", (double)rep->hard_violations);
    cJSON_AddNumberToObject(score, "soft", rep->soft_cost);
    cJSON_AddItemToObject(root, "score_recomputed", score);

    cJSON *msgs = cJSON_CreateArray();
    for (int i = 0; i < rep->n_msgs; i++) {
        const report_msg_t *m = &rep->msgs[i];
        cJSON *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "level", m->level);
        if (m->code[0]) cJSON_AddStringToObject(o, "code", m->code);
        if (m->constraint[0]) cJSON_AddStringToObject(o, "constraint", m->constraint);
        if (m->cost != 0.0) cJSON_AddNumberToObject(o, "cost", m->cost);
        if (m->entities[0]) {
            cJSON *ea = cJSON_CreateArray();
            cJSON_AddItemToArray(ea, cJSON_CreateString(m->entities));
            cJSON_AddItemToObject(o, "entities", ea);
        }
        if (m->where[0]) cJSON_AddStringToObject(o, "where", m->where);
        cJSON_AddStringToObject(o, "message", m->message);
        cJSON_AddItemToArray(msgs, o);
    }
    cJSON_AddItemToObject(root, "messages", msgs);

    if (rep->n_breakdown > 0) {
        cJSON *bd = cJSON_CreateObject();
        for (int i = 0; i < rep->n_breakdown; i++) {
            cJSON_AddNumberToObject(bd, rep->c_breakdown[i].id, rep->c_breakdown[i].verifier_cost);
        }
        cJSON_AddItemToObject(root, "by_constraint", bd);
    }

    cJSON *sc = cJSON_CreateObject();
    cJSON_AddNumberToObject(sc, "students_without_room", rep->students_without_room);
    cJSON_AddNumberToObject(sc, "students_in_several_rooms", rep->students_in_several_rooms);
    cJSON_AddNumberToObject(sc, "students_not_enrolled_in_event", rep->students_not_enrolled);
    cJSON_AddNumberToObject(sc, "count_mismatches", rep->count_mismatches);
    cJSON_AddNumberToObject(sc, "rooms_over_capacity", rep->rooms_over_capacity);
    cJSON_AddItemToObject(root, "seating_check", sc);

    if (rep->extra_json) {
        cJSON *dup = cJSON_Duplicate(rep->extra_json, 1);
        cJSON *it = NULL;
        cJSON_ArrayForEach(it, dup) {
            cJSON_AddItemToObject(root, it->string, cJSON_Duplicate(it, 1));
        }
        cJSON_Delete(dup);
    }

    char *out = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return out;
}

/* ---------- Lookup Helpers ---------- */
int planc_find_room(const planc_instance *inst, const char *id) {
    if (!id) return -1;
    for (int i = 0; i < inst->n_rooms; i++)
        if (strcmp(inst->rooms[i].id, id) == 0) return i;
    return -1;
}

int planc_find_teacher(const planc_instance *inst, const char *id) {
    if (!id) return -1;
    for (int i = 0; i < inst->n_teachers; i++)
        if (strcmp(inst->teachers[i].id, id) == 0) return i;
    return -1;
}

int planc_find_class(const planc_instance *inst, const char *j) {
    if (!j) return -1;
    for (int i = 0; i < inst->n_classes; i++)
        if (strcmp(inst->classes[i].j, j) == 0) return i;
    return -1;
}

int planc_find_subject(const planc_instance *inst, const char *m) {
    if (!m) return -1;
    for (int i = 0; i < inst->n_subjects; i++)
        if (strcmp(inst->subjects[i].m, m) == 0) return i;
    return -1;
}

int planc_find_service(const planc_instance *inst, const char *id) {
    if (!id) return -1;
    for (int i = 0; i < inst->n_services; i++)
        if (strcmp(inst->services[i].id, id) == 0) return i;
    return -1;
}

static int find_building(const planc_instance *inst, const char *id) {
    if (!id) return -1;
    for (int i = 0; i < inst->n_buildings; i++)
        if (strcmp(inst->buildings[i].id, id) == 0) return i;
    return -1;
}

static int find_or_add_equip(planc_instance *inst, const char *id) {
    for (int i = 0; i < inst->n_equipment; i++)
        if (strcmp(inst->equipment[i].id, id) == 0) return i;
    if (inst->n_equipment >= PLANC_MAX_EQUIP) return -1;
    int idx = inst->n_equipment++;
    safe_strcpy(inst->equipment[idx].id, sizeof(inst->equipment[idx].id), id);
    inst->equipment[idx].countable = true;
    return idx;
}

static int find_day(const planc_instance *inst, const char *day) {
    if (!day) return -1;
    for (int i = 0; i < inst->n_days; i++)
        if (strcmp(inst->days[i], day) == 0) return i;
    return -1;
}

int planc_iso_weekday_idx(const planc_instance *inst, const char *date_str) {
    if (!inst || !date_str || strlen(date_str) < 10) return -1;
    int y = 0, m = 0, d = 0;
    if (sscanf(date_str, "%d-%d-%d", &y, &m, &d) != 3) return -1;
    if (m < 1 || m > 12 || d < 1 || d > 31) return -1;
    static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    int yy = y - (m < 3 ? 1 : 0);
    int dow = (yy + yy / 4 - yy / 100 + yy / 400 + t[m - 1] + d) % 7;
    if (dow < 0) dow += 7;
    static const char *names[7] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
    return find_day(inst, names[dow]);
}

static int find_grid(const planc_instance *inst, const char *id) {
    if (!id) return -1;
    for (int i = 0; i < inst->n_grids; i++)
        if (strcmp(inst->grids[i].id, id) == 0) return i;
    return -1;
}

const constraint_cfg_t *planc_get_constraint(const planc_instance *inst, const char *id) {
    if (!inst || !id) return NULL;
    for (int i = 0; i < inst->n_constraints; i++)
        if (strcmp(inst->constraints[i].id, id) == 0) return &inst->constraints[i];
    return NULL;
}

c_mode_t planc_constraint_mode(const planc_instance *inst, const char *id, c_mode_t def_mode) {
    if (strcmp(id, "EH-02") == 0) return C_MODE_HARD; /* Locked invariant */
    const constraint_cfg_t *c = planc_get_constraint(inst, id);
    return c ? c->mode : def_mode;
}

double planc_constraint_weight(const planc_instance *inst, const char *id, double def_weight) {
    const constraint_cfg_t *c = planc_get_constraint(inst, id);
    return (c && c->weight > 0.0) ? c->weight : def_weight;
}

int planc_constraint_param_int(const planc_instance *inst, const char *id, const char *key, int def_val) {
    const constraint_cfg_t *c = planc_get_constraint(inst, id);
    if (!c || !c->params_json) return def_val;
    cJSON *v = cJSON_GetObjectItemCaseSensitive(c->params_json, key);
    return cJSON_IsNumber(v) ? v->valueint : def_val;
}

double planc_constraint_param_dbl(const planc_instance *inst, const char *id, const char *key, double def_val) {
    const constraint_cfg_t *c = planc_get_constraint(inst, id);
    if (!c || !c->params_json) return def_val;
    cJSON *v = cJSON_GetObjectItemCaseSensitive(c->params_json, key);
    return cJSON_IsNumber(v) ? v->valuedouble : def_val;
}

bool planc_teacher_avail_at(const planc_instance *inst, int t_idx, int day, int slot_idx, int *wish_pen) {
    if (wish_pen) *wish_pen = 0;
    if (t_idx < 0 || t_idx >= inst->n_teachers || day < 0 || day >= inst->n_days) return false;
    const teacher_t *t = &inst->teachers[t_idx];
    const char *av = t->avail_days[day];
    if (av && slot_idx >= 0 && (size_t)slot_idx < strlen(av)) {
        char ch = av[slot_idx];
        if (ch == '0') return false;
        if (ch == '2' && wish_pen) *wish_pen += 3;
    }
    const char *ws = t->wishes_days[day];
    if (ws && slot_idx >= 0 && (size_t)slot_idx < strlen(ws)) {
        char ch = ws[slot_idx];
        if (ch == '2' && wish_pen) *wish_pen += 2;
        else if (ch == '1' && wish_pen) *wish_pen += 0;
    }
    return true;
}

bool planc_room_avail_at(const planc_instance *inst, int r_idx, int day, int slot_idx) {
    if (r_idx < 0 || r_idx >= inst->n_rooms || day < 0 || day >= inst->n_days) return false;
    const room_t *r = &inst->rooms[r_idx];
    if (!r->active) return false;
    const char *av = r->avail_days[day];
    if (av && slot_idx >= 0 && (size_t)slot_idx < strlen(av)) {
        if (av[slot_idx] == '0') return false;
    }
    if (r->is_combined) {
        for (int p = 0; p < r->n_phys_rooms; p++) {
            if (!planc_room_avail_at(inst, r->phys_rooms[p], day, slot_idx)) return false;
        }
    }
    return true;
}

bool planc_leaf_avail_at(const planc_instance *inst, int leaf_idx, int day, int slot_idx) {
    if (leaf_idx < 0 || leaf_idx >= inst->n_leaves || day < 0 || day >= inst->n_days) return false;
    const leaf_t *lf = &inst->leaves[leaf_idx];
    const class_t *cl = &inst->classes[lf->j_idx];
    if (cl->avail_days[day] && slot_idx >= 0 && (size_t)slot_idx < strlen(cl->avail_days[day])) {
        if (cl->avail_days[day][slot_idx] == '0') return false;
    }
    if (lf->k_idx >= 0 && lf->k_idx < cl->n_sections) {
        const section_t *sec = &cl->sections[lf->k_idx];
        if (sec->avail_days[day] && slot_idx >= 0 && (size_t)slot_idx < strlen(sec->avail_days[day])) {
            if (sec->avail_days[day][slot_idx] == '0') return false;
        }
        if (lf->l_idx >= 0 && lf->l_idx < sec->n_tp_groups) {
            const tp_group_t *tp = &sec->tp_groups[lf->l_idx];
            if (tp->avail_days[day] && slot_idx >= 0 && (size_t)slot_idx < strlen(tp->avail_days[day])) {
                if (tp->avail_days[day][slot_idx] == '0') return false;
            }
        }
    }
    return true;
}

bool planc_span_teacher_avail(const planc_instance *inst, int t_idx, int grid_idx, int day, int t0, int t1, int *wish_pen) {
    if (wish_pen) *wish_pen = 0;
    if (grid_idx < 0 || grid_idx >= inst->n_grids) return planc_teacher_avail_at(inst, t_idx, day, 0, wish_pen);
    const time_grid_t *g = &inst->grids[grid_idx];
    bool ok = true;
    int total_wp = 0;
    for (int sl = 0; sl < g->n_slots; sl++) {
        if (planc_intervals_overlap(t0, t1, g->slots[sl].start_tick, g->slots[sl].end_tick)) {
            int p = 0;
            if (!planc_teacher_avail_at(inst, t_idx, day, sl, &p)) ok = false;
            total_wp += p;
        }
    }
    if (wish_pen) *wish_pen = total_wp;
    return ok;
}

bool planc_span_room_avail(const planc_instance *inst, int r_idx, int grid_idx, int day, int t0, int t1) {
    if (grid_idx < 0 || grid_idx >= inst->n_grids) return planc_room_avail_at(inst, r_idx, day, 0);
    const time_grid_t *g = &inst->grids[grid_idx];
    for (int sl = 0; sl < g->n_slots; sl++) {
        if (planc_intervals_overlap(t0, t1, g->slots[sl].start_tick, g->slots[sl].end_tick)) {
            if (!planc_room_avail_at(inst, r_idx, day, sl)) return false;
        }
    }
    return true;
}

bool planc_span_leaf_avail(const planc_instance *inst, int leaf_idx, int grid_idx, int day, int t0, int t1) {
    if (grid_idx < 0 || grid_idx >= inst->n_grids) return planc_leaf_avail_at(inst, leaf_idx, day, 0);
    const time_grid_t *g = &inst->grids[grid_idx];
    for (int sl = 0; sl < g->n_slots; sl++) {
        if (planc_intervals_overlap(t0, t1, g->slots[sl].start_tick, g->slots[sl].end_tick)) {
            if (!planc_leaf_avail_at(inst, leaf_idx, day, sl)) return false;
        }
    }
    return true;
}

/* ---------- Instance Loader ---------- */
static void parse_avail_obj(const planc_instance *inst, const cJSON *obj, char *out_days[PLANC_MAX_DAYS]) {
    if (!cJSON_IsObject(obj)) return;
    for (int d = 0; d < inst->n_days; d++) {
        const cJSON *v = cJSON_GetObjectItemCaseSensitive(obj, inst->days[d]);
        if (cJSON_IsString(v) && v->valuestring) {
            out_days[d] = planc_strdup(v->valuestring);
        }
    }
}

static int cmp_int(const void *a, const void *b) {
    int va = *(const int *)a, vb = *(const int *)b;
    return (va > vb) - (va < vb);
}

static int find_period_by_id(const planc_instance *inst, const char *id) {
    if (!id) return -1;
    for (int i = 0; i < inst->n_periods; i++)
        if (strcmp(inst->periods[i].id, id) == 0) return i;
    return -1;
}

static int find_student_by_id(const planc_instance *inst, const char *id) {
    if (!id) return -1;
    for (int i = 0; i < inst->n_students; i++)
        if (strcmp(inst->students[i].id, id) == 0) return i;
    return -1;
}

static int find_exam_by_id(const planc_instance *inst, const char *id) {
    if (!id) return -1;
    for (int i = 0; i < inst->n_exams; i++)
        if (strcmp(inst->exams[i].id, id) == 0 || strcmp(inst->exams[i].m_id, id) == 0) return i;
    return -1;
}

planc_status planc_instance_load(const char *json, size_t len,
                                 planc_instance **out, planc_report **err) {
    *out = NULL;
    if (err) *err = NULL;
    planc_report *rep = planc_report_new();
    if (!rep) return PLANC_E_NOMEM;

    if (!json || len == 0) {
        planc_report_add(rep, "error", "PARSE_EMPTY", "", 0, "", "", "Entree JSON vide.");
        if (err) *err = rep; else planc_free_report(rep);
        return PLANC_E_PARSE;
    }

    cJSON *root = cJSON_ParseWithLength(json, len);
    if (!root) {
        planc_report_add(rep, "error", "PARSE_ERROR", "", 0, "", "", "JSON invalide.");
        if (err) *err = rep; else planc_free_report(rep);
        return PLANC_E_PARSE;
    }
    if (!cJSON_IsObject(root)) {
        planc_report_add(rep, "error", "PARSE_NOT_OBJECT", "", 0, "", "", "La racine JSON doit etre un objet.");
        rep->valid = false;
        cJSON_Delete(root);
        if (err) *err = rep; else planc_free_report(rep);
        return PLANC_E_SCHEMA;
    }

    planc_instance *inst = (planc_instance *)calloc(1, sizeof(planc_instance));
    if (!inst) {
        cJSON_Delete(root);
        planc_free_report(rep);
        return PLANC_E_NOMEM;
    }

#define FAIL_LOAD(st_code, code_str, constr_str, ent_str, where_str, msg_str) do { \
    planc_report_add(rep, "error", (code_str), (constr_str), 0, (ent_str), (where_str), (msg_str)); \
    rep->valid = false; \
    safe_strcpy(rep->outcome, sizeof(rep->outcome), "INVALID"); \
    cJSON_Delete(root); \
    planc_free_instance(inst); \
    if (err) *err = rep; else planc_free_report(rep); \
    return (st_code); \
} while (0)
    inst->raw_json = (char *)malloc(len + 1);
    if (inst->raw_json) {
        memcpy(inst->raw_json, json, len);
        inst->raw_json[len] = '\0';
        inst->raw_json_len = len;
    }
    inst->exam_capacity_ratio = 0.5;
    inst->invig_ratio = 25;
    inst->invig_min_per_room = 2;
    inst->tick_minutes = 5;
    inst->strict_student_enrollment = (PLANC_POLICY_UNENROLLED_STRICT != 0);
    inst->reject_empty_project = (PLANC_POLICY_EMPTY_PROJECT_STRICT != 0);
    inst->allow_duplicate_ids = (PLANC_POLICY_ALLOW_DUPLICATE_IDS != 0);

    const cJSON *pol = cJSON_GetObjectItemCaseSensitive(root, "policies");
    if (cJSON_IsObject(pol)) {
        const cJSON *pse = cJSON_GetObjectItemCaseSensitive(pol, "strict_student_enrollment");
        const cJSON *pep = cJSON_GetObjectItemCaseSensitive(pol, "reject_empty_project");
        const cJSON *pad = cJSON_GetObjectItemCaseSensitive(pol, "allow_duplicate_ids");
        if (cJSON_IsBool(pse)) inst->strict_student_enrollment = cJSON_IsTrue(pse);
        if (cJSON_IsBool(pep)) inst->reject_empty_project = cJSON_IsTrue(pep);
        if (cJSON_IsBool(pad)) inst->allow_duplicate_ids = cJSON_IsTrue(pad);
    }

    const cJSON *sv = cJSON_GetObjectItemCaseSensitive(root, "schema_version");
    safe_strcpy(inst->schema_version, sizeof(inst->schema_version),
                cJSON_IsString(sv) ? sv->valuestring : "1.0");

    const cJSON *pb = cJSON_GetObjectItemCaseSensitive(root, "problem");
    if (cJSON_IsString(pb) && strcmp(pb->valuestring, "exams") == 0)
        inst->problem = PLANC_PB_EXAMS;
    else
        inst->problem = PLANC_PB_TIMETABLE;

    const cJSON *meta = cJSON_GetObjectItemCaseSensitive(root, "meta");
    if (cJSON_IsObject(meta)) {
        const cJSON *im = cJSON_GetObjectItemCaseSensitive(meta, "institution");
        const cJSON *pm = cJSON_GetObjectItemCaseSensitive(meta, "period");
        if (cJSON_IsString(im)) safe_strcpy(inst->institution, sizeof(inst->institution), im->valuestring);
        if (cJSON_IsString(pm)) safe_strcpy(inst->period_name, sizeof(inst->period_name), pm->valuestring);
    }

    /* Params */
    inst->default_params.problem = inst->problem;
    inst->default_params.time_limit_s = 30.0;
    inst->default_params.seed = 42;
    inst->default_params.threads = 1;
    inst->default_params.target_cost = -1.0;
    const cJSON *prms = cJSON_GetObjectItemCaseSensitive(root, "params");
    if (cJSON_IsObject(prms)) {
        const cJSON *tl = cJSON_GetObjectItemCaseSensitive(prms, "time_limit_s");
        const cJSON *sd = cJSON_GetObjectItemCaseSensitive(prms, "seed");
        const cJSON *th = cJSON_GetObjectItemCaseSensitive(prms, "threads");
        const cJSON *rx = cJSON_GetObjectItemCaseSensitive(prms, "relaxed");
        const cJSON *mh = cJSON_GetObjectItemCaseSensitive(prms, "metaheuristic");
        const cJSON *sf = cJSON_GetObjectItemCaseSensitive(prms, "stop_at_feasible");
        const cJSON *tc = cJSON_GetObjectItemCaseSensitive(prms, "target_cost");
        if (cJSON_IsNumber(tl)) inst->default_params.time_limit_s = tl->valuedouble;
        if (cJSON_IsNumber(sd)) inst->default_params.seed = (uint64_t)sd->valuedouble;
        if (cJSON_IsNumber(th)) inst->default_params.threads = th->valueint;
        if (cJSON_IsBool(rx))   inst->default_params.relaxed = cJSON_IsTrue(rx) ? 1 : 0;
        if (cJSON_IsString(mh) && strcmp(mh->valuestring, "lahc") == 0) inst->default_params.metaheuristic = 1;
        if (cJSON_IsBool(sf))   inst->default_params.stop_at_feasible = cJSON_IsTrue(sf) ? 1 : 0;
        if (cJSON_IsNumber(tc)) inst->default_params.target_cost = tc->valuedouble;
    }

    /* Constraints (check locked EH-02 strictly!) */
    const cJSON *cons = cJSON_GetObjectItemCaseSensitive(root, "constraints");
    if (cJSON_IsArray(cons)) {
        int nc = cJSON_GetArraySize(cons);
        inst->constraints = (constraint_cfg_t *)calloc((size_t)nc + 1, sizeof(constraint_cfg_t));
        for (int i = 0; i < nc; i++) {
            const cJSON *ci = cJSON_GetArrayItem(cons, i);
            const cJSON *tp = cJSON_GetObjectItemCaseSensitive(ci, "type");
            if (!cJSON_IsString(tp)) continue;
            constraint_cfg_t *cc = &inst->constraints[inst->n_constraints++];
            safe_strcpy(cc->id, sizeof(cc->id), tp->valuestring);
            const cJSON *md = cJSON_GetObjectItemCaseSensitive(ci, "mode");
            const cJSON *wt = cJSON_GetObjectItemCaseSensitive(ci, "weight");
            const cJSON *pm = cJSON_GetObjectItemCaseSensitive(ci, "params");
            const cJSON *sc = cJSON_GetObjectItemCaseSensitive(ci, "scope");

            if (strcmp(cc->id, "EH-02") == 0) {
                cc->locked = true;
                bool bad = false;
                if (!cJSON_IsString(md) || strcmp(md->valuestring, "hard") != 0) bad = true;
                if (wt != NULL && !cJSON_IsNull(wt)) bad = true;
                if (pm != NULL && !cJSON_IsNull(pm) && !(cJSON_IsObject(pm) && cJSON_GetArraySize(pm) == 0)) bad = true;
                if (sc != NULL && !cJSON_IsNull(sc)) bad = true;
                if (bad) {
                    planc_report_add(rep, "error", "LOCKED_CONSTRAINT_MODIFIED", "EH-02", 0, "EH-02", "",
                                     "La contrainte EH-02 est verrouillee : seul mode='hard' sans poids, parametres ni portee partielle est autorise.");
                    rep->valid = false;
                    safe_strcpy(rep->outcome, sizeof(rep->outcome), "INVALID");
                    cJSON_Delete(root);
                    planc_free_instance(inst);
                    if (err) *err = rep; else planc_free_report(rep);
                    return PLANC_E_SCHEMA;
                }
                cc->mode = C_MODE_HARD;
            } else {
                cc->mode = C_MODE_HARD;
                if (cJSON_IsString(md)) {
                    if (strcmp(md->valuestring, "off") == 0) cc->mode = C_MODE_OFF;
                    else if (strcmp(md->valuestring, "soft") == 0) cc->mode = C_MODE_SOFT;
                    else cc->mode = C_MODE_HARD;
                }
                cc->weight = cJSON_IsNumber(wt) ? wt->valuedouble : 1.0;
                if (pm && !cJSON_IsNull(pm)) cc->params_json = cJSON_Duplicate(pm, 1);
                if (sc && !cJSON_IsNull(sc)) cc->scope_json = cJSON_Duplicate(sc, 1);
            }
        }
    }

    /* Time model */
    const cJSON *tm = cJSON_GetObjectItemCaseSensitive(root, "time");
    if (cJSON_IsObject(tm)) {
        const cJSON *tkm = cJSON_GetObjectItemCaseSensitive(tm, "tick_minutes");
        if (cJSON_IsNumber(tkm) && tkm->valueint > 0) inst->tick_minutes = tkm->valueint;
        inst->ticks_per_day = 1440 / inst->tick_minutes;
        const cJSON *days = cJSON_GetObjectItemCaseSensitive(tm, "days");
        if (cJSON_IsArray(days)) {
            int nd = cJSON_GetArraySize(days);
            if (nd > PLANC_MAX_DAYS) {
                char msg[192];
                snprintf(msg, sizeof(msg), "Nombre de jours (%d) depasse la limite PLANC_MAX_DAYS (%d).", nd, PLANC_MAX_DAYS);
                FAIL_LOAD(PLANC_E_SCHEMA, "LIMIT_EXCEEDED", "", "time.days", "", msg);
            }
            for (int d = 0; d < nd; d++) {
                const cJSON *dv = cJSON_GetArrayItem(days, d);
                if (!cJSON_IsString(dv)) {
                    FAIL_LOAD(PLANC_E_SCHEMA, "INVALID_FIELD_TYPE", "", "time.days", "", "Chaque element de time.days doit etre une chaine.");
                }
                safe_strcpy(inst->days[inst->n_days++], 16, dv->valuestring);
            }
        }
        const cJSON *grids = cJSON_GetObjectItemCaseSensitive(tm, "grids");
        if (cJSON_IsArray(grids)) {
            int ng = cJSON_GetArraySize(grids);
            inst->grids = (time_grid_t *)calloc((size_t)ng + 1, sizeof(time_grid_t));
            for (int g = 0; g < ng; g++) {
                const cJSON *gi = cJSON_GetArrayItem(grids, g);
                if (!cJSON_IsObject(gi)) {
                    FAIL_LOAD(PLANC_E_SCHEMA, "INVALID_FIELD_TYPE", "", "time.grids", "", "Chaque grille de time.grids doit etre un objet.");
                }
                time_grid_t *tg = &inst->grids[inst->n_grids++];
                const cJSON *gid = cJSON_GetObjectItemCaseSensitive(gi, "id");
                safe_strcpy(tg->id, sizeof(tg->id), cJSON_IsString(gid) ? gid->valuestring : "DEFAULT");
                const cJSON *slots = cJSON_GetObjectItemCaseSensitive(gi, "slots");
                if (cJSON_IsArray(slots)) {
                    int ns = cJSON_GetArraySize(slots);
                    tg->slots = (grid_slot_t *)calloc((size_t)ns + 1, sizeof(grid_slot_t));
                    for (int s = 0; s < ns; s++) {
                        const cJSON *sl = cJSON_GetArrayItem(slots, s);
                        if (!cJSON_IsArray(sl) || cJSON_GetArraySize(sl) < 2) {
                            FAIL_LOAD(PLANC_E_SCHEMA, "INVALID_FIELD_TYPE", "H-13", tg->id, "", "Chaque creneau de grille doit etre un couple [debut, fin].");
                        }
                        const cJSON *s0j = cJSON_GetArrayItem(sl, 0);
                        const cJSON *s1j = cJSON_GetArrayItem(sl, 1);
                        if (!cJSON_IsString(s0j) || !cJSON_IsString(s1j)) {
                            FAIL_LOAD(PLANC_E_SCHEMA, "INVALID_FIELD_TYPE", "H-13", tg->id, "", "Les bornes d'un creneau doivent etre des chaines HH:MM.");
                        }
                        int m0 = planc_parse_hhmm(s0j->valuestring);
                        int m1 = planc_parse_hhmm(s1j->valuestring);
                        if (m0 < 0 || m1 <= m0) {
                            FAIL_LOAD(PLANC_E_SCHEMA, "BAD_TIME_FORMAT", "H-13", tg->id, s0j->valuestring,
                                      "Format d'heure invalide dans une grille horaire (attendu HH:MM).");
                        }
                        tg->slots[tg->n_slots].start_tick = m0 / inst->tick_minutes;
                        tg->slots[tg->n_slots].end_tick = m1 / inst->tick_minutes;
                        tg->slots[tg->n_slots].half_day = (m0 < 13 * 60) ? 0 : 1;
                        tg->n_slots++;
                    }
                }
                const cJSON *brks = cJSON_GetObjectItemCaseSensitive(gi, "breaks_not_crossable");
                if (cJSON_IsArray(brks)) {
                    int nb = cJSON_GetArraySize(brks);
                    tg->breaks = calloc((size_t)nb + 1, sizeof(*tg->breaks));
                    for (int b = 0; b < nb; b++) {
                        const cJSON *bi = cJSON_GetArrayItem(brks, b);
                        if (!cJSON_IsArray(bi) || cJSON_GetArraySize(bi) < 2) {
                            FAIL_LOAD(PLANC_E_SCHEMA, "INVALID_FIELD_TYPE", "H-13", tg->id, "breaks_not_crossable",
                                      "Chaque pause dans breaks_not_crossable doit etre un couple [debut, fin].");
                        }
                        const cJSON *b0 = cJSON_GetArrayItem(bi, 0);
                        const cJSON *b1 = cJSON_GetArrayItem(bi, 1);
                        if (!cJSON_IsString(b0) || !cJSON_IsString(b1)) {
                            FAIL_LOAD(PLANC_E_SCHEMA, "INVALID_FIELD_TYPE", "H-13", tg->id, "breaks_not_crossable",
                                      "Les heures de breaks_not_crossable doivent etre des chaines HH:MM.");
                        }
                        int m0 = planc_parse_hhmm(b0->valuestring);
                        int m1 = planc_parse_hhmm(b1->valuestring);
                        if (m0 < 0 || m1 <= m0) {
                            FAIL_LOAD(PLANC_E_SCHEMA, "BAD_TIME_FORMAT", "H-13", tg->id, b0->valuestring,
                                      "Format d'heure invalide dans breaks_not_crossable (attendu HH:MM).");
                        }
                        tg->breaks[tg->n_breaks][0] = m0 / inst->tick_minutes;
                        tg->breaks[tg->n_breaks][1] = m1 / inst->tick_minutes;
                        tg->n_breaks++;
                    }
                }
            }
        }
        const cJSON *forb = cJSON_GetObjectItemCaseSensitive(tm, "forbidden");
        if (cJSON_IsArray(forb)) {
            int nf = cJSON_GetArraySize(forb);
            inst->forbidden = (forbidden_span_t *)calloc((size_t)nf + 1, sizeof(forbidden_span_t));
            for (int i = 0; i < nf; i++) {
                const cJSON *fi = cJSON_GetArrayItem(forb, i);
                if (!cJSON_IsObject(fi)) continue;
                const cJSON *fd = cJSON_GetObjectItemCaseSensitive(fi, "day");
                const cJSON *f0 = cJSON_GetObjectItemCaseSensitive(fi, "from");
                const cJSON *f1 = cJSON_GetObjectItemCaseSensitive(fi, "to");
                const cJSON *fs = cJSON_GetObjectItemCaseSensitive(fi, "scope");
                int d_idx = cJSON_IsString(fd) ? find_day(inst, fd->valuestring) : -1;
                int m0 = cJSON_IsString(f0) ? planc_parse_hhmm(f0->valuestring) : 0;
                int m1 = cJSON_IsString(f1) ? planc_parse_hhmm(f1->valuestring) : 1440;
                if (d_idx >= 0 && m0 >= 0 && m1 > m0) {
                    forbidden_span_t *sp = &inst->forbidden[inst->n_forbidden++];
                    sp->day = d_idx;
                    sp->start_tick = m0 / inst->tick_minutes;
                    sp->end_tick = (m1 + inst->tick_minutes - 1) / inst->tick_minutes;
                    safe_strcpy(sp->scope, sizeof(sp->scope), cJSON_IsString(fs) ? fs->valuestring : "all");
                }
            }
        }
    }
    if (inst->n_days == 0) {
        const char *def_days[6] = {"MON","TUE","WED","THU","FRI","SAT"};
        for (int i = 0; i < 6; i++) safe_strcpy(inst->days[inst->n_days++], 16, def_days[i]);
    }
    if (inst->ticks_per_day <= 0) inst->ticks_per_day = 1440 / inst->tick_minutes;

    /* Buildings & Travel matrix */
    const cJSON *blds = cJSON_GetObjectItemCaseSensitive(root, "buildings");
    if (cJSON_IsArray(blds)) {
        int nb = cJSON_GetArraySize(blds);
        inst->buildings = (building_t *)calloc((size_t)nb + 1, sizeof(building_t));
        for (int i = 0; i < nb; i++) {
            const cJSON *bi = cJSON_GetArrayItem(blds, i);
            if (!cJSON_IsObject(bi)) continue;
            const cJSON *bid = cJSON_GetObjectItemCaseSensitive(bi, "id");
            if (cJSON_IsString(bid)) safe_strcpy(inst->buildings[inst->n_buildings++].id, 64, bid->valuestring);
        }
    }
    if (inst->n_buildings > 0) {
        inst->travel_matrix = (int *)calloc((size_t)inst->n_buildings * (size_t)inst->n_buildings, sizeof(int));
        const cJSON *trv = cJSON_GetObjectItemCaseSensitive(root, "travel_minutes");
        if (cJSON_IsArray(trv)) {
            int nt = cJSON_GetArraySize(trv);
            for (int i = 0; i < nt; i++) {
                const cJSON *ti = cJSON_GetArrayItem(trv, i);
                if (!cJSON_IsArray(ti) || cJSON_GetArraySize(ti) < 3) {
                    FAIL_LOAD(PLANC_E_SCHEMA, "INVALID_FIELD_TYPE", "H-22", "travel_minutes", "",
                              "Chaque entree de travel_minutes doit etre un triplet [bloc1, bloc2, minutes].");
                }
                const cJSON *t0 = cJSON_GetArrayItem(ti, 0);
                const cJSON *t1 = cJSON_GetArrayItem(ti, 1);
                const cJSON *t2 = cJSON_GetArrayItem(ti, 2);
                if (!cJSON_IsString(t0) || !cJSON_IsString(t1) || !cJSON_IsNumber(t2)) {
                    FAIL_LOAD(PLANC_E_SCHEMA, "INVALID_FIELD_TYPE", "H-22", "travel_minutes", "",
                              "travel_minutes attend [chaine, chaine, nombre].");
                }
                int b1 = find_building(inst, t0->valuestring);
                int b2 = find_building(inst, t1->valuestring);
                int mins = t2->valueint;
                if (b1 >= 0 && b2 >= 0) {
                    inst->travel_matrix[b1 * inst->n_buildings + b2] = mins;
                    inst->travel_matrix[b2 * inst->n_buildings + b1] = mins;
                }
            }
        }
    }

    /* Equipment */
    const cJSON *eqs = cJSON_GetObjectItemCaseSensitive(root, "equipment");
    if (cJSON_IsArray(eqs)) {
        int ne = cJSON_GetArraySize(eqs);
        for (int i = 0; i < ne; i++) {
            const cJSON *ei = cJSON_GetArrayItem(eqs, i);
            if (!cJSON_IsObject(ei)) continue;
            const cJSON *eid = cJSON_GetObjectItemCaseSensitive(ei, "id");
            const cJSON *cnt = cJSON_GetObjectItemCaseSensitive(ei, "countable");
            if (cJSON_IsString(eid)) {
                int idx = find_or_add_equip(inst, eid->valuestring);
                if (idx < 0) {
                    char msg[160];
                    snprintf(msg, sizeof(msg), "Nombre d'equipements depasse la limite PLANC_MAX_EQUIP (%d).", PLANC_MAX_EQUIP);
                    FAIL_LOAD(PLANC_E_SCHEMA, "LIMIT_EXCEEDED", "", eid->valuestring, "equipment", msg);
                }
                if (cJSON_IsBool(cnt)) inst->equipment[idx].countable = cJSON_IsTrue(cnt);
            }
        }
    }

    /* Rooms + Combined rooms */
    const cJSON *rms = cJSON_GetObjectItemCaseSensitive(root, "rooms");
    const cJSON *rcmb = cJSON_GetObjectItemCaseSensitive(root, "room_combinations");
    int nr = cJSON_IsArray(rms) ? cJSON_GetArraySize(rms) : 0;
    int nc_r = cJSON_IsArray(rcmb) ? cJSON_GetArraySize(rcmb) : 0;
    inst->rooms = (room_t *)calloc((size_t)(nr + nc_r) + 1, sizeof(room_t));
    for (int i = 0; i < nr; i++) {
        const cJSON *ri = cJSON_GetArrayItem(rms, i);
        if (!cJSON_IsObject(ri)) continue;
        const cJSON *rid = cJSON_GetObjectItemCaseSensitive(ri, "id");
        if (!cJSON_IsString(rid)) continue;
        if (!inst->allow_duplicate_ids && planc_find_room(inst, rid->valuestring) >= 0) {
            char msg[192];
            snprintf(msg, sizeof(msg), "Identifiant de salle en double : '%s'.", rid->valuestring);
            FAIL_LOAD(PLANC_E_SCHEMA, "DUPLICATE_ID", "", rid->valuestring, "rooms", msg);
        }
        int ridx = inst->n_rooms++;
        room_t *r = &inst->rooms[ridx];
        safe_strcpy(r->id, sizeof(r->id), rid->valuestring);
        const cJSON *rb = cJSON_GetObjectItemCaseSensitive(ri, "building");
        r->building_idx = cJSON_IsString(rb) ? find_building(inst, rb->valuestring) : -1;
        const cJSON *rt = cJSON_GetObjectItemCaseSensitive(ri, "types");
        if (cJSON_IsArray(rt)) {
            int nrt = cJSON_GetArraySize(rt);
            if (nrt > PLANC_MAX_ROOM_TYPES) {
                char msg[192];
                snprintf(msg, sizeof(msg), "Salle '%s' : %d types depassent PLANC_MAX_ROOM_TYPES (%d).", r->id, nrt, PLANC_MAX_ROOM_TYPES);
                FAIL_LOAD(PLANC_E_SCHEMA, "LIMIT_EXCEEDED", "", r->id, "rooms.types", msg);
            }
            for (int k = 0; k < nrt; k++) {
                const cJSON *tv = cJSON_GetArrayItem(rt, k);
                if (!cJSON_IsString(tv)) {
                    FAIL_LOAD(PLANC_E_SCHEMA, "INVALID_FIELD_TYPE", "", r->id, "rooms.types", "Chaque type de salle doit etre une chaine.");
                }
                safe_strcpy(r->types[r->n_types++], 32, tv->valuestring);
            }
        }
        const cJSON *cap = cJSON_GetObjectItemCaseSensitive(ri, "capacity");
        const cJSON *ecap = cJSON_GetObjectItemCaseSensitive(ri, "exam_capacity");
        r->capacity = cJSON_IsNumber(cap) ? cap->valueint : 0;
        r->exam_capacity = cJSON_IsNumber(ecap) ? ecap->valueint : (r->capacity / 2);
        const cJSON *cst = cJSON_GetObjectItemCaseSensitive(ri, "cost");
        r->cost = cJSON_IsNumber(cst) ? cst->valuedouble : 0.0;
        const cJSON *pmr = cJSON_GetObjectItemCaseSensitive(ri, "accessible_pmr");
        r->accessible_pmr = cJSON_IsBool(pmr) ? cJSON_IsTrue(pmr) : true;
        const cJSON *act = cJSON_GetObjectItemCaseSensitive(ri, "active");
        r->active = cJSON_IsBool(act) ? cJSON_IsTrue(act) : true;
        const cJSON *resv = cJSON_GetObjectItemCaseSensitive(ri, "reserved_for");
        if (cJSON_IsString(resv)) safe_strcpy(r->reserved_for, sizeof(r->reserved_for), resv->valuestring);
        const cJSON *req = cJSON_GetObjectItemCaseSensitive(ri, "equipment");
        if (cJSON_IsObject(req)) {
            cJSON *it = NULL;
            cJSON_ArrayForEach(it, req) {
                int eidx = find_or_add_equip(inst, it->string);
                if (eidx < 0) {
                    char msg[160];
                    snprintf(msg, sizeof(msg), "Nombre d'equipements depasse la limite PLANC_MAX_EQUIP (%d).", PLANC_MAX_EQUIP);
                    FAIL_LOAD(PLANC_E_SCHEMA, "LIMIT_EXCEEDED", "", r->id, "rooms.equipment", msg);
                }
                if (cJSON_IsNumber(it)) r->equip_qty[eidx] = it->valueint;
            }
        }
        parse_avail_obj(inst, cJSON_GetObjectItemCaseSensitive(ri, "availability"), r->avail_days);
        r->phys_rooms = (int *)malloc(sizeof(int));
        r->phys_rooms[0] = ridx;
        r->n_phys_rooms = 1;
    }
    for (int i = 0; i < nc_r; i++) {
        const cJSON *ci = cJSON_GetArrayItem(rcmb, i);
        if (!cJSON_IsObject(ci)) {
            FAIL_LOAD(PLANC_E_SCHEMA, "INVALID_FIELD_TYPE", "", "room_combinations", "", "Chaque combinaison de salles doit etre un objet.");
        }
        const cJSON *cid = cJSON_GetObjectItemCaseSensitive(ci, "id");
        const cJSON *cr = cJSON_GetObjectItemCaseSensitive(ci, "rooms");
        if (!cJSON_IsString(cid) || !cJSON_IsArray(cr)) {
            FAIL_LOAD(PLANC_E_SCHEMA, "INVALID_FIELD_TYPE", "", "room_combinations", "", "room_combinations attend {id: chaine, rooms: [chaines]}.");
        }
        int ncr = cJSON_GetArraySize(cr);
        if (ncr <= 0) continue;
        int ridx = inst->n_rooms++;
        room_t *r = &inst->rooms[ridx];
        safe_strcpy(r->id, sizeof(r->id), cid->valuestring);
        r->is_combined = true;
        r->active = true;
        r->accessible_pmr = true;
        r->phys_rooms = (int *)calloc((size_t)ncr, sizeof(int));
        for (int k = 0; k < ncr; k++) {
            const cJSON *cr_k = cJSON_GetArrayItem(cr, k);
            if (!cJSON_IsString(cr_k)) {
                FAIL_LOAD(PLANC_E_SCHEMA, "INVALID_FIELD_TYPE", "", r->id, "room_combinations.rooms",
                          "Chaque identifiant dans room_combinations.rooms doit etre une chaine.");
            }
            int p = planc_find_room(inst, cr_k->valuestring);
            if (p < 0) {
                char msg[192];
                snprintf(msg, sizeof(msg), "Salle physique inconnue '%s' dans la combinaison '%s'.", cr_k->valuestring, r->id);
                FAIL_LOAD(PLANC_E_REF, "UNKNOWN_REFERENCE", "", cr_k->valuestring, "room_combinations", msg);
            }
            if (p >= 0) {
                r->phys_rooms[r->n_phys_rooms++] = p;
                r->capacity += inst->rooms[p].capacity;
                r->exam_capacity += inst->rooms[p].exam_capacity;
                if (r->building_idx < 0) r->building_idx = inst->rooms[p].building_idx;
                if (!inst->rooms[p].active) r->active = false;
                if (!inst->rooms[p].accessible_pmr) r->accessible_pmr = false;
                for (int t = 0; t < inst->rooms[p].n_types && r->n_types < PLANC_MAX_ROOM_TYPES; t++) {
                    bool dup = false;
                    for (int x = 0; x < r->n_types; x++) if (strcmp(r->types[x], inst->rooms[p].types[t]) == 0) dup = true;
                    if (!dup) safe_strcpy(r->types[r->n_types++], 32, inst->rooms[p].types[t]);
                }
            }
        }
    }

    /* Classes, Sections, TP Groups -> Leaves */
    const cJSON *cls = cJSON_GetObjectItemCaseSensitive(root, "classes");
    if (cJSON_IsArray(cls)) {
        int ncl = cJSON_GetArraySize(cls);
        inst->classes = (class_t *)calloc((size_t)ncl + 1, sizeof(class_t));
        int leaf_cap = 32;
        inst->leaves = (leaf_t *)calloc((size_t)leaf_cap, sizeof(leaf_t));
        for (int i = 0; i < ncl; i++) {
            const cJSON *ci = cJSON_GetArrayItem(cls, i);
            if (!cJSON_IsObject(ci)) continue;
            const cJSON *cj = cJSON_GetObjectItemCaseSensitive(ci, "j");
            if (!cJSON_IsString(cj)) continue;
            if (!inst->allow_duplicate_ids && planc_find_class(inst, cj->valuestring) >= 0) {
                char msg[192];
                snprintf(msg, sizeof(msg), "Identifiant de classe en double : '%s'.", cj->valuestring);
                FAIL_LOAD(PLANC_E_SCHEMA, "DUPLICATE_ID", "", cj->valuestring, "classes", msg);
            }
            int cidx = inst->n_classes++;
            class_t *c = &inst->classes[cidx];
            safe_strcpy(c->j, sizeof(c->j), cj->valuestring);
            const cJSON *fl = cJSON_GetObjectItemCaseSensitive(ci, "filiere");
            const cJSON *sm = cJSON_GetObjectItemCaseSensitive(ci, "semestre");
            const cJSON *sz = cJSON_GetObjectItemCaseSensitive(ci, "size");
            const cJSON *gr = cJSON_GetObjectItemCaseSensitive(ci, "grid");
            const cJSON *dr = cJSON_GetObjectItemCaseSensitive(ci, "dedicated_room");
            if (cJSON_IsString(fl)) safe_strcpy(c->filiere, sizeof(c->filiere), fl->valuestring);
            if (cJSON_IsString(sm)) safe_strcpy(c->semestre, sizeof(c->semestre), sm->valuestring);
            c->size = cJSON_IsNumber(sz) ? sz->valueint : 0;
            if (cJSON_IsString(gr) && gr->valuestring[0]) {
                c->grid_idx = find_grid(inst, gr->valuestring);
                if (c->grid_idx < 0 && inst->n_grids > 0) {
                    char msg[192];
                    snprintf(msg, sizeof(msg), "Grille horaire inconnue '%s' referencee par la classe '%s'.", gr->valuestring, c->j);
                    FAIL_LOAD(PLANC_E_REF, "UNKNOWN_REFERENCE", "", gr->valuestring, c->j, msg);
                }
            } else {
                c->grid_idx = 0;
            }
            if (c->grid_idx < 0) c->grid_idx = 0;
            if (cJSON_IsString(dr)) safe_strcpy(c->dedicated_room, sizeof(c->dedicated_room), dr->valuestring);
            parse_avail_obj(inst, cJSON_GetObjectItemCaseSensitive(ci, "availability"), c->avail_days);

            const cJSON *secs = cJSON_GetObjectItemCaseSensitive(ci, "sections");
            int nsec = cJSON_IsArray(secs) ? cJSON_GetArraySize(secs) : 0;
            if (nsec == 0) {
                c->sections = (section_t *)calloc(1, sizeof(section_t));
                c->n_sections = 1;
                safe_strcpy(c->sections[0].k, 32, "1");
                c->sections[0].size = c->size;
            } else {
                c->sections = (section_t *)calloc((size_t)nsec, sizeof(section_t));
                c->n_sections = nsec;
                for (int s = 0; s < nsec; s++) {
                    const cJSON *si = cJSON_GetArrayItem(secs, s);
                    if (!cJSON_IsObject(si)) continue;
                    section_t *sec = &c->sections[s];
                    const cJSON *sk = cJSON_GetObjectItemCaseSensitive(si, "k");
                    const cJSON *ssz = cJSON_GetObjectItemCaseSensitive(si, "size");
                    const cJSON *sdr = cJSON_GetObjectItemCaseSensitive(si, "dedicated_room");
                    safe_strcpy(sec->k, 32, cJSON_IsString(sk) ? sk->valuestring : "1");
                    sec->size = cJSON_IsNumber(ssz) ? ssz->valueint : c->size;
                    if (cJSON_IsString(sdr)) safe_strcpy(sec->dedicated_room, sizeof(sec->dedicated_room), sdr->valuestring);
                    parse_avail_obj(inst, cJSON_GetObjectItemCaseSensitive(si, "availability"), sec->avail_days);
                    const cJSON *tpgs = cJSON_GetObjectItemCaseSensitive(si, "tp_groups");
                    int ntp = cJSON_IsArray(tpgs) ? cJSON_GetArraySize(tpgs) : 0;
                    if (ntp > 0) {
                        sec->tp_groups = (tp_group_t *)calloc((size_t)ntp, sizeof(tp_group_t));
                        sec->n_tp_groups = ntp;
                        for (int g = 0; g < ntp; g++) {
                            const cJSON *gi = cJSON_GetArrayItem(tpgs, g);
                            if (!cJSON_IsObject(gi)) continue;
                            const cJSON *gl = cJSON_GetObjectItemCaseSensitive(gi, "l");
                            const cJSON *gsz = cJSON_GetObjectItemCaseSensitive(gi, "size");
                            safe_strcpy(sec->tp_groups[g].l, 32, cJSON_IsString(gl) ? gl->valuestring : "G1");
                            sec->tp_groups[g].size = cJSON_IsNumber(gsz) ? gsz->valueint : sec->size;
                            parse_avail_obj(inst, cJSON_GetObjectItemCaseSensitive(gi, "availability"), sec->tp_groups[g].avail_days);
                        }
                    }
                }
            }
            /* Build leaves for class cidx */
            for (int s = 0; s < c->n_sections; s++) {
                section_t *sec = &c->sections[s];
                if (sec->n_tp_groups == 0) {
                    if (inst->n_leaves >= leaf_cap) {
                        leaf_cap *= 2;
                        inst->leaves = (leaf_t *)realloc(inst->leaves, (size_t)leaf_cap * sizeof(leaf_t));
                    }
                    leaf_t *lf = &inst->leaves[inst->n_leaves++];
                    lf->j_idx = cidx; lf->k_idx = s; lf->l_idx = -1;
                    lf->size = sec->size;
                    snprintf(lf->key, sizeof(lf->key), "%s/%s/*", c->j, sec->k);
                } else {
                    for (int g = 0; g < sec->n_tp_groups; g++) {
                        if (inst->n_leaves >= leaf_cap) {
                            leaf_cap *= 2;
                            inst->leaves = (leaf_t *)realloc(inst->leaves, (size_t)leaf_cap * sizeof(leaf_t));
                        }
                        leaf_t *lf = &inst->leaves[inst->n_leaves++];
                        lf->j_idx = cidx; lf->k_idx = s; lf->l_idx = g;
                        lf->size = sec->tp_groups[g].size;
                        snprintf(lf->key, sizeof(lf->key), "%s/%s/%s", c->j, sec->k, sec->tp_groups[g].l);
                    }
                }
            }
        }
    }

    /* Teachers */
    const cJSON *tchs = cJSON_GetObjectItemCaseSensitive(root, "teachers");
    if (cJSON_IsArray(tchs)) {
        int nt = cJSON_GetArraySize(tchs);
        inst->teachers = (teacher_t *)calloc((size_t)nt + 1, sizeof(teacher_t));
        for (int i = 0; i < nt; i++) {
            const cJSON *ti = cJSON_GetArrayItem(tchs, i);
            if (!cJSON_IsObject(ti)) continue;
            const cJSON *tid = cJSON_GetObjectItemCaseSensitive(ti, "id");
            if (!cJSON_IsString(tid)) continue;
            if (!inst->allow_duplicate_ids && planc_find_teacher(inst, tid->valuestring) >= 0) {
                char msg[192];
                snprintf(msg, sizeof(msg), "Identifiant d'enseignant en double : '%s'.", tid->valuestring);
                FAIL_LOAD(PLANC_E_SCHEMA, "DUPLICATE_ID", "", tid->valuestring, "teachers", msg);
            }
            teacher_t *t = &inst->teachers[inst->n_teachers++];
            safe_strcpy(t->id, sizeof(t->id), tid->valuestring);
            const cJSON *nm = cJSON_GetObjectItemCaseSensitive(ti, "name");
            safe_strcpy(t->name, sizeof(t->name), cJSON_IsString(nm) ? nm->valuestring : t->id);
            const cJSON *st = cJSON_GetObjectItemCaseSensitive(ti, "status");
            t->is_vacataire = (cJSON_IsString(st) && strcmp(st->valuestring, "vacataire") == 0);
            const cJSON *md = cJSON_GetObjectItemCaseSensitive(ti, "max_day_min");
            const cJSON *mw = cJSON_GetObjectItemCaseSensitive(ti, "max_week_min");
            const cJSON *mc = cJSON_GetObjectItemCaseSensitive(ti, "max_consecutive");
            const cJSON *mdy = cJSON_GetObjectItemCaseSensitive(ti, "max_days");
            const cJSON *ci = cJSON_GetObjectItemCaseSensitive(ti, "can_invigilate");
            const cJSON *iqs = cJSON_GetObjectItemCaseSensitive(ti, "invig_quota_session");
            const cJSON *iqd = cJSON_GetObjectItemCaseSensitive(ti, "invig_quota_day");
            const cJSON *pb_id = cJSON_GetObjectItemCaseSensitive(ti, "preferred_building");
            const cJSON *pr_id = cJSON_GetObjectItemCaseSensitive(ti, "preferred_room");
            t->max_day_min = cJSON_IsNumber(md) ? md->valueint : 360;
            t->max_week_min = cJSON_IsNumber(mw) ? mw->valueint : 1080;
            t->max_consecutive = cJSON_IsNumber(mc) ? mc->valueint : 3;
            t->max_days = cJSON_IsNumber(mdy) ? mdy->valueint : (t->is_vacataire ? 2 : 6);
            t->can_invigilate = cJSON_IsBool(ci) ? cJSON_IsTrue(ci) : true;
            t->invig_quota_session = cJSON_IsNumber(iqs) ? iqs->valueint : 8;
            t->invig_quota_day = cJSON_IsNumber(iqd) ? iqd->valueint : 2;
            if (cJSON_IsString(pb_id)) safe_strcpy(t->preferred_building, sizeof(t->preferred_building), pb_id->valuestring);
            if (cJSON_IsString(pr_id)) safe_strcpy(t->preferred_room, sizeof(t->preferred_room), pr_id->valuestring);
            parse_avail_obj(inst, cJSON_GetObjectItemCaseSensitive(ti, "availability"), t->avail_days);
            parse_avail_obj(inst, cJSON_GetObjectItemCaseSensitive(ti, "wishes"), t->wishes_days);
        }
    }

    /* Subjects */
    const cJSON *subjs = cJSON_GetObjectItemCaseSensitive(root, "subjects");
    if (cJSON_IsArray(subjs)) {
        int nsb = cJSON_GetArraySize(subjs);
        inst->subjects = (subject_t *)calloc((size_t)nsb + 1, sizeof(subject_t));
        for (int i = 0; i < nsb; i++) {
            const cJSON *si = cJSON_GetArrayItem(subjs, i);
            if (!cJSON_IsObject(si)) continue;
            const cJSON *sm = cJSON_GetObjectItemCaseSensitive(si, "m");
            if (!cJSON_IsString(sm)) continue;
            if (!inst->allow_duplicate_ids && planc_find_subject(inst, sm->valuestring) >= 0) {
                char msg[192];
                snprintf(msg, sizeof(msg), "Identifiant de module en double : '%s'.", sm->valuestring);
                FAIL_LOAD(PLANC_E_SCHEMA, "DUPLICATE_ID", "", sm->valuestring, "subjects", msg);
            }
            subject_t *sb = &inst->subjects[inst->n_subjects++];
            safe_strcpy(sb->m, sizeof(sb->m), sm->valuestring);
            const cJSON *nm = cJSON_GetObjectItemCaseSensitive(si, "name");
            safe_strcpy(sb->name, sizeof(sb->name), cJSON_IsString(nm) ? nm->valuestring : sb->m);
            const cJSON *cf = cJSON_GetObjectItemCaseSensitive(si, "coef");
            const cJSON *mpd = cJSON_GetObjectItemCaseSensitive(si, "max_per_day");
            const cJSON *smd = cJSON_GetObjectItemCaseSensitive(si, "spread_min_days");
            sb->coef = cJSON_IsNumber(cf) ? cf->valuedouble : 1.0;
            sb->max_per_day = cJSON_IsNumber(mpd) ? mpd->valueint : 2;
            sb->spread_min_days = cJSON_IsNumber(smd) ? smd->valueint : 1;
        }
    }

    /* Cohorts */
    const cJSON *cohs = cJSON_GetObjectItemCaseSensitive(root, "cohorts");
    if (cJSON_IsArray(cohs)) {
        int nch = cJSON_GetArraySize(cohs);
        inst->cohorts = (cohort_t *)calloc((size_t)nch + 1, sizeof(cohort_t));
        for (int i = 0; i < nch; i++) {
            const cJSON *ci = cJSON_GetArrayItem(cohs, i);
            const cJSON *cid = cJSON_GetObjectItemCaseSensitive(ci, "id");
            const cJSON *csz = cJSON_GetObjectItemCaseSensitive(ci, "size");
            const cJSON *cfl = cJSON_GetObjectItemCaseSensitive(ci, "follows");
            if (!cJSON_IsString(cid)) continue;
            cohort_t *co = &inst->cohorts[inst->n_cohorts++];
            safe_strcpy(co->id, sizeof(co->id), cid->valuestring);
            co->size = cJSON_IsNumber(csz) ? csz->valueint : 1;
            if (cJSON_IsArray(cfl)) {
                int nf = cJSON_GetArraySize(cfl);
                co->follows = (cohort_follow_t *)calloc((size_t)nf + 1, sizeof(cohort_follow_t));
                for (int f = 0; f < nf; f++) {
                    const cJSON *fi = cJSON_GetArrayItem(cfl, f);
                    const cJSON *fj = cJSON_GetObjectItemCaseSensitive(fi, "j");
                    const cJSON *fk = cJSON_GetObjectItemCaseSensitive(fi, "k");
                    const cJSON *fl = cJSON_GetObjectItemCaseSensitive(fi, "l");
                    const cJSON *fm = cJSON_GetObjectItemCaseSensitive(fi, "m");
                    int j_idx = cJSON_IsString(fj) ? planc_find_class(inst, fj->valuestring) : -1;
                    if (j_idx < 0) continue;
                    cohort_follow_t *cf = &co->follows[co->n_follows++];
                    cf->j_idx = j_idx;
                    cf->k_idx = -1;
                    cf->l_idx = -1;
                    cf->m_idx = cJSON_IsString(fm) ? planc_find_subject(inst, fm->valuestring) : -1;
                    if (cJSON_IsString(fk) && strcmp(fk->valuestring, "*") != 0) {
                        for (int s = 0; s < inst->classes[j_idx].n_sections; s++) {
                            if (strcmp(inst->classes[j_idx].sections[s].k, fk->valuestring) == 0) {
                                cf->k_idx = s;
                                if (cJSON_IsString(fl) && strcmp(fl->valuestring, "*") != 0) {
                                    for (int g = 0; g < inst->classes[j_idx].sections[s].n_tp_groups; g++) {
                                        if (strcmp(inst->classes[j_idx].sections[s].tp_groups[g].l, fl->valuestring) == 0) {
                                            cf->l_idx = g; break;
                                        }
                                    }
                                }
                                break;
                            }
                        }
                    }
                }
            }
        }
    }

    /* Services (for Timetable) */
    const cJSON *svcs = cJSON_GetObjectItemCaseSensitive(root, "services");
    if (cJSON_IsArray(svcs)) {
        int nsv = cJSON_GetArraySize(svcs);
        inst->services = (service_t *)calloc((size_t)nsv + 1, sizeof(service_t));
        for (int i = 0; i < nsv; i++) {
            const cJSON *si = cJSON_GetArrayItem(svcs, i);
            if (!cJSON_IsObject(si)) continue;
            const cJSON *sid = cJSON_GetObjectItemCaseSensitive(si, "id");
            const cJSON *sj = cJSON_GetObjectItemCaseSensitive(si, "j");
            const cJSON *sm = cJSON_GetObjectItemCaseSensitive(si, "m");
            if (!cJSON_IsString(sid) || !cJSON_IsString(sj) || !cJSON_IsString(sm)) {
                FAIL_LOAD(PLANC_E_SCHEMA, "INVALID_FIELD_TYPE", "", "services", "", "Chaque service requiert id, j et m (chaines).");
            }
            if (!inst->allow_duplicate_ids && planc_find_service(inst, sid->valuestring) >= 0) {
                char msg[192];
                snprintf(msg, sizeof(msg), "Identifiant de service en double : '%s'.", sid->valuestring);
                FAIL_LOAD(PLANC_E_SCHEMA, "DUPLICATE_ID", "", sid->valuestring, "services", msg);
            }
            int j_idx = planc_find_class(inst, sj->valuestring);
            if (j_idx < 0) {
                char msg[192];
                snprintf(msg, sizeof(msg), "Service '%s' reference une classe inconnue '%s'.", sid->valuestring, sj->valuestring);
                FAIL_LOAD(PLANC_E_REF, "UNKNOWN_REFERENCE", "", sj->valuestring, sid->valuestring, msg);
            }
            int m_idx = planc_find_subject(inst, sm->valuestring);
            if (m_idx < 0) {
                char msg[192];
                snprintf(msg, sizeof(msg), "Service '%s' reference un module inconnu '%s'.", sid->valuestring, sm->valuestring);
                FAIL_LOAD(PLANC_E_REF, "UNKNOWN_REFERENCE", "", sm->valuestring, sid->valuestring, msg);
            }

            const cJSON *h = cJSON_GetObjectItemCaseSensitive(si, "H");
            int h_val = 1;
            if (h != NULL) {
                if (!cJSON_IsNumber(h) || h->valueint < 1 || h->valueint > PLANC_MAX_SERVICE_H) {
                    char msg[192];
                    snprintf(msg, sizeof(msg), "Service '%s' : H doit etre un entier dans [1, %d].", sid->valuestring, PLANC_MAX_SERVICE_H);
                    FAIL_LOAD(PLANC_E_SCHEMA, "INVALID_SERVICE_H", "", sid->valuestring, "services.H", msg);
                }
                h_val = h->valueint;
            }
            const cJSON *dm = cJSON_GetObjectItemCaseSensitive(si, "duration_min");
            int dm_val = 105;
            if (dm != NULL) {
                if (!cJSON_IsNumber(dm) || dm->valueint < 1 || dm->valueint > 720) {
                    char msg[192];
                    snprintf(msg, sizeof(msg), "Service '%s' : duration_min doit etre dans [1, 720].", sid->valuestring);
                    FAIL_LOAD(PLANC_E_SCHEMA, "INVALID_DURATION", "", sid->valuestring, "services.duration_min", msg);
                }
                dm_val = dm->valueint;
            }

            service_t *sv_obj = &inst->services[inst->n_services++];
            safe_strcpy(sv_obj->id, sizeof(sv_obj->id), sid->valuestring);
            sv_obj->j_idx = j_idx;
            sv_obj->m_idx = m_idx;
            sv_obj->k_idx = -1;
            sv_obj->l_idx = -1;

            const cJSON *sk = cJSON_GetObjectItemCaseSensitive(si, "k");
            const cJSON *sl = cJSON_GetObjectItemCaseSensitive(si, "l");
            const class_t *cl = &inst->classes[j_idx];
            if (cJSON_IsString(sk) && strcmp(sk->valuestring, "*") != 0) {
                for (int s = 0; s < cl->n_sections; s++) {
                    if (strcmp(cl->sections[s].k, sk->valuestring) == 0) {
                        sv_obj->k_idx = s;
                        if (cJSON_IsString(sl) && strcmp(sl->valuestring, "*") != 0) {
                            for (int g = 0; g < cl->sections[s].n_tp_groups; g++) {
                                if (strcmp(cl->sections[s].tp_groups[g].l, sl->valuestring) == 0) {
                                    sv_obj->l_idx = g; break;
                                }
                            }
                        }
                        break;
                    }
                }
            }
            if (sv_obj->k_idx < 0) sv_obj->size = cl->size;
            else if (sv_obj->l_idx < 0) sv_obj->size = cl->sections[sv_obj->k_idx].size;
            else sv_obj->size = cl->sections[sv_obj->k_idx].tp_groups[sv_obj->l_idx].size;

            const cJSON *sn = cJSON_GetObjectItemCaseSensitive(si, "n");
            if (cJSON_IsArray(sn)) {
                int nn = cJSON_GetArraySize(sn);
                if (nn > PLANC_MAX_TEACHERS_PER_SESSION) {
                    char msg[192];
                    snprintf(msg, sizeof(msg), "Service '%s' : %d enseignants depassent la limite PLANC_MAX_TEACHERS_PER_SESSION (%d).",
                             sv_obj->id, nn, PLANC_MAX_TEACHERS_PER_SESSION);
                    FAIL_LOAD(PLANC_E_SCHEMA, "LIMIT_EXCEEDED", "", sv_obj->id, "services.n", msg);
                }
                for (int t = 0; t < nn; t++) {
                    const cJSON *tn = cJSON_GetArrayItem(sn, t);
                    if (!cJSON_IsString(tn)) {
                        FAIL_LOAD(PLANC_E_SCHEMA, "INVALID_FIELD_TYPE", "", sv_obj->id, "services.n",
                                  "Chaque enseignant du service doit etre une chaine.");
                    }
                    int tidx = planc_find_teacher(inst, tn->valuestring);
                    if (tidx < 0) {
                        char msg[192];
                        snprintf(msg, sizeof(msg), "Service '%s' reference un enseignant inconnu '%s'.", sv_obj->id, tn->valuestring);
                        FAIL_LOAD(PLANC_E_REF, "UNKNOWN_REFERENCE", "", tn->valuestring, sv_obj->id, msg);
                    }
                    sv_obj->teachers[sv_obj->n_teachers++] = tidx;
                }
            }
            const cJSON *knd = cJSON_GetObjectItemCaseSensitive(si, "kind");
            safe_strcpy(sv_obj->kind, sizeof(sv_obj->kind), cJSON_IsString(knd) ? knd->valuestring : "CM");
            sv_obj->H = h_val;
            sv_obj->duration_min = dm_val;
            const cJSON *rts = cJSON_GetObjectItemCaseSensitive(si, "room_types");
            if (cJSON_IsArray(rts)) {
                int nrt = cJSON_GetArraySize(rts);
                if (nrt > PLANC_MAX_ROOM_TYPES) {
                    char msg[192];
                    snprintf(msg, sizeof(msg), "Service '%s' : %d room_types depassent PLANC_MAX_ROOM_TYPES (%d).",
                             sv_obj->id, nrt, PLANC_MAX_ROOM_TYPES);
                    FAIL_LOAD(PLANC_E_SCHEMA, "LIMIT_EXCEEDED", "", sv_obj->id, "services.room_types", msg);
                }
                for (int r = 0; r < nrt; r++) {
                    const cJSON *rv = cJSON_GetArrayItem(rts, r);
                    if (!cJSON_IsString(rv)) {
                        FAIL_LOAD(PLANC_E_SCHEMA, "INVALID_FIELD_TYPE", "", sv_obj->id, "services.room_types",
                                  "Chaque type de salle dans services.room_types doit etre une chaine.");
                    }
                    safe_strcpy(sv_obj->room_types[sv_obj->n_room_types++], 32, rv->valuestring);
                }
            }
            const cJSON *eq = cJSON_GetObjectItemCaseSensitive(si, "equipment");
            if (cJSON_IsObject(eq)) {
                cJSON *it = NULL;
                cJSON_ArrayForEach(it, eq) {
                    int eidx = find_or_add_equip(inst, it->string);
                    if (eidx < 0) {
                        char msg[160];
                        snprintf(msg, sizeof(msg), "Nombre d'equipements depasse la limite PLANC_MAX_EQUIP (%d).", PLANC_MAX_EQUIP);
                        FAIL_LOAD(PLANC_E_SCHEMA, "LIMIT_EXCEEDED", "", sv_obj->id, "services.equipment", msg);
                    }
                    if (cJSON_IsNumber(it)) sv_obj->equip_req[eidx] = it->valueint;
                }
            }
            const cJSON *sr = cJSON_GetObjectItemCaseSensitive(si, "same_room");
            sv_obj->same_room = cJSON_IsBool(sr) ? cJSON_IsTrue(sr) : false;
        }
    }

    /* Locks & Links */
    const cJSON *lks = cJSON_GetObjectItemCaseSensitive(root, "locks");
    if (cJSON_IsArray(lks)) {
        int nlk = cJSON_GetArraySize(lks);
        inst->locks = (lock_spec_t *)calloc((size_t)nlk + 1, sizeof(lock_spec_t));
        for (int i = 0; i < nlk; i++) {
            const cJSON *li = cJSON_GetArrayItem(lks, i);
            if (!cJSON_IsObject(li)) continue;
            const cJSON *ls = cJSON_GetObjectItemCaseSensitive(li, "service");
            int sidx = cJSON_IsString(ls) ? planc_find_service(inst, ls->valuestring) : -1;
            if (sidx < 0) {
                const char *sname = cJSON_IsString(ls) ? ls->valuestring : "";
                char msg[192];
                snprintf(msg, sizeof(msg), "Verrou (lock) reference un service inconnu '%s'.", sname);
                FAIL_LOAD(PLANC_E_REF, "UNKNOWN_REFERENCE", "", sname, "locks", msg);
            }
            lock_spec_t *lk = &inst->locks[inst->n_locks++];
            lk->service_idx = sidx;
            const cJSON *occ = cJSON_GetObjectItemCaseSensitive(li, "occurrence");
            lk->occurrence = cJSON_IsNumber(occ) ? occ->valueint : 1;
            const cJSON *dy = cJSON_GetObjectItemCaseSensitive(li, "day");
            lk->day = cJSON_IsString(dy) ? find_day(inst, dy->valuestring) : -1;
            const cJSON *st = cJSON_GetObjectItemCaseSensitive(li, "start");
            int m0 = cJSON_IsString(st) ? planc_parse_hhmm(st->valuestring) : -1;
            lk->start_tick = (m0 >= 0) ? (m0 / inst->tick_minutes) : -1;
            const cJSON *rm = cJSON_GetObjectItemCaseSensitive(li, "room");
            lk->room_idx = -1;
            if (cJSON_IsString(rm) && rm->valuestring[0]) {
                lk->room_idx = planc_find_room(inst, rm->valuestring);
                if (lk->room_idx < 0) {
                    char msg[192];
                    snprintf(msg, sizeof(msg), "Verrou (lock) sur '%s' reference une salle inconnue '%s'.", ls->valuestring, rm->valuestring);
                    FAIL_LOAD(PLANC_E_REF, "UNKNOWN_REFERENCE", "", rm->valuestring, "locks", msg);
                }
            }
            lk->teacher_idx = -1;
        }
    }

    const cJSON *lnks = cJSON_GetObjectItemCaseSensitive(root, "links");
    if (cJSON_IsArray(lnks)) {
        int nln = cJSON_GetArraySize(lnks);
        inst->links = (service_link_t *)calloc((size_t)nln + 1, sizeof(service_link_t));
        for (int i = 0; i < nln; i++) {
            const cJSON *li = cJSON_GetArrayItem(lnks, i);
            if (!cJSON_IsObject(li)) {
                FAIL_LOAD(PLANC_E_SCHEMA, "INVALID_LINK", "", "links", "", "Chaque element de links doit etre un objet.");
            }
            const cJSON *kd = cJSON_GetObjectItemCaseSensitive(li, "kind");
            const cJSON *sa = cJSON_GetObjectItemCaseSensitive(li, "a");
            const cJSON *sb = cJSON_GetObjectItemCaseSensitive(li, "b");
            if (!cJSON_IsString(kd) || !cJSON_IsObject(sa) || !cJSON_IsObject(sb)) {
                FAIL_LOAD(PLANC_E_SCHEMA, "INVALID_LINK", "", "links", "", "Un lien de services requiert kind (chaine) et objets a, b.");
            }
            const cJSON *sa_sv = cJSON_GetObjectItemCaseSensitive(sa, "service");
            const cJSON *sb_sv = cJSON_GetObjectItemCaseSensitive(sb, "service");
            if (!cJSON_IsString(sa_sv) || !cJSON_IsString(sb_sv)) {
                FAIL_LOAD(PLANC_E_SCHEMA, "INVALID_LINK", "", "links", "", "Chaque extremite a/b d'un lien requiert un champ 'service' (chaine).");
            }
            int idx_a = planc_find_service(inst, sa_sv->valuestring);
            int idx_b = planc_find_service(inst, sb_sv->valuestring);
            if (idx_a < 0 || idx_b < 0) {
                const char *bad_sv = idx_a < 0 ? sa_sv->valuestring : sb_sv->valuestring;
                char msg[192];
                snprintf(msg, sizeof(msg), "Lien de services reference un service inconnu '%s'.", bad_sv);
                FAIL_LOAD(PLANC_E_REF, "UNKNOWN_REFERENCE", "", bad_sv, "links", msg);
            }
            service_link_t *sl = &inst->links[inst->n_links++];
            if (strcmp(kd->valuestring, "simultaneous") == 0) sl->kind = LINK_SIMULTANEOUS;
            else if (strcmp(kd->valuestring, "never_simultaneous") == 0) sl->kind = LINK_NEVER_SIMULTANEOUS;
            else sl->kind = LINK_PRECEDENCE;
            sl->svc_a = idx_a; sl->svc_b = idx_b;
            const cJSON *oa = cJSON_GetObjectItemCaseSensitive(sa, "occurrence");
            const cJSON *ob = cJSON_GetObjectItemCaseSensitive(sb, "occurrence");
            sl->occ_a = cJSON_IsNumber(oa) ? oa->valueint : 0;
            sl->occ_b = cJSON_IsNumber(ob) ? ob->valueint : 0;
        }
    }

    /* Unroll timetable items & build critical instants Theta* */
    int total_items = 0;
    for (int s = 0; s < inst->n_services; s++) total_items += inst->services[s].H;
    if (total_items > 0) {
        inst->tt_items = (tt_item_t *)calloc((size_t)total_items, sizeof(tt_item_t));
        for (int s = 0; s < inst->n_services; s++) {
            const service_t *sv_obj = &inst->services[s];
            int gidx = inst->classes[sv_obj->j_idx].grid_idx;
            for (int q = 1; q <= sv_obj->H; q++) {
                tt_item_t *it = &inst->tt_items[inst->n_tt_items++];
                it->service_idx = s;
                it->occurrence = q;
                it->grid_idx = gidx;
                it->duration_ticks = (sv_obj->duration_min + inst->tick_minutes - 1) / inst->tick_minutes;
                it->lock_day = -1; it->lock_tick = -1; it->lock_room = -1;
                for (int lk = 0; lk < inst->n_locks; lk++) {
                    if (inst->locks[lk].service_idx == s &&
                        (inst->locks[lk].occurrence == 0 || inst->locks[lk].occurrence == q)) {
                        if (inst->locks[lk].day >= 0) it->lock_day = inst->locks[lk].day;
                        if (inst->locks[lk].start_tick >= 0) it->lock_tick = inst->locks[lk].start_tick;
                        if (inst->locks[lk].room_idx >= 0) it->lock_room = inst->locks[lk].room_idx;
                    }
                }
                /* Find covered leaves */
                it->leaves = (int *)malloc((size_t)(inst->n_leaves + 1) * sizeof(int));
                for (int lf = 0; lf < inst->n_leaves; lf++) {
                    const leaf_t *leaf = &inst->leaves[lf];
                    if (leaf->j_idx != sv_obj->j_idx) continue;
                    if (sv_obj->k_idx >= 0 && leaf->k_idx != sv_obj->k_idx) continue;
                    if (sv_obj->l_idx >= 0 && leaf->l_idx != sv_obj->l_idx) continue;
                    it->leaves[it->n_leaves++] = lf;
                }
                /* Find cohorts following this (u, m) */
                if (inst->n_cohorts > 0) {
                    it->cohorts = (int *)malloc((size_t)(inst->n_cohorts + 1) * sizeof(int));
                    for (int c = 0; c < inst->n_cohorts; c++) {
                        const cohort_t *co = &inst->cohorts[c];
                        bool match = false;
                        for (int f = 0; f < co->n_follows; f++) {
                            const cohort_follow_t *cf = &co->follows[f];
                            if (cf->j_idx != sv_obj->j_idx) continue;
                            if (cf->m_idx >= 0 && cf->m_idx != sv_obj->m_idx) continue;
                            if (cf->m_idx < 0) {
                                /* Whole leaf of cohort matches this service's public */
                                bool leaf_hit = false;
                                for (int lf = 0; lf < it->n_leaves; lf++) {
                                    const leaf_t *leaf = &inst->leaves[it->leaves[lf]];
                                    if (leaf->j_idx == cf->j_idx &&
                                        (cf->k_idx < 0 || leaf->k_idx == cf->k_idx) &&
                                        (cf->l_idx < 0 || leaf->l_idx == cf->l_idx)) {
                                        leaf_hit = true; break;
                                    }
                                }
                                if (leaf_hit) { match = true; break; }
                            } else {
                                /* Specific (j,k,l,m) followed by cohort */
                                if ((cf->k_idx < 0 || sv_obj->k_idx < 0 || cf->k_idx == sv_obj->k_idx) &&
                                    (cf->l_idx < 0 || sv_obj->l_idx < 0 || cf->l_idx == sv_obj->l_idx)) {
                                    match = true; break;
                                }
                            }
                        }
                        if (match) it->cohorts[it->n_cohorts++] = c;
                    }
                }
            }
        }
    }

    /* Build critical instants Theta* across all grids & days */
    int max_crit = inst->n_days * 64 + 16;
    int *raw_crit = (int *)malloc((size_t)max_crit * sizeof(int));
    int n_raw = 0;
    for (int d = 0; d < inst->n_days; d++) {
        for (int g = 0; g < inst->n_grids; g++) {
            for (int s = 0; s < inst->grids[g].n_slots; s++) {
                int gt = d * inst->ticks_per_day + inst->grids[g].slots[s].start_tick;
                if (n_raw < max_crit) raw_crit[n_raw++] = gt;
            }
        }
    }
    if (n_raw > 0) {
        qsort(raw_crit, (size_t)n_raw, sizeof(int), cmp_int);
        inst->crit_ticks = (int *)malloc((size_t)n_raw * sizeof(int));
        for (int i = 0; i < n_raw; i++) {
            if (i == 0 || raw_crit[i] != raw_crit[i - 1]) {
                inst->crit_ticks[inst->n_crit_ticks++] = raw_crit[i];
            }
        }
    }
    free(raw_crit);

    /* ---------- Exams Loading ---------- */
    if (inst->problem == PLANC_PB_EXAMS) {
        const cJSON *sess = cJSON_GetObjectItemCaseSensitive(root, "sessions");
        const cJSON *pds = cJSON_GetObjectItemCaseSensitive(root, "periods");
        if (cJSON_IsArray(sess) && cJSON_GetArraySize(sess) > 0) {
            const cJSON *s0 = cJSON_GetArrayItem(sess, 0);
            const cJSON *ecr = cJSON_GetObjectItemCaseSensitive(s0, "exam_capacity_ratio");
            const cJSON *ir = cJSON_GetObjectItemCaseSensitive(s0, "invig_ratio");
            const cJSON *imr = cJSON_GetObjectItemCaseSensitive(s0, "invig_min_per_room");
            const cJSON *rdd = cJSON_GetObjectItemCaseSensitive(s0, "retake_delay_days");
            const cJSON *ssd = cJSON_GetObjectItemCaseSensitive(s0, "start_date");
            const cJSON *nsed = cJSON_GetObjectItemCaseSensitive(s0, "normal_session_end_date");
            if (cJSON_IsNumber(ecr)) inst->exam_capacity_ratio = ecr->valuedouble;
            if (cJSON_IsNumber(ir)) inst->invig_ratio = ir->valueint;
            if (cJSON_IsNumber(imr)) inst->invig_min_per_room = imr->valueint;
            if (cJSON_IsNumber(rdd)) inst->retake_delay_days = rdd->valueint;
            if (cJSON_IsString(ssd)) safe_strcpy(inst->session_start_date, 16, ssd->valuestring);
            if (cJSON_IsString(nsed)) safe_strcpy(inst->normal_session_end_date, 16, nsed->valuestring);
            if (!pds) pds = cJSON_GetObjectItemCaseSensitive(s0, "periods");
        }
        if (cJSON_IsArray(pds)) {
            int np = cJSON_GetArraySize(pds);
            inst->periods = (exam_period_t *)calloc((size_t)np + 1, sizeof(exam_period_t));
            inst->cap_exam_days = 16;
            inst->exam_dates = calloc((size_t)inst->cap_exam_days, sizeof(*inst->exam_dates));
            for (int i = 0; i < np; i++) {
                const cJSON *pi = cJSON_GetArrayItem(pds, i);
                if (!cJSON_IsObject(pi)) continue;
                const cJSON *pid = cJSON_GetObjectItemCaseSensitive(pi, "id");
                const cJSON *pdt = cJSON_GetObjectItemCaseSensitive(pi, "date");
                const cJSON *ps = cJSON_GetObjectItemCaseSensitive(pi, "start");
                const cJSON *pe = cJSON_GetObjectItemCaseSensitive(pi, "end");
                if (!cJSON_IsString(pdt) || !cJSON_IsString(ps) || !cJSON_IsString(pe)) continue;
                int m0 = planc_parse_hhmm(ps->valuestring);
                int m1 = planc_parse_hhmm(pe->valuestring);
                if (m0 < 0 || m1 <= m0) continue;
                exam_period_t *ep = &inst->periods[inst->n_periods++];
                if (cJSON_IsString(pid)) safe_strcpy(ep->id, sizeof(ep->id), pid->valuestring);
                else snprintf(ep->id, sizeof(ep->id), "P%d", inst->n_periods);
                safe_strcpy(ep->date, sizeof(ep->date), pdt->valuestring);
                int didx = -1;
                for (int d = 0; d < inst->n_exam_days; d++) {
                    if (strcmp(inst->exam_dates[d], ep->date) == 0) { didx = d; break; }
                }
                if (didx < 0) {
                    if (inst->n_exam_days >= inst->cap_exam_days) {
                        int ncap = inst->cap_exam_days ? inst->cap_exam_days * 2 : 16;
                        char (*ndates)[16] = realloc(inst->exam_dates, (size_t)ncap * sizeof(*ndates));
                        if (!ndates) {
                            FAIL_LOAD(PLANC_E_NOMEM, "NOMEM", "", ep->date, "periods.date", "Memoire insuffisante pour exam_dates.");
                        }
                        inst->exam_dates = ndates;
                        inst->cap_exam_days = ncap;
                    }
                    didx = inst->n_exam_days++;
                    safe_strcpy(inst->exam_dates[didx], 16, ep->date);
                }
                ep->day_idx = didx;
                ep->start_tick = m0 / inst->tick_minutes;
                ep->end_tick = m1 / inst->tick_minutes;
                ep->duration_min = m1 - m0;
            }
        }
        /* Check EXAM_PERIODS_OVERLAP (v1 requires disjoint periods on same date) */
        for (int a = 0; a < inst->n_periods; a++) {
            for (int b = a + 1; b < inst->n_periods; b++) {
                if (strcmp(inst->periods[a].date, inst->periods[b].date) == 0 &&
                    planc_intervals_overlap(inst->periods[a].start_tick, inst->periods[a].end_tick,
                                            inst->periods[b].start_tick, inst->periods[b].end_tick)) {
                    char msg[256];
                    snprintf(msg, sizeof(msg), "Les periodes d'examen %s et %s du %s se chevauchent (v1 : periodes disjointes).",
                             inst->periods[a].id, inst->periods[b].id, inst->periods[a].date);
                    planc_report_add(rep, "error", "EXAM_PERIODS_OVERLAP", "EH-03", 0, inst->periods[a].id, inst->periods[a].date, msg);
                    rep->valid = false;
                    safe_strcpy(rep->outcome, sizeof(rep->outcome), "INVALID");
                    cJSON_Delete(root);
                    planc_free_instance(inst);
                    if (err) *err = rep; else planc_free_report(rep);
                    return PLANC_E_SCHEMA;
                }
            }
        }

        /* Students */
        const cJSON *stus = cJSON_GetObjectItemCaseSensitive(root, "students");
        int nst = cJSON_IsArray(stus) ? cJSON_GetArraySize(stus) : 0;
        /* Also check exam cohorts to expand if needed */
        int extra_cohort_students = 0;
        for (int c = 0; c < inst->n_cohorts; c++) extra_cohort_students += inst->cohorts[c].size;
        inst->students = (student_t *)calloc((size_t)(nst + extra_cohort_students + 1), sizeof(student_t));
        for (int i = 0; i < nst; i++) {
            const cJSON *si = cJSON_GetArrayItem(stus, i);
            if (!cJSON_IsObject(si)) continue;
            const cJSON *sid = cJSON_GetObjectItemCaseSensitive(si, "id");
            if (!cJSON_IsString(sid)) continue;
            if (!inst->allow_duplicate_ids && find_student_by_id(inst, sid->valuestring) >= 0) {
                char msg[192];
                snprintf(msg, sizeof(msg), "Identifiant d'etudiant en double : '%s'.", sid->valuestring);
                FAIL_LOAD(PLANC_E_SCHEMA, "DUPLICATE_ID", "", sid->valuestring, "students", msg);
            }
            student_t *st = &inst->students[inst->n_students++];
            safe_strcpy(st->id, sizeof(st->id), sid->valuestring);
            const cJSON *nm = cJSON_GetObjectItemCaseSensitive(si, "name");
            const cJSON *cl = cJSON_GetObjectItemCaseSensitive(si, "class_id");
            const cJSON *sc = cJSON_GetObjectItemCaseSensitive(si, "section_id");
            const cJSON *tp = cJSON_GetObjectItemCaseSensitive(si, "tp_group_id");
            const cJSON *af = cJSON_GetObjectItemCaseSensitive(si, "adjustment_factor");
            const cJSON *pmr = cJSON_GetObjectItemCaseSensitive(si, "pmr");
            if (cJSON_IsString(nm)) safe_strcpy(st->name, sizeof(st->name), nm->valuestring);
            if (cJSON_IsString(cl)) safe_strcpy(st->class_id, sizeof(st->class_id), cl->valuestring);
            if (cJSON_IsString(sc)) safe_strcpy(st->section_id, sizeof(st->section_id), sc->valuestring);
            if (cJSON_IsString(tp)) safe_strcpy(st->tp_group_id, sizeof(st->tp_group_id), tp->valuestring);
            st->adjustment_factor = cJSON_IsNumber(af) ? af->valuedouble : 1.0;
            st->has_adjustment = (st->adjustment_factor > 1.001);
            st->pmr = cJSON_IsBool(pmr) ? cJSON_IsTrue(pmr) : false;
        }

        /* Exams */
        const cJSON *exs = cJSON_GetObjectItemCaseSensitive(root, "exams");
        if (cJSON_IsArray(exs)) {
            int nex = cJSON_GetArraySize(exs);
            inst->exams = (exam_t *)calloc((size_t)nex + 1, sizeof(exam_t));
            for (int i = 0; i < nex; i++) {
                const cJSON *ei = cJSON_GetArrayItem(exs, i);
                if (!cJSON_IsObject(ei)) continue;
                const cJSON *eid = cJSON_GetObjectItemCaseSensitive(ei, "id");
                const cJSON *em = cJSON_GetObjectItemCaseSensitive(ei, "m");
                if (!cJSON_IsString(eid) && !cJSON_IsString(em)) continue;
                const char *ex_id_str = cJSON_IsString(eid) ? eid->valuestring : em->valuestring;
                if (!inst->allow_duplicate_ids) {
                    bool dup_ex = false;
                    for (int prev = 0; prev < inst->n_exams; prev++) {
                        if (strcmp(inst->exams[prev].id, ex_id_str) == 0) { dup_ex = true; break; }
                    }
                    if (dup_ex) {
                        char msg[192];
                        snprintf(msg, sizeof(msg), "Identifiant d'epreuve en double : '%s'.", ex_id_str);
                        FAIL_LOAD(PLANC_E_SCHEMA, "DUPLICATE_ID", "", ex_id_str, "exams", msg);
                    }
                }
                exam_t *ex = &inst->exams[inst->n_exams++];
                safe_strcpy(ex->id, sizeof(ex->id), ex_id_str);
                safe_strcpy(ex->m_id, sizeof(ex->m_id), cJSON_IsString(em) ? em->valuestring : ex->id);
                const cJSON *ej = cJSON_GetObjectItemCaseSensitive(ei, "j");
                if (cJSON_IsString(ej)) safe_strcpy(ex->j_id, sizeof(ex->j_id), ej->valuestring);
                const cJSON *ek = cJSON_GetObjectItemCaseSensitive(ei, "kind");
                safe_strcpy(ex->kind, sizeof(ex->kind), cJSON_IsString(ek) ? ek->valuestring : "written");
                const cJSON *ed = cJSON_GetObjectItemCaseSensitive(ei, "duration_min");
                ex->duration_min = cJSON_IsNumber(ed) ? ed->valueint : 120;
                const cJSON *ediv = cJSON_GetObjectItemCaseSensitive(ei, "divisible");
                ex->divisible = cJSON_IsBool(ediv) ? cJSON_IsTrue(ediv) : true;
                const cJSON *epass = cJSON_GetObjectItemCaseSensitive(ei, "passages");
                if (epass != NULL) {
                    if (!cJSON_IsNumber(epass) || epass->valueint < 1 || epass->valueint > PLANC_MAX_EXAM_PASSAGES) {
                        char msg[192];
                        snprintf(msg, sizeof(msg), "Epreuve '%s' : passages=%d hors limite [1, %d] (PLANC_MAX_EXAM_PASSAGES).",
                                 ex->id, cJSON_IsNumber(epass) ? epass->valueint : -1, PLANC_MAX_EXAM_PASSAGES);
                        FAIL_LOAD(PLANC_E_SCHEMA, "LIMIT_EXCEEDED", "", ex->id, "exams.passages", msg);
                    }
                    ex->passages = epass->valueint;
                } else {
                    ex->passages = 1;
                }
                const cJSON *eresp = cJSON_GetObjectItemCaseSensitive(ei, "responsible");
                if (cJSON_IsString(eresp) && eresp->valuestring[0]) {
                    ex->responsible_teacher_idx = planc_find_teacher(inst, eresp->valuestring);
                    if (ex->responsible_teacher_idx < 0) {
                        char msg[192];
                        snprintf(msg, sizeof(msg), "Epreuve '%s' reference un responsable inconnu '%s'.", ex->id, eresp->valuestring);
                        FAIL_LOAD(PLANC_E_REF, "UNKNOWN_REFERENCE", "EH-07", eresp->valuestring, ex->id, msg);
                    }
                } else {
                    ex->responsible_teacher_idx = -1;
                }
                const cJSON *einv = cJSON_GetObjectItemCaseSensitive(ei, "invigilators_required");
                ex->invig_req_override = cJSON_IsNumber(einv) ? einv->valueint : 0;
                const cJSON *ecoef = cJSON_GetObjectItemCaseSensitive(ei, "coef");
                ex->coef = cJSON_IsNumber(ecoef) ? ecoef->valuedouble : 1.0;
                const cJSON *esh = cJSON_GetObjectItemCaseSensitive(ei, "shared_group_id");
                if (cJSON_IsString(esh)) safe_strcpy(ex->shared_group_id, sizeof(ex->shared_group_id), esh->valuestring);
                const cJSON *rts = cJSON_GetObjectItemCaseSensitive(ei, "room_types");
                if (cJSON_IsArray(rts)) {
                    int nrt = cJSON_GetArraySize(rts);
                    if (nrt > PLANC_MAX_ROOM_TYPES) {
                        char msg[192];
                        snprintf(msg, sizeof(msg), "Epreuve '%s' : %d room_types depassent PLANC_MAX_ROOM_TYPES (%d).",
                                 ex->id, nrt, PLANC_MAX_ROOM_TYPES);
                        FAIL_LOAD(PLANC_E_SCHEMA, "LIMIT_EXCEEDED", "", ex->id, "exams.room_types", msg);
                    }
                    for (int r = 0; r < nrt; r++) {
                        const cJSON *rv = cJSON_GetArrayItem(rts, r);
                        if (!cJSON_IsString(rv)) {
                            FAIL_LOAD(PLANC_E_SCHEMA, "INVALID_FIELD_TYPE", "", ex->id, "exams.room_types",
                                      "Chaque type de salle dans exams.room_types doit etre une chaine.");
                        }
                        safe_strcpy(ex->room_types[ex->n_room_types++], 32, rv->valuestring);
                    }
                }
                const cJSON *ap = cJSON_GetObjectItemCaseSensitive(ei, "allowed_periods");
                if (cJSON_IsArray(ap)) {
                    int nap = cJSON_GetArraySize(ap);
                    ex->allowed_periods = (int *)malloc((size_t)nap * sizeof(int));
                    for (int p = 0; p < nap; p++) {
                        const cJSON *ap_item = cJSON_GetArrayItem(ap, p);
                        if (!cJSON_IsString(ap_item)) {
                            FAIL_LOAD(PLANC_E_SCHEMA, "INVALID_FIELD_TYPE", "", ex->id, "exams.allowed_periods",
                                      "Chaque identifiant dans allowed_periods doit etre une chaine.");
                        }
                        int pidx = find_period_by_id(inst, ap_item->valuestring);
                        if (pidx < 0) {
                            char msg[192];
                            snprintf(msg, sizeof(msg), "Epreuve '%s' reference une periode inconnue '%s' dans allowed_periods.", ex->id, ap_item->valuestring);
                            FAIL_LOAD(PLANC_E_REF, "UNKNOWN_REFERENCE", "EH-03", ap_item->valuestring, ex->id, msg);
                        }
                        ex->allowed_periods[ex->n_allowed_periods++] = pidx;
                    }
                }
            }
        }

        /* Enrollments */
        const cJSON *enrs = cJSON_GetObjectItemCaseSensitive(root, "enrollments");
        int nenr = cJSON_IsArray(enrs) ? cJSON_GetArraySize(enrs) : 0;
        inst->enrollments = (enrollment_t *)calloc((size_t)(nenr + 1), sizeof(enrollment_t));
        /* Temporary tracking per (exam, passage) and (exam, adj) sized to exact passage sum + slack */
        int total_passages = 0;
        for (int e = 0; e < inst->n_exams; e++) total_passages += inst->exams[e].passages;
        int max_evs = total_passages + inst->n_exams * 2 + 16;
        inst->events = (exam_event_t *)calloc((size_t)max_evs, sizeof(exam_event_t));

        /* Pre-create events per exam: passages 1..passages + optional adjustment event */
        int (*ev_map)[32] = calloc((size_t)(inst->n_exams + 1), sizeof(*ev_map)); /* [exam][0=adj, 1..passages] */
        for (int e = 0; e < inst->n_exams; e++) {
            for (int p = 0; p < 32; p++) ev_map[e][p] = -1;
            for (int p = 1; p <= inst->exams[e].passages && p < 32; p++) {
                if (inst->n_events >= max_evs) {
                    int ncap = max_evs * 2;
                    exam_event_t *nev_arr = (exam_event_t *)realloc(inst->events, (size_t)ncap * sizeof(exam_event_t));
                    if (!nev_arr) { free(ev_map); FAIL_LOAD(PLANC_E_NOMEM, "NOMEM", "", inst->exams[e].id, "", "Memoire insuffisante."); }
                    memset(nev_arr + max_evs, 0, (size_t)(ncap - max_evs) * sizeof(exam_event_t));
                    inst->events = nev_arr;
                    max_evs = ncap;
                }
                int evi = inst->n_events++;
                exam_event_t *ev = &inst->events[evi];
                snprintf(ev->id, sizeof(ev->id), "%s#%d", inst->exams[e].id, p);
                ev->exam_idx = e;
                ev->passage = p;
                ev->is_adjustment = false;
                ev->linked_main_event = -1;
                ev->duration_min = inst->exams[e].duration_min;
                ev->students = (int *)malloc((size_t)(inst->n_students + 1) * sizeof(int));
                if (inst->exams[e].responsible_teacher_idx >= 0 && inst->exams[e].passages > 1) {
                    ev->jury_teachers = (int *)malloc(sizeof(int));
                    ev->jury_teachers[0] = inst->exams[e].responsible_teacher_idx;
                    ev->n_jury = 1;
                }
                ev_map[e][p] = evi;
            }
        }

        /* Track temporary adjustment events keyed by (exam, passage, duration_min) */
        typedef struct { int exam_idx; int passage; int dur; int ev_idx; } adj_key_t;
        int max_adj = inst->n_exams * 32 + 64;
        adj_key_t *adj_keys = (adj_key_t *)calloc((size_t)max_adj, sizeof(adj_key_t));
        int n_adj_keys = 0;
        int *stu_ex_cnt = (int *)calloc((size_t)(inst->n_students + 1) * (size_t)(inst->n_exams + 1), sizeof(int));
        for (int i = 0; i < nenr; i++) {
            const cJSON *ei = cJSON_GetArrayItem(enrs, i);
            if (!cJSON_IsObject(ei)) {
                free(stu_ex_cnt); free(ev_map); free(adj_keys);
                FAIL_LOAD(PLANC_E_SCHEMA, "INVALID_FIELD_TYPE", "EH-01", "enrollments", "", "Chaque inscription doit etre un objet JSON.");
            }
            const cJSON *se = cJSON_GetObjectItemCaseSensitive(ei, "sits_exam");
            if (cJSON_IsBool(se) && !cJSON_IsTrue(se)) continue;
            const cJSON *st_id = cJSON_GetObjectItemCaseSensitive(ei, "student");
            const cJSON *it_id = cJSON_GetObjectItemCaseSensitive(ei, "item");
            const cJSON *ps_val = cJSON_GetObjectItemCaseSensitive(ei, "passage");
            const char *st_s = cJSON_IsString(st_id) ? st_id->valuestring : "";
            const char *it_s = cJSON_IsString(it_id) ? it_id->valuestring : "";
            int sidx = cJSON_IsString(st_id) ? find_student_by_id(inst, st_s) : -1;
            int eidx = cJSON_IsString(it_id) ? find_exam_by_id(inst, it_s) : -1;
            if (sidx < 0 || eidx < 0) {
                char msg[256];
                snprintf(msg, sizeof(msg), "Reference d'inscription inconnue : student='%s', item='%s'.", st_s, it_s);
                planc_report_add(rep, "error", "UNKNOWN_REFERENCE", "EH-01", 0, st_s, it_s, msg);
                rep->valid = false;
                free(stu_ex_cnt); free(ev_map); free(adj_keys);
                cJSON_Delete(root); planc_free_instance(inst);
                if (err) *err = rep; else planc_free_report(rep);
                return PLANC_E_REF;
            }

            int p = cJSON_IsNumber(ps_val) ? ps_val->valueint : 1;
            if (p < 1 || p > inst->exams[eidx].passages || p >= 32) {
                planc_report_add(rep, "error", "STUDENT_PASSAGE_AMBIGUOUS", "EH-01", 0,
                                 inst->students[sidx].id, inst->exams[eidx].id,
                                 "Passage invalide pour l'inscription de l'etudiant.");
                rep->valid = false;
                free(stu_ex_cnt); free(ev_map); free(adj_keys);
                cJSON_Delete(root); planc_free_instance(inst);
                if (err) *err = rep; else planc_free_report(rep);
                return PLANC_E_SCHEMA;
            }
            stu_ex_cnt[sidx * inst->n_exams + eidx]++;
            if (stu_ex_cnt[sidx * inst->n_exams + eidx] > 1) {
                planc_report_add(rep, "error", "STUDENT_PASSAGE_AMBIGUOUS", "EH-01", 0,
                                 inst->students[sidx].id, inst->exams[eidx].id,
                                 "Etudiant inscrit dans plusieurs passages d'une meme epreuve.");
                rep->valid = false;
                free(stu_ex_cnt); free(ev_map); free(adj_keys);
                cJSON_Delete(root); planc_free_instance(inst);
                if (err) *err = rep; else planc_free_report(rep);
                return PLANC_E_SCHEMA;
            }

            int target_ev = ev_map[eidx][p];
            if (inst->students[sidx].has_adjustment) {
                int adj_dur = (int)ceil(inst->exams[eidx].duration_min * inst->students[sidx].adjustment_factor);
                int found_adj = -1;
                for (int ak = 0; ak < n_adj_keys; ak++) {
                    if (adj_keys[ak].exam_idx == eidx && adj_keys[ak].passage == p && adj_keys[ak].dur == adj_dur) {
                        found_adj = adj_keys[ak].ev_idx;
                        break;
                    }
                }
                if (found_adj < 0) {
                    if (inst->n_events >= max_evs) {
                        max_evs *= 2;
                        inst->events = (exam_event_t *)realloc(inst->events, (size_t)max_evs * sizeof(exam_event_t));
                    }
                    int aevi = inst->n_events++;
                    exam_event_t *aev = &inst->events[aevi];
                    memset(aev, 0, sizeof(*aev));
                    snprintf(aev->id, sizeof(aev->id), "%s#%d_adj%d", inst->exams[eidx].id, p, adj_dur);
                    aev->exam_idx = eidx;
                    aev->passage = p;
                    aev->is_adjustment = true;
                    aev->linked_main_event = ev_map[eidx][p];
                    aev->duration_min = adj_dur;
                    aev->requires_pmr = inst->students[sidx].pmr;
                    aev->students = (int *)malloc((size_t)(inst->n_students + 1) * sizeof(int));
                    found_adj = aevi;
                    if (n_adj_keys < max_adj) adj_keys[n_adj_keys++] = (adj_key_t){ eidx, p, adj_dur, aevi };
                }
                if (inst->students[sidx].pmr) inst->events[found_adj].requires_pmr = true;
                target_ev = found_adj;
            }
            exam_event_t *tev = &inst->events[target_ev];
            tev->students[tev->n_students++] = sidx;
            enrollment_t *en = &inst->enrollments[inst->n_enrollments++];
            en->student_idx = sidx;
            en->exam_idx = eidx;
            en->event_idx = target_ev;
            en->sits_exam = true;
        }
        free(stu_ex_cnt);
        free(ev_map);
        free(adj_keys);

        /* Detach adjustment events whose main passage event has 0 students so DSATUR schedules them directly */
        for (int ev = 0; ev < inst->n_events; ev++) {
            int lm = inst->events[ev].linked_main_event;
            if (inst->events[ev].is_adjustment && lm >= 0 && inst->events[lm].n_students == 0) {
                inst->events[ev].linked_main_event = -1;
                inst->events[ev].is_adjustment = false;
            }
        }

        /* Check ENROLLMENT_COVERAGE_GAP against expected_enrollments (object or array) */
        const cJSON *exp_enr = cJSON_GetObjectItemCaseSensitive(root, "expected_enrollments");
        if (cJSON_IsObject(exp_enr)) {
            cJSON *it = NULL;
            cJSON_ArrayForEach(it, exp_enr) {
                int eidx = find_exam_by_id(inst, it->string);
                if (eidx >= 0 && cJSON_IsNumber(it)) {
                    int actual = 0;
                    for (int ev = 0; ev < inst->n_events; ev++)
                        if (inst->events[ev].exam_idx == eidx) actual += inst->events[ev].n_students;
                    if (actual != it->valueint) {
                        char msg[256];
                        snprintf(msg, sizeof(msg), "Ecart de couverture pour %s : %d inscrits trouves contre %d attendus.",
                                 inst->exams[eidx].id, actual, it->valueint);
                        planc_report_add(rep, "error", "ENROLLMENT_COVERAGE_GAP", "EH-01", 0, inst->exams[eidx].id, "", msg);
                        rep->valid = false;
                        cJSON_Delete(root); planc_free_instance(inst);
                        if (err) *err = rep; else planc_free_report(rep);
                        return PLANC_E_SCHEMA;
                    }
                }
            }
        } else if (cJSON_IsArray(exp_enr)) {
            const cJSON *it = NULL;
            cJSON_ArrayForEach(it, exp_enr) {
                const char *eid = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(it, "item"));
                const cJSON *cnt = cJSON_GetObjectItemCaseSensitive(it, "count");
                int eidx = eid ? find_exam_by_id(inst, eid) : -1;
                if (eidx >= 0 && cJSON_IsNumber(cnt)) {
                    int actual = 0;
                    for (int ev = 0; ev < inst->n_events; ev++)
                        if (inst->events[ev].exam_idx == eidx) actual += inst->events[ev].n_students;
                    if (actual != cnt->valueint) {
                        char msg[256];
                        snprintf(msg, sizeof(msg), "Ecart de couverture pour %s : %d inscrits trouves contre %d attendus.",
                                 inst->exams[eidx].id, actual, cnt->valueint);
                        planc_report_add(rep, "error", "ENROLLMENT_COVERAGE_GAP", "EH-01", 0, inst->exams[eidx].id, "", msg);
                        rep->valid = false;
                        cJSON_Delete(root); planc_free_instance(inst);
                        if (err) *err = rep; else planc_free_report(rep);
                        return PLANC_E_SCHEMA;
                    }
                }
            }
        }

        /* Remove empty events (e.g. exam with 0 students) or check EVENT_DOES_NOT_FIT_PERIOD */
        for (int ev = 0; ev < inst->n_events; ev++) {
            if (inst->events[ev].n_students == 0) continue;
            int ex = inst->events[ev].exam_idx;
            bool fits = false;
            if (inst->exams[ex].n_allowed_periods > 0) {
                for (int ap = 0; ap < inst->exams[ex].n_allowed_periods; ap++) {
                    int pidx = inst->exams[ex].allowed_periods[ap];
                    if (inst->periods[pidx].duration_min >= inst->events[ev].duration_min) { fits = true; break; }
                }
            } else {
                for (int p = 0; p < inst->n_periods; p++) {
                    if (inst->periods[p].duration_min >= inst->events[ev].duration_min) { fits = true; break; }
                }
            }
            if (!fits) {
                char msg[256];
                snprintf(msg, sizeof(msg), "L'evenement %s dure %d min, aucune periode autorisee ne le contient.",
                         inst->events[ev].id, inst->events[ev].duration_min);
                planc_report_add(rep, "error", "EVENT_DOES_NOT_FIT_PERIOD", "EH-03", 0, inst->events[ev].id, "", msg);
                rep->valid = false;
                cJSON_Delete(root); planc_free_instance(inst);
                if (err) *err = rep; else planc_free_report(rep);
                return PLANC_E_SCHEMA;
            }
        }

        /* Exam links */
        const cJSON *elks = cJSON_GetObjectItemCaseSensitive(root, "exam_links");
        if (cJSON_IsArray(elks)) {
            int nel = cJSON_GetArraySize(elks);
            inst->exam_links = (exam_link_t *)calloc((size_t)nel + 1, sizeof(exam_link_t));
            for (int i = 0; i < nel; i++) {
                const cJSON *li = cJSON_GetArrayItem(elks, i);
                const cJSON *kd = cJSON_GetObjectItemCaseSensitive(li, "kind");
                const cJSON *ea = cJSON_GetObjectItemCaseSensitive(li, "a");
                const cJSON *eb = cJSON_GetObjectItemCaseSensitive(li, "b");
                int ia = cJSON_IsString(ea) ? find_exam_by_id(inst, ea->valuestring) : -1;
                int ib = cJSON_IsString(eb) ? find_exam_by_id(inst, eb->valuestring) : -1;
                if (ia < 0 || ib < 0 || !cJSON_IsString(kd)) continue;
                exam_link_t *el = &inst->exam_links[inst->n_exam_links++];
                el->exam_a = ia; el->exam_b = ib;
                if (strcmp(kd->valuestring, "same_period") == 0) el->kind = 0;
                else if (strcmp(kd->valuestring, "never_same_period") == 0) el->kind = 1;
                else el->kind = 2;
            }
        }
    }

    cJSON_Delete(root);
    planc_free_report(rep);
    *out = inst;
    return PLANC_OK;
}

void planc_free_instance(planc_instance *inst) {
    if (!inst) return;
    for (int g = 0; g < inst->n_grids; g++) {
        free(inst->grids[g].slots);
        free(inst->grids[g].breaks);
    }
    free(inst->grids);
    free(inst->forbidden);
    free(inst->buildings);
    free(inst->travel_matrix);
    for (int r = 0; r < inst->n_rooms; r++) {
        free(inst->rooms[r].phys_rooms);
        for (int d = 0; d < PLANC_MAX_DAYS; d++) free(inst->rooms[r].avail_days[d]);
    }
    free(inst->rooms);
    for (int c = 0; c < inst->n_classes; c++) {
        for (int d = 0; d < PLANC_MAX_DAYS; d++) free(inst->classes[c].avail_days[d]);
        for (int s = 0; s < inst->classes[c].n_sections; s++) {
            for (int d = 0; d < PLANC_MAX_DAYS; d++) free(inst->classes[c].sections[s].avail_days[d]);
            for (int g = 0; g < inst->classes[c].sections[s].n_tp_groups; g++) {
                for (int d = 0; d < PLANC_MAX_DAYS; d++)
                    free(inst->classes[c].sections[s].tp_groups[g].avail_days[d]);
            }
            free(inst->classes[c].sections[s].tp_groups);
        }
        free(inst->classes[c].sections);
    }
    free(inst->classes);
    free(inst->leaves);
    for (int c = 0; c < inst->n_cohorts; c++) free(inst->cohorts[c].follows);
    free(inst->cohorts);
    for (int t = 0; t < inst->n_teachers; t++) {
        for (int d = 0; d < PLANC_MAX_DAYS; d++) {
            free(inst->teachers[t].avail_days[d]);
            free(inst->teachers[t].wishes_days[d]);
        }
    }
    free(inst->teachers);
    free(inst->subjects);
    for (int s = 0; s < inst->n_services; s++) free(inst->services[s].cand_teachers);
    free(inst->services);
    free(inst->locks);
    free(inst->links);
    for (int c = 0; c < inst->n_constraints; c++) {
        if (inst->constraints[c].params_json) cJSON_Delete(inst->constraints[c].params_json);
        if (inst->constraints[c].scope_json) cJSON_Delete(inst->constraints[c].scope_json);
    }
    free(inst->constraints);
    for (int i = 0; i < inst->n_tt_items; i++) {
        free(inst->tt_items[i].leaves);
        free(inst->tt_items[i].cohorts);
        free(inst->tt_items[i].dom);
    }
    free(inst->tt_items);
    free(inst->crit_ticks);
    free(inst->exam_dates);
    free(inst->periods);
    free(inst->students);
    for (int e = 0; e < inst->n_exams; e++) free(inst->exams[e].allowed_periods);
    free(inst->exams);
    for (int ev = 0; ev < inst->n_events; ev++) {
        free(inst->events[ev].students);
        free(inst->events[ev].jury_teachers);
    }
    free(inst->events);
    free(inst->enrollments);
    free(inst->exam_links);
    free(inst->edt_busy);
    free(inst->raw_json);
    free(inst);
}

/* ---------- Solution Serialization & Deserialization ---------- */
void planc_free_solution(planc_solution *sol) {
    if (!sol) return;
    free(sol->tt_assign);
    free(sol->ev_period);
    free(sol->seating);
    free(sol->invig);
    planc_free_report(sol->eval_report);
    planc_free_report(sol->verify_report);
    free(sol);
}

char *planc_solution_to_json(const planc_instance *inst, const planc_solution *sol) {
    if (!inst || !sol) return NULL;
    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "schema_version", "1.0");
    cJSON_AddStringToObject(root, "problem", sol->problem == PLANC_PB_EXAMS ? "exams" : "timetable");

    cJSON *eng = cJSON_CreateObject();
    cJSON_AddStringToObject(eng, "version", planc_version());
    cJSON_AddNumberToObject(eng, "seed", (double)sol->seed);
    cJSON_AddNumberToObject(eng, "elapsed_s", sol->elapsed_s);
    cJSON_AddNumberToObject(eng, "iterations", (double)sol->iterations);
    if (sol->max_iterations > 0) {
        cJSON_AddNumberToObject(eng, "max_iterations", (double)sol->max_iterations);
    }
    if (sol->time_limit_s > 0.0) {
        cJSON_AddNumberToObject(eng, "time_limit_s", sol->time_limit_s);
    }
    cJSON_AddNumberToObject(eng, "threads", sol->threads > 0 ? sol->threads : 1);
    cJSON_AddItemToObject(root, "engine", eng);

    cJSON *st = cJSON_CreateObject();
    cJSON_AddStringToObject(st, "outcome", sol->outcome[0] ? sol->outcome : "SOLVED_FEASIBLE");
    cJSON_AddBoolToObject(st, "valid", sol->valid);
    cJSON_AddBoolToObject(st, "optimal", sol->optimal);
    if (sol->stop_reason[0]) cJSON_AddStringToObject(st, "stop_reason", sol->stop_reason);
    if (sol->verify_report) {
        cJSON *vf = cJSON_CreateObject();
        cJSON_AddStringToObject(vf, "by", "planc verify");
        cJSON_AddBoolToObject(vf, "ok", sol->verify_report->valid && sol->verify_report->engine_agrees);
        cJSON_AddNumberToObject(vf, "locked_violations", (double)sol->verify_report->locked_violations);
        cJSON_AddItemToObject(st, "verified", vf);
    }
    cJSON_AddItemToObject(root, "status", st);

    cJSON *sc = cJSON_CreateObject();
    cJSON_AddNumberToObject(sc, "hard", (double)sol->hard_violations);
    cJSON_AddNumberToObject(sc, "soft", sol->soft_cost);
    if (sol->eval_report && sol->eval_report->n_breakdown > 0) {
        cJSON *bc = cJSON_CreateObject();
        for (int i = 0; i < sol->eval_report->n_breakdown; i++) {
            cJSON_AddNumberToObject(bc, sol->eval_report->c_breakdown[i].id,
                                    sol->eval_report->c_breakdown[i].engine_cost);
        }
        cJSON_AddItemToObject(sc, "by_constraint", bc);
    }
    cJSON_AddItemToObject(root, "score", sc);

    cJSON *unsched = cJSON_CreateArray();
    if (sol->problem == PLANC_PB_TIMETABLE) {
        cJSON *xarr = cJSON_CreateArray();
        for (int i = 0; i < sol->n_tt_assign; i++) {
            const tt_assign_t *a = &sol->tt_assign[i];
            const tt_item_t *it = &inst->tt_items[a->item_idx];
            const service_t *sv = &inst->services[it->service_idx];
            if (a->day < 0 || a->room_idx < 0) {
                cJSON *u = cJSON_CreateObject();
                cJSON_AddStringToObject(u, "service", sv->id);
                cJSON_AddNumberToObject(u, "occurrence", it->occurrence);
                cJSON_AddItemToArray(unsched, u);
                continue;
            }
            cJSON *xo = cJSON_CreateObject();
            cJSON_AddStringToObject(xo, "i", inst->rooms[a->room_idx].id);
            cJSON_AddStringToObject(xo, "j", inst->classes[sv->j_idx].j);
            cJSON_AddStringToObject(xo, "k", sv->k_idx >= 0 ? inst->classes[sv->j_idx].sections[sv->k_idx].k : "*");
            cJSON_AddStringToObject(xo, "l", (sv->k_idx >= 0 && sv->l_idx >= 0) ?
                                    inst->classes[sv->j_idx].sections[sv->k_idx].tp_groups[sv->l_idx].l : "*");
            cJSON_AddStringToObject(xo, "m", inst->subjects[sv->m_idx].m);
            cJSON *narr = cJSON_CreateArray();
            for (int t = 0; t < a->n_teachers; t++)
                cJSON_AddItemToArray(narr, cJSON_CreateString(inst->teachers[a->teachers[t]].id));
            cJSON_AddItemToObject(xo, "n", narr);
            cJSON *to = cJSON_CreateObject();
            cJSON_AddStringToObject(to, "day", inst->days[a->day]);
            char b0[16], b1[16];
            planc_format_hhmm(a->start_tick * inst->tick_minutes, b0, sizeof(b0));
            planc_format_hhmm(a->end_tick * inst->tick_minutes, b1, sizeof(b1));
            cJSON_AddStringToObject(to, "start", b0);
            cJSON_AddStringToObject(to, "end", b1);
            cJSON_AddItemToObject(xo, "t", to);
            cJSON_AddStringToObject(xo, "service", sv->id);
            cJSON_AddNumberToObject(xo, "q", it->occurrence);
            cJSON_AddStringToObject(xo, "kind", sv->kind);
            cJSON_AddItemToArray(xarr, xo);
        }
        cJSON_AddItemToObject(root, "x", xarr);
    } else {
        cJSON *evs = cJSON_CreateArray();
        for (int ev = 0; ev < inst->n_events; ev++) {
            if (inst->events[ev].n_students == 0) continue;
            int p = (sol->ev_period && ev < inst->n_events) ? sol->ev_period[ev] : -1;
            if (p < 0) {
                cJSON *u = cJSON_CreateObject();
                cJSON_AddStringToObject(u, "event", inst->events[ev].id);
                cJSON_AddStringToObject(u, "exam", inst->exams[inst->events[ev].exam_idx].id);
                cJSON_AddItemToArray(unsched, u);
                continue;
            }
            cJSON *eo = cJSON_CreateObject();
            cJSON_AddStringToObject(eo, "event", inst->events[ev].id);
            cJSON_AddStringToObject(eo, "exam", inst->exams[inst->events[ev].exam_idx].id);
            cJSON *po = cJSON_CreateObject();
            cJSON_AddStringToObject(po, "id", inst->periods[p].id);
            cJSON_AddStringToObject(po, "date", inst->periods[p].date);
            char b0[16], b1[16];
            planc_format_hhmm(inst->periods[p].start_tick * inst->tick_minutes, b0, sizeof(b0));
            planc_format_hhmm(inst->periods[p].start_tick * inst->tick_minutes + inst->events[ev].duration_min, b1, sizeof(b1));
            cJSON_AddStringToObject(po, "start", b0);
            cJSON_AddStringToObject(po, "end", b1);
            cJSON_AddItemToObject(eo, "period", po);

            cJSON *rarr = cJSON_CreateArray();
            for (int r = 0; r < inst->n_rooms; r++) {
                int cnt = 0;
                for (int s = 0; s < sol->n_seating; s++) {
                    if (sol->seating[s].event_idx == ev && sol->seating[s].room_idx == r) cnt++;
                }
                if (cnt == 0) continue;
                cJSON *ro = cJSON_CreateObject();
                cJSON_AddStringToObject(ro, "i", inst->rooms[r].id);
                cJSON_AddNumberToObject(ro, "count", cnt);
                cJSON *iarr = cJSON_CreateArray();
                for (int iv = 0; iv < sol->n_invig; iv++) {
                    if (sol->invig[iv].period_idx == p && sol->invig[iv].room_idx == r) {
                        cJSON_AddItemToArray(iarr, cJSON_CreateString(inst->teachers[sol->invig[iv].teacher_idx].id));
                    }
                }
                cJSON_AddItemToObject(ro, "invigilators", iarr);
                cJSON_AddItemToArray(rarr, ro);
            }
            cJSON_AddItemToObject(eo, "rooms", rarr);
            cJSON_AddItemToArray(evs, eo);
        }
        cJSON_AddItemToObject(root, "events", evs);

        cJSON *starr = cJSON_CreateArray();
        for (int s = 0; s < sol->n_seating; s++) {
            cJSON *so = cJSON_CreateObject();
            cJSON_AddStringToObject(so, "student", inst->students[sol->seating[s].student_idx].id);
            cJSON_AddStringToObject(so, "event", inst->events[sol->seating[s].event_idx].id);
            cJSON_AddStringToObject(so, "i", inst->rooms[sol->seating[s].room_idx].id);
            char sbuf[16];
            snprintf(sbuf, sizeof(sbuf), "%02d", sol->seating[s].seat_num);
            cJSON_AddStringToObject(so, "seat", sbuf);
            cJSON_AddItemToArray(starr, so);
        }
        cJSON_AddItemToObject(root, "seating", starr);
    }
    cJSON_AddItemToObject(root, "unscheduled", unsched);

    cJSON *viols = cJSON_CreateArray();
    const planc_report *vr = sol->eval_report;
    if (vr) {
        for (int i = 0; i < vr->n_msgs; i++) {
            const report_msg_t *m = &vr->msgs[i];
            cJSON *vo = cJSON_CreateObject();
            cJSON_AddStringToObject(vo, "constraint", m->constraint);
            cJSON_AddStringToObject(vo, "level", m->level);
            cJSON_AddNumberToObject(vo, "cost", m->cost);
            cJSON *ea = cJSON_CreateArray();
            if (m->entities[0]) cJSON_AddItemToArray(ea, cJSON_CreateString(m->entities));
            cJSON_AddItemToObject(vo, "entities", ea);
            cJSON_AddStringToObject(vo, "where", m->where);
            cJSON_AddStringToObject(vo, "message", m->message);
            cJSON_AddItemToArray(viols, vo);
        }
    }
    cJSON_AddItemToObject(root, "violations", viols);

    char *out = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return out;
}

planc_status planc_solution_load(const planc_instance *inst, const char *json, size_t len,
                                 planc_solution **out) {
    *out = NULL;
    if (!inst || !json || len == 0) return PLANC_E_PARSE;
    cJSON *root = cJSON_ParseWithLength(json, len);
    if (!root || !cJSON_IsObject(root)) { if (root) cJSON_Delete(root); return PLANC_E_PARSE; }

    planc_solution *sol = (planc_solution *)calloc(1, sizeof(planc_solution));
    if (!sol) { cJSON_Delete(root); return PLANC_E_NOMEM; }
    sol->problem = inst->problem;

    const cJSON *st = cJSON_GetObjectItemCaseSensitive(root, "status");
    if (cJSON_IsObject(st)) {
        const cJSON *oc = cJSON_GetObjectItemCaseSensitive(st, "outcome");
        const cJSON *vl = cJSON_GetObjectItemCaseSensitive(st, "valid");
        const cJSON *op = cJSON_GetObjectItemCaseSensitive(st, "optimal");
        if (cJSON_IsString(oc)) safe_strcpy(sol->outcome, sizeof(sol->outcome), oc->valuestring);
        if (cJSON_IsBool(vl)) sol->valid = cJSON_IsTrue(vl);
        if (cJSON_IsBool(op)) sol->optimal = cJSON_IsTrue(op);
    }
    const cJSON *sc = cJSON_GetObjectItemCaseSensitive(root, "score");
    if (cJSON_IsObject(sc)) {
        const cJSON *hd = cJSON_GetObjectItemCaseSensitive(sc, "hard");
        const cJSON *sf = cJSON_GetObjectItemCaseSensitive(sc, "soft");
        if (cJSON_IsNumber(hd)) sol->hard_violations = (long)hd->valuedouble;
        if (cJSON_IsNumber(sf)) sol->soft_cost = sf->valuedouble;
    }

    if (inst->problem == PLANC_PB_TIMETABLE) {
        sol->n_tt_assign = inst->n_tt_items;
        sol->tt_assign = (tt_assign_t *)calloc((size_t)inst->n_tt_items + 1, sizeof(tt_assign_t));
        for (int i = 0; i < inst->n_tt_items; i++) {
            sol->tt_assign[i].item_idx = i;
            sol->tt_assign[i].day = -1;
            sol->tt_assign[i].slot_idx = -1;
            sol->tt_assign[i].room_idx = -1;
        }
        const cJSON *xarr = cJSON_GetObjectItemCaseSensitive(root, "x");
        if (cJSON_IsArray(xarr)) {
            int nx = cJSON_GetArraySize(xarr);
            for (int k = 0; k < nx; k++) {
                const cJSON *xo = cJSON_GetArrayItem(xarr, k);
                const cJSON *sv_id = cJSON_GetObjectItemCaseSensitive(xo, "service");
                const cJSON *q_val = cJSON_GetObjectItemCaseSensitive(xo, "q");
                const cJSON *rm_id = cJSON_GetObjectItemCaseSensitive(xo, "i");
                const cJSON *to = cJSON_GetObjectItemCaseSensitive(xo, "t");
                if (!cJSON_IsString(sv_id) || !cJSON_IsObject(to)) continue;
                int sidx = planc_find_service(inst, sv_id->valuestring);
                int q = cJSON_IsNumber(q_val) ? q_val->valueint : 1;
                int item_idx = -1;
                for (int it = 0; it < inst->n_tt_items; it++) {
                    if (inst->tt_items[it].service_idx == sidx && inst->tt_items[it].occurrence == q) {
                        item_idx = it; break;
                    }
                }
                if (item_idx < 0) continue;
                tt_assign_t *a = &sol->tt_assign[item_idx];
                a->room_idx = cJSON_IsString(rm_id) ? planc_find_room(inst, rm_id->valuestring) : -1;
                const cJSON *dy = cJSON_GetObjectItemCaseSensitive(to, "day");
                const cJSON *ts = cJSON_GetObjectItemCaseSensitive(to, "start");
                a->day = cJSON_IsString(dy) ? find_day(inst, dy->valuestring) : -1;
                int m0 = cJSON_IsString(ts) ? planc_parse_hhmm(ts->valuestring) : -1;
                a->start_tick = (m0 >= 0) ? (m0 / inst->tick_minutes) : -1;
                a->end_tick = a->start_tick + inst->tt_items[item_idx].duration_ticks;
                int gidx = inst->tt_items[item_idx].grid_idx;
                if (gidx >= 0 && gidx < inst->n_grids) {
                    for (int sl = 0; sl < inst->grids[gidx].n_slots; sl++) {
                        if (inst->grids[gidx].slots[sl].start_tick == a->start_tick) {
                            a->slot_idx = sl; break;
                        }
                    }
                }
                const service_t *sv = &inst->services[sidx];
                a->n_teachers = sv->n_teachers;
                for (int t = 0; t < sv->n_teachers; t++) a->teachers[t] = sv->teachers[t];
            }
        }
    } else {
        sol->ev_period = (int *)malloc((size_t)inst->n_events * sizeof(int));
        for (int e = 0; e < inst->n_events; e++) sol->ev_period[e] = -1;
        const cJSON *evs = cJSON_GetObjectItemCaseSensitive(root, "events");
        int inv_cap = 64;
        sol->invig = (invig_entry_t *)calloc((size_t)inv_cap, sizeof(invig_entry_t));
        if (cJSON_IsArray(evs)) {
            int nev = cJSON_GetArraySize(evs);
            for (int i = 0; i < nev; i++) {
                const cJSON *eo = cJSON_GetArrayItem(evs, i);
                const cJSON *eid = cJSON_GetObjectItemCaseSensitive(eo, "event");
                const cJSON *po = cJSON_GetObjectItemCaseSensitive(eo, "period");
                if (!cJSON_IsString(eid) || !cJSON_IsObject(po)) continue;
                int ev_idx = -1;
                for (int e = 0; e < inst->n_events; e++) {
                    if (strcmp(inst->events[e].id, eid->valuestring) == 0) { ev_idx = e; break; }
                }
                if (ev_idx < 0) continue;
                const cJSON *pid = cJSON_GetObjectItemCaseSensitive(po, "id");
                int pidx = cJSON_IsString(pid) ? find_period_by_id(inst, pid->valuestring) : -1;
                if (pidx < 0) {
                    const cJSON *pdt = cJSON_GetObjectItemCaseSensitive(po, "date");
                    const cJSON *pst = cJSON_GetObjectItemCaseSensitive(po, "start");
                    int m0 = cJSON_IsString(pst) ? planc_parse_hhmm(pst->valuestring) : -1;
                    if (cJSON_IsString(pdt) && m0 >= 0) {
                        for (int p = 0; p < inst->n_periods; p++) {
                            if (strcmp(inst->periods[p].date, pdt->valuestring) == 0 &&
                                inst->periods[p].start_tick == m0 / inst->tick_minutes) { pidx = p; break; }
                        }
                    }
                }
                sol->ev_period[ev_idx] = pidx;
                const cJSON *rms = cJSON_GetObjectItemCaseSensitive(eo, "rooms");
                if (cJSON_IsArray(rms) && pidx >= 0) {
                    int nrm = cJSON_GetArraySize(rms);
                    for (int r = 0; r < nrm; r++) {
                        const cJSON *ro = cJSON_GetArrayItem(rms, r);
                        const cJSON *ri = cJSON_GetObjectItemCaseSensitive(ro, "i");
                        int ridx = cJSON_IsString(ri) ? planc_find_room(inst, ri->valuestring) : -1;
                        const cJSON *inv = cJSON_GetObjectItemCaseSensitive(ro, "invigilators");
                        if (ridx >= 0 && cJSON_IsArray(inv)) {
                            int ni = cJSON_GetArraySize(inv);
                            for (int k = 0; k < ni; k++) {
                                const cJSON *inv_item = cJSON_GetArrayItem(inv, k);
                                if (!cJSON_IsString(inv_item)) continue;
                                int tidx = planc_find_teacher(inst, inv_item->valuestring);
                                if (tidx >= 0) {
                                    /* Avoid duplicate (period, room, teacher) if shared room */
                                    bool dup = false;
                                    for (int z = 0; z < sol->n_invig; z++) {
                                        if (sol->invig[z].period_idx == pidx && sol->invig[z].room_idx == ridx &&
                                            sol->invig[z].teacher_idx == tidx) { dup = true; break; }
                                    }
                                    if (!dup) {
                                        if (sol->n_invig >= inv_cap) {
                                            inv_cap *= 2;
                                            sol->invig = (invig_entry_t *)realloc(sol->invig, (size_t)inv_cap * sizeof(invig_entry_t));
                                        }
                                        sol->invig[sol->n_invig++] = (invig_entry_t){ pidx, ridx, tidx };
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        const cJSON *starr = cJSON_GetObjectItemCaseSensitive(root, "seating");
        if (cJSON_IsArray(starr)) {
            int nst = cJSON_GetArraySize(starr);
            sol->seating = (seating_entry_t *)calloc((size_t)nst + 1, sizeof(seating_entry_t));
            for (int s = 0; s < nst; s++) {
                const cJSON *so = cJSON_GetArrayItem(starr, s);
                const cJSON *st_id = cJSON_GetObjectItemCaseSensitive(so, "student");
                const cJSON *ev_id = cJSON_GetObjectItemCaseSensitive(so, "event");
                const cJSON *rm_id = cJSON_GetObjectItemCaseSensitive(so, "i");
                const cJSON *seat_id = cJSON_GetObjectItemCaseSensitive(so, "seat");
                int sidx = cJSON_IsString(st_id) ? find_student_by_id(inst, st_id->valuestring) : -1;
                int ridx = cJSON_IsString(rm_id) ? planc_find_room(inst, rm_id->valuestring) : -1;
                int ev_idx = -1;
                if (cJSON_IsString(ev_id)) {
                    for (int e = 0; e < inst->n_events; e++)
                        if (strcmp(inst->events[e].id, ev_id->valuestring) == 0) { ev_idx = e; break; }
                }
                if (sidx >= 0 && ev_idx >= 0 && ridx >= 0) {
                    int sn = cJSON_IsString(seat_id) ? atoi(seat_id->valuestring) : (cJSON_IsNumber(seat_id) ? seat_id->valueint : s + 1);
                    sol->seating[sol->n_seating++] = (seating_entry_t){ sidx, ev_idx, ridx, sn };
                }
            }
        }
    }

    cJSON_Delete(root);
    *out = sol;
    return PLANC_OK;
}
