#include "planc.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *read_file_all(const char *path, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    if (sz < 0) { fclose(f); return NULL; }
    fseek(f, 0, SEEK_SET);
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t rd = fread(buf, 1, (size_t)sz, f);
    buf[rd] = '\0';
    fclose(f);
    if (out_len) *out_len = rd;
    return buf;
}

static int write_file_all(const char *path, const char *data) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    size_t n = strlen(data);
    size_t wr = fwrite(data, 1, n, f);
    fclose(f);
    return (wr == n) ? 0 : -1;
}

static int map_exit_code(planc_status st) {
    switch (st) {
        case PLANC_OK: return 0;
        case PLANC_E_PARSE:
        case PLANC_E_SCHEMA:
        case PLANC_E_REF: return 2;
        case PLANC_E_PROVEN_INFEASIBLE: return 3;
        case PLANC_E_CANCELLED: return 4;
        case PLANC_E_NO_SOLUTION: return 6;
        case PLANC_E_VERIFY_FAILED: return 7;
        default: return 5;
    }
}

static void progress_jsonl_cb(const planc_progress *p, void *user) {
    (void)user;
    fprintf(stderr,
            "{\"type\":\"progress\",\"phase\":\"%s\",\"elapsed\":%.3f,\"hard\":%ld,\"soft\":%.2f,\"best\":%.2f,\"iter\":%ld}\n",
            p->phase ? p->phase : "solve", p->elapsed_s, p->hard_violations,
            p->soft_cost, p->best_soft_cost, p->iterations);
    fflush(stderr);
}

static char *read_line_dyn(FILE *f, int *out_too_large) {
    if (out_too_large) *out_too_large = 0;
    size_t cap = 8192, len = 0;
    char *buf = (char *)malloc(cap);
    if (!buf) return NULL;
    int ch;
    const size_t max_bytes = (size_t)(64 * 1024 * 1024);
    while ((ch = fgetc(f)) != EOF) {
        if (len + 2 >= cap) {
            if (cap > max_bytes) {
                /* Drain rest of overlong line so next JSON-RPC line stays aligned */
                while (ch != '\n' && ch != EOF) ch = fgetc(f);
                free(buf);
                if (out_too_large) *out_too_large = 1;
                return NULL;
            }
            cap *= 2;
            char *nb = (char *)realloc(buf, cap);
            if (!nb) { free(buf); return NULL; }
            buf = nb;
        }
        buf[len++] = (char)ch;
        if (ch == '\n') break;
    }
    if (len == 0 && ch == EOF) { free(buf); return NULL; }
    buf[len] = '\0';
    return buf;
}

static void print_help(void) {
    printf(
        "PlanC v%s - Moteur d'ordonnancement academique (EDT & Examens)\n\n"
        "Usage:\n"
        "  planc <validate|solve|evaluate|verify|serve|version> [options]\n"
        "  planc --help\n\n"
        "Options:\n"
        "  --in <fichier.json>        Fichier d'instance JSON (requis sauf serve/version)\n"
        "  --out <fichier.json>       Fichier de sortie (defaut: stdout)\n"
        "  --solution <sol.json>      Fichier solution (pour evaluate / verify)\n"
        "  --warm <sol.json>          Solution initiale optionnelle pour solve\n"
        "  --time <secondes>          Budget temps max en secondes (si <= 0: defaut 20s EDT / 15s examens avec arret a convergence)\n"
        "  --max-iter <N>             Nombre exact d'iterations avant arret (deterministe, independant du CPU)\n"
        "  --seed <entier>            Graine PRNG (defaut: 42; 0 est respectee comme graine distincte)\n"
        "  --threads <n>              Mono-thread deterministe force (threads=1; avertissement si > 1)\n"
        "  --relaxed                  Mode relache (autorise non-placees/penalites, EH-02 toujours verrouillee)\n"
        "  --meta <sa|lahc>           Metaheuristique: Recuit Simule (sa) ou LAHC (lahc)\n"
        "  --progress jsonl           Affiche la progression JSON Lines sur stderr\n",
        planc_version()
    );
}

static int run_serve(void) {
    planc_instance *inst = NULL;
    planc_solution *sol = NULL;
    char *line = NULL;
    int too_large = 0;

    while (1) {
        too_large = 0;
        line = read_line_dyn(stdin, &too_large);
        if (!line) {
            if (too_large) {
                printf("{\"jsonrpc\":\"2.0\",\"id\":null,\"error\":{\"code\":-32001,\"message\":\"Line exceeds 64 MiB limit\"}}\n");
                fflush(stdout);
                continue;
            }
            break;
        }
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = '\0';
        if (len == 0) { free(line); continue; }

        cJSON *req = cJSON_Parse(line);
        free(line);
        if (!req || !cJSON_IsObject(req)) {
            if (req) cJSON_Delete(req);
            printf("{\"jsonrpc\":\"2.0\",\"id\":null,\"error\":{\"code\":-32700,\"message\":\"Parse error\"}}\n");
            fflush(stdout);
            continue;
        }
        const cJSON *id = cJSON_GetObjectItemCaseSensitive(req, "id");
        const char *method = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(req, "method"));
        const cJSON *params = cJSON_GetObjectItemCaseSensitive(req, "params");

        cJSON *resp = cJSON_CreateObject();
        cJSON_AddStringToObject(resp, "jsonrpc", "2.0");
        if (id) cJSON_AddItemToObject(resp, "id", cJSON_Duplicate(id, 1));
        else cJSON_AddNullToObject(resp, "id");

        if (!method) {
            cJSON *err = cJSON_CreateObject();
            cJSON_AddNumberToObject(err, "code", -32600);
            cJSON_AddStringToObject(err, "message", "Missing method");
            cJSON_AddItemToObject(resp, "error", err);
        } else if (strcmp(method, "shutdown") == 0) {
            cJSON_AddBoolToObject(resp, "result", 1);
            char *out = cJSON_PrintUnformatted(resp);
            printf("%s\n", out);
            fflush(stdout);
            free(out);
            cJSON_Delete(resp);
            cJSON_Delete(req);
            break;
        } else if (strcmp(method, "load") == 0) {
            if (!params || !cJSON_IsObject(params)) {
                cJSON *err = cJSON_CreateObject();
                cJSON_AddNumberToObject(err, "code", -32602);
                cJSON_AddStringToObject(err, "message", "Invalid params for load (JSON object expected)");
                cJSON_AddItemToObject(resp, "error", err);
            } else {
                char *inst_str = cJSON_PrintUnformatted(params);
                planc_report *erep = NULL;
                planc_instance *new_inst = NULL;
                planc_status st = inst_str ? planc_instance_load(inst_str, strlen(inst_str), &new_inst, &erep) : PLANC_E_NOMEM;
                free(inst_str);
                if (st == PLANC_OK) {
                    planc_free_solution(sol); sol = NULL;
                    planc_free_instance(inst); inst = new_inst;
                    cJSON *res = cJSON_CreateObject();
                    cJSON_AddBoolToObject(res, "ok", 1);
                    cJSON_AddItemToObject(resp, "result", res);
                } else {
                    char *rs = erep ? planc_report_to_json(erep) : NULL;
                    cJSON *err = cJSON_CreateObject();
                    cJSON_AddNumberToObject(err, "code", map_exit_code(st));
                    cJSON_AddStringToObject(err, "message", rs ? rs : "Load error");
                    cJSON_AddItemToObject(resp, "error", err);
                    free(rs);
                }
                planc_free_report(erep);
            }
        } else if (strcmp(method, "load_solution") == 0) {
            if (!inst) {
                cJSON *err = cJSON_CreateObject();
                cJSON_AddNumberToObject(err, "code", -32000);
                cJSON_AddStringToObject(err, "message", "No instance loaded");
                cJSON_AddItemToObject(resp, "error", err);
            } else if (!cJSON_IsObject(params)) {
                cJSON *err = cJSON_CreateObject();
                cJSON_AddNumberToObject(err, "code", -32602);
                cJSON_AddStringToObject(err, "message", "Invalid params for load_solution (JSON object expected)");
                cJSON_AddItemToObject(resp, "error", err);
            } else {
                char *sol_str = cJSON_PrintUnformatted(params);
                planc_solution *new_sol = NULL;
                planc_status st = sol_str ? planc_solution_load(inst, sol_str, strlen(sol_str), &new_sol) : PLANC_E_NOMEM;
                free(sol_str);
                if (st == PLANC_OK && new_sol) {
                    planc_free_solution(sol);
                    sol = new_sol;
                    cJSON *res = cJSON_CreateObject();
                    cJSON_AddBoolToObject(res, "ok", 1);
                    cJSON_AddItemToObject(resp, "result", res);
                } else {
                    cJSON *err = cJSON_CreateObject();
                    cJSON_AddNumberToObject(err, "code", map_exit_code(st));
                    cJSON_AddStringToObject(err, "message", "Solution load error");
                    cJSON_AddItemToObject(resp, "error", err);
                }
            }
        } else if (strcmp(method, "validate") == 0) {
            if (!inst) {
                cJSON_AddStringToObject(resp, "error", "No instance loaded");
            } else {
                planc_report *rep = NULL;
                planc_validate(inst, &rep);
                char *rs = planc_report_to_json(rep);
                cJSON_AddItemToObject(resp, "result", cJSON_Parse(rs));
                free(rs);
                planc_free_report(rep);
            }
        } else if (strcmp(method, "solve") == 0) {
            if (!inst) {
                cJSON_AddStringToObject(resp, "error", "No instance loaded");
            } else {
                planc_params prm = {0};
                prm.problem = PLANC_PB_TIMETABLE;
                prm.time_limit_s = 15.0;
                prm.seed = 42;
                prm.threads = 1;
                prm.target_cost = -1.0;
                if (cJSON_IsObject(params)) {
                    const cJSON *tl = cJSON_GetObjectItemCaseSensitive(params, "time_limit_s");
                    const cJSON *mi = cJSON_GetObjectItemCaseSensitive(params, "max_iterations");
                    const cJSON *sd = cJSON_GetObjectItemCaseSensitive(params, "seed");
                    const cJSON *rx = cJSON_GetObjectItemCaseSensitive(params, "relaxed");
                    const cJSON *mh = cJSON_GetObjectItemCaseSensitive(params, "metaheuristic");
                    if (cJSON_IsNumber(tl)) prm.time_limit_s = tl->valuedouble;
                    if (cJSON_IsNumber(mi)) prm.max_iterations = (long)mi->valuedouble;
                    if (cJSON_IsNumber(sd)) prm.seed = (uint64_t)sd->valuedouble;
                    if (cJSON_IsBool(rx)) prm.relaxed = cJSON_IsTrue(rx);
                    if (cJSON_IsString(mh) && strcmp(mh->valuestring, "lahc") == 0) prm.metaheuristic = 1;
                }
                planc_solution *nsol = NULL;
                planc_status st = planc_solve(inst, &prm, sol, progress_jsonl_cb, NULL, &nsol);
                if (nsol) {
                    planc_free_solution(sol);
                    sol = nsol;
                    char *sj = planc_solution_to_json(inst, sol);
                    cJSON_AddItemToObject(resp, "result", cJSON_Parse(sj));
                    planc_free_string(sj);
                } else {
                    cJSON *err = cJSON_CreateObject();
                    cJSON_AddNumberToObject(err, "code", map_exit_code(st));
                    cJSON_AddStringToObject(err, "message", st == PLANC_E_PROVEN_INFEASIBLE ? "Proven infeasible" : "No solution found");
                    cJSON_AddItemToObject(resp, "error", err);
                }
            }
        } else if (strcmp(method, "move_options") == 0) {
            int idx = cJSON_IsObject(params) && cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(params, "item_index"))
                ? cJSON_GetObjectItemCaseSensitive(params, "item_index")->valueint : -1;
            if (!inst || !sol) {
                cJSON_AddStringToObject(resp, "error", "No instance or solution");
            } else {
                planc_report *rep = NULL;
                planc_status st = planc_move_options(inst, sol, idx, &rep);
                if (st == PLANC_OK && rep) {
                    char *rs = planc_report_to_json(rep);
                    cJSON_AddItemToObject(resp, "result", cJSON_Parse(rs));
                    free(rs);
                } else {
                    cJSON_AddStringToObject(resp, "error", "Invalid item_index");
                }
                planc_free_report(rep);
            }
        } else if (strcmp(method, "apply_move") == 0) {
            if (!inst || !sol) {
                cJSON_AddStringToObject(resp, "error", "No instance or solution");
            } else {
                char *ms = cJSON_PrintUnformatted(params);
                planc_status st = planc_apply_move(inst, sol, ms);
                free(ms);
                if (st == PLANC_OK) {
                    char *sj = planc_solution_to_json(inst, sol);
                    cJSON_AddItemToObject(resp, "result", cJSON_Parse(sj));
                    planc_free_string(sj);
                } else {
                    cJSON *err = cJSON_CreateObject();
                    cJSON_AddNumberToObject(err, "code", -32001);
                    cJSON_AddStringToObject(err, "message", "Move rejected (hard or locked constraint violated)");
                    cJSON_AddItemToObject(resp, "error", err);
                }
            }
        } else if (strcmp(method, "get_solution") == 0) {
            if (inst && sol) {
                char *sj = planc_solution_to_json(inst, sol);
                cJSON_AddItemToObject(resp, "result", cJSON_Parse(sj));
                planc_free_string(sj);
            } else {
                cJSON_AddNullToObject(resp, "result");
            }
        } else if (strcmp(method, "evaluate") == 0) {
            if (inst && sol) {
                planc_report *rep = NULL;
                planc_evaluate(inst, sol, &rep);
                char *rs = planc_report_to_json(rep);
                cJSON_AddItemToObject(resp, "result", cJSON_Parse(rs));
                free(rs);
                planc_free_report(rep);
            } else {
                cJSON *err = cJSON_CreateObject();
                cJSON_AddNumberToObject(err, "code", -32000);
                cJSON_AddStringToObject(err, "message", "No solution loaded");
                cJSON_AddItemToObject(resp, "error", err);
            }
        } else {
            cJSON *err = cJSON_CreateObject();
            cJSON_AddNumberToObject(err, "code", -32601);
            char msg[160];
            snprintf(msg, sizeof(msg), "Unknown method: %s", method);
            cJSON_AddStringToObject(err, "message", msg);
            cJSON_AddItemToObject(resp, "error", err);
        }

        char *out = cJSON_PrintUnformatted(resp);
        printf("%s\n", out);
        fflush(stdout);
        free(out);
        cJSON_Delete(resp);
        cJSON_Delete(req);
    }

    planc_free_solution(sol);
    planc_free_instance(inst);
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        print_help();
        return 2;
    }
    const char *cmd = argv[1];
    if (strcmp(cmd, "--help") == 0 || strcmp(cmd, "-h") == 0 || strcmp(cmd, "help") == 0) {
        print_help();
        return 0;
    }
    if (strcmp(cmd, "version") == 0) {
        printf("planc %s\n", planc_version());
        return 0;
    }
    if (strcmp(cmd, "serve") == 0) {
        return run_serve();
    }

    const char *in_path = NULL;
    const char *out_path = NULL;
    const char *sol_path = NULL;
    const char *warm_path = NULL;
    double time_limit = 30.0;
    long max_iter = 0;
    uint64_t seed = 42;
    int threads = 1;
    int relaxed = 0;
    int meta = 0;
    int prog_jsonl = 0;

    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) { print_help(); return 0; }
        else if (strcmp(argv[i], "--in") == 0 && i + 1 < argc) in_path = argv[++i];
        else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_path = argv[++i];
        else if (strcmp(argv[i], "--solution") == 0 && i + 1 < argc) sol_path = argv[++i];
        else if (strcmp(argv[i], "--warm") == 0 && i + 1 < argc) warm_path = argv[++i];
        else if (strcmp(argv[i], "--time") == 0 && i + 1 < argc) time_limit = atof(argv[++i]);
        else if (strcmp(argv[i], "--max-iter") == 0 && i + 1 < argc) max_iter = atol(argv[++i]);
        else if (strcmp(argv[i], "--seed") == 0 && i + 1 < argc) seed = (uint64_t)strtoull(argv[++i], NULL, 10);
        else if (strcmp(argv[i], "--threads") == 0 && i + 1 < argc) {
            threads = atoi(argv[++i]);
            if (threads != 1) {
                fprintf(stderr, "Note: --threads %d ignore pour reproductibilite (execution mono-thread threads=1).\n", threads);
                threads = 1;
            }
        }
        else if (strcmp(argv[i], "--relaxed") == 0) relaxed = 1;
        else if (strcmp(argv[i], "--meta") == 0 && i + 1 < argc) {
            const char *m = argv[++i];
            meta = (strcmp(m, "lahc") == 0) ? 1 : 0;
        }
        else if (strcmp(argv[i], "--progress") == 0 && i + 1 < argc) {
            if (strcmp(argv[++i], "jsonl") == 0) prog_jsonl = 1;
        }
    }

    if (!in_path) {
        fprintf(stderr, "Missing --in <instance.json>\n");
        return 2;
    }
    size_t in_len = 0;
    char *in_json = read_file_all(in_path, &in_len);
    if (!in_json) {
        fprintf(stderr, "Cannot read %s\n", in_path);
        return 2;
    }

    planc_instance *inst = NULL;
    planc_report *load_err = NULL;
    planc_status lst = planc_instance_load(in_json, in_len, &inst, &load_err);
    free(in_json);
    if (lst != PLANC_OK) {
        if (load_err) {
            char *rs = planc_report_to_json(load_err);
            if (out_path) write_file_all(out_path, rs);
            else fprintf(stderr, "%s\n", rs);
            free(rs);
            planc_free_report(load_err);
        }
        return map_exit_code(lst);
    }

    if (strcmp(cmd, "validate") == 0) {
        planc_report *rep = NULL;
        planc_status st = planc_validate(inst, &rep);
        char *rs = planc_report_to_json(rep);
        if (out_path) write_file_all(out_path, rs);
        else printf("%s\n", rs);
        free(rs);
        planc_free_report(rep);
        planc_free_instance(inst);
        return map_exit_code(st);
    }

    if (strcmp(cmd, "solve") == 0) {
        planc_params prm = {0};
        prm.problem = PLANC_PB_TIMETABLE;
        prm.time_limit_s = time_limit;
        prm.seed = seed;
        prm.threads = threads;
        prm.relaxed = relaxed;
        prm.metaheuristic = meta;
        prm.target_cost = -1.0;
        prm.max_iterations = max_iter;

        planc_solution *warm = NULL;
        if (warm_path) {
            size_t wl = 0;
            char *wj = read_file_all(warm_path, &wl);
            if (wj) {
                planc_solution_load(inst, wj, wl, &warm);
                free(wj);
            }
        }

        planc_solution *sol = NULL;
        planc_status st = planc_solve(inst, &prm, warm, prog_jsonl ? progress_jsonl_cb : NULL, NULL, &sol);
        planc_free_solution(warm);

        if (sol) {
            char *sj = planc_solution_to_json(inst, sol);
            if (out_path) write_file_all(out_path, sj);
            else printf("%s\n", sj);
            planc_free_string(sj);
            planc_free_solution(sol);
        } else if (st == PLANC_E_PROVEN_INFEASIBLE) {
            planc_report *vrep = NULL;
            planc_validate(inst, &vrep);
            char *rs = planc_report_to_json(vrep);
            if (out_path) write_file_all(out_path, rs);
            else fprintf(stderr, "%s\n", rs);
            free(rs);
            planc_free_report(vrep);
        }
        planc_free_instance(inst);
        return map_exit_code(st);
    }

    if (strcmp(cmd, "evaluate") == 0 || strcmp(cmd, "verify") == 0) {
        if (!sol_path) {
            fprintf(stderr, "Missing --solution <solution.json>\n");
            planc_free_instance(inst);
            return 2;
        }
        size_t slen = 0;
        char *sjson = read_file_all(sol_path, &slen);
        if (!sjson) {
            fprintf(stderr, "Cannot read %s\n", sol_path);
            planc_free_instance(inst);
            return 2;
        }
        if (strcmp(cmd, "verify") == 0) {
            planc_report *rep = NULL;
            planc_status st = planc_verify_raw(inst, sjson, slen, &rep);
            free(sjson);
            char *rs = planc_report_to_json(rep);
            if (out_path) write_file_all(out_path, rs);
            else printf("%s\n", rs);
            free(rs);
            planc_free_report(rep);
            planc_free_instance(inst);
            return map_exit_code(st);
        }
        planc_solution *sol = NULL;
        planc_status sst = planc_solution_load(inst, sjson, slen, &sol);
        free(sjson);
        if (sst != PLANC_OK) {
            planc_free_instance(inst);
            return map_exit_code(sst);
        }
        planc_report *rep = NULL;
        planc_status st = planc_evaluate(inst, sol, &rep);
        char *rs = planc_report_to_json(rep);
        if (out_path) write_file_all(out_path, rs);
        else printf("%s\n", rs);
        free(rs);
        planc_free_report(rep);
        planc_free_solution(sol);
        planc_free_instance(inst);
        return map_exit_code(st);
    }

    planc_free_instance(inst);
    return 2;
}
