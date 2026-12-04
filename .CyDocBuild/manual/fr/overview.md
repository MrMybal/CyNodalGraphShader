---
id: overview
title: CyNodalGraphShader
description: Créer des graphes shader et intégrer un compilateur modulaire en C++20.
section: Guides
order: 0
sourceRevision: 1
---

## Choisir une intégration {#start}

CyNodalGraphShader est une bibliothèque C++20 destinée aux applications qui éditent ou compilent des graphes shader. Son Core possède les nœuds typés, pins sémantiques, variables et documents de graphe. Son Generator traduit ces graphes en Slang, GLSL ou HLSL. L'éditeur optionnel intègre les vrais panneaux CyUI dans une frame ImGui appartenant à l'application.

L'hôte fournit les ressources graphiques, la compilation shader de son moteur et le renderer de prévisualisation. La bibliothèque produit du code source shader et des instructions de preshader CPU ; elle ne crée pas de périphérique graphique.

- Commencer par une [compilation minimale des sources](doc:getting-started#minimal).
- Créer un [graphe Dataflow](doc:dataflow#first-graph) pour les matériaux ou expressions procédurales.
- Employer les [régions Imperative](doc:imperative#execution) pour les variables locales, branches et boucles.
- Intégrer les [panneaux séparément](doc:editor#panels) dans un outil d'édition.

## Pipeline de compilation {#pipeline}

```diagram
{"type":"flow","title":"Du graphe au shader","description":"La validation contrôle le graphe actif. L'abaissement structuré crée les valeurs SSA et les régions ; l'optimisation prépare l'émission du code et le travail CPU optionnel.","nodes":[{"id":"graph","label":"Graphe typé","x":0,"y":0},{"id":"ir","label":"IR structuré","x":260,"y":0},{"id":"opt","label":"Optimisation","x":520,"y":0},{"id":"shader","label":"Shader + preshader","x":780,"y":0}],"edges":[{"from":"graph","to":"ir","label":"Valider et abaisser"},{"from":"ir","to":"opt","label":"Passes hôte"},{"from":"opt","to":"shader","label":"Émettre"}]}
```

Les graphes Dataflow et Imperative partagent le même IR structuré. Les valeurs portent des identifiants immuables ; les instructions ordonnées et régions imbriquées préservent les écritures de variables et les effets. Le contrôle de flux généré utilise les branches et boucles natives du langage.

## Modules et licence {#modules}

`Core` ne dépend d'aucune bibliothèque UI ou GPU. `Generator` dépend de Core. Enregistrer uniquement les backends liés par l'application. `LibStandard`, `SpecLwc`, `Contexts`, `ConverterBridge` et `UI` ajoutent des services optionnels.

CyNodalGraphShader utilise la licence MIT, Copyright (c) 2026 MrMybal CyberAlien. Les dépendances optionnelles conservent leurs licences. Le lecteur de cette documentation utilise CyDoc 0.2.0 ; sa licence est fournie dans `DocData/licenses`.

Consulter la [référence d'intégration](doc:reference#modules) pour les en-têtes et cibles publics.
