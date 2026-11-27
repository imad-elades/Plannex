# Journal des Correctifs — PlanC (Étapes A à G)

## Étape A — Crashs, sécurité mémoire, parsing JSON, limites & CLI (`planc`)
- **Correctifs moteur C** ([internal.h](engine/src/internal.h), [json_io.c](engine/src/json_io.c), [main.c](engine/src/main.c), [tt_solver.c](engine/src/tt_solver.c), [exam_solver.c](engine/src/exam_solver.c), [planc.h](engine/include/planc.h)) :
  - Validation stricte de `services[].H` (`1 <= H <= PLANC_MAX_SERVICE_H (40)`) et `duration_min` (`1..720`) ; bornes `min=1` / `max=40` ajoutées côté UI ([DataViews.tsx](frontend/src/components/DataViews.tsx)).
  - Dimensionnement exact + `realloc` dynamique de `inst->events` sur le total réel de passages (`1 <= passages <= PLANC_MAX_EXAM_PASSAGES (31)`), corrigeant le dépassement de tas à `94 × 31 = 2914` événements.
  - Suppression du plafond figé à `64` dates d'examen : `inst->exam_dates` alloué dynamiquement (`realloc`), supportant `70+` dates sans troncature ni crash.
  - Contrôles stricts de type et présence sur toutes les lectures JSON (`root` objet, `links` sans `service` -> `PLANC_E_SCHEMA` sans SEGV, types non-texte dans `breaks_not_crossable`, `travel_minutes`, `room_combinations`, `services.n`, `room_types`, `allowed_periods`).
  - Plus aucune troncature silencieuse : dépassements de `PLANC_MAX_DAYS (14)`, `PLANC_MAX_EQUIP (32)`, `PLANC_MAX_TEACHERS_PER_SESSION (4)`, `PLANC_MAX_ROOM_TYPES (8)`, `PLANC_MAX_EXAM_PASSAGES (31)` et lignes > `64 MiB` dans `serve` renvoient une erreur explicite nommant la limite.
  - `main.c serve` : `load` sans `params` objet renvoie JSON-RPC `-32602` (plus de SEGV), méthode inconnue renvoie `-32601`, et `load` invalide renvoie une erreur.
  - `main.c` / solveurs : ajout de `--help`, avertissement explicite si `--threads > 1`, documentation claire de `--time <= 0`, et respect de `--seed 0` (non réécrite en `42`).
- **Tests vérifiés** :
  - `planc_tests.exe` (Debug + MSVC ASan `/fsanitize=address` & Release) : `35/35` tests réussis (dont `94 × 31` passages sous ASan, `H=-5`, `links` sans `service`, types invalides, `70` dates d'examen, `seed=0`, et boucle fuzz JSON tronqués/malformés).
  - `python backend/tests/test_step_a.py` : `--help` et JSON-RPC `serve` passent.
  - `python backend/tests/test_e2e.py` : suite E2E existante passe intégralement.

## Étape B — Validation des données, références orphelines, doublons & UI (`validate.c`, `json_io.c`, backend, React)
- **Couverture inscriptions (T-15) & Projet vide** ([internal.h](engine/src/internal.h), [json_io.c](engine/src/json_io.c), [validate.c](engine/src/validate.c)) :
  - Étudiants sans inscription active (`STUDENT_NO_ENROLLMENT`) et projet sans service/épreuve (`EMPTY_PROJECT`) émettent un avertissement visible (`VALIDATED_WITH_WARNINGS`) par défaut, avec réglages `policies.strict_student_enrollment` / `policies.reject_empty_project` documentés dans [docs/DECISIONS_OUVERTES.md](docs/DECISIONS_OUVERTES.md).
  - Aucune suppression silencieuse d'inscriptions ou verrous orphelins dans [instance_builder.py](backend/instance_builder.py) ; détection stricte de `UNKNOWN_REFERENCE`, `SERVICE_NO_TEACHER` et `DUPLICATE_ID` (`rooms`, `classes`, `teachers`, `subjects`, `services`, `exams`, `students`).
- **Diagnostics précis** :
  - `ROOM_DOMAIN_EMPTY` détaille la cause exacte (durée/ticks incompatibles avec la grille, coupure de pause, créneau interdit `H-12`, indisponibilité salle/enseignant/groupe). `TEACHER_OVERLOADED` (`H-14`) préservé inchangé.
  - Messages d'erreur [excel_io.py](backend/excel_io.py) citent explicitement `Feuille '...', ligne ...`.
  - [DataViews.tsx](frontend/src/components/DataViews.tsx), [DashboardView.tsx](frontend/src/components/DashboardView.tsx), [GenerateView.tsx](frontend/src/components/GenerateView.tsx) : confirmations & blocage de suppression orpheline sur salle/classe/enseignant, champs obligatoires vides par défaut + durée alignée sur la grille à l'ajout d'un module, aide `+33 %` tiers-temps et titres de diagnostic non trompeurs (`EVENT_DOES_NOT_FIT_PERIOD`).
- **Tests vérifiés** :
  - `planc_tests.exe` (ASan & Release) : `42/42` tests passés (B1..B5).
  - `npm run build` + `test_step_a.py` + `test_e2e.py` : tous passés.

## Étape C — Intégrité du vérificateur indépendant (`verify.c`, `verifier.py`) et `EH-16`
- **Vérificateur C11 indépendant renforcé** ([verify.c](engine/src/verify.c)) :
  - Refus explicite avec code précis sur toute solution falsifiée : durée `<= 0` (`INVALID_DURATION`), discordance de durée EDT (`H01_DURATION_MISMATCH`), jour inconnu (`UNKNOWN_DAY`), salle inconnue (`UNKNOWN_ROOM`), service inconnu (`UNKNOWN_SERVICE`), classe/enseignant inconnus (`UNKNOWN_CLASS`, `UNKNOWN_TEACHER`), période d'examen absente ou hors session (`EH03_INVALID_PERIOD`), dépassement fin de période (`EH03_EXCEEDS_PERIOD`), et indisponibilité responsable sur le vrai jour de semaine (`EH16_RESP_UNAVAIL`).
  - Ajout du champ `verification_scope` dans le rapport JSON pour afficher exactement les règles contrôlées.
- **Correctif `EH-16` côté solveur d'examens** ([json_io.c](engine/src/json_io.c), [exam_solver.c](engine/src/exam_solver.c)) :
  - Conversion explicite de `period.date` (`YYYY-MM-DD`) en jour réel de semaine ISO (`planc_iso_weekday_idx`, 0=Lundi..6=Dimanche) au lieu d'utiliser `day_idx` comme jour de semaine.
  - Vérification de **toutes** les plages horaires chevauchées par la période (sur grille `grid_ids[0]` ou 4 créneaux par défaut), et pas uniquement la première plage.
- **Vérificateur Python & UI** ([verifier.py](backend/verifier.py), [GenerateView.tsx](frontend/src/components/GenerateView.tsx)) :
  - Couverture étendue dans `verifier.py` (`H-01..H-28` de structure/durée/références/capacités/disponibilités et `EH-01..EH-16` de périodes/capacités/salles/AJAC/EH-16) et mention explicite du périmètre `VERIFIED_OK` dans l'interface React et les rapports.
- **Tests vérifiés** :
  - `planc_tests.exe` (Debug + MSVC ASan & Release) : `50/50` tests passés (`C1`..`C3b`, solutions falsifiées + cas `EH-16` A et B).
  - `python backend/tests/test_step_c.py` + `test_step_a.py` + `test_e2e.py` + `npm run build` : tous passés.

## Étape D — Examens : calendrier dynamique & déplacements cohérents (`exam_solver.c`, `tt_solver.c`, `main.c`, `engine_client.py`, `ExamsResultsView.tsx`)
- **Calendrier d'examens dynamique** ([ExamsResultsView.tsx](frontend/src/components/ExamsResultsView.tsx)) :
  - Remplacement des 3 colonnes fixes (`08:30`, `11:00`, `14:30`) par des colonnes triées générées dynamiquement depuis `exam_sessions[].periods` et `solution.events[].period` (affichant les créneaux `17:00` ou tout horaire personnalisé) ; distinction visuelle des options `"orange"`.
- **Déplacement groupé & atomique** ([exam_solver.c](engine/src/exam_solver.c), [tt_solver.c](engine/src/tt_solver.c), [main.c](engine/src/main.c), [engine_client.py](backend/engine_client.py), [main.py](backend/main.py)) :
  - `planc_move_options_ex` et `planc_apply_move_ex` déplacent désormais l'événement principal avec tous ses événements d'aménagement `1/3 temps` liés (`linked_main_event`) et évaluent `EH-02`, `EH-03`, `EH-12`, `EH-13..EH-16` et capacité/surveillance ensemble.
  - Rollback atomique dans `planc_apply_move_ex` et `planc_apply_move_tt` si la vérification indépendante refuse (aucune corruption de `sol`), plus construction paresseuse de `it->dom` après `load_solution`.
  - Ajout de la méthode JSON-RPC `load_solution` dans `planc serve` et raccordement de `/api/solutions/{id}/move-options` et `/api/solutions/{id}/apply-move` directement sur le moteur C (cohérence `H-28` / `EH-16` / `EH-02`).
- **Tests vérifiés** :
  - `planc_tests.exe` (Debug + ASan & Release) : `61/61` tests passés (`D1`, `D2`).
  - `python backend/tests/test_step_d.py` + `test_step_c.py` + `test_step_a.py` + `test_e2e.py` + `npm run build` : tous passés.

## Étape E — Import Excel & API `/import-plan` (`excel_io.py`, `main.py`)
- **Fusion Excel sans écrasement ni perte des zéros** ([excel_io.py](backend/excel_io.py)) :
  - Mode fusion (`replace=False`) préserve désormais les attributs existants non présents dans les colonnes importées (`rooms.equipment`, `reserved_for`, `cost`, `teachers.max_consecutive`, `invig_quota_session`, `invig_quota_day`, `preferred_modules`, `availability`, `wishes`, `classes.dedicated_room`, etc.).
  - Suppression des replis `or` qui transformaient un `0` explicite en valeur par défaut (`max_day_min=0`, `coef=0`, `H`, `duration_min`, `adjustment_factor`).
  - Marquage explicite `[EXEMPLE]` des lignes exemples dans `modele_import.xlsx` + ignorance automatique à l'import avec mention claire (n'ajoute plus d'enseignant fantôme `48 -> 49`), tout en conservant `modele_import.xlsx` valide et importable.
  - Normalisation documentée des jours (`MON..SAT` et alias français `Lundi..Samedi`) avec erreur explicite citant feuille et numéro réel de ligne Excel (sans décalage dû aux lignes vides).
- **Endpoint `/api/projects/import-plan`** ([main.py](backend/main.py)) :
  - Validation de schéma stricte retournant `400` clair au lieu de `500` sur JSON `.plan` malformé.
- **Tests vérifiés** :
  - `python backend/tests/test_step_e.py` + `test_step_d.py` + `test_step_c.py` + `test_step_a.py` + `test_e2e.py` + `planc_tests.exe` (`61/61`) : tous passés.

## Étape F — Exports PDF/XLSX/ICS, coordonnées réelles, lanceur & suppression projet (`exports.py`, `demo_projects.py`, `App.tsx`, `DashboardView.tsx`, `Lancer_Plannex.bat`)
- **PDF d'émargement complet** ([exports.py](backend/exports.py)) :
  - Suppression de la troncature `[:400]` sur `export_exams_pdf(..., doc_type="seating")` et pagination structurée par `(épreuve, salle)` afin d'imprimer l'intégralité des affectations (3 188+ places).
- **Export ICS conforme RFC 5545** ([exports.py](backend/exports.py)) :
  - Suppression de la semaine figée `20261005` et du domaine statique : calcul dynamique du lundi de référence depuis `time.start_date` ou l'année universitaire, ajout de `DTSTAMP`, `X-WR-TIMEZONE` et `DTSTART;TZID=...`.
- **XLSX 31 caractères & grilles 5+ créneaux** ([exports.py](backend/exports.py)) :
  - `_unique_sheet_name` nettoie tous les caractères interdits Excel (`: \ / ? * [ ] '`) dans la limite de 31 caractères.
  - Suppression du découpage `slots[:4]` dans `_slots_for_class` pour exporter le 5e créneau et suivants dans les matrices PDF et Excel.
- **Données de coordonnateurs** ([exports.py](backend/exports.py), [demo_projects.py](backend/demo_projects.py)) :
  - Suppression des e-mails inventés et du repli `scolarite@etablissement.ma` : n'affiche que les coordonnées saisies par l'utilisateur (et marque explicitement les exemples démo).
- **Suppression de projet React & lanceur** ([App.tsx](frontend/src/App.tsx), [DashboardView.tsx](frontend/src/components/DashboardView.tsx), [Lancer_Plannex.bat](Lancer_Plannex.bat), [requirements.txt](backend/requirements.txt)) :
  - `loadListAndProject` bascule automatiquement sur le projet restant quand le projet actif est supprimé (plus de 404 après DELETE) ; `pillow` vérifié et listé dans les dépendances.
- **Tests vérifiés** :
  - `python backend/tests/test_step_f.py` + `test_step_e.py` + `test_step_d.py` + `test_step_c.py` + `test_step_a.py` + `test_e2e.py` + `npm run build` : tous passés (`Lancer_Plannex.bat` vérifié par revue statique + test `test_step_f.py`).

## Étape G — Reproductibilité `--max-iter`, sécurité CORS/bornes, constantes & benchmark x5
- **Mode déterministe `--max-iter` / `max_iterations`** ([planc.h](engine/include/planc.h), [internal.h](engine/src/internal.h), [main.c](engine/src/main.c), [tt_solver.c](engine/src/tt_solver.c), [exam_solver.c](engine/src/exam_solver.c), [json_io.c](engine/src/json_io.c), [engine_client.py](backend/engine_client.py), [GenerateView.tsx](frontend/src/components/GenerateView.tsx)) :
  - Ajout du paramètre déterministe `max_iterations` (`--max-iter`), indépendant de la vitesse CPU, enregistré dans `solution.engine` (`seed`, `iterations`, `max_iterations`, `time_limit_s`, `stop_reason`) et affiché dans les pieds de page PDF ([exports.py](backend/exports.py)).
- **Constantes nommées & sécurité serveur** ([exports.py](backend/exports.py), [main.py](backend/main.py)) :
  - Extraction de `DEFAULT_TT_SLOTS`, `DEFAULT_EX_SLOTS` et `CONSOLIDATED_BLOCK_MIN_THRESHOLD_MIN`.
  - Restriction CORS aux origines locales configurables (`PLANC_CORS_ORIGINS` ou `localhost`/`127.0.0.1`, fin de `allow_origins=["*"]`) et validation stricte des bornes sur `/solve` (`0.1 <= time_limit_s <= 600.0`, `seed >= 0`, `0 <= max_iterations <= 10_000_000`).
- **Benchmark 1x vs 5x & optimisation ciblée** ([exam_solver.c](engine/src/exam_solver.c)) :
  - Benchmark avant optimisation (`time_limit_s=1.0`) : EDT 1x (`116` services) = `1.12s` (`eng=1.00s`, valide) ; EDT 5x (`580` services) = `1.23s` (`eng=1.00s`) ; Examens 1x (`94` épreuves) = `1.33s` (`eng=1.00s`, valide) ; Examens 5x (`470` épreuves) = `19.68s`–`21.47s` (`eng=11.23s`–`13.10s`).
  - Optimisation de `build_conflict_matrix` (indexation étudiant -> épreuves) et de `eval_exams_period_only_fast` (liste CSR creuse + `ev_deg` précalculé), réduisant Examens 5x à `15.46s` mur / `7.33s` moteur (-44 % côté solveur ; DSATUR Phase 1 et `verify` restent quadratiques sur très grandes instances > 5x).
- **Tests vérifiés** :
  - `planc_tests.exe` (Debug + MSVC ASan & Release) : `61/61` tests passés.
  - `python backend/tests/test_step_g.py` (déterminisme `--max-iter`, métadonnées PDF, CORS/bornes, résolution à `70` dates d'examen) + `test_step_a..f.py` + `test_e2e.py` + `npm run build` : tous passés.






