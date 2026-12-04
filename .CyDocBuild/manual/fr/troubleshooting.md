---
id: troubleshooting
title: Diagnostiquer les problèmes d'intégration
description: Résoudre les dépendances manquantes, diagnostics de graphe, bindings et échecs d'aperçu.
section: Guides
parent: overview
order: 60
sourceRevision: 1
---

## Échec de compilation ou de paquet {#build}

**Les cibles CyUI manquent.** Utiliser un preset headless, désactiver UI ou fournir `CYUI_DIR`/`CMAKE_PREFIX_PATH` vers un CyUI local contenant les modules requis. CMake ne le télécharge pas automatiquement.

**Un composant installé est introuvable.** Vérifier qu'il était activé dans le build producteur, réinstaller ce build et utiliser son préfixe. La présence d'en-têtes facultatifs ne signifie pas que leur cible est activée.

**L'assistant Windows ne trouve pas les outils.** Installer les outils C++ et composants LLVM de Visual Studio, ou configurer CMake directement dans un terminal développeur adapté. L'assistant est propre à Windows ; les presets portables acceptent le compilateur choisi par l'hôte.

## Diagnostics de génération {#graph}

**Backend non enregistré.** Lier le module voulu et ajouter son instance à `generator.backends`.

**Conversion ou type d'entrée incompatible.** Vérifier pin source, `inputTypes` destination, dimensions et sémantiques. Enregistrer les règles et opérations d'abaissement nécessaires. Un cast numérique ne remplace pas une soustraction LWC en position relative.

**Sortie requise ou entrée de contexte manquante.** Employer les noms exacts et types sémantiques du profil actif. Un contexte peut exiger davantage qu'un champ OutColor.

**Boucle ou cycle d'exécution.** Remplacer les arêtes de retour par une région ForLoop/WhileLoop. Fournir un corps, une variable d'induction valide et une limite finie. Garder Break/Continue dans les régions applicables.

**Diagnostic de gradients dans le contrôle de flux.** Employer un LOD/des gradients explicites ou revoir la condition variable. La politique de LOD zéro explicite modifie le choix des mipmaps ; elle n'est pas équivalente aux gradients implicites.

## Compilation ou rendu du shader {#shader}

**Le code personnalisé n'a pas de variante cible.** Ajouter un corps dans le langage choisi ou configurer un convertisseur avec le backend requis. Si la conversion ne conserve pas la fonction callable, fournir une variante manuelle.

**Les uniformes sont incorrects.** Transférer les sorties du preshader et obtenir la disposition binaire des uniformes auprès du compilateur cible. Ne pas réutiliser les offsets std140 dans un cbuffer sans rapport.

**Les écritures Compute se chevauchent ou dépassent le buffer.** Faire correspondre DispatchExtent au dispatch total et allouer tous les résultats linéaires. Pour un domaine partiel, protéger les accès mémoire dans une enveloppe callable du moteur.

**L'aperçu reste en mode de repli.** Fournir le moteur de rendu et sa texture `cyui::ImageData` valide. La référence logicielle ne rend pas les maillages et n'échantillonne pas de textures. Garder la texture vivante pendant son affichage CyUI.

## Manuel hors ligne {#manual}

Ouvrir `Documentation.html` avec le dossier `DocData` complet à côté. Conserver les noms relatifs lors de l'installation. La lecture ne nécessite ni serveur, ni Node.js, ni outil d'édition documentaire. Si le stockage local du navigateur est indisponible, lecture et navigation fonctionnent ; les favoris personnels peuvent alors durer seulement le temps de la session.
