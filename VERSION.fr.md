# CyNodalGraphShader 1.0.0

[English](VERSION.md) · [README](README.fr.md)

Édition sources. Cette version identifie le paquet CMake de la bibliothèque ; le lecteur documentaire utilise séparément CyDoc 0.2.0.

## Contenu

Documents de graphe typés, annulation/rétablissement, compilation Dataflow et Imperative, vérification SSA structurée, émetteurs Slang/GLSL/HLSL, preshaders CPU, déplacement affine vertex, nœuds standards, conversions sémantiques, spécifications LWC, contextes et intégration CyUI/ConverterBridge facultative.

## Limites d'intégration

- L'hôte fournit son périphérique graphique, compilateur shader binaire, ses ressources, son contrat de sortie et son moteur d'aperçu.
- La disposition des uniformes provient du compilateur cible ; les métadonnées de types générées ne définissent pas seules le placement binaire.
- Le déplacement vertex se limite aux expressions affines. L'algèbre non sûre est facultative. Les résultats intrinsèques CPU/GPU ne sont pas nécessairement identiques au bit près.
- Le FP64 natif exige un profil autorisant son usage et une carte compatible. Les différences TileOffset doivent rester dans la plage int32.
- ConverterBridge dépend de ses backends et de la conservation des signatures callable ; le code non pris en charge nécessite une variante manuelle.
- L'aperçu logiciel évalue le Dataflow numérique pur pris en charge. Il ne rend pas les maillages et n'échantillonne pas de textures.
- Les assistants PowerShell ciblent Windows. Les autres environnements utilisent CMake portable avec leur compilateur et leurs dépendances.

Signaler les problèmes reproductibles dans le [suivi des problèmes](https://github.com/MrMybal/CyNodalGraphShader/issues), avec les modules choisis et un petit exemple de graphe.