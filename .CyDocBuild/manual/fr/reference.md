---
id: reference
title: Référence publique d'intégration
description: Retrouver les en-têtes publics, cibles CMake et règles de propriété pour intégrer un moteur.
section: Référence
parent: overview
order: 50
sourceRevision: 1
---

## Modules et en-têtes {#modules}

Toutes les API C++ utilisent `CyNodalGraphShader` ; celles de l'éditeur ajoutent `::UI`.

| Composant CMake | En-tête public |
|---|---|
| Core | `Graph.h`, `Types.h`, `Context.h`, `NodeRegistry.h` |
| Documents/historique Core | `Serialization.h`, `UndoStack.h` |
| Generator | `Generator/Generator.h`, `Generator/Ir.h` |
| BackendSlang | `Generator/Backends/SlangBackend.h` |
| BackendGlsl | `Generator/Backends/GlslBackend.h` |
| BackendHlsl | `Generator/Backends/HlslBackend.h` |
| SpecLwc | `Specs/LwcSpec.h` |
| Contexts | `Contexts/BuiltinContexts.h` |
| ConverterBridge | `Bridge/ConverterBridge.h` |
| UI | `UI/EditorSession.h`, `UI/Panels.h`, `UI/PreviewRenderer.h` |

Les chemins sont relatifs au dossier d'inclusion installé `CyNodalGraphShader/`. `registerStandardLibrary(NodeRegistry&)` appartient à `LibStandard` et est déclaré dans `NodeRegistry.h`.

## Opérations principales {#operations}

| Opération | Entrée et résultat |
|---|---|
| `NodeGraph::add` | Op, PinType résultat et identifiants d'arguments ; renvoie un NodeId |
| `NodeGraph::connect` | Source, destination, indice d'entrée et erreur ; callback de compatibilité facultatif |
| `serialize` | Graphe vers une chaîne JSON déterministe |
| `deserialize` | JSON vers un graphe destination ; renvoie bool et texte d'erreur |
| `CommandStack::edit` | Graphe et callback de mutation ; enregistre une transaction annulable |
| `ShaderGraphGenerator::generate` | Graphe et GenerationOptions ; renvoie GeneratedShader |
| `PreshaderProgram::evaluate` | Paramètres nommés vers sorties CPU nommées ; peut lever une exception sur entrée invalide |
| `TypeConversionRegistry::find` | Types source/destination et limite d'étapes facultative ; renvoie un chemin de conversion |
| `verifyIr` | IR structurée vers diagnostics |

`GeneratedShader` contient success, source, vertexSource, IR, statistiques d'optimisation, preshader, déplacements vertex, bindings, types uniformes et diagnostics. Examiner success et les diagnostics avant compilation ou rendu.

## Propriété et concurrence {#ownership}

Le graphe possède ses valeurs et documents enfants. L'hôte possède le contexte ImGui, les ressources GPU, le moteur d'aperçu et la résolution des includes externes. Graphes et registres sont des données applicatives mutables ; ne pas les modifier pendant la génération.

Un générateur peut servir plusieurs générations concurrentes en lecture seule si ses spécifications et son convertisseur autorisent ce partage. `CommandStack` et `EditorSession` appartiennent au thread d'édition. Les hooks de spécification et callbacks du moteur doivent appliquer leurs propres contrats de durée de vie et de concurrence.

Employer les [spécifications de génération](doc:generation#specifications) pour un contrat personnalisé plutôt que modifier les émetteurs dans un projet consommateur.
