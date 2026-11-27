# Décisions Ouvertes — Politiques d'Établissement (PlanC)

Ce document recense les questions de politique fonctionnelle non tranchées par le cahier des charges. PlanC adopte le **comportement le plus prudent par défaut** (avertissement explicite et visible, jamais de silence ni de résultat faussement « VALIDATED ») et place chaque politique derrière un réglage ou une constante nommée.

## 1. Étudiant sans aucune inscription d'examen (Étape B)
- **Situation** : Un étudiant déclaré dans `students[]` n'apparaît dans aucune entrée `enrollments[]` active (`sits_exam=true`).
- **Comportement par défaut** : Avertissement visible (`STUDENT_NO_ENROLLMENT`, niveau `warning`) lors de la validation C11 (`planc validate`), empêchant un passage silencieux sans alerte.
- **Réglage / constante** : `PLANC_POLICY_UNENROLLED_ERROR` (ou champ JSON `policies.strict_student_enrollment: true`) pour promouvoir l'avertissement en erreur bloquante (`error`) si l'établissement exige que 100 % des étudiants aient au moins une épreuve.

## 2. Projet vide (aucun service en EDT ou aucune épreuve en Examens) (Étape B)
- **Situation** : Instance sans aucun service (`n_services == 0`) en mode EDT, ou sans aucune épreuve/période en mode Examens.
- **Comportement par défaut** : Avertissement explicite (`EMPTY_PROJECT`, niveau `warning`), et l'issue `outcome` reflète cet avertissement au lieu d'un `VALIDATED` silencieux.
- **Réglage / constante** : `PLANC_POLICY_EMPTY_PROJECT_ERROR` (`policies.reject_empty_project: true`) pour bloquer en erreur stricte si souhaité.

## 3. Identifiants en double (`rooms`, `teachers`, `classes`) (Étape B)
- **Situation** : Deux entrées partagent le même `id` (`j` pour les classes).
- **Décision ouverte** : Faut-il rejeter strictement le fichier (refus net) ou fusionner selon une règle déterministe ?
- **Comportement par défaut** : Signalement explicite `DUPLICATE_ID` (erreur bloquante dans le moteur/import afin d'éviter qu'un doublon n'écrase ou ne masque silencieusement une ressource).
- **Réglage / constante** : Contrôlé par `policies.allow_duplicate_ids` (non activé par défaut).

## 4. Mode fusion Excel : cellules vides et format des jours (Étape E)
- **Situation** : En import Excel incrémental (`replace=false`), une cellule optionnelle vide signifie-t-elle « conserver l'existant » ou « effacer » ? De même pour la tolérance d'écriture des jours (`LUNDI` vs `MON`).
- **Comportement par défaut** : Une cellule vide conserve la valeur existante ; les libellés de jours reconnus (`MON`..`SUN` et `LUNDI`..`DIMANCHE`) sont documentés explicitement dans les rapports d'import.

## 5. Seuils de reproductibilité vs budget temps (Étape G)
- **Situation** : Le moteur garantit la reproductibilité exacte sur une même graine lorsqu'il est borné par nombre d'itérations (`max_iterations`) ; si l'école privilégie une durée murale fixe (`time_limit_s`), la vitesse CPU peut faire varier le nombre d'itérations atteintes.
- **Comportement par défaut** : Mode reproductible activé avec `seed` + plafond déterministe `max_iterations` configurables et affichés dans les rapports exportés.
