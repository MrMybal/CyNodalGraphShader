---
id: custom-code
title: Code personnalisé et bibliothèques de shaders
description: Écrire des variantes par langage, exposer des fonctions externes et convertir du code callable en option.
section: Guides
parent: generation
order: 33
sourceRevision: 2
---

## Écrire un nœud {#variants}

Un nœud CustomCode reçoit des arguments typés nommés `a0`, `a1`, etc. Sa table `custom.variants` contient un corps de fonction pour chaque langage cible pris en charge.

```cpp
auto value = graph.input("Value");
auto custom = graph.add(Op::CustomCode, Float(), {value});
graph.at(custom).custom.variants[ShaderLanguage::Slang] =
    "return a0 * a0 + 0.125;";
graph.outputs["OutColor"] = custom;
```

Le générateur crée une fonction enveloppe et l'appelle avec les arguments du nœud. Fournir une variante dans le langage cible évite la dépendance au convertisseur. Pour plusieurs sorties, utiliser une structure de résultat personnalisée et définir son type, son initialisation et son contrat de sortie moteur par une spécification.

`custom.pure=false` place le nœud sur la chaîne Imperative et préserve son ordre d'exécution. Déclarer la pureté correctement : l'optimiseur s'y fie. `custom.dependency` peut fournir une directive include/import gérée par le moteur.

## Enregistrer une bibliothèque de shaders {#libraries}

Créer des descripteurs `ShaderFunction` avec un identifiant, un nom callable, un type de résultat et des types de paramètres. Fournir les dépendances et/ou corps intégrés pour chaque langage. Ajouter les descripteurs à `generator.libraries`, puis appeler `expose(registry)` pour les rendre disponibles dans une palette.

Un nœud `Op::LibraryCall` utilise l'identifiant du descripteur comme `symbol`. Le générateur émet l'appel et la dépendance requise. Il ne découvre pas les déclarations de fonctions dans des sources arbitraires et ne résout pas les imports réseau.

`loadDescriptor` accepte un JSON contenant un tableau `functions`. Chaque entrée fournit `id`, `name`, `result`, `parameters` et `dependencies`. Les types suivent le tableau du schéma v1 `[base, rows, cols, semantic, "customTypeId"]`. Préférer le descripteur C++ typé pour maintenir une intégration hôte.

## ConverterBridge facultatif {#bridge}

Activer `CYNODALGRAPH_ENABLE_CONVERTER_BRIDGE` et fournir `CYSHADERCONVERTER_DIR` ou son paquet CMake installé. Créer un `ConverterBridge` avec une instance partagée de CyShaderConverter, puis l'affecter à `generator.converter`.

Lorsqu'un corps manque pour le langage cible, le pont enveloppe les fonctions numériques prises en charge dans un shader, convertit ce shader et conserve la fonction callable. Les arguments de tout type numérique scalaire, vectoriel ou matriciel, booléens compris, sont acceptés. Les conversions réussies utilisent un cache XXH64 borné avec comparaison de la clé complète contre les collisions. Le pont accepte aussi directement un shader complet.

La conversion dépend des compilateurs disponibles et de la conservation de la signature callable. Les ressources, dépendances ou signatures non prises en charge produisent un diagnostic demandant une variante manuelle. Les messages du convertisseur figurent dans les diagnostics de génération et sont rattachés au nœud personnalisé. Le pont ne substitue jamais silencieusement du code sans rapport.
