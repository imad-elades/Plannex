<a id="readme-top"></a>

<div align="center">

[![Licence][license-shield]][license-url]
[![Moteur C11][c11-shield]][c11-url]
[![FastAPI][fastapi-shield]][fastapi-url]
[![React][react-shield]][react-url]
[![Tests][tests-shield]](#tests--vérification)

<br />

<a href="https://github.com/imad-elades/Plannex">
  <img src="docs/assets/plannex-logo.svg" alt="Plannex Logo" width="96" height="96" />
</a>

<h3 align="center">Plannex</h3>

<p align="center">
  Plateforme générique d'ordonnancement académique (Emplois du Temps &amp; Examens) propulsée par un moteur combinatoire C11, FastAPI et React 19.
  <br />
  <a href="#utilisation"><strong>Explorer les captures &amp; usages »</strong></a>
  <br />
  <br />
  <a href="#vidéo-explicative--démonstration">🎬 Vidéo explicative (Démo HD)</a>
  &middot;
  <a href="#démarrage-rapide">Démarrage rapide</a>
  &middot;
  <a href="https://plannex1.vercel.app/">🌐 Site en ligne</a>
  &middot;
  <a href="https://github.com/imad-elades/Plannex/issues/new?labels=bug">Signaler un bug</a>
  &middot;
  <a href="https://github.com/imad-elades/Plannex/issues/new?labels=enhancement">Proposer une fonctionnalité</a>
</p>

</div>

---

<details>
  <summary>Table des matières</summary>
  <ol>
    <li>
      <a href="#à-propos-du-projet">À propos du projet</a>
      <ul>
        <li><a href="#construit-avec">Construit avec</a></li>
      </ul>
    </li>
    <li><a href="#vidéo-explicative--démonstration">Vidéo explicative &amp; Démonstration</a></li>
    <li>
      <a href="#démarrage-rapide">Démarrage rapide</a>
      <ul>
        <li><a href="#prérequis">Prérequis</a></li>
        <li><a href="#installation">Installation</a></li>
        <li><a href="#lancement-de-lapplication">Lancement de l'application</a></li>
        <li><a href="#déploiement-sur-vercel">Déploiement sur Vercel</a></li>
      </ul>
    </li>
    <li><a href="#utilisation">Utilisation &amp; Captures d'écran</a></li>
    <li><a href="#jeux-de-démonstration--conformité-cndp">Jeux de démonstration &amp; Conformité CNDP</a></li>
    <li><a href="#tests--vérification">Tests &amp; Vérification</a></li>
    <li><a href="#feuille-de-route">Feuille de route</a></li>
    <li><a href="#contribuer">Contribuer</a></li>
    <li><a href="#licence">Licence</a></li>
    <li><a href="#contact">Contact</a></li>
    <li><a href="#remerciements">Remerciements</a></li>
  </ol>
</details>

---

## À propos du projet

<div align="center">
  <img src="docs/screenshots/dashboard.png" alt="Tableau de bord Plannex" width="95%" />
</div>

**Plannex** automatise la génération, la vérification mathématique et l'ajustement interactif des **emplois du temps hebdomadaires (EDT)** et des **sessions d'examens** pour tout établissement d'enseignement supérieur (écoles d'ingénieurs, facultés, instituts multi-cycles).

### Points forts

- **Moteur d'optimisation C11 haute performance (`engine/`)** : recuit simulé (SA), LAHC (Late Acceptance Hill Climbing), coloration DSATUR pour les examens, support multi-grilles à la granularité des ticks (ex. `1h30` cycle préparatoire &amp; `3h45` pause incluse en cycle ingénieur) et arrêt déterministe configurable (`--seed` + `--max-iter` ou `--time`).
- **Vérificateur indépendant (`planc verify` &amp; `verifier.py`)** : recontrôle complet hors solveur des contraintes dures (`H-01..H-28`, `EH-01..EH-16`), avec affichage explicite du périmètre `VERIFIED_OK`.
- **Invariant AJAC verrouillé (`EH-02`)** : aucun chevauchement d'épreuves pour un même étudiant (y compris entre semestres différents), même en mode relâché diagnostique.
- **Aménagements PMR &amp; Tiers-temps (`+33 %`)** : gestion native des événements liés (`main` + `adjustment`), affectation nominative des places et surveillances.
- **Import / Export complet** : classeur modèle Excel à 12 onglets avec marqueurs `[EXEMPLE]` et mode fusion non destructif, exports **PDF matriciel** (avec logo de l'établissement et coordonnateur par filière), **Excel (`.xlsx`)**, **CSV**, **iCalendar (`.ics`)** conforme RFC 5545, lot **ZIP** et pseudonymisation RGPD/CNDP à l'export.

<p align="right">(<a href="#readme-top">haut de page</a>)</p>

### Construit avec

* [![C11][c11-shield]][c11-url] — Moteur d'optimisation &amp; vérificateur (`CMake`, `cJSON`)
* [![FastAPI][fastapi-shield]][fastapi-url] — API REST, SSE temps réel, `SQLAlchemy` + SQLite
* [![React][react-shield]][react-url] — Interface `React 19` + `TypeScript` + `Vite`
* [![ReportLab][python-shield]][python-url] — Exports PDF matriciels (`reportlab`, `pillow`), Excel (`openpyxl`), CSV &amp; ICS

<p align="right">(<a href="#readme-top">haut de page</a>)</p>

---

## Vidéo explicative & Démonstration

Découvrez le workflow complet de **Plannex** en vidéo HD (`1280×720`, ~2 min 05 s) : paramétrage du calendrier et des grilles horaires multi-cycles, import Excel, lancement en 1 clic du moteur combinatoire **C11** avec suivi temps réel SSE, vérification indépendante `VERIFIED_OK`, résolution des conflits AJAC (`EH-02`) et exports.

<div align="center">

[![🎬 Regarder la Vidéo Explicative Plannex](docs/demo_preview.png)](docs/Plannex.mp4)

<br />

[![Voir sur GitHub](https://img.shields.io/badge/%E2%96%B6_Lire_sur_GitHub-docs%2FPlannex.mp4-3B5BDB?style=for-the-badge&logo=github&logoColor=white)](docs/Plannex.mp4)
[![Streaming Direct Portfolio](https://img.shields.io/badge/%E2%96%B6_Streaming_Direct-imadelades.vercel.app-0CA678?style=for-the-badge&logo=vercel&logoColor=white)](https://imadelades.vercel.app/videos/Plannex.mp4)

</div>

<p align="right">(<a href="#readme-top">haut de page</a>)</p>

---

## Démarrage rapide

Suivez ces étapes pour compiler le moteur C11, préparer l'environnement et lancer **Plannex** en local.

### Prérequis

- **Python** `3.10+` (`pip`)
- **CMake** `3.16+` et un compilateur **C11** (MSVC Build Tools sous Windows, GCC ou Clang sous Linux/macOS)
- **Node.js** `18+` &amp; `npm`

### Installation

1. Cloner le dépôt :
   ```bash
   git clone https://github.com/imad-elades/Plannex.git
   cd Plannex
   ```
2. Installer les dépendances Python du backend :
   ```bash
   python -m venv .venv
   # Windows PowerShell : .\.venv\Scripts\Activate.ps1
   # Linux / macOS      : source .venv/bin/activate
   pip install -r backend/requirements.txt
   ```
3. Compiler le moteur C11 (`planc` / `planc_tests`) :
   ```bash
   cmake -S engine -B engine/build
   cmake --build engine/build --config Release
   ```
4. Compiler l'interface React (`frontend/dist/`) :
   ```bash
   cd frontend
   npm install
   npm run build
   cd ..
   ```

### Lancement de l'application

- **Lancement universel (Windows / Linux / macOS)** :
  ```bash
  python run.py
  ```
  Le serveur FastAPI démarre sur `http://127.0.0.1:8765` (ou le premier port libre) et ouvre automatiquement le navigateur.

- **Lanceur automatique Windows en un clic** :
  Double-cliquez sur `Lancer_Plannex.bat` (vérifie Python, installe les dépendances manquantes, compile le moteur C11 et le frontend si absents, puis démarre l'application).

### Déploiement sur Vercel

Le dépôt inclut une configuration prête pour Vercel ([vercel.json](vercel.json), [api/index.py](api/index.py), [requirements.txt](requirements.txt), [scripts/vercel_build.sh](scripts/vercel_build.sh) et [Dockerfile](Dockerfile)) :

1. **Déploiement tout-en-un sur Vercel** :
   - Importez `imad-elades/Plannex` dans **Vercel** (Framework Preset : *Other* — `vercel.json` pilote le build et les réécritures).
   - Le script `scripts/vercel_build.sh` compile `frontend/dist` et tente la compilation C11 (`engine/build/planc` si `gcc`/`cc` est disponible dans l'image de build).
   - L'API Python (`api/index.py`) expose `/api/*` avec résolution synchrone sans SSE inter-instances (`/api/projects/{id}/solve-sync`), activée automatiquement par l'interface quand `serverless: true`.
   - **Persistance recommandée** : ajoutez la variable d'environnement `DATABASE_URL` (PostgreSQL Neon, Vercel Postgres ou Supabase). À défaut, Vercel utilise `/tmp/plannex_app.db` (SQLite éphémère).

2. **Architecture hybride (Frontend Vercel + Backend Docker sans limite de durée / CMake garanti)** :
   - Déployez le [Dockerfile](Dockerfile) sur Render, Railway ou Fly.io.
   - Sur Vercel, définissez `VITE_API_BASE_URL=https://votre-api-docker` (et côté backend `PLANC_CORS_ORIGINS=https://votre-app.vercel.app`).

<p align="right">(<a href="#readme-top">haut de page</a>)</p>

---

## Utilisation &amp; Captures d'écran

1. **Configurer votre établissement** : importez votre logo PNG/JPG, saisissez vos coordonnateurs par filière et choisissez votre grille horaire ou basculez entre **Semestre Impair (S1·S3·S5)** et **Semestre Pair (S2·S4·S6 PFE)**.
2. **Importer vos données** : téléchargez `modele_import.xlsx` (12 onglets documentés avec lignes `[EXEMPLE]`) et importez en mode *Ajout/Fusion* ou *Remplacement*.
3. **Générer &amp; Suivre en direct (SSE)** : ajustez la graine déterministe (`--seed`), le budget temps ou le plafond exact d'itérations (`--max-iter`), et suivez la convergence en direct :

<div align="center">
  <img src="docs/screenshots/generate_edt.png" alt="Génération C11 et courbe de convergence SSE" width="90%" />
</div>

4. **Visualiser &amp; Ajuster les emplois du temps** : filtrez par promotion, enseignant, créneau, section ou groupe TP, et déplacez une séance avec retour visuel vert/orange/rouge validé par le moteur C :

<div align="center">
  <img src="docs/screenshots/timetable_results.png" alt="Grille d'emploi du temps générée" width="90%" />
</div>

5. **Planifier les examens &amp; Analyser les conflits AJAC (`EH-02`)** : calendrier dynamique multi-créneaux, déplacement groupé avec événements `1/3 temps`, graphe interactif des conflits et émargement complet :

<div align="center">
  <img src="docs/screenshots/exams_calendar.png" alt="Calendrier des examens multi-créneaux" width="90%" />
  <br /><br />
  <img src="docs/screenshots/exam_conflicts.png" alt="Graphe interactif des conflits AJAC" width="90%" />
</div>

<p align="right">(<a href="#readme-top">haut de page</a>)</p>

---

## Jeux de démonstration &amp; Conformité CNDP

Par respect de la **Loi 09-08 (CNDP)** sur la protection des données personnelles, **aucune donnée nominative ou réelle d'établissement n'est incluse dans ce dépôt**.

À la première exécution, Plannex initialise automatiquement **deux projets de démonstration** sélectionnables à tout moment :

1. **Institut Polytechnique Atlas — Démo Complète (`demo_polytech_atlas`)** : jeu de données **100 % synthétique** reproduisant une complexité réelle multi-cycles (`40` salles dont `1` hors service, `14` promotions sur `2` grilles horaires, `48` enseignants synthétiques dont `3` vacataires, `94` modules, `116` services EDT, `94` épreuves, `480` dossiers étudiants pour `952` places, `~3 200` inscriptions, `3` cohortes AJAC et `12` étudiants PMR / `1/3 temps`).
2. **Démo Vide — Gabarit Vierge (`demo_empty_starter`)** : squelette vierge prêt à accueillir vos propres données manuellement ou via import Excel.

Les politiques ouvertes configurables (étudiant sans inscription, projet vide, doublons, mode fusion Excel, budget temps vs itérations) sont documentées dans [docs/DECISIONS_OUVERTES.md](docs/DECISIONS_OUVERTES.md).

<p align="right">(<a href="#readme-top">haut de page</a>)</p>

---

## Tests &amp; Vérification

```powershell
# 1. Tests unitaires C11 (61/61 — validations, solveurs, vérificateur, fuzz)
.\engine\build\Release\planc_tests.exe

# 2. Suite d'acceptation & non-régression Backend / API / Exports
python backend\tests\test_e2e.py
python backend\tests\test_step_a.py
python backend\tests\test_step_c.py
python backend\tests\test_step_d.py
python backend\tests\test_step_e.py
python backend\tests\test_step_f.py
python backend\tests\test_step_g.py
```

Le détail de chaque campagne de correctifs et de benchmarks figure dans [CHANGELOG_CORRECTIFS.md](CHANGELOG_CORRECTIFS.md).

<p align="right">(<a href="#readme-top">haut de page</a>)</p>

---

## Feuille de route

- [x] Moteur combinatoire C11 (`planc`) avec vérificateur indépendant et invariant `EH-02` verrouillé
- [x] Double démo intégrée 100 % synthétique (Complète + Vide) sans aucune donnée nominative
- [x] Déplacements interactifs EDT &amp; Examens (incluant événements liés `1/3 temps`) validés côté moteur C
- [x] Exports complets PDF matriciel (avec logo), Excel, CSV, iCal RFC 5545 et ZIP
- [ ] Mode Docker Compose prêt pour déploiement serveur multi-utilisateurs
- [ ] Support d'import/export JSON-LD / API Apogée générique

Consultez les [issues ouvertes](https://github.com/imad-elades/Plannex/issues) pour suivre les évolutions.

<p align="right">(<a href="#readme-top">haut de page</a>)</p>

---

## Contribuer

Les contributions sont les bienvenues !

1. Forkez le projet
2. Créez votre branche (`git checkout -b feature/AmazingFeature`)
3. Commitez vos modifications (`git commit -m 'Add AmazingFeature'`)
4. Poussez la branche (`git push origin feature/AmazingFeature`)
5. Ouvrez une Pull Request

<p align="right">(<a href="#readme-top">haut de page</a>)</p>

---

## Licence

Distribué sous licence **MIT**. Voir [LICENSE](LICENSE) pour plus d'informations.

<p align="right">(<a href="#readme-top">haut de page</a>)</p>

---

## Contact

**Imad El Ades** — Dépôt du projet : [https://github.com/imad-elades/Plannex](https://github.com/imad-elades/Plannex)

<p align="right">(<a href="#readme-top">haut de page</a>)</p>

---

## Remerciements

- [othneildrew/Best-README-Template](https://github.com/othneildrew/Best-README-Template) pour la structure du README
- [cJSON](https://github.com/DaveGamble/cJSON) (MIT) pour le parseur JSON embarqué en C
- [FastAPI](https://fastapi.tiangolo.com/), [React](https://react.dev/), [Lucide Icons](https://lucide.dev/), [ReportLab](https://www.reportlab.com/) et [OpenPyXL](https://openpyxl.readthedocs.io/)

<p align="right">(<a href="#readme-top">haut de page</a>)</p>

<!-- Markdown Links & Badges -->
[license-shield]: https://img.shields.io/badge/Licence-MIT-0CA678.svg?style=for-the-badge
[license-url]: LICENSE
[c11-shield]: https://img.shields.io/badge/Moteur-C11%20CMake-3B5BDB.svg?style=for-the-badge&logo=c&logoColor=white
[c11-url]: engine/
[fastapi-shield]: https://img.shields.io/badge/Backend-FastAPI-009688.svg?style=for-the-badge&logo=fastapi&logoColor=white
[fastapi-url]: https://fastapi.tiangolo.com/
[react-shield]: https://img.shields.io/badge/Frontend-React%2019%20%2B%20TS-7048E8.svg?style=for-the-badge&logo=react&logoColor=white
[react-url]: https://react.dev/
[python-shield]: https://img.shields.io/badge/Python-3.10%2B-3776AB.svg?style=for-the-badge&logo=python&logoColor=white
[python-url]: https://www.python.org/
[tests-shield]: https://img.shields.io/badge/Tests-61%2F61%20C11%20%2B%20E2E-0CA678.svg?style=for-the-badge
