#include "planc.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>

static int tests_run = 0;
static int tests_failed = 0;

#define CHECK(cond, name) do { \
    tests_run++; \
    if (!(cond)) { \
        fprintf(stderr, "[FAIL] %s (line %d)\n", (name), __LINE__); \
        tests_failed++; \
    } else { \
        printf("[PASS] %s\n", (name)); \
    } \
} while (0)

static void test_timetable_dual_grids_and_ajac(void) {
    const char *json =
        "{"
        "\"schema_version\":\"1.0\",\"problem\":\"timetable\","
        "\"time\":{\"tick_minutes\":5,\"days\":[\"MON\",\"TUE\"],"
        "\"grids\":["
        "{\"id\":\"G_API\",\"slots\":[[\"08:30\",\"10:00\"],[\"10:15\",\"11:45\"]]},"
        "{\"id\":\"G_CI\",\"slots\":[[\"08:30\",\"10:15\"],[\"10:30\",\"12:15\"]]}"
        "]},"
        "\"buildings\":[{\"id\":\"A\"}],"
        "\"rooms\":[{\"id\":\"A01\",\"building\":\"A\",\"types\":[\"lecture\"],\"capacity\":150}],"
        "\"classes\":["
        "{\"j\":\"API_S1\",\"size\":120,\"grid\":\"G_API\",\"sections\":[{\"k\":\"1\",\"size\":120}]},"
        "{\"j\":\"TDI_S3\",\"size\":40,\"grid\":\"G_CI\",\"sections\":[{\"k\":\"1\",\"size\":40}]}"
        "],"
        "\"cohorts\":[{\"id\":\"AJAC1\",\"size\":2,\"follows\":[{\"j\":\"API_S1\",\"k\":\"1\",\"l\":\"*\",\"m\":\"M1\"},{\"j\":\"TDI_S3\",\"k\":\"*\",\"l\":\"*\",\"m\":\"M2\"}]}],"
        "\"teachers\":[{\"id\":\"P1\",\"name\":\"Prof 1\"},{\"id\":\"P2\",\"name\":\"Prof 2\"}],"
        "\"subjects\":[{\"m\":\"M1\",\"name\":\"Maths\"},{\"m\":\"M2\",\"name\":\"Info\"}],"
        "\"services\":["
        "{\"id\":\"S1\",\"j\":\"API_S1\",\"k\":\"1\",\"l\":\"*\",\"m\":\"M1\",\"n\":[\"P1\"],\"H\":1,\"duration_min\":90,\"room_types\":[\"lecture\"]},"
        "{\"id\":\"S2\",\"j\":\"TDI_S3\",\"k\":\"*\",\"l\":\"*\",\"m\":\"M2\",\"n\":[\"P2\"],\"H\":1,\"duration_min\":105,\"room_types\":[\"lecture\"]}"
        "],"
        "\"params\":{\"time_limit_s\":2.0,\"seed\":42}"
        "}";

    planc_instance *inst = NULL;
    planc_report *rep = NULL;
    planc_status st = planc_instance_load(json, strlen(json), &inst, &rep);
    CHECK(st == PLANC_OK && inst != NULL, "T-01 Load dual-grid + AJAC timetable");

    planc_params prm = { PLANC_PB_TIMETABLE, 2.0, 42, 1, 0, 0, 0, -1.0 };
    planc_solution *sol = NULL;
    st = planc_solve(inst, &prm, NULL, NULL, NULL, &sol);
    CHECK(st == PLANC_OK && sol != NULL, "T-01 Solve dual-grid + AJAC timetable");

    planc_report *vrep = NULL;
    planc_status vst = planc_verify(inst, sol, &vrep);
    CHECK(vst == PLANC_OK && vrep != NULL, "T-02 Independent verifier passes dual-grid timetable");

    planc_free_report(vrep);
    planc_free_solution(sol);
    planc_free_instance(inst);
}

static void test_eh02_locked_and_ajac_exams(void) {
    /* Attempt to disable EH-02 -> MUST be rejected */
    const char *bad_json =
        "{"
        "\"schema_version\":\"1.0\",\"problem\":\"exams\","
        "\"constraints\":[{\"type\":\"EH-02\",\"mode\":\"soft\",\"weight\":10}],"
        "\"periods\":[{\"id\":\"P1\",\"date\":\"2027-01-18\",\"start\":\"08:30\",\"end\":\"10:30\"}],"
        "\"rooms\":[{\"id\":\"A14\",\"capacity\":60,\"exam_capacity\":30,\"types\":[\"exam\"]}],"
        "\"students\":[{\"id\":\"E1\"}],\"exams\":[],\"enrollments\":[]"
        "}";
    planc_instance *inst = NULL;
    planc_report *err = NULL;
    planc_status st = planc_instance_load(bad_json, strlen(bad_json), &inst, &err);
    CHECK(st == PLANC_E_SCHEMA && inst == NULL, "T-14(viii) Reject modifying locked EH-02");
    planc_free_report(err);

    /* AJAC single-student clique of 2 exams with only 1 period -> PROVEN_INFEASIBLE */
    const char *inf_json =
        "{"
        "\"schema_version\":\"1.0\",\"problem\":\"exams\","
        "\"periods\":[{\"id\":\"P1\",\"date\":\"2027-01-18\",\"start\":\"08:30\",\"end\":\"10:30\"}],"
        "\"rooms\":[{\"id\":\"A14\",\"capacity\":60,\"exam_capacity\":30,\"types\":[\"exam\"]}],"
        "\"students\":[{\"id\":\"ETU_AJAC\"}],"
        "\"exams\":[{\"id\":\"EX1\",\"m\":\"M1\",\"duration_min\":90},{\"id\":\"EX2\",\"m\":\"M2\",\"duration_min\":90}],"
        "\"enrollments\":[{\"student\":\"ETU_AJAC\",\"item\":\"EX1\",\"sits_exam\":true},{\"student\":\"ETU_AJAC\",\"item\":\"EX2\",\"sits_exam\":true}]"
        "}";
    st = planc_instance_load(inf_json, strlen(inf_json), &inst, &err);
    CHECK(st == PLANC_OK, "T-14(vii) Load 1-student AJAC clique instance");
    planc_report *vrep = NULL;
    st = planc_validate(inst, &vrep);
    CHECK(st == PLANC_E_PROVEN_INFEASIBLE, "T-14(vii) Prove infeasibility for AJAC student clique > periods");
    planc_free_report(vrep);

    /* In relaxed mode, EH-02 is STILL locked: second exam must remain unscheduled, NOT overlap! */
    planc_params prm = { PLANC_PB_EXAMS, 1.0, 42, 1, 1, 0, 0, -1.0 };
    planc_solution *sol = NULL;
    st = planc_solve(inst, &prm, NULL, NULL, NULL, &sol);
    CHECK(sol != NULL, "T-14(x) Relaxed exam solve returns diagnostic solution");
    char *sj = planc_solution_to_json(inst, sol);
    cJSON *root = cJSON_Parse(sj);
    cJSON *unsched = cJSON_GetObjectItemCaseSensitive(root, "unscheduled");
    CHECK(cJSON_IsArray(unsched) && cJSON_GetArraySize(unsched) == 1, "T-14(x) Conflicting AJAC exam left unscheduled (EH-02 never violated)");
    cJSON_Delete(root);
    planc_free_string(sj);
    planc_free_solution(sol);
    planc_free_instance(inst);

    /* With 2 periods -> SOLVED_FEASIBLE and verified */
    const char *ok_json =
        "{"
        "\"schema_version\":\"1.0\",\"problem\":\"exams\","
        "\"periods\":["
        "{\"id\":\"P1\",\"date\":\"2027-01-18\",\"start\":\"08:30\",\"end\":\"10:30\"},"
        "{\"id\":\"P2\",\"date\":\"2027-01-18\",\"start\":\"11:00\",\"end\":\"13:00\"}"
        "],"
        "\"rooms\":[{\"id\":\"A14\",\"capacity\":60,\"exam_capacity\":30,\"types\":[\"exam\"]}],"
        "\"students\":[{\"id\":\"ETU_AJAC\"}],"
        "\"exams\":[{\"id\":\"EX1\",\"m\":\"M1\",\"duration_min\":90},{\"id\":\"EX2\",\"m\":\"M2\",\"duration_min\":90}],"
        "\"enrollments\":[{\"student\":\"ETU_AJAC\",\"item\":\"EX1\",\"sits_exam\":true},{\"student\":\"ETU_AJAC\",\"item\":\"EX2\",\"sits_exam\":true}]"
        "}";
    st = planc_instance_load(ok_json, strlen(ok_json), &inst, &err);
    CHECK(st == PLANC_OK, "T-14(vii-b) Load solvable AJAC exam instance");
    prm.relaxed = 0;
    sol = NULL;
    st = planc_solve(inst, &prm, NULL, NULL, NULL, &sol);
    CHECK(st == PLANC_OK && sol != NULL, "T-14(vii-b) Solve AJAC exam instance");
    vrep = NULL;
    planc_status vst = planc_verify(inst, sol, &vrep);
    CHECK(vst == PLANC_OK, "T-14(vii-b) Independent verifier confirms 0 EH-02 violations");
    planc_free_report(vrep);
    planc_free_solution(sol);
    planc_free_instance(inst);
}

static void test_exam_validation_rejects(void) {
    /* Overlapping periods */
    const char *ov_json =
        "{\"schema_version\":\"1.0\",\"problem\":\"exams\","
        "\"periods\":[{\"id\":\"P1\",\"date\":\"2027-01-18\",\"start\":\"08:30\",\"end\":\"10:30\"},"
        "{\"id\":\"P2\",\"date\":\"2027-01-18\",\"start\":\"10:00\",\"end\":\"12:00\"}]}";
    planc_instance *inst = NULL; planc_report *err = NULL;
    planc_status st = planc_instance_load(ov_json, strlen(ov_json), &inst, &err);
    CHECK(st == PLANC_E_SCHEMA, "T-15 Reject overlapping exam periods");
    planc_free_report(err);

    /* Event too long with 1/3 adjustment */
    const char *long_json =
        "{\"schema_version\":\"1.0\",\"problem\":\"exams\","
        "\"periods\":[{\"id\":\"P1\",\"date\":\"2027-01-18\",\"start\":\"08:30\",\"end\":\"10:30\"}],"
        "\"rooms\":[{\"id\":\"A14\",\"capacity\":60,\"exam_capacity\":30}],"
        "\"students\":[{\"id\":\"E1\",\"adjustment_factor\":1.333333}],"
        "\"exams\":[{\"id\":\"EX1\",\"m\":\"M1\",\"duration_min\":120}],"
        "\"enrollments\":[{\"student\":\"E1\",\"item\":\"EX1\",\"sits_exam\":true}]}";
    st = planc_instance_load(long_json, strlen(long_json), &inst, &err);
    CHECK(st == PLANC_E_SCHEMA, "T-15 Reject event exceeding period after tiers-temps adjustment");
    planc_free_report(err);
}

static void test_step_a_crash_and_validation_repro(void) {
    planc_instance *inst = NULL;
    planc_report *err = NULL;

    /* A1: Negative service H must return PLANC_E_SCHEMA cleanly (no heap corruption / abort) */
    const char *neg_h_json =
        "{\"schema_version\":\"1.0\",\"problem\":\"timetable\","
        "\"classes\":[{\"j\":\"C1\",\"size\":20}],"
        "\"subjects\":[{\"m\":\"M1\",\"name\":\"Math\"}],"
        "\"services\":[{\"id\":\"S1\",\"j\":\"C1\",\"m\":\"M1\",\"H\":-5,\"duration_min\":60}]}";
    planc_status st = planc_instance_load(neg_h_json, strlen(neg_h_json), &inst, &err);
    CHECK(st == PLANC_E_SCHEMA && inst == NULL, "A1 Reject negative service H (-5) cleanly");
    if (inst) planc_free_instance(inst);
    if (err) { planc_free_report(err); err = NULL; }

    /* A2: 94 exams x 31 passages (2914 events > old 94*16+16=1520 cap) must not heap-overflow */
    {
        cJSON *root = cJSON_CreateObject();
        cJSON_AddStringToObject(root, "schema_version", "1.0");
        cJSON_AddStringToObject(root, "problem", "exams");
        cJSON *pds = cJSON_AddArrayToObject(root, "periods");
        cJSON *p0 = cJSON_CreateObject();
        cJSON_AddStringToObject(p0, "id", "P1");
        cJSON_AddStringToObject(p0, "date", "2027-01-18");
        cJSON_AddStringToObject(p0, "start", "08:30");
        cJSON_AddStringToObject(p0, "end", "10:30");
        cJSON_AddItemToArray(pds, p0);
        cJSON *exs = cJSON_AddArrayToObject(root, "exams");
        for (int e = 0; e < 94; e++) {
            char eid[32];
            snprintf(eid, sizeof(eid), "EX_%03d", e);
            cJSON *eo = cJSON_CreateObject();
            cJSON_AddStringToObject(eo, "id", eid);
            cJSON_AddNumberToObject(eo, "passages", 31);
            cJSON_AddNumberToObject(eo, "duration_min", 60);
            cJSON_AddItemToArray(exs, eo);
        }
        char *jstr = cJSON_PrintUnformatted(root);
        cJSON_Delete(root);
        st = planc_instance_load(jstr, strlen(jstr), &inst, &err);
        free(jstr);
        CHECK(st == PLANC_OK && inst != NULL, "A2 Load 94 exams x 31 passages without heap overflow");
        if (inst) planc_free_instance(inst);
        if (err) { planc_free_report(err); err = NULL; }
    }

    /* A3: links without service field must return error (no SEGV) */
    const char *bad_links =
        "{\"schema_version\":\"1.0\",\"problem\":\"timetable\","
        "\"links\":[{\"kind\":\"simultaneous\",\"a\":{},\"b\":{\"occurrence\":1}}]}";
    st = planc_instance_load(bad_links, strlen(bad_links), &inst, &err);
    CHECK(st == PLANC_E_SCHEMA && inst == NULL, "A3 Reject links missing service field without SEGV");
    if (inst) planc_free_instance(inst);
    if (err) { planc_free_report(err); err = NULL; }

    /* A4: Non-string types in breaks_not_crossable / travel_minutes / room_combinations must error explicitly */
    const char *bad_brk =
        "{\"schema_version\":\"1.0\",\"problem\":\"timetable\","
        "\"time\":{\"grids\":[{\"id\":\"G1\",\"slots\":[[\"08:30\",\"10:00\"]],\"breaks_not_crossable\":[[123,\"13:00\"]]}]}}";
    st = planc_instance_load(bad_brk, strlen(bad_brk), &inst, &err);
    CHECK(st == PLANC_E_SCHEMA && inst == NULL, "A4 Reject non-string breaks_not_crossable");
    if (inst) planc_free_instance(inst);
    if (err) { planc_free_report(err); err = NULL; }

    const char *bad_trv =
        "{\"schema_version\":\"1.0\",\"problem\":\"timetable\","
        "\"buildings\":[{\"id\":\"A\"},{\"id\":\"B\"}],"
        "\"travel_minutes\":[[123,\"B\",5]]}";
    st = planc_instance_load(bad_trv, strlen(bad_trv), &inst, &err);
    CHECK(st == PLANC_E_SCHEMA && inst == NULL, "A4 Reject non-string travel_minutes building id");
    if (inst) planc_free_instance(inst);
    if (err) { planc_free_report(err); err = NULL; }

    const char *bad_cmb =
        "{\"schema_version\":\"1.0\",\"problem\":\"timetable\","
        "\"rooms\":[{\"id\":\"A1\",\"capacity\":30}],"
        "\"room_combinations\":[{\"id\":\"C1\",\"rooms\":[99]}]}";
    st = planc_instance_load(bad_cmb, strlen(bad_cmb), &inst, &err);
    CHECK(st == PLANC_E_SCHEMA && inst == NULL, "A4 Reject non-string room_combinations room id");
    if (inst) planc_free_instance(inst);
    if (err) { planc_free_report(err); err = NULL; }

    /* A5: Fixed limits (5 teachers, 15 days, 33 equipment) -> explicit error naming limit; >64 exam dates -> supported */
    const char *too_many_teach =
        "{\"schema_version\":\"1.0\",\"problem\":\"timetable\","
        "\"teachers\":[{\"id\":\"T1\"},{\"id\":\"T2\"},{\"id\":\"T3\"},{\"id\":\"T4\"},{\"id\":\"T5\"}],"
        "\"classes\":[{\"j\":\"C1\",\"size\":20}],"
        "\"subjects\":[{\"m\":\"M1\"}],"
        "\"services\":[{\"id\":\"S1\",\"j\":\"C1\",\"m\":\"M1\",\"n\":[\"T1\",\"T2\",\"T3\",\"T4\",\"T5\"],\"H\":1,\"duration_min\":60}]}";
    st = planc_instance_load(too_many_teach, strlen(too_many_teach), &inst, &err);
    CHECK(st == PLANC_E_SCHEMA && inst == NULL, "A5 Reject 5th teacher in service explicitly");
    if (inst) planc_free_instance(inst);
    if (err) { planc_free_report(err); err = NULL; }

    const char *too_many_days =
        "{\"schema_version\":\"1.0\",\"problem\":\"timetable\","
        "\"time\":{\"days\":[\"D1\",\"D2\",\"D3\",\"D4\",\"D5\",\"D6\",\"D7\",\"D8\",\"D9\",\"D10\",\"D11\",\"D12\",\"D13\",\"D14\",\"D15\"]}}";
    st = planc_instance_load(too_many_days, strlen(too_many_days), &inst, &err);
    CHECK(st == PLANC_E_SCHEMA && inst == NULL, "A5 Reject >14 days explicitly");
    if (inst) planc_free_instance(inst);
    if (err) { planc_free_report(err); err = NULL; }

    /* A5b: 70 distinct exam dates must load cleanly without cap-64 loss */
    {
        cJSON *root = cJSON_CreateObject();
        cJSON_AddStringToObject(root, "schema_version", "1.0");
        cJSON_AddStringToObject(root, "problem", "exams");
        cJSON *pds = cJSON_AddArrayToObject(root, "periods");
        for (int d = 0; d < 70; d++) {
            char pid[16], dt[16];
            snprintf(pid, sizeof(pid), "P%03d", d);
            snprintf(dt, sizeof(dt), "2027-%02d-%02d", 1 + (d / 28), 1 + (d % 28));
            cJSON *po = cJSON_CreateObject();
            cJSON_AddStringToObject(po, "id", pid);
            cJSON_AddStringToObject(po, "date", dt);
            cJSON_AddStringToObject(po, "start", "08:30");
            cJSON_AddStringToObject(po, "end", "10:30");
            cJSON_AddItemToArray(pds, po);
        }
        char *jstr = cJSON_PrintUnformatted(root);
        cJSON_Delete(root);
        st = planc_instance_load(jstr, strlen(jstr), &inst, &err);
        free(jstr);
        CHECK(st == PLANC_OK && inst != NULL, "A5b Load 70 exam dates cleanly without silent cap-64 drop");
        if (inst) planc_free_instance(inst);
        if (err) { planc_free_report(err); err = NULL; }
    }

    /* A6: 33 equipment types (> PLANC_MAX_EQUIP=32) must error explicitly */
    {
        cJSON *root = cJSON_CreateObject();
        cJSON_AddStringToObject(root, "schema_version", "1.0");
        cJSON_AddStringToObject(root, "problem", "timetable");
        cJSON *eqs = cJSON_AddArrayToObject(root, "equipment");
        for (int i = 0; i < 33; i++) {
            char eid[16];
            snprintf(eid, sizeof(eid), "EQ_%02d", i);
            cJSON *eo = cJSON_CreateObject();
            cJSON_AddStringToObject(eo, "id", eid);
            cJSON_AddItemToArray(eqs, eo);
        }
        char *jstr = cJSON_PrintUnformatted(root);
        cJSON_Delete(root);
        st = planc_instance_load(jstr, strlen(jstr), &inst, &err);
        free(jstr);
        CHECK(st == PLANC_E_SCHEMA && inst == NULL, "A6 Reject >32 equipment items explicitly");
        if (inst) planc_free_instance(inst);
        if (err) { planc_free_report(err); err = NULL; }
    }

    /* A7: seed=0 must remain seed 0 (not silently rewritten to 42) */
    {
        const char *min_json =
            "{\"schema_version\":\"1.0\",\"problem\":\"timetable\","
            "\"time\":{\"tick_minutes\":5,\"days\":[\"MON\"],\"grids\":[{\"id\":\"G1\",\"slots\":[[\"08:30\",\"10:00\"]]}]},"
            "\"buildings\":[{\"id\":\"A\"}],\"rooms\":[{\"id\":\"R1\",\"building\":\"A\",\"types\":[\"lecture\"],\"capacity\":40}],"
            "\"classes\":[{\"j\":\"C1\",\"size\":20,\"grid\":\"G1\"}],\"teachers\":[{\"id\":\"P1\",\"name\":\"P1\"}],"
            "\"subjects\":[{\"m\":\"M1\",\"name\":\"Math\"}],"
            "\"services\":[{\"id\":\"S1\",\"j\":\"C1\",\"m\":\"M1\",\"n\":[\"P1\"],\"H\":1,\"duration_min\":90,\"room_types\":[\"lecture\"]}]}";
        planc_instance *i0 = NULL; planc_report *e0 = NULL;
        st = planc_instance_load(min_json, strlen(min_json), &i0, &e0);
        if (e0) planc_free_report(e0);
        planc_params p0 = { PLANC_PB_TIMETABLE, 1.0, 0ULL, 1, 0, 0, 0, -1.0 };
        planc_solution *s0 = NULL;
        planc_status sst = planc_solve(i0, &p0, NULL, NULL, NULL, &s0);
        int seen_seed = -1;
        if (s0) {
            char *sj = planc_solution_to_json(i0, s0);
            cJSON *sr = sj ? cJSON_Parse(sj) : NULL;
            const cJSON *eng = sr ? cJSON_GetObjectItemCaseSensitive(sr, "engine") : NULL;
            const cJSON *sdv = eng ? cJSON_GetObjectItemCaseSensitive(eng, "seed") : NULL;
            if (cJSON_IsNumber(sdv)) seen_seed = sdv->valueint;
            if (sr) cJSON_Delete(sr);
            planc_free_string(sj);
        }
        CHECK(sst == PLANC_OK && s0 != NULL && seen_seed == 0, "A7 seed=0 respected cleanly (not rewritten to 42)");
        if (s0) planc_free_solution(s0);
        if (i0) planc_free_instance(i0);
    }

    /* A8: Malformed / truncated / random fuzz inputs must never crash */
    const char *fuzz_inputs[] = {
        "null", "[]", "12345", "\"hello\"", "{", "{\"services\":[123,null]}",
        "{\"time\":{\"grids\":[123]}}", "{\"rooms\":[null,{\"id\":123}]}",
        "{\"classes\":[{\"j\":\"C1\",\"sections\":[null,{\"tp_groups\":[123]}]}]}",
        "{\"problem\":\"exams\",\"exams\":[{\"id\":\"E1\",\"allowed_periods\":[123]}],\"enrollments\":[null]}"
    };
    for (size_t i = 0; i < sizeof(fuzz_inputs) / sizeof(fuzz_inputs[0]); i++) {
        inst = NULL; err = NULL;
        planc_status fst = planc_instance_load(fuzz_inputs[i], strlen(fuzz_inputs[i]), &inst, &err);
        CHECK(fst == PLANC_OK || fst == PLANC_E_PARSE || fst == PLANC_E_SCHEMA || fst == PLANC_E_REF, "A8 Fuzz input handled cleanly");
        if (inst) planc_free_instance(inst);
        if (err) planc_free_report(err);
    }
    const char *base_sample = "{\"schema_version\":\"1.0\",\"problem\":\"exams\",\"periods\":[{\"id\":\"P1\",\"date\":\"2027-01-18\",\"start\":\"08:30\",\"end\":\"10:30\"}],\"students\":[{\"id\":\"E1\"}],\"exams\":[{\"id\":\"X1\",\"duration_min\":60}],\"enrollments\":[{\"student\":\"E1\",\"item\":\"X1\"}]}";
    size_t blen = strlen(base_sample);
    char *trunc_buf = (char *)malloc(blen + 1);
    for (size_t cut = 1; cut < blen; cut += 7) {
        memcpy(trunc_buf, base_sample, cut);
        trunc_buf[cut] = '\0';
        inst = NULL; err = NULL;
        planc_status fst = planc_instance_load(trunc_buf, cut, &inst, &err);
        if (inst) planc_free_instance(inst);
        if (err) planc_free_report(err);
        (void)fst;
    }
    free(trunc_buf);
    CHECK(1, "A8b Prefix-truncated JSON fuzz loop completed cleanly under ASan");
}

static void test_step_b_validation_repro(void) {
    planc_instance *inst = NULL;
    planc_report *rep = NULL;
    planc_status st;

    /* B1: Student without enrollment must emit STUDENT_NO_ENROLLMENT warning (never silent VALIDATED) */
    const char *unenr_json =
        "{\"schema_version\":\"1.0\",\"problem\":\"exams\","
        "\"periods\":[{\"id\":\"P1\",\"date\":\"2027-01-18\",\"start\":\"08:30\",\"end\":\"10:30\"}],"
        "\"rooms\":[{\"id\":\"R1\",\"capacity\":40,\"exam_capacity\":20,\"types\":[\"exam\"]}],"
        "\"students\":[{\"id\":\"E1\"},{\"id\":\"E2\"}],"
        "\"exams\":[{\"id\":\"EX1\",\"m\":\"M1\",\"duration_min\":90}],"
        "\"enrollments\":[{\"student\":\"E1\",\"item\":\"EX1\",\"sits_exam\":true}]}";
    st = planc_instance_load(unenr_json, strlen(unenr_json), &inst, &rep);
    CHECK(st == PLANC_OK && inst != NULL, "B1 Load instance with unenrolled student");
    if (rep) { planc_free_report(rep); rep = NULL; }
    if (inst) {
        st = planc_validate(inst, &rep);
        char *rj = rep ? planc_report_to_json(rep) : NULL;
        CHECK(st == PLANC_OK && rj && strstr(rj, "STUDENT_NO_ENROLLMENT") != NULL && strstr(rj, "VALIDATED_WITH_WARNINGS") != NULL,
              "B1 Unenrolled student emits STUDENT_NO_ENROLLMENT & VALIDATED_WITH_WARNINGS");
        free(rj);
        if (rep) { planc_free_report(rep); rep = NULL; }
        planc_free_instance(inst); inst = NULL;
    }

    /* B1b: strict_student_enrollment policy promotes unenrolled student to error */
    const char *unenr_strict =
        "{\"schema_version\":\"1.0\",\"problem\":\"exams\","
        "\"policies\":{\"strict_student_enrollment\":true},"
        "\"periods\":[{\"id\":\"P1\",\"date\":\"2027-01-18\",\"start\":\"08:30\",\"end\":\"10:30\"}],"
        "\"rooms\":[{\"id\":\"R1\",\"capacity\":40,\"exam_capacity\":20,\"types\":[\"exam\"]}],"
        "\"students\":[{\"id\":\"E1\"},{\"id\":\"E2\"}],"
        "\"exams\":[{\"id\":\"EX1\",\"m\":\"M1\",\"duration_min\":90}],"
        "\"enrollments\":[{\"student\":\"E1\",\"item\":\"EX1\",\"sits_exam\":true}]}";
    st = planc_instance_load(unenr_strict, strlen(unenr_strict), &inst, &rep);
    if (rep) { planc_free_report(rep); rep = NULL; }
    if (inst) {
        st = planc_validate(inst, &rep);
        CHECK(st == PLANC_E_PROVEN_INFEASIBLE, "B1b strict_student_enrollment rejects unenrolled student");
        if (rep) { planc_free_report(rep); rep = NULL; }
        planc_free_instance(inst); inst = NULL;
    }

    /* B2: Orphan references (unknown teacher in service, unknown class in service) must reject */
    const char *orphan_teach =
        "{\"schema_version\":\"1.0\",\"problem\":\"timetable\","
        "\"classes\":[{\"j\":\"C1\",\"size\":20}],"
        "\"subjects\":[{\"m\":\"M1\",\"name\":\"Math\"}],"
        "\"teachers\":[{\"id\":\"P1\",\"name\":\"Prof 1\"}],"
        "\"services\":[{\"id\":\"S1\",\"j\":\"C1\",\"m\":\"M1\",\"n\":[\"P_GHOST\"],\"H\":1,\"duration_min\":90}]}";
    st = planc_instance_load(orphan_teach, strlen(orphan_teach), &inst, &rep);
    CHECK(st == PLANC_E_REF && inst == NULL, "B2 Reject orphan teacher reference in service");
    if (inst) { planc_free_instance(inst); inst = NULL; }
    if (rep) { planc_free_report(rep); rep = NULL; }

    /* B3: Duplicate room / teacher / class IDs must be rejected */
    const char *dup_room =
        "{\"schema_version\":\"1.0\",\"problem\":\"timetable\","
        "\"rooms\":[{\"id\":\"A1\",\"capacity\":30},{\"id\":\"A1\",\"capacity\":40}]}";
    st = planc_instance_load(dup_room, strlen(dup_room), &inst, &rep);
    char *drj = rep ? planc_report_to_json(rep) : NULL;
    CHECK(st == PLANC_E_SCHEMA && inst == NULL && drj && strstr(drj, "DUPLICATE_ID") != NULL, "B3 Reject duplicate room ID cleanly");
    free(drj);
    if (inst) { planc_free_instance(inst); inst = NULL; }
    if (rep) { planc_free_report(rep); rep = NULL; }

    /* B4: ROOM_DOMAIN_EMPTY caused by grid/duration/tick mismatch must state exact cause */
    const char *bad_dur =
        "{\"schema_version\":\"1.0\",\"problem\":\"timetable\","
        "\"time\":{\"tick_minutes\":10,\"days\":[\"MON\"],\"grids\":[{\"id\":\"G1\",\"slots\":[[\"08:30\",\"10:00\"]]}]},"
        "\"buildings\":[{\"id\":\"A\"}],\"rooms\":[{\"id\":\"A1\",\"building\":\"A\",\"types\":[\"lecture\"],\"capacity\":40}],"
        "\"classes\":[{\"j\":\"C1\",\"size\":20,\"grid\":\"G1\"}],\"teachers\":[{\"id\":\"P1\",\"name\":\"P1\"}],"
        "\"subjects\":[{\"m\":\"M1\",\"name\":\"M1\"}],"
        "\"services\":[{\"id\":\"S1\",\"j\":\"C1\",\"m\":\"M1\",\"n\":[\"P1\"],\"H\":1,\"duration_min\":105,\"room_types\":[\"lecture\"]}]}";
    st = planc_instance_load(bad_dur, strlen(bad_dur), &inst, &rep);
    if (rep) { planc_free_report(rep); rep = NULL; }
    if (inst) {
        st = planc_validate(inst, &rep);
        char *rj = rep ? planc_report_to_json(rep) : NULL;
        CHECK(st == PLANC_E_PROVEN_INFEASIBLE && rj && strstr(rj, "ROOM_DOMAIN_EMPTY") != NULL && strstr(rj, "duree") != NULL,
              "B4 ROOM_DOMAIN_EMPTY explains duration/grid/tick mismatch cause");
        free(rj);
        if (rep) { planc_free_report(rep); rep = NULL; }
        planc_free_instance(inst); inst = NULL;
    }

    /* B5: Empty project must emit EMPTY_PROJECT warning & VALIDATED_WITH_WARNINGS */
    const char *empty_tt = "{\"schema_version\":\"1.0\",\"problem\":\"timetable\"}";
    st = planc_instance_load(empty_tt, strlen(empty_tt), &inst, &rep);
    if (rep) { planc_free_report(rep); rep = NULL; }
    if (inst) {
        st = planc_validate(inst, &rep);
        char *rj = rep ? planc_report_to_json(rep) : NULL;
        CHECK(st == PLANC_OK && rj && strstr(rj, "EMPTY_PROJECT") != NULL && strstr(rj, "VALIDATED_WITH_WARNINGS") != NULL,
              "B5 Empty timetable project emits EMPTY_PROJECT & VALIDATED_WITH_WARNINGS");
        free(rj);
        if (rep) { planc_free_report(rep); rep = NULL; }
        planc_free_instance(inst); inst = NULL;
    }
}

static void test_step_c_verifier_and_eh16_repro(void) {
    planc_instance *inst = NULL;
    planc_report *rep = NULL;
    planc_status st;

    /* C1: False TT solutions must ALL be rejected by planc_verify_raw */
    const char *tt_inst =
        "{\"schema_version\":\"1.0\",\"problem\":\"timetable\","
        "\"time\":{\"tick_minutes\":5,\"days\":[\"MON\",\"TUE\"],\"grids\":[{\"id\":\"G1\",\"slots\":[[\"08:30\",\"10:15\"],[\"10:30\",\"12:15\"]]}]},"
        "\"buildings\":[{\"id\":\"A\"}],\"rooms\":[{\"id\":\"A01\",\"building\":\"A\",\"types\":[\"lecture\"],\"capacity\":40}],"
        "\"classes\":[{\"j\":\"C1\",\"size\":20,\"grid\":\"G1\"}],\"teachers\":[{\"id\":\"P1\",\"name\":\"Prof 1\"}],"
        "\"subjects\":[{\"m\":\"M1\",\"name\":\"Maths\"}],"
        "\"services\":[{\"id\":\"S1\",\"j\":\"C1\",\"m\":\"M1\",\"n\":[\"P1\"],\"H\":1,\"duration_min\":105,\"room_types\":[\"lecture\"]}]}";
    st = planc_instance_load(tt_inst, strlen(tt_inst), &inst, &rep);
    if (rep) { planc_free_report(rep); rep = NULL; }
    CHECK(st == PLANC_OK && inst != NULL, "C1 Load base TT instance");

    const char *bad_tt_sols[] = {
        /* zero duration 08:30 -> 08:30 */
        "{\"score\":{\"hard\":0,\"soft\":0},\"x\":[{\"i\":\"A01\",\"j\":\"C1\",\"k\":\"*\",\"l\":\"*\",\"m\":\"M1\",\"n\":[\"P1\"],\"service\":\"S1\",\"q\":1,\"t\":{\"day\":\"MON\",\"start\":\"08:30\",\"end\":\"08:30\"}}]}",
        /* 15-min event for 105-min service */
        "{\"score\":{\"hard\":0,\"soft\":0},\"x\":[{\"i\":\"A01\",\"j\":\"C1\",\"k\":\"*\",\"l\":\"*\",\"m\":\"M1\",\"n\":[\"P1\"],\"service\":\"S1\",\"q\":1,\"t\":{\"day\":\"MON\",\"start\":\"08:30\",\"end\":\"08:45\"}}]}",
        /* unknown room */
        "{\"score\":{\"hard\":0,\"soft\":0},\"x\":[{\"i\":\"UNKNOWN_RM\",\"j\":\"C1\",\"k\":\"*\",\"l\":\"*\",\"m\":\"M1\",\"n\":[\"P1\"],\"service\":\"S1\",\"q\":1,\"t\":{\"day\":\"MON\",\"start\":\"08:30\",\"end\":\"10:15\"}}]}",
        /* unknown day */
        "{\"score\":{\"hard\":0,\"soft\":0},\"x\":[{\"i\":\"A01\",\"j\":\"C1\",\"k\":\"*\",\"l\":\"*\",\"m\":\"M1\",\"n\":[\"P1\"],\"service\":\"S1\",\"q\":1,\"t\":{\"day\":\"ZORG\",\"start\":\"08:30\",\"end\":\"10:15\"}}]}"
    };
    const char *bad_tt_names[] = {
        "C1 Reject zero-duration TT event",
        "C1 Reject 15-min TT event for 105-min service",
        "C1 Reject unknown room in TT solution",
        "C1 Reject unknown day in TT solution"
    };
    for (int i = 0; i < 4; i++) {
        rep = NULL;
        planc_status vst = planc_verify_raw(inst, bad_tt_sols[i], strlen(bad_tt_sols[i]), &rep);
        CHECK(vst == PLANC_E_VERIFY_FAILED, bad_tt_names[i]);
        if (rep) { planc_free_report(rep); rep = NULL; }
    }
    planc_free_instance(inst); inst = NULL;

    /* C2: Exam solution with period absent from session must be rejected */
    const char *ex_inst =
        "{\"schema_version\":\"1.0\",\"problem\":\"exams\","
        "\"periods\":[{\"id\":\"P1\",\"date\":\"2027-01-18\",\"start\":\"08:30\",\"end\":\"10:30\"}],"
        "\"rooms\":[{\"id\":\"A1\",\"capacity\":40,\"exam_capacity\":20,\"types\":[\"exam\"]}],"
        "\"students\":[{\"id\":\"E1\"}],\"exams\":[{\"id\":\"EX1\",\"m\":\"M1\",\"duration_min\":90}],"
        "\"enrollments\":[{\"student\":\"E1\",\"item\":\"EX1\",\"sits_exam\":true}]}";
    st = planc_instance_load(ex_inst, strlen(ex_inst), &inst, &rep);
    if (rep) { planc_free_report(rep); rep = NULL; }
    const char *bad_ex_period =
        "{\"score\":{\"hard\":0,\"soft\":0},\"events\":[{\"event\":\"EX1#1\",\"exam\":\"EX1\",\"period\":{\"id\":\"GHOST_P\",\"date\":\"2099-12-31\",\"start\":\"22:00\",\"end\":\"23:30\"},\"rooms\":[{\"i\":\"A1\",\"count\":1,\"invigilators\":[]}]}],"
        "\"seating\":[{\"student\":\"E1\",\"event\":\"EX1#1\",\"i\":\"A1\",\"seat\":\"01\"}]}";
    rep = NULL;
    planc_status evst = planc_verify_raw(inst, bad_ex_period, strlen(bad_ex_period), &rep);
    CHECK(evst == PLANC_E_VERIFY_FAILED, "C2 Reject exam period absent or outside session");
    if (rep) planc_free_report(rep);
    planc_free_instance(inst); inst = NULL;

    /* C3a (EH-16 Cas A): 2027-01-18 is Monday (day_idx=1 after Sunday 2027-01-17), teacher has MON=0000 -> MUST NOT place on Monday & verify rejects if placed on Monday */
    const char *eh16_cas_a =
        "{\"schema_version\":\"1.0\",\"problem\":\"exams\","
        "\"time\":{\"days\":[\"MON\",\"TUE\",\"WED\",\"THU\",\"FRI\",\"SAT\"]},"
        "\"periods\":["
        "{\"id\":\"P_SUN\",\"date\":\"2027-01-17\",\"start\":\"08:30\",\"end\":\"10:30\"},"
        "{\"id\":\"P_MON\",\"date\":\"2027-01-18\",\"start\":\"08:30\",\"end\":\"10:30\"}"
        "],"
        "\"rooms\":[{\"id\":\"A1\",\"capacity\":40,\"exam_capacity\":20,\"types\":[\"exam\"]}],"
        "\"teachers\":[{\"id\":\"T1\",\"name\":\"T1\",\"availability\":{\"MON\":\"0000\",\"TUE\":\"1111\",\"WED\":\"1111\",\"THU\":\"1111\",\"FRI\":\"1111\",\"SAT\":\"1111\",\"SUN\":\"1111\"}}],"
        "\"students\":[{\"id\":\"E1\"}],\"exams\":[{\"id\":\"EX1\",\"m\":\"M1\",\"duration_min\":90,\"responsible\":\"T1\"}],"
        "\"enrollments\":[{\"student\":\"E1\",\"item\":\"EX1\",\"sits_exam\":true}]}";
    st = planc_instance_load(eh16_cas_a, strlen(eh16_cas_a), &inst, &rep);
    if (rep) { planc_free_report(rep); rep = NULL; }
    const char *placed_on_mon =
        "{\"score\":{\"hard\":0,\"soft\":0},\"events\":[{\"event\":\"EX1#1\",\"exam\":\"EX1\",\"period\":{\"id\":\"P_MON\",\"date\":\"2027-01-18\",\"start\":\"08:30\",\"end\":\"10:00\"},\"rooms\":[{\"i\":\"A1\",\"count\":1,\"invigilators\":[\"T1\"]}]}],"
        "\"seating\":[{\"student\":\"E1\",\"event\":\"EX1#1\",\"i\":\"A1\",\"seat\":\"01\"}]}";
    rep = NULL;
    evst = planc_verify_raw(inst, placed_on_mon, strlen(placed_on_mon), &rep);
    CHECK(evst == PLANC_E_VERIFY_FAILED, "C3a EH-16 Reject exam placed on Monday when responsible teacher MON=0000 (even if day_idx != 0)");
    if (rep) planc_free_report(rep);
    planc_free_instance(inst); inst = NULL;

    /* C3b (EH-16 Cas B): 2027-01-25 is Monday at day_idx=5 (5 % 6 = 5 = SAT previously!), teacher MON=1111 & SAT=0000 -> MUST allow Monday cleanly */
    const char *eh16_cas_b =
        "{\"schema_version\":\"1.0\",\"problem\":\"exams\","
        "\"time\":{\"days\":[\"MON\",\"TUE\",\"WED\",\"THU\",\"FRI\",\"SAT\"]},"
        "\"periods\":["
        "{\"id\":\"D0\",\"date\":\"2027-01-20\",\"start\":\"08:30\",\"end\":\"10:30\"},"
        "{\"id\":\"D1\",\"date\":\"2027-01-21\",\"start\":\"08:30\",\"end\":\"10:30\"},"
        "{\"id\":\"D2\",\"date\":\"2027-01-22\",\"start\":\"08:30\",\"end\":\"10:30\"},"
        "{\"id\":\"D3\",\"date\":\"2027-01-23\",\"start\":\"08:30\",\"end\":\"10:30\"},"
        "{\"id\":\"D4\",\"date\":\"2027-01-24\",\"start\":\"08:30\",\"end\":\"10:30\"},"
        "{\"id\":\"P_MON5\",\"date\":\"2027-01-25\",\"start\":\"14:00\",\"end\":\"16:00\"}"
        "],"
        "\"rooms\":[{\"id\":\"A1\",\"capacity\":40,\"exam_capacity\":20,\"types\":[\"exam\"]}],"
        "\"teachers\":[{\"id\":\"T1\",\"name\":\"T1\",\"availability\":{\"MON\":\"1111\",\"TUE\":\"1111\",\"WED\":\"1111\",\"THU\":\"1111\",\"FRI\":\"1111\",\"SAT\":\"0000\"}},{\"id\":\"T2\",\"name\":\"T2\",\"availability\":{\"MON\":\"1111\",\"TUE\":\"1111\",\"WED\":\"1111\",\"THU\":\"1111\",\"FRI\":\"1111\",\"SAT\":\"1111\"}}],"
        "\"students\":[{\"id\":\"E1\"}],\"exams\":[{\"id\":\"EX1\",\"m\":\"M1\",\"duration_min\":90,\"responsible\":\"T1\",\"allowed_periods\":[\"P_MON5\"]}],"
        "\"enrollments\":[{\"student\":\"E1\",\"item\":\"EX1\",\"sits_exam\":true}]}";
    st = planc_instance_load(eh16_cas_b, strlen(eh16_cas_b), &inst, &rep);
    if (rep) { planc_free_report(rep); rep = NULL; }
    planc_params prm_b = { PLANC_PB_EXAMS, 1.0, 42, 1, 0, 0, 0, -1.0 };
    planc_solution *sol_b = NULL;
    st = planc_solve(inst, &prm_b, NULL, NULL, NULL, &sol_b);
    CHECK(st == PLANC_OK && sol_b != NULL, "C3b EH-16 Solve Monday period at day_idx=5 when MON=1111 and SAT=0000");
    if (sol_b) planc_free_solution(sol_b);
    planc_free_instance(inst); inst = NULL;
}

static void test_step_d_moves_and_linked_events_repro(void) {
    /* Case D1: Exam with linked 1/3 temps adjustment event + EH-16 unavailable period */
    const char *ex_json =
        "{"
        "\"schema_version\":\"1.0\",\"problem\":\"exams\",\"seed\":11,"
        "\"constraints\":["
        "{\"id\":\"EH-01\",\"mode\":\"hard\"},{\"id\":\"EH-02\",\"mode\":\"hard\",\"locked\":true},"
        "{\"id\":\"EH-03\",\"mode\":\"hard\"},{\"id\":\"EH-13\",\"mode\":\"hard\",\"params\":{\"min_invigilators\":1,\"ratio\":40}},"
        "{\"id\":\"EH-16\",\"mode\":\"hard\"}"
        "],"
        "\"time\":{\"tick_minutes\":15,\"days\":[\"MON\",\"TUE\",\"WED\"],\"grids\":[{\"id\":\"G_EX\",\"slots\":[[\"08:30\",\"10:30\"],[\"11:00\",\"13:00\"]]}]},"
        "\"buildings\":[{\"id\":\"B1\"}],"
        "\"rooms\":[{\"id\":\"R1\",\"building\":\"B1\",\"capacity\":40,\"exam_capacity\":20,\"types\":[\"exam\",\"lecture\"],\"pmr\":true,\"active\":true}],"
        "\"teachers\":["
        "{\"id\":\"T1\",\"name\":\"Resp\",\"can_invigilate\":true,\"availability\":{\"MON\":\"0000\",\"TUE\":\"1111\",\"WED\":\"1111\"}},"
        "{\"id\":\"T2\",\"name\":\"Surv\",\"can_invigilate\":true,\"availability\":{\"MON\":\"1111\",\"TUE\":\"1111\",\"WED\":\"1111\"}}"
        "],"
        "\"classes\":[{\"j\":\"C1\",\"grid\":\"G_EX\",\"size\":10}],"
        "\"subjects\":[{\"m\":\"M1\",\"name\":\"Analyse\"}],"
        "\"periods\":["
        "{\"id\":\"P_TUE\",\"date\":\"2026-06-09\",\"start\":\"08:30\",\"end\":\"10:30\"},"
        "{\"id\":\"P_WED\",\"date\":\"2026-06-10\",\"start\":\"08:30\",\"end\":\"10:30\"},"
        "{\"id\":\"P_MON\",\"date\":\"2026-06-08\",\"start\":\"08:30\",\"end\":\"10:30\"}"
        "],"
        "\"exams\":[{\"id\":\"EX1\",\"m\":\"M1\",\"name\":\"Analyse\",\"j\":\"C1\",\"duration_min\":90,\"room_types\":[\"exam\"],\"responsible_teacher\":\"T1\"}],"
        "\"students\":[{\"id\":\"S1\",\"adjustment_factor\":1.0},{\"id\":\"S2\",\"adjustment_factor\":1.333333}],"
        "\"enrollments\":[{\"student\":\"S1\",\"item\":\"EX1\",\"sits_exam\":true},{\"student\":\"S2\",\"item\":\"EX1\",\"sits_exam\":true}]"
        "}";
    planc_instance *inst = NULL; planc_report *rep = NULL;
    planc_status st = planc_instance_load(ex_json, strlen(ex_json), &inst, &rep);
    CHECK(st == PLANC_OK && inst != NULL, "D1 Load exam with linked adjustment event");
    if (rep) { planc_free_report(rep); rep = NULL; }

    planc_params prm = {0};
    prm.problem = PLANC_PB_EXAMS; prm.time_limit_s = 1.0; prm.seed = 11; prm.threads = 1;
    planc_solution *sol = NULL;
    st = planc_solve(inst, &prm, NULL, NULL, NULL, &sol);
    char *s0 = sol ? planc_solution_to_json(inst, sol) : NULL;
    cJSON *sj0 = s0 ? cJSON_Parse(s0) : NULL;
    const cJSON *evs0 = sj0 ? cJSON_GetObjectItemCaseSensitive(sj0, "events") : NULL;
    const cJSON *st0 = sj0 ? cJSON_GetObjectItemCaseSensitive(sj0, "status") : NULL;
    CHECK(st == PLANC_OK && sol != NULL && st0 && cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(st0, "valid")) && cJSON_GetArraySize(evs0) == 2,
          "D1 Solve exam with linked adjustment event");

    if (sol && evs0 && cJSON_GetArraySize(evs0) == 2) {
        const char *cur_pid = cJSON_GetObjectItemCaseSensitive(
            cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(evs0, 0), "period"), "id")->valuestring;
        planc_report *mrep = NULL;
        st = planc_move_options(inst, sol, 0, &mrep);
        CHECK(st == PLANC_OK && mrep != NULL, "D1 move_options returns PLANC_OK");
        char *mjson = mrep ? planc_report_to_json(mrep) : NULL;
        cJSON *mj = mjson ? cJSON_Parse(mjson) : NULL;
        const cJSON *opts = mj ? cJSON_GetObjectItemCaseSensitive(mj, "options") : NULL;
        const char *other_ok_pid = NULL;
        const char *mon_status = NULL;
        for (int i = 0; i < (opts ? cJSON_GetArraySize(opts) : 0); i++) {
            const cJSON *o = cJSON_GetArrayItem(opts, i);
            const char *pid = cJSON_GetObjectItemCaseSensitive(o, "period")->valuestring;
            const char *stt = cJSON_GetObjectItemCaseSensitive(o, "status")->valuestring;
            if (strcmp(pid, "P_MON") == 0) mon_status = stt;
            if (strcmp(pid, cur_pid) != 0 && strcmp(stt, "red") != 0) other_ok_pid = pid;
        }
        CHECK(mon_status && strcmp(mon_status, "red") == 0, "D1 move_options marks EH-16 MON period red");
        CHECK(other_ok_pid != NULL, "D1 move_options keeps other valid period non-red for linked adjustment");

        /* Try rejecting P_MON atomically: sol must remain unchanged & valid */
        planc_status bad_mv = planc_apply_move(inst, sol, "{\"item_index\":0,\"period\":\"P_MON\"}");
        char *sb = planc_solution_to_json(inst, sol);
        cJSON *sjb = sb ? cJSON_Parse(sb) : NULL;
        const cJSON *evsb = sjb ? cJSON_GetObjectItemCaseSensitive(sjb, "events") : NULL;
        const char *p0b = evsb ? cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(evsb, 0), "period"), "id")->valuestring : "";
        const char *p1b = evsb ? cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(evsb, 1), "period"), "id")->valuestring : "";
        CHECK(bad_mv != PLANC_OK && strcmp(p0b, cur_pid) == 0 && strcmp(p1b, cur_pid) == 0,
              "D1 apply_move rejects EH-16 invalid move atomically without corrupting sol");
        cJSON_Delete(sjb); planc_free_string(sb);

        /* Apply valid green move: both main (0) and adjustment (1) must move together cleanly */
        if (other_ok_pid) {
            char mv_buf[128];
            snprintf(mv_buf, sizeof(mv_buf), "{\"item_index\":0,\"period\":\"%s\"}", other_ok_pid);
            planc_status ok_mv = planc_apply_move(inst, sol, mv_buf);
            planc_report *vrep = NULL;
            planc_status vst = planc_verify(inst, sol, &vrep);
            char *sa = planc_solution_to_json(inst, sol);
            cJSON *sja = sa ? cJSON_Parse(sa) : NULL;
            const cJSON *evsa = sja ? cJSON_GetObjectItemCaseSensitive(sja, "events") : NULL;
            const char *p0a = evsa ? cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(evsa, 0), "period"), "id")->valuestring : "";
            const char *p1a = evsa ? cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(evsa, 1), "period"), "id")->valuestring : "";
            CHECK(ok_mv == PLANC_OK && vst == PLANC_OK,
                  "D1 apply_move moves linked events together and passes verify");
            CHECK(strcmp(p0a, other_ok_pid) == 0 && strcmp(p1a, other_ok_pid) == 0,
                  "D1 linked adjustment event stays co-scheduled with main event after move");
            cJSON_Delete(sja); planc_free_string(sa); planc_free_report(vrep);
        }
        cJSON_Delete(mj); free(mjson); planc_free_report(mrep);
    }
    cJSON_Delete(sj0); planc_free_string(s0);
    planc_free_solution(sol);
    planc_free_instance(inst);

    /* Case D2: Timetable H-28 atomic move rejection when moving out of dedicated room */
    const char *tt_json =
        "{"
        "\"schema_version\":\"1.0\",\"problem\":\"timetable\",\"seed\":7,"
        "\"constraints\":[{\"id\":\"H-01\",\"mode\":\"hard\"},{\"id\":\"H-04\",\"mode\":\"hard\"},{\"id\":\"H-28\",\"mode\":\"hard\"}],"
        "\"time\":{\"tick_minutes\":15,\"days\":[\"MON\"],\"grids\":[{\"id\":\"G_CI\",\"slots\":[[\"08:30\",\"12:15\"]]}]},"
        "\"buildings\":[{\"id\":\"A\"}],"
        "\"rooms\":["
        "{\"id\":\"A01\",\"building\":\"A\",\"capacity\":40,\"types\":[\"lecture\"],\"active\":true},"
        "{\"id\":\"A02\",\"building\":\"A\",\"capacity\":40,\"types\":[\"lecture\"],\"active\":true}"
        "],"
        "\"classes\":[{\"j\":\"CI1\",\"grid\":\"G_CI\",\"size\":20,\"dedicated_room\":\"A01\",\"dedicated_room_mode\":\"hard\"}],"
        "\"teachers\":[{\"id\":\"T1\",\"name\":\"Prof\",\"availability\":{\"MON\":\"1111\"}}],"
        "\"subjects\":[{\"m\":\"S1\",\"name\":\"Algo\"}],"
        "\"services\":[{\"id\":\"SV1\",\"m\":\"S1\",\"j\":\"CI1\",\"k\":\"*\",\"type\":\"COURS\",\"n\":[\"T1\"],\"H\":1,\"duration_min\":225,\"room_types\":[\"lecture\"]}]"
        "}";
    inst = NULL; rep = NULL;
    st = planc_instance_load(tt_json, strlen(tt_json), &inst, &rep);
    if (rep) { planc_free_report(rep); rep = NULL; }
    CHECK(st == PLANC_OK && inst != NULL, "D2 Load H-28 dedicated room instance");
    prm.problem = PLANC_PB_TIMETABLE; prm.time_limit_s = 1.0;
    sol = NULL;
    st = planc_solve(inst, &prm, NULL, NULL, NULL, &sol);
    CHECK(st == PLANC_OK && sol != NULL, "D2 Solve H-28 instance");
    if (sol) {
        planc_status bad_tt = planc_apply_move(inst, sol, "{\"item_index\":0,\"day\":\"MON\",\"start\":\"08:30\",\"room\":\"A02\"}");
        char *stt = planc_solution_to_json(inst, sol);
        cJSON *sjtt = stt ? cJSON_Parse(stt) : NULL;
        const cJSON *x = sjtt ? cJSON_GetObjectItemCaseSensitive(sjtt, "x") : NULL;
        const char *rm = x && cJSON_GetArraySize(x) > 0 ? cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(x, 0), "i")->valuestring : "";
        CHECK(bad_tt != PLANC_OK && strcmp(rm, "A01") == 0,
              "D2 apply_move_tt rejects H-28 dedicated room violation atomically");
        cJSON_Delete(sjtt); planc_free_string(stt);
        planc_free_solution(sol);
    }
    planc_free_instance(inst);
}

int main(void) {
    printf("Running planc C11 unit tests (v%s)...\n", planc_version());
    test_timetable_dual_grids_and_ajac();
    test_eh02_locked_and_ajac_exams();
    test_exam_validation_rejects();
    test_step_a_crash_and_validation_repro();
    test_step_b_validation_repro();
    test_step_c_verifier_and_eh16_repro();
    test_step_d_moves_and_linked_events_repro();
    printf("Summary: %d/%d tests passed.\n", tests_run - tests_failed, tests_run);
    return tests_failed == 0 ? 0 : 1;
}
