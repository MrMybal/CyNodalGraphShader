---
id: graphs
title: Documents de graphe et édition
description: Gérer les nœuds typés, connexions, sérialisation, annulation et subgraphs réutilisables.
section: Guides
parent: overview
order: 20
sourceRevision: 1
---

## Posséder un document de graphe {#model}

`NodeGraph` possède les nœuds, pins, liens, variables, groupes et reroutes. `NodeId`, `PinId` et `VariableId` sont des identifiants 64 bits. Utiliser `add`, `constant`, `input`, `uniform` et `addVariable` pour les allouer de façon cohérente. `at(id)` retrouve un nœud à configurer.

Les `inputs` d'un nœud contiennent les identifiants de ses sources dans l'ordre des arguments. `inputTypes` décrit les types attendus ; les pins portent les métadonnées des connexions visuelles correspondantes. `outputs` associe les noms de champs de sortie publics aux valeurs racines.

## Relier des valeurs {#connections}

Utiliser `connect` ou `connectPins` pour refuser les cycles et formes numériques incompatibles avant de valider la connexion. Fournir un callback de conversion pour les types sémantiques ou spécifiques à l'hôte :

```cpp
std::string error;
bool connected = graph.connect(source, destination, inputIndex, error,
    [&](PinType from, PinType to) {
        return generator.conversions.find(from, to).has_value();
    });
```

Garder `inputTypes` et le type du pin d'entrée cohérents lors de la définition d'un contrat personnalisé. Le générateur insère les conversions explicites pendant l'abaissement. Un graphe peut contenir des brouillons incomplets déconnectés ; la génération part des racines et du point d'entrée Exec actifs.

## Enregistrer et annuler {#documents}

`serialize(graph)` produit du JSON déterministe et versionné. `deserialize(json, destination, error)` ne remplace la destination qu'après un parsing réussi. Les schémas non pris en charge et références cassées sont refusés. Les IDs sont stockés comme chaînes pour préserver les valeurs supérieures à 2^53.

`CommandStack::edit` applique une mutation à une copie du graphe et enregistre un snapshot. `undo` et `redo` parcourent l'historique. Une édition après annulation remplace l'ancienne branche de rétablissement. Les copies de graphe clonent les subgraphs pour éviter de partager des documents enfants mutables entre états d'historique.

```cpp
CommandStack history;
history.edit(graph, [](NodeGraph& next) {
    next.name = "Surface material";
});
history.undo();
history.redo();
```

## Réutiliser un subgraph {#subgraphs}

Placer un graphe enfant dans `graph.subgraphs[name]`. Cet enfant est un Dataflow à une sortie. Ses nœuds `Input` définissent les paramètres dans l'ordre des identifiants de nœud. Créer un nœud `Op::Subgraph` dans le parent, donner ce nom à `symbol` et fournir ses arguments.

Les subgraphs sont abaissés dans leur appelant. La récursion et les effets impératifs dans un enfant sont refusés. Employer les [régions Imperative](doc:imperative#execution) pour le contrôle de flux ordonné du parent.
