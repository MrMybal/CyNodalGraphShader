# Documentation authoring

The public reader is `../Documentation/Documentation.html`. This directory contains its sources, not a second manual.

Use Node.js 22+ and a built **CyDoc 0.2.0** SDK. Prepare the local package and dependencies from the repository root:

```powershell
./.CyDocBuild/setup.ps1 -CyDocDirectory /path/to/CyDoc
npm --prefix .CyDocBuild run build
npm --prefix .CyDocBuild run check
```

The local SDK archive, dependency cache and `node_modules` are ignored. Both commands generate the reader, `DocAI.md` and `DocData`; commit the complete generated output. The wrapper rejects any other CyDoc version and includes its license in `DocData/licenses`.

English is the source locale. Match page IDs, parent IDs, explicit anchors and content in French; increment English `revision` and update French `sourceRevision` after translation. Keep generation instructions and internal reports outside the human manual. Edit sources here rather than generated bundles.