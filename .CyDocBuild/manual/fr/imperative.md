---
id: imperative
title: Variables, branches et boucles
description: Décrire une exécution structurée mêlant expressions pures et effets ordonnés.
section: Guides
parent: graphs
order: 22
sourceRevision: 1
---

## Commencer une chaîne d'exécution {#execution}

Définir `graph.mode = ExecutionMode::Imperative` puis `entry`. Le champ `next` d'un nœud désigne son successeur ; `branches` contient les régions structurées. Ne pas créer d'arête d'exécution arrière : utiliser un nœud de boucle.

Les expressions pures restent évaluées à la demande. `GetVar` fige une lecture de variable locale au point où son consommateur est évalué. Les écritures et autres effets suivent l'ordre de la chaîne Exec.

```cpp
graph.mode = ExecutionMode::Imperative;
auto variable = graph.addVariable("Intensity", Float(), Value(0.0));
auto assignment = graph.add(Op::SetVar, Float(),
    {graph.constant(Value(0.75))});
graph.at(assignment).variable = variable;
graph.entry = assignment;
auto read = graph.add(Op::GetVar, Float());
graph.at(read).variable = variable;
graph.outputs["OutColor"] = read;
```

## Conventions des régions {#regions}

| Nœud | Configuration |
|---|---|
| `If` | Une entrée bool scalaire ; `branches={then,else}` |
| `Switch` | Sélecteur entier ; `caseLabels` ; régions des cases suivies du default |
| `Sequence` | Régions exécutées dans l'ordre |
| `ForLoop` | Entrées début/fin/pas ; `variable` d'induction ; une région body |
| `WhileLoop` | Condition bool réévaluée à chaque tour ; une région body |
| `Output` | Une valeur ; `symbol` nomme un champ de sortie |
| `Return` | Retourne la structure de sortie, avec affectation optionnelle du premier champ |

Un ID de région nul signifie une région vide. Toutes les variables ont une valeur initiale et un stockage local à la fonction. `DeclareVar` peut leur affecter une autre valeur à son point d'exécution.

## Borner les boucles {#loops}

Le For capture ses bornes et son pas à l'entrée, exclut la borne de fin et tient compte du signe du pas. Un pas nul n'exécute aucun tour. `Break` quitte la boucle ou le switch applicable ; `Continue` avance la boucle. `maxIterations` borne chaque boucle et doit respecter le budget du contexte. `unroll` fournit une indication au backend.

Les bornes statiques obligatoires et la profondeur maximale sont contrôlées par `GraphConstraintProfile`. Une valeur mutable dans une condition est relue dans sa région, plutôt que mise en cache au-delà d'une écriture.

## Effets Compute et dérivées {#effects}

`ImageStore` écrit des float4 dans une image de stockage. `AtomicAdd` agit sur un buffer de uint ; le nœud standard n'expose pas la valeur retournée par l'atomique. `Barrier` synchronise la mémoire du groupe et exige un contrôle de flux Compute uniforme.

Les dérivées de texture implicites sont dangereuses après des transferts de contrôle divergents ou dans des boucles non uniformes. Fournir des gradients/LOD explicites, ou choisir la politique de LOD explicite du contexte avec son effet sur les mipmaps. Voir [génération et bindings](doc:generation#compute).
