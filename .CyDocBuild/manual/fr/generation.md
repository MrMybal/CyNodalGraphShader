---
id: generation
title: Générer le code shader et ses bindings
description: Sélectionner un émetteur, produire un module callable et fournir les ressources du moteur.
section: Guides
parent: overview
order: 30
sourceRevision: 1
---

## Enregistrer un émetteur {#backends}

Lier et enregistrer `SlangBackend`, `GlslBackend` ou `HlslBackend`, puis définir `GenerationOptions::language` avec le `ShaderLanguage` correspondant. Un backend non enregistré produit un diagnostic. Lier un backend ne demande pas les deux autres.

`BackendOptions` choisit le stage, point d'entrée, nom de fonction et profil de langage. GLSL propose Vulkan 450/460 et OpenGL 330/450/460. HLSL expose SM5.0, SM6.0 et SM6.6. Choisir des opérations et capacités compatibles avec la cible.

## Module callable ou shader complet {#modules}

```cpp
GenerationOptions options;
options.language = ShaderLanguage::Slang;
options.backend.mode = EmissionMode::CallableModule;
options.backend.functionName = "EvalMaterial";
auto shader = generator.generate(graph, options);
```

La forme callable fournit `GraphInput`, `GraphOutput` et une fonction. L'inclure ou l'importer depuis un shader du moteur. C'est le contrat adapté aux sorties multiples de matériau et aux interfaces vertex/fragment personnalisées.

La forme complète ajoute un point d'entrée autonome. Les wrappers fragment et vertex convertissent le premier champ de sortie en float4. Un moteur à sorties multiples doit mapper explicitement la structure avec son point d'entrée ou template.

## Contrat des ressources {#bindings}

`bindings` décrit les ressources ; `uniformTypes` décrit les champs d'uniforms déclarés, y compris les sorties extraites du preshader. Les ressources standards sont des textures float4, samplers séparés, images de stockage rgba32f et buffers atomiques uint. OpenGL 330 utilise des samplers combinés.

L'hôte fournit les objets de ressources et les uploads de buffers. Obtenir les offsets et alignements binaires avec le compilateur shader et la réflexion du moteur : ces descriptions ne définissent pas un layout universel entre std140, cbuffers HLSL et structs personnalisés.

## Point d'entrée Compute {#compute}

Définir `backend.stage = ShaderStage::Compute` et choisir `workgroupSize`. Le wrapper standard écrit des float4 dans `cy_result`, avec l'index :

```text
(id.z * DispatchExtent.y + id.y) * DispatchExtent.x + id.x
```

Fournir l'uniform uint3 `DispatchExtent` avec l'étendue totale dispatchée et allouer le buffer correspondant. Le wrapper ne supprime pas les threads de bord avant d'évaluer le graphe : une sortie anticipée pourrait invalider une barrière de groupe. Employer un module callable et garder les accès mémoire lors d'un dispatch partiellement occupé.

## Spécifications de l'hôte {#specifications}

Ajouter des instances de `ICodegenSpec` à `options.specs`. Une spécification peut nommer les types personnalisés, fournir `zeroValue`, abaisser des opérations, ajouter un préambule conditionnel, remapper les bindings et fournir des `ISpecialLoweringPass` avant ou après optimisation.

`shaderTemplate` accepte `{{preamble}}`, `{{declarations}}`, `{{function}}` et `{{entry}}`. Garder les helpers conditionnels à l'IR vivant. Les passes doivent préserver le contrôle structuré et la dominance ; `verifyIr` diagnostique les usages de valeurs invalides.
