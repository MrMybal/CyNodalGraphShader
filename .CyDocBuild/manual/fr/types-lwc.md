---
id: types-lwc
title: Types sémantiques et grands mondes
description: Appliquer des conversions explicites et préserver la précision des positions relatives avec LWC.
section: Guides
parent: generation
order: 32
sourceRevision: 1
---

## Décrire une valeur {#types}

`PinType` combine un type de base, des dimensions lignes/colonnes, une sémantique et un identifiant de type personnalisé facultatif. Employer par exemple `Float(3, SemanticTag::WorldNormal)` pour un vecteur annoté. La sémantique décrit le sens en plus du stockage numérique.

Le registre standard gère les conversions numériques, la diffusion d'un scalaire, la réduction des vecteurs, les unités, les angles et les couleurs. Une destination numérique sans annotation peut consommer des composantes numériques ordinaires annotées ; WorldPositionLWC nécessite une règle explicite qui conserve la précision.

Implémenter `ITypeConversionRule::candidates` pour ajouter des conversions. `TypeConversionRegistry::find` cherche un chemin court, limité à deux étapes par défaut. Fournir `ICodegenSpec::operation` pour les opérations de conversion inconnues des émetteurs standards.

## Activer LWC {#configuration}

Lier `SpecLwc`, employer `LwcVector3()` pour les coordonnées mondiales, enregistrer `LwcConversionRule` et ajouter un `LwcSpec` aux options :

```cpp
#include <CyNodalGraphShader/Specs/LwcSpec.h>
generator.conversions.add(std::make_shared<LwcConversionRule>());
GenerationOptions options;
options.specs.push_back(std::make_shared<LwcSpec>());
```

La représentation par défaut est DoubleFloat. Choisir `LwcRepresentation::TileOffset` ou `NativeFP64` dans `LwcSpecConfig` lorsque l'hôte utilise une autre représentation. Le FP64 natif exige aussi `allowFp64=true` dans le profil actif et sa prise en charge par la carte graphique.

## Soustraire avant de réduire la précision {#relative}

```cpp
auto world = graph.uniform("World", LwcVector3());
auto camera = graph.uniform("Camera", LwcVector3());
graph.outputs["Relative"] = graph.add(Op::Subtract,
    Float(3, SemanticTag::RelativeWorldPosition), {world, camera});
```

L'abaissement LWC calcule la différence en haute précision avant de produire un float3. DoubleFloat utilise les composantes hi/lo ; TileOffset soustrait les tuiles et décalages locaux avant la réduction ; NativeFP64 soustrait des double3. Les fonctions auxiliaires ne sont émises que si des valeurs vivantes en ont besoin.

`Add(LWC, float3)` ajoute un décalage. Convertir une valeur mondiale en RelativeWorldPosition utilise l'uniforme `ViewOriginLWC`. Fournir cette origine dans la représentation sélectionnée.

## Limites des représentations {#limits}

TileOffset utilise des tuiles GPU int3 et une taille configurable, 2^21 par défaut. Garder les différences de tuiles dans la plage int32 GPU et choisir des origines proches. Les sorties flottantes conservent les limites de précision relative du float. Une représentation propre au moteur peut définir ses noms de types, valeurs nulles et opérations d'abaissement.
