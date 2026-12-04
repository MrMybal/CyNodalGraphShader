---
id: dataflow
title: Créer un shader Dataflow
description: Construire un graphe d'expressions évalué à la demande et lire le code produit.
section: Guides
parent: graphs
order: 21
sourceRevision: 1
---

## Premier graphe {#first-graph}

Dataflow est le mode d'exécution par défaut. Les expressions pures sont évaluées depuis les valeurs nommées dans `outputs`, sans fil Exec.

```cpp
#include <CyNodalGraphShader/Generator/Generator.h>
#include <CyNodalGraphShader/Generator/Backends/SlangBackend.h>
using namespace CyNodalGraphShader;

NodeGraph graph;
auto uv = graph.input("UV", Float(2));
auto scale = graph.uniform("Tiling");
auto mapped = graph.add(Op::Multiply, Float(2), {uv, scale});
graph.outputs["OutColor"] = graph.add(Op::Sin, Float(2), {mapped});

ShaderGraphGenerator generator;
generator.backends.add(std::make_shared<SlangBackend>());
auto shader = generator.generate(graph);
if (!shader.success) {
    // Présenter shader.diagnostics à l'utilisateur.
}
```

`UV` est une entrée shader fournie par l'hôte ; `Tiling` est un paramètre uniforme. Le wrapper fragment complet convertit cette première sortie en float4. Employer un module callable lorsque le moteur possède le point d'entrée ou utilise plusieurs sorties de matériau.

## Déclarer le contrat {#outputs}

Les noms des sorties deviennent les champs de `GraphOutput`. Employer des identifiants shader valides pour les entrées, uniforms, fonctions et sorties. Le préfixe `cy_` est réservé au code généré.

Les entrées portent une annotation de fréquence. Choisir `Frequency::Vertex` seulement si l'hôte fournit réellement une valeur dépendant des sommets. Les entrées fragment ordinaires utilisent `Pixel` ; `uniform` établit la fréquence Uniform. Ces annotations guident les optimisations sûres.

## Ajouter des nœuds standards {#catalogue}

Lier `LibStandard`, appeler `registerStandardLibrary(registry)` et instancier un `NodeDef` par son ID. Les définitions fournissent les contrats d'entrée et catégories de palette. Le catalogue comprend mathématiques scalaires/vectorielles, matrices, logique, textures, contrôle et CustomCode.

Un brouillon instancié peut avoir des entrées non connectées. Relier les pins nécessaires avant d'en faire une racine active. Configurer les swizzles, références de variables ou variantes de code lorsque le nœud le demande.

## Lire le résultat {#result}

Vérifier `GeneratedShader::success` avant d'utiliser la source. Les diagnostics comportent un code, une sévérité et l'ID du nœud source. Le résultat contient aussi l'IR optimisé, les statistiques, bindings, types d'uniforms et l'éventuel travail de preshader CPU.

Le générateur ne compile pas la source pour un pilote GPU. Transmettre le résultat au compilateur shader du moteur ou utiliser le [pont de conversion optionnel](doc:custom-code#bridge).
