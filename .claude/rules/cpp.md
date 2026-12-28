---
paths:
  - "src/core/**"
  - "src/app/**"
  - "src/platform/**"
---
- `src/core` uses Qt Core and Network only; `src/app` (module `LogViewer.App`) uses Qt Qml, never Qt Quick.
- Register types for QML with `QML_ELEMENT` / `QML_SINGLETON` (+ `setInstance` / `create`), not context properties. `Q_PROPERTY` types are fully qualified (`lv::LogListModel*`) so tooling resolves them.
- Heavy work (parsing, histogram, facets, patterns, filters) runs on the thread pool via `ParseExecutor::run`; results are applied when ready and stale ones are dropped.
