#ifndef PLANC_INTERNAL_H
#define PLANC_INTERNAL_H

#include "planc.h"
#include "cJSON.h"
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#define PLANC_MAX_EQUIP 32
#define PLANC_MAX_DAYS  14
#define PLANC_MAX_TEACHERS_PER_SESSION 4
#define PLANC_MAX_ROOM_TYPES 8
#define PLANC_MAX_SERVICE_H 40
#define PLANC_MAX_EXAM_PASSAGES 31
#define PLANC_POLICY_UNENROLLED_STRICT 0
#define PLANC_POLICY_EMPTY_PROJECT_STRICT 0
#define PLANC_POLICY_ALLOW_DUPLICATE_IDS 0

/* ---------- RNG & Timer (rng.c) ---------- */
typedef struct {
    uint64_t s[4];
} planc_rng;

void     planc_rng_seed(planc_rng *rng, uint64_t seed);
uint64_t planc_rng_next(planc_rng *rng);
uint32_t planc_rng_bound(planc_rng *rng, uint32_t bound);
double   planc_rng_double(planc_rng *rng);
double   planc_now_seconds(void);

/* ---------- Constraint Mode & Config ---------- */
typedef enum {
    C_MODE_OFF = 0,
    C_MODE_HARD = 1,
    C_MODE_SOFT = 2
} c_mode_t;

typedef struct {
    char     id[32];
    c_mode_t mode;
    double   weight;
    bool     locked;
    int      param_int;
    double   param_dbl;
    char     param_str[128];
    cJSON   *params_json; /* owned copy if needed */
    cJSON   *scope_json;  /* owned copy if needed */
} constraint_cfg_t;

/* ---------- Time Model ---------- */
typedef struct {
    int start_tick;   /* tick within day: minutes_from_midnight / tick_min */
    int end_tick;
    int half_day;     /* 0 = morning (<13:00), 1 = afternoon */
} grid_slot_t;

typedef struct {
    char id[64];
    grid_slot_t *slots;
    int n_slots;
    int (*breaks)[2]; /* [start_tick, end_tick] */
    int n_breaks;
} time_grid_t;

typedef struct {
    int day;
    int start_tick;
    int end_tick;
    char scope[64]; /* "all" or class/filiere id */
} forbidden_span_t;

/* ---------- Physical Resources ---------- */
typedef struct {
    char id[64];
} building_t;

typedef struct {
    char id[64];
    bool countable;
} equipment_t;

typedef struct {
    char id[64];
    int  building_idx;
    char types[8][32];
    int  n_types;
    int  capacity;
    int  exam_capacity;
    int  equip_qty[PLANC_MAX_EQUIP];
    double cost;
    bool accessible_pmr;
    bool active;
    bool is_combined;
    int *phys_rooms;     /* indices of physical rooms (self if physical, components if combined) */
    int  n_phys_rooms;
    char reserved_for[64];
    char *avail_days[PLANC_MAX_DAYS]; /* string like "1111" or NULL (all 1) */
} room_t;

/* ---------- Pedagogical Hierarchy ---------- */
typedef struct {
    char l[32];
    int  size;
    char *avail_days[PLANC_MAX_DAYS];
} tp_group_t;

typedef struct {
    char k[32];
    int  size;
    char dedicated_room[64];
    tp_group_t *tp_groups;
    int n_tp_groups;
    char *avail_days[PLANC_MAX_DAYS];
} section_t;

typedef struct {
    char j[64];
    char filiere[64];
    char semestre[32];
    int  size;
    int  grid_idx;
    char dedicated_room[64];
    section_t *sections;
    int n_sections;
    char *avail_days[PLANC_MAX_DAYS];
} class_t;

typedef struct {
    int j_idx;
    int k_idx; /* -1 = * */
    int l_idx; /* -1 = * */
    char key[128]; /* "TDI_S5/1/G1" or "API_S1/1/all" */
    int size;
} leaf_t;

typedef struct {
    int j_idx;
    int k_idx; /* -1 = * */
    int l_idx; /* -1 = * */
    int m_idx; /* -1 if whole leaf */
} cohort_follow_t;

typedef struct {
    char id[64];
    int  size;
    cohort_follow_t *follows;
    int n_follows;
} cohort_t;

/* ---------- Teachers & Subjects & Services ---------- */
typedef struct {
    char id[64];
    char name[128];
    bool is_vacataire;
    int  max_day_min;
    int  max_week_min;
    int  max_consecutive;
    int  max_days;
    bool can_invigilate;
    int  invig_quota_session;
    int  invig_quota_day;
    char preferred_building[64];
    char preferred_room[64];
    char *avail_days[PLANC_MAX_DAYS]; /* '1','0','2' per slot */
    char *wishes_days[PLANC_MAX_DAYS]; /* '0','1','2' */
} teacher_t;

typedef struct {
    char m[64];
    char name[128];
    double coef;
    int max_per_day;
    int spread_min_days;
} subject_t;

typedef struct {
    char id[64];
    int  j_idx;
    int  k_idx; /* -1 = * */
    int  l_idx; /* -1 = * */
    int  m_idx;
    int  teachers[PLANC_MAX_TEACHERS_PER_SESSION];
    int  n_teachers;
    int *cand_teachers;
    int  n_cand_teachers;
    int  num_teachers_req;
    char kind[16]; /* CM, TD, TP */
    int  H;
    int  duration_min;
    char room_types[8][32];
    int  n_room_types;
    int  equip_req[PLANC_MAX_EQUIP];
    int  size; /* computed E_u */
    bool same_room;
    bool same_teacher;
} service_t;

typedef struct {
    int service_idx;
    int occurrence; /* 1-based, 0 = all */
    int day;        /* -1 if not locked */
    int start_tick; /* -1 if not locked */
    int room_idx;   /* -1 if not locked */
    int teacher_idx;/* -1 if not locked */
} lock_spec_t;

typedef enum {
    LINK_SIMULTANEOUS = 0,
    LINK_NEVER_SIMULTANEOUS = 1,
    LINK_PRECEDENCE = 2
} link_kind_t;

typedef struct {
    link_kind_t kind;
    int svc_a;
    int occ_a; /* 0 = any */
    int svc_b;
    int occ_b;
} service_link_t;

/* ---------- Exams Data Structures ---------- */
typedef struct {
    char id[64];
    char date[16];
    int  day_idx; /* index within distinct ordered exam dates */
    int  start_tick;
    int  end_tick;
    int  duration_min;
} exam_period_t;

typedef struct {
    char id[64];
    char name[128];
    char class_id[64];
    char section_id[32];
    char tp_group_id[32];
    bool has_adjustment;
    double adjustment_factor; /* e.g. 1.333333 */
    bool pmr;
} student_t;

typedef struct {
    char id[64];
    char m_id[64];
    char j_id[64];
    char kind[24]; /* written, tp, oral, computer */
    int  duration_min;
    char room_types[8][32];
    int  n_room_types;
    int  equip_req[PLANC_MAX_EQUIP];
    bool divisible;
    int  passages;
    int  responsible_teacher_idx;
    int  invig_req_override;
    double coef;
    char shared_group_id[64]; /* EH-08 */
    int *allowed_periods;
    int  n_allowed_periods;
} exam_t;

typedef struct {
    char id[128]; /* e.g. "TDI_S5_OPD#1" */
    int  exam_idx;
    int  passage; /* 1-based */
    bool is_adjustment;
    int  linked_main_event; /* -1 if main */
    int  duration_min;
    bool requires_pmr;
    int *students; /* dense student indices */
    int  n_students;
    int *jury_teachers;
    int  n_jury;
} exam_event_t;

typedef struct {
    int student_idx;
    int exam_idx;
    int event_idx;
    bool sits_exam;
} enrollment_t;

typedef struct {
    int kind; /* 0=same_period, 1=never_same, 2=before */
    int exam_a;
    int exam_b;
} exam_link_t;

typedef struct {
    int teacher_idx;
    int room_idx;
    int day_idx;
    int start_tick;
    int end_tick;
} edt_busy_t;

/* ---------- Session Item (Timetable Unrolled Occurrence) ---------- */
typedef struct {
    int  day;
    int  slot_idx;
    int  start_tick;
    int  end_tick;
    int  room_idx;
    double base_cost;
} tt_domain_opt_t;

typedef struct {
    int service_idx;
    int occurrence; /* 1..H */
    int grid_idx;
    int duration_ticks;
    int *leaves; /* indices in inst->leaves covered by this session's public u */
    int  n_leaves;
    int *cohorts; /* indices in inst->cohorts that follow this (u,m) */
    int  n_cohorts;
    int  lock_day;
    int  lock_tick;
    int  lock_room;
    tt_domain_opt_t *dom;
    int  n_dom;
} tt_item_t;

/* ---------- Report & Diagnostics ---------- */
typedef struct {
    char level[16]; /* "error", "warning", "info" */
    char code[64];
    char message[512];
    char constraint[32];
    double cost;
    char entities[256];
    char where[128];
} report_msg_t;

struct planc_report {
    char outcome[48]; /* SOLVED_OPTIMAL, SOLVED_FEASIBLE, PROVEN_INFEASIBLE, NO_SOLUTION_FOUND, RELAXED_INVALID, VALIDATED */
    bool valid;
    bool optimal;
    bool engine_agrees;
    char stop_reason[48];
    long hard_violations;
    long locked_violations;
    double soft_cost;
    double engine_reported_soft;
    long   engine_reported_hard;
    report_msg_t *msgs;
    int n_msgs;
    int cap_msgs;
    /* Per-constraint breakdown */
    struct {
        char id[32];
        double engine_cost;
        double verifier_cost;
    } *c_breakdown;
    int n_breakdown;
    /* Exam seating check */
    int students_without_room;
    int students_in_several_rooms;
    int students_not_enrolled;
    int count_mismatches;
    int rooms_over_capacity;
    /* Optional move_options JSON payload */
    cJSON *extra_json;
};

/* ---------- Instance ---------- */
struct planc_instance {
    planc_problem problem;
    char schema_version[32];
    char institution[128];
    char period_name[128];

    int  tick_minutes;
    char days[PLANC_MAX_DAYS][16];
    int  n_days;

    time_grid_t *grids;
    int n_grids;

    forbidden_span_t *forbidden;
    int n_forbidden;

    building_t *buildings;
    int n_buildings;
    int *travel_matrix; /* n_buildings x n_buildings */

    equipment_t equipment[PLANC_MAX_EQUIP];
    int n_equipment;

    room_t *rooms;
    int n_rooms;

    class_t *classes;
    int n_classes;

    leaf_t *leaves;
    int n_leaves;

    cohort_t *cohorts;
    int n_cohorts;

    teacher_t *teachers;
    int n_teachers;

    subject_t *subjects;
    int n_subjects;

    service_t *services;
    int n_services;

    lock_spec_t *locks;
    int n_locks;

    service_link_t *links;
    int n_links;

    constraint_cfg_t *constraints;
    int n_constraints;

    /* Default params from JSON */
    planc_params default_params;

    /* Timetable unrolled items */
    tt_item_t *tt_items;
    int n_tt_items;

    /* Critical instants Theta* (global ticks: day * ticks_per_day + tick) */
    int *crit_ticks;
    int  n_crit_ticks;
    int  ticks_per_day;

    /* Exam entities */
    int    n_exam_days;
    int    cap_exam_days;
    char (*exam_dates)[16];
    exam_period_t *periods;
    int    n_periods;
    double exam_capacity_ratio;
    int    invig_ratio;       /* rho */
    int    invig_min_per_room;/* sigma */
    int    retake_delay_days;
    char   session_start_date[16];
    char   normal_session_end_date[16];

    student_t *students;
    int n_students;

    exam_t *exams;
    int n_exams;

    exam_event_t *events;
    int n_events;

    enrollment_t *enrollments;
    int n_enrollments;

    exam_link_t *exam_links;
    int n_exam_links;

    edt_busy_t *edt_busy;
    int n_edt_busy;

    /* Policy toggles (documented in docs/DECISIONS_OUVERTES.md) */
    bool strict_student_enrollment;
    bool reject_empty_project;
    bool allow_duplicate_ids;

    /* Cancellation flag (thread-safe via volatile/atomic) */
    volatile int cancel_requested;

    /* Retained raw JSON for independent verifier */
    char *raw_json;
    size_t raw_json_len;
};

/* ---------- Solution ---------- */
typedef struct {
    int item_idx;
    int day;
    int slot_idx;
    int start_tick;
    int end_tick;
    int room_idx;
    int teachers[PLANC_MAX_TEACHERS_PER_SESSION];
    int n_teachers;
} tt_assign_t;

typedef struct {
    int event_idx;
    int period_idx; /* -1 if unscheduled */
    int *room_counts; /* length inst->n_rooms */
    int *room_invig;  /* flat [n_rooms * max_invig] or dynamic lists below */
} exam_event_assign_t;

typedef struct {
    int student_idx;
    int event_idx;
    int room_idx;
    int seat_num;
} seating_entry_t;

typedef struct {
    int period_idx;
    int room_idx;
    int teacher_idx;
} invig_entry_t;

struct planc_solution {
    planc_problem problem;
    uint64_t seed;
    double elapsed_s;
    double time_limit_s;
    long iterations;
    long max_iterations;
    int threads;
    char outcome[48];
    bool valid;
    bool optimal;
    char stop_reason[48];
    long hard_violations;
    long locked_violations;
    double soft_cost;

    /* Timetable assignments (length inst->n_tt_items) */
    tt_assign_t *tt_assign;
    int n_tt_assign;

    /* Exam assignments */
    int *ev_period; /* length inst->n_events, -1 = unscheduled */
    seating_entry_t *seating;
    int n_seating;
    invig_entry_t *invig;
    int n_invig;

    /* Breakdown & violations from engine */
    planc_report *eval_report;
    planc_report *verify_report;
};

/* ---------- Internal Helpers ---------- */
planc_report *planc_report_new(void);
void planc_report_add(planc_report *r, const char *level, const char *code,
                      const char *constraint, double cost,
                      const char *entities, const char *where, const char *msg);

const constraint_cfg_t *planc_get_constraint(const planc_instance *inst, const char *id);
c_mode_t planc_constraint_mode(const planc_instance *inst, const char *id, c_mode_t def_mode);
double   planc_constraint_weight(const planc_instance *inst, const char *id, double def_weight);
int      planc_constraint_param_int(const planc_instance *inst, const char *id, const char *key, int def_val);
double   planc_constraint_param_dbl(const planc_instance *inst, const char *id, const char *key, double def_val);

int  planc_parse_hhmm(const char *hhmm);
void planc_format_hhmm(int minutes, char *buf, size_t cap);
int  planc_iso_weekday_idx(const planc_instance *inst, const char *date_str);
int  planc_find_room(const planc_instance *inst, const char *id);
int  planc_find_teacher(const planc_instance *inst, const char *id);
int  planc_find_class(const planc_instance *inst, const char *j);
int  planc_find_subject(const planc_instance *inst, const char *m);
int  planc_find_service(const planc_instance *inst, const char *id);

bool planc_teacher_avail_at(const planc_instance *inst, int t_idx, int day, int slot_idx, int *wish_pen);
bool planc_room_avail_at(const planc_instance *inst, int r_idx, int day, int slot_idx);
bool planc_leaf_avail_at(const planc_instance *inst, int leaf_idx, int day, int slot_idx);
bool planc_span_teacher_avail(const planc_instance *inst, int t_idx, int grid_idx, int day, int t0, int t1, int *wish_pen);
bool planc_span_room_avail(const planc_instance *inst, int r_idx, int grid_idx, int day, int t0, int t1);
bool planc_span_leaf_avail(const planc_instance *inst, int leaf_idx, int grid_idx, int day, int t0, int t1);
bool planc_intervals_overlap(int a1, int b1, int a2, int b2);

/* Validation & Diagnostics */
planc_status planc_validate_internal(const planc_instance *inst, planc_report *rep);

/* Solvers */
planc_status planc_solve_timetable(planc_instance *inst, const planc_params *prm,
                                   const planc_solution *warm_start,
                                   planc_progress_cb cb, void *user,
                                   planc_solution **out);
planc_status planc_solve_exams(planc_instance *inst, const planc_params *prm,
                               const planc_solution *warm_start,
                               planc_progress_cb cb, void *user,
                               planc_solution **out);

/* Evaluation & Interactive moves */
planc_status planc_evaluate_timetable(const planc_instance *inst, const planc_solution *sol, planc_report *rep);
planc_status planc_evaluate_exams(const planc_instance *inst, const planc_solution *sol, planc_report *rep);
planc_status planc_move_options_tt(const planc_instance *inst, const planc_solution *sol, int item_idx, planc_report *rep);
planc_status planc_move_options_ex(const planc_instance *inst, const planc_solution *sol, int ev_idx, planc_report *rep);
planc_status planc_apply_move_tt(const planc_instance *inst, planc_solution *sol, const cJSON *mv);
planc_status planc_apply_move_ex(const planc_instance *inst, planc_solution *sol, const cJSON *mv);

/* Independent Verifier */
planc_status planc_verify_independent(const planc_instance *inst, const planc_solution *sol, planc_report **out);

#endif /* PLANC_INTERNAL_H */
