<table width="100%">
  <tr>
    <td width="300" align="left" valign="top">
      <a href="Documentation/Documentation.html#/fr/overview">Manuel</a><br>
      <a href="https://github.com/MrMybal/CyNodalGraphShader">Dépôt</a><br><br>
      <sub>README</sub><br><a href="README.md">English</a> · <a href="README.fr.md">Français</a>
    </td>
    <td width="400" align="center" valign="middle"><strong>C++20<br>Graphes de shaders</strong></td>
    <td width="300" align="right" valign="top">
      <p><sub>Licence de la bibliothèque</sub><br><a href="LICENSE"><strong>MIT</strong></a></p>
      <p><sub>Version</sub><br><a href="VERSION.fr.md"><strong>1.0.0</strong></a><br><strong>ÉDITION SOURCES</strong></p>
    </td>
  </tr>
</table>

<h1 align="center">CyNodalGraphShader</h1>

Bibliothèque modulaire C++20 pour les développeurs de moteurs et d'outils qui ont besoin de graphes de shaders typés, d'une compilation structurée et d'un éditeur intégrable. Génère du Slang, GLSL ou HLSL depuis des graphes Dataflow et Imperative.

> **Édition sources · 1.0.0**
>
> Compiler la bibliothèque et sélectionner les modules utiles à l'hôte. L'hôte fournit les ressources graphiques et le rendu. Consulter les [notes de version et limites d'intégration](VERSION.fr.md) et le [suivi des problèmes](https://github.com/MrMybal/CyNodalGraphShader/issues).

## Du graphe au moteur

Core possède le graphe, les types sémantiques des pins, les variables, la sérialisation et l'historique annulable sans dépendance UI ou GPU. Generator abaisse le graphe en régions SSA structurées, le vérifie, optimise les valeurs et émet du code callable ou une enveloppe shader complète. Enregistrer chaque backend de langage explicitement.

L'éditeur CyUI facultatif fournit les panneaux graphe, palette, inspecteur, variables, code, diagnostics et aperçu dans une frame ImGui gérée par l'application. Composer les panneaux ou utiliser l'espace de travail à onglets.

## Fonctionnalités

- **Exécution :** expressions Dataflow pures et branches, variables locales, boucles et effets Imperative ordonnés.
- **Optimisation :** repliement borné jusqu'à stabilisation, CSE par dominance, élimination de code/branches morts, extraction CPU preshader et déplacement affine vertex facultatifs. Les transformations modifiant les propriétés IEEE exigent une autorisation explicite.
- **Intégration :** conversions sémantiques, contraintes, contextes Material/PostProcess/UI/Compute/Vfx et hooks de génération propres au moteur.
- **Grands mondes :** DoubleFloat, TileOffset et FP64 natif facultatif, avec soustraction des positions relatives avant réduction de précision.
- **Code personnalisé :** corps de nœuds par langage, bibliothèques de fonctions et pont CyShaderConverter facultatif.
- **Manuel hors ligne :** lecteur anglais et français généré avec CyDoc **0.2.0**. Ouvrir `Documentation/Documentation.html` localement avec son dossier `DocData` complet.

---

## Installation

Cette édition est distribuée en sources. Utiliser CMake **3.24+**, Ninja et un compilateur C++20. L'assistant Windows utilise les outils C++ de Visual Studio, clang-cl et lld-link. La configuration ne télécharge aucune dépendance.

```sh
git clone https://github.com/MrMybal/CyNodalGraphShader.git
cd CyNodalGraphShader
cmake --preset minimal -DCMAKE_CXX_COMPILER=clang++
cmake --build --preset minimal
ctest --preset minimal
cmake --install build/minimal
```

Sous Windows, lancer `./tools/Build.ps1 -Preset minimal` dans PowerShell à la place des commandes de configuration/compilation/test. Le preset minimal construit Core, Generator et Slang sans CyUI.

## Sources, compilation et intégration

| Preset | Modules |
|---|---|
| `core` | Modèle de graphe seul |
| `minimal` | Core, Generator, Slang |
| `headless` | Trois backends, bibliothèque standard, LWC et contextes sans UI |
| `full` | Modules headless et éditeur CyUI local |

Pour `full`, fournir `CYUI_DIR` ou un paquet CMake CyUI exposant Core, Nodes, CodeEditor, Inspector, Viewport, Diagnostics, Diff, Curves et Commands. L'assistant Windows accepte `-CyUI <dossier-source>` et peut trouver un dépôt voisin `CyImgui_Interface`. ConverterBridge est désactivé par défaut ; activer `CYNODALGRAPH_ENABLE_CONVERTER_BRIDGE` et fournir `CYSHADERCONVERTER_DIR` pour l'utiliser.

```cpp
#include <CyNodalGraphShader/Generator/Generator.h>
#include <CyNodalGraphShader/Generator/Backends/SlangBackend.h>
using namespace CyNodalGraphShader;

NodeGraph graph;
auto uv = graph.input("UV", Float(2));
auto tiling = graph.uniform("Tiling");
auto mapped = graph.add(Op::Multiply, Float(2), {uv, tiling});
graph.outputs["OutColor"] = graph.add(Op::Sin, Float(2), {mapped});

ShaderGraphGenerator generator;
generator.backends.add(std::make_shared<SlangBackend>());
auto shader = generator.generate(graph);
// Examiner shader.success et shader.diagnostics avant d'utiliser shader.source.
```

Installer le paquet, pointer `CMAKE_PREFIX_PATH` vers son préfixe et lier les composants demandés :

```cmake
find_package(CyNodalGraphShader 1 CONFIG REQUIRED
  COMPONENTS Core Generator BackendSlang)
target_link_libraries(my_engine PRIVATE
  CyNodalGraphShader::Core
  CyNodalGraphShaderGenerator
  CyNodalGraphShader::BackendSlang)
```

`CyNodalGraphShaderGenerator` est l'alias de Generator. Les cibles facultatives sont `BackendGlsl`, `BackendHlsl`, `LibStandard`, `SpecLwc`, `Contexts`, `UI` et `ConverterBridge` dans l'espace `CyNodalGraphShader::`. Les options `CYNODALGRAPH_ENABLE_*` correspondantes sélectionnent les modules. `CYNODALGRAPH_BUILD_GENERATOR` contrôle Generator lui-même.

<details>
<summary>Outils de compilation des shaders</summary>

L'hôte compile le source généré. Les suites de contrats peuvent aussi compiler les shaders produits en SPIR-V et appeler `spirv-val` avec des outils locaux. Fournir `CYNODALGRAPH_SLANGC`, `CYNODALGRAPH_GLSLANG` et `CYNODALGRAPH_SPIRV_VAL`, ou `CYNODALGRAPH_SHADER_TOOLS_DIR`.

```powershell
./tools/InstallSlang.ps1 -SdkDirectory /chemin/vers/sdk-slang
```

Ce script copie un SDK Slang existant dans le dossier de compilation ignoré. `tools/BuildShaderTools.ps1 -Sources <sources-dépendances>` construit glslang et SPIRV-Tools depuis des sources présentes. Ces assistants ne téléchargent aucun compilateur. Définir `CYNODALGRAPH_REQUIRE_SPIRV_VALIDATION=ON` pour exiger compilateur et validateur pour chaque backend activé lors de la configuration des tests.

</details>

---

## Licence

[MIT](LICENSE), Copyright (c) 2026 MrMybal CyberAlien. Les notices des dépendances s'appliquent aux composants sélectionnés par l'hôte. Cet index ne remplace pas leurs textes complets.

| Bibliothèque / source | Licence / texte | Utilisation / périmètre |
|---|---|---|
| [CyUI](https://github.com/MrMybal/CyUI) | [MIT](https://github.com/MrMybal/CyUI/blob/main/LICENSE) | Éditeur facultatif ; voir les notices transitives amont |
| [CyShaderConverter](https://github.com/MrMybal/CyShaderConverter) | [MIT](https://github.com/MrMybal/CyShaderConverter/blob/main/LICENSE) | Pont de conversion facultatif |
| [CyDoc 0.2.0](https://github.com/MrMybal/CyDoc) | [MIT](Documentation/DocData/licenses/CyDoc-MIT.txt) | Lecteur et génération documentaire |
| [marked](https://github.com/markedjs/marked) / [PrismJS](https://github.com/PrismJS/prism) / [esbuild](https://github.com/evanw/esbuild) | [MIT](https://github.com/markedjs/marked/blob/master/LICENSE.md) / [MIT](https://github.com/PrismJS/prism/blob/master/LICENSE) / [MIT](https://github.com/evanw/esbuild/blob/main/LICENSE.md) | Dépendances de génération documentaire |
| [Slang](https://github.com/shader-slang/slang) | [Apache-2.0 WITH LLVM-exception](https://github.com/shader-slang/slang/blob/master/LICENSE) | Compilateur externe ; backend facultatif du convertisseur |
| [glslang](https://github.com/KhronosGroup/glslang) | [Plusieurs licences permissives](https://github.com/KhronosGroup/glslang/blob/main/LICENSE.txt) | Compilateur externe ; dépendance facultative du convertisseur |
| [SPIRV-Tools](https://github.com/KhronosGroup/SPIRV-Tools) | [Apache-2.0](https://github.com/KhronosGroup/SPIRV-Tools/blob/main/LICENSE) | Outils externes ; dépendance facultative du convertisseur |

## Références

- [English manual](Documentation/Documentation.html#/en/overview) · [Manuel français](Documentation/Documentation.html#/fr/overview)
- [Notes de version](VERSION.fr.md) · [Problèmes](https://github.com/MrMybal/CyNodalGraphShader/issues)
- [En-têtes publics](include/CyNodalGraphShader) · [Exemple CMake consommateur](tests/Consumer)