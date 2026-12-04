---
id: optimization
title: Optimiser le travail GPU et CPU
description: Choisir un profil, évaluer un preshader et raccorder les varyings du vertex shader.
section: Guides
parent: generation
order: 31
sourceRevision: 1
---

## Choisir un profil {#profiles}

| Profil | Comportement |
|---|---|
| `O0_Debug` | Conserve les valeurs intermédiaires explicites pour inspection |
| `O1_Fast` | Repliement des constantes, identités algébriques, suppression du code et des branches morts, CSE tenant compte de la dominance |
| `O2_Aggressive` | Travail de O1 avec extraction CPU et déplacement vers le vertex shader en option |

Les réécritures se répètent jusqu'à stabilisation, avec un nombre de passes borné. Des lectures de texture identiques peuvent partager un résultat lorsque la dominance et les effets le permettent. Les effets empêchent la réutilisation incorrecte d'une lecture de ressource.

`allowUnsafeAlgebra` autorise des transformations pouvant modifier les NaN, le zéro signé ou l'arrondi, notamment les identités de multiplication par zéro et les réécritures FMA/rsqrt. Laisser cette option désactivée lorsque ces distinctions comptent.

## Évaluer un preshader {#preshader}

Les expressions Uniform pures peuvent être évaluées une fois sur le CPU au lieu de chaque invocation GPU. Le compilateur extrait les opérations numériques prises en charge dans `GeneratedShader::preshader` et remplace leurs valeurs de sortie par des champs uniformes.

```cpp
std::map<std::string, Value> parameters{
    {"Time", Value(time)}, {"Speed", Value(speed)}
};
auto outputs = shader.preshader.evaluate(parameters);
// Transférer les sorties nommées avec les autres uniformes du shader.
```

Fournir chaque paramètre utilisé par le programme extrait. Les valeurs manquantes, dimensions incompatibles et opérations indéfinies déclenchent des exceptions. Les expressions protégées par une condition restent sur le GPU pour éviter d'évaluer inconditionnellement un sqrt/log/quotient hors de son domaine.

L'évaluateur CPU arrondit les valeurs selon leur type déclaré. La précision des intrinsèques GPU peut différer de la bibliothèque mathématique CPU ; les bits ne sont pas garantis identiques sur chaque carte graphique.

## Déplacer le travail affine vers les sommets {#vertex}

Activer `enableVertexHoisting` et marquer les véritables entrées de sommets avec `Frequency::Vertex`. L'optimiseur choisit les expressions flottantes affines qui préservent l'interpolation, dans la limite de `maxInterpolators`. Les expressions non linéaires restent dans le fragment shader.

`vertexSource` est un compagnon callable contenant `EvalGraphVertex` et les sorties `VertexHoistN`. Raccorder ces sorties aux champs d'entrée correspondants du fragment shader dans l'interface de varyings du moteur. L'hôte conserve la gestion des attributs de maillage et des transformations de position.

## Lire les statistiques {#statistics}

`OptimizationStats` compte les valeurs IR avant et après traitement, les expressions mutualisées, les valeurs repliées, les branches éliminées et les sorties CPU/vertex extraites. Ces nombres décrivent l'IR du compilateur, pas les instructions GPU. Examiner le source généré et les outils du compilateur de la carte pour comprendre le code machine final.
