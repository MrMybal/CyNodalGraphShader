---
id: editor
title: Contextes, panneaux et aperçus
description: Appliquer les contraintes de contexte et composer l'éditeur CyUI dans une application hôte.
section: Guides
parent: overview
order: 40
sourceRevision: 1
---

## Choisir un contexte {#contexts}

`IShaderContext` fournit un nom, des contraintes, une étape et un type d'aperçu. Les contextes intégrés sont Material, PostProcess, UI, Compute et Vfx. Ils décrivent des contrats d'intégration.

Material exige BaseColor, Roughness, Metallic, Normal, Emissive et Opacity avec leurs types sémantiques déclarés. PostProcess/UI exigent OutColor. Compute/Vfx fournissent des entrées liées au dispatch et des contraintes Compute. Configurer les valeurs typées correspondantes ; renommer les sorties ne suffit pas.

`GraphConstraintProfile` contrôle les modes d'exécution, langages cibles, catégories, nœuds interdits, CustomCode, FP64, entrées/sorties, budgets d'échantillonnage, interpolateurs et limites de boucle. Le contexte associé à la génération fournit le profil et l'étape actifs.

## Composer les panneaux {#panels}

Lier `CyNodalGraphShader::UI` avec les cibles CyUI locales : Core, Nodes, CodeEditor, Inspector, Viewport, Diagnostics, Diff, Curves et Commands. L'hôte crée le contexte ImGui et la frame ; la bibliothèque de shaders ne crée aucune fenêtre.

Créer un `EditorSession`, configurer son graphe, sa palette, ses backends et ses options, puis choisir les panneaux :

```cpp
UI::DrawGraphCanvas(session);
UI::DrawNodePalette(session);
UI::DrawInspector(session);
UI::DrawVariablesPanel(session);
UI::DrawCustomCodePanel(session);
UI::DrawGeneratedCodePanel(session);
UI::DrawPreviewPanel(session, previewRenderer);
UI::DrawDiagnosticsPanel(session);
```

`DrawWorkspace` assemble les panneaux en onglets. Fournir des portées d'identifiants ImGui distinctes pour plusieurs éditeurs dans une fenêtre. La palette respecte le profil du graphe et filtre les nœuds compatibles lors d'un ajout depuis un pin. Les fils Exec ont des pins visuellement distincts.

## Gérer les modifications {#session}

Employer `session.edit` pour les mutations annulables. `undo` et `redo` parcourent la pile de commandes. Appeler `markDirty` après une modification du graphe par l'hôte. `update` régénère le source après un délai d'inactivité configurable, 100 ms par défaut ; `update(true)` force la régénération.

Le copier/coller typé conserve code, types de pins, variables et graphes enfants tout en attribuant de nouveaux identifiants. L'inspecteur configure constantes, références de variables, limites de boucle et pureté. Le code généré est en lecture seule et peut afficher un diff O0/optimisé. Sélectionner un diagnostic révèle son nœud source.

## Fournir un moteur d'aperçu {#preview}

`IPreviewRenderer::render` reçoit un `GeneratedShader` et une `PreviewRequest`, puis renvoie `cyui::ImageData`. L'hôte possède les textures et le transfert GPU. Les aperçus de maillage utilisent OrbitCamera/ViewportState ; les vues image utilisent zoom/pan ; BufferTable fournit un affichage de paramètres de repli.

`NullPreviewRenderer` fournit les dimensions sans image GPU. `SoftwarePreviewRenderer` évalue le Dataflow numérique pur pris en charge et expose des pixels RGBA8 avec une fonction de transfert facultative. Les textures, l'éclairage de maillage, les effets et les véritables tableaux de buffers GPU nécessitent le moteur de rendu de l'hôte.
