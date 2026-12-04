---
id: getting-started
title: Compiler et intégrer la bibliothèque
description: Configurer un build minimal, installer le package et lier un consommateur C++.
section: Guides
parent: overview
order: 10
sourceRevision: 1
---

## Compilation minimale des sources {#minimal}

Utiliser CMake 3.24 ou plus récent, Ninja et un compilateur C++20. La configuration ne télécharge aucune dépendance. Le preset minimal active Core, Generator et BackendSlang sans CyUI ni les autres modules optionnels.

```sh
cmake --preset minimal -DCMAKE_CXX_COMPILER=clang++
cmake --build --preset minimal
ctest --preset minimal
cmake --install build/minimal
```

Sous Windows, le script sélectionne les outils C++ de Visual Studio installés, clang-cl et lld-link :

```powershell
./tools/Build.ps1 -Preset minimal
```

Les presets activent les contrats et mesures. Hors presets, les tests s'activent avec `CYNODALGRAPH_BUILD_TESTS` et `CYNODALGRAPH_BUILD_BENCHMARKS`.

## Choisir les modules optionnels {#configuration}

`headless` active les trois émetteurs et les modules standard, LWC et contextes, sans UI. `full` demande en plus les sources locales de CyUI ou un package fournissant ses cibles requises. `core` construit le modèle de graphe seul.

```sh
cmake --preset full -DCYUI_DIR=/chemin/vers/CyUI -DCMAKE_CXX_COMPILER=clang++
cmake --build --preset full
```

Régler les options `CYNODALGRAPH_ENABLE_*` pour sélectionner les langages et services. Désactiver `CYNODALGRAPH_ENABLE_UI` dans un runtime sans éditeur. ConverterBridge est désactivé par défaut et demande un package ou des sources CyShaderConverter fournis explicitement.

## Consommer le package installé {#consumer}

Faire pointer `CMAKE_PREFIX_PATH` vers le préfixe d'installation et demander les composants utilisés :

```cmake
find_package(CyNodalGraphShader 1 CONFIG REQUIRED
  COMPONENTS Core Generator BackendSlang)
target_link_libraries(my_engine PRIVATE
  CyNodalGraphShader::Core
  CyNodalGraphShaderGenerator
  CyNodalGraphShader::BackendSlang)
```

`CyNodalGraphShaderGenerator` est l'alias CMake de Generator. L'alias C++ homonyme appartient à `CyNodalGraphShader`. Un consommateur qui choisit ses composants n'a pas besoin des dépendances UI des autres composants installés.

Le manuel installé se trouve dans `share/CyNodalGraphShader/Documentation` du package. Ouvrir `Documentation.html` avec le dossier `DocData` complet à côté.

Poursuivre avec [un premier graphe](doc:dataflow#first-graph).
