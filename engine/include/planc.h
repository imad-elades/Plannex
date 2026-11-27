#ifndef PLANC_H
#define PLANC_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct planc_instance planc_instance;
typedef struct planc_solution planc_solution;
typedef struct planc_report   planc_report;

typedef enum {
    PLANC_OK = 0,
    PLANC_E_PARSE = 1,
    PLANC_E_SCHEMA = 2,
    PLANC_E_REF = 3,
    PLANC_E_PROVEN_INFEASIBLE = 4,   /* infaisabilite PROUVEE (certificat) */
    PLANC_E_NO_SOLUTION = 5,         /* aucune solution valide trouvee : PAS une preuve */
    PLANC_E_CANCELLED = 6,
    PLANC_E_NOMEM = 7,
    PLANC_E_INTERNAL = 8,
    PLANC_E_VERIFY_FAILED = 9
} planc_status;

typedef enum {
    PLANC_PB_TIMETABLE = 0,
    PLANC_PB_EXAMS = 1
} planc_problem;

typedef struct {
    planc_problem problem;
    double   time_limit_s;      /* <= 0 : budget par defaut (20s EDT / 15s examens) + arret a convergence */
    uint64_t seed;
    int      threads;           /* 1 = reproductible (le solveur C11 reste mono-thread) */
    int      relaxed;           /* 1 = autoriser non placees / dures (penalisees), JAMAIS EH-02 */
    int      metaheuristic;     /* 0 = recuit simule (SA), 1 = LAHC */
    int      stop_at_feasible;  /* 1 = s'arreter des 0 violation dure */
    double   target_cost;       /* s'arreter si cout <= cible (-1 = ignorer) */
    long     max_iterations;    /* > 0 = arret deterministe exact apres N iterations (independant du CPU) */
} planc_params;

typedef struct {
    const char *phase;          /* "validate", "construct", "repair", "optimize", "rooms", "invigilators" */
    double elapsed_s;
    long   hard_violations;
    double soft_cost;
    double best_soft_cost;
    long   iterations;
} planc_progress;

typedef void (*planc_progress_cb)(const planc_progress *p, void *user);

planc_status planc_instance_load(const char *json, size_t len,
                                 planc_instance **out, planc_report **err);
planc_status planc_validate(const planc_instance *inst, planc_report **out);
planc_status planc_solve(planc_instance *inst, const planc_params *prm,
                         const planc_solution *warm_start,
                         planc_progress_cb cb, void *user,
                         planc_solution **out);
void         planc_cancel(planc_instance *inst);
planc_status planc_solution_load(const planc_instance *inst, const char *json, size_t len,
                                 planc_solution **out);
planc_status planc_evaluate(const planc_instance *inst, const planc_solution *sol,
                            planc_report **out);
planc_status planc_verify(const planc_instance *inst, const planc_solution *sol,
                          planc_report **out);
planc_status planc_verify_raw(const planc_instance *inst, const char *sol_json, size_t len,
                              planc_report **out);
planc_status planc_move_options(const planc_instance *inst, const planc_solution *sol,
                                int item_index, planc_report **out);
planc_status planc_apply_move(planc_instance *inst, planc_solution *sol,
                              const char *move_json);
char        *planc_solution_to_json(const planc_instance *inst, const planc_solution *sol);
char        *planc_report_to_json(const planc_report *rep);
void         planc_free_instance(planc_instance *inst);
void         planc_free_solution(planc_solution *sol);
void         planc_free_report(planc_report *rep);
void         planc_free_string(char *s);
const char  *planc_version(void);

#ifdef __cplusplus
}
#endif

#endif /* PLANC_H */
