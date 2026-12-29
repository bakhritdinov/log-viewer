# CLAUDE.md

LogViewer 3: Qt 6.8 / C++20 client for Grafana's Loki / VictoriaLogs datasources (`/api/ds/query`, LogsQL). Two designs, picked at build time: desktop and mobile (the phone design, shipped as a PWA via Qt for WebAssembly). Decisions and stage status: `docs/REWRITE_PLAN.md`; PWA hosting and the CORS block for DevOps: `docs/PWA.md`.

# Commands
- Build: `cmake -B build -DCMAKE_BUILD_TYPE=Debug -DLOGVIEWER_TESTS=ON && cmake --build build -j`
- Design: `-DLOGVIEWER_UI=desktop|mobile` (default mobile for WASM / Android / iOS); one build dir per design: `build-desktop`, `build-mobile`
- Tests: `ctest --test-dir build -j8`; one scenario: `ctest --test-dir build-mobile -R tst_ui_mobile_feed`
- QML lint: `cmake --build build --target logviewer_ui_qmllint logviewer_ui_desktop_qmllint` (or `logviewer_ui_mobile_qmllint`). The targets succeed whatever qmllint prints: zero `Warning:` lines is the bar (CI fails on any)
- C++ style: `cmake --build build --target format` (check: `format_check`); clang-format 21, as in CI. Claude's edits are formatted by a hook
- Static analysis, after a build: `cmake --build build --target tidy` (clang-tidy, `.clang-tidy`; `pipx install clang-tidy`), `clazy` (Qt checks); both fail on any finding. Duplicates: `npx jscpd@4.0.5 --config .jscpd.json` (at most 1 %)
- Warnings: `-DLOGVIEWER_WERROR=ON` makes the project's own warnings errors (CI); new targets get `lv_target_warnings(<target>)`
- Translations: `cmake --build build --target update_translations` — build the modules first: lupdate silently skips a QML file it can't parse, and `-no-obsolete` then drops that file's translations
- PWA: `<qt-wasm>/bin/qt-cmake -S . -B build-wasm -DCMAKE_BUILD_TYPE=Release -DQT_HOST_PATH=<qt-desktop>`, then `cmake --build build-wasm --target LogViewer` (Qt 6.8 `wasm_singlethread`, Emscripten 3.1.56). Don't start or rebuild a local web stand unless asked.

# Rules
- Logic lives in C++ (`src/core`, view-models in `src/app`); QML only renders and forwards intent. No string building with markup, escaping, date math or filtering in QML — add a presenter or `Session` invokable and test it in C++. Rich text (search highlights, JSON colours) is produced in C++.
- The design is fixed at build time; never switch designs at runtime in QML.
- Every defect the user reports gets a test that fails on the previous code (revert the files, run, restore).
- Visual fixes: render the screen at 2× from a QtQuickTest (`grabToImage`) and look at it before calling it done; check every edge, not only the reported one.
- Every user-visible string goes through `qsTr` / `QCoreApplication::translate` with an English source and gets ru and uz translations (no `type="unfinished"` left). Same English text with two meanings needs a disambiguation comment.
- Commit per finished piece with green tests; push only when asked.

# Gotchas
- QML scenario tests (`tests/qml_desktop`, `tests/qml_mobile`) fail on any QML warning.
- CI lints with Qt 6.8.2's qmllint and clang-tidy 21 (pipx): newer qmllint misses findings 6.8's reports, so check QML in a build configured with Qt 6.8.2 (`-DCMAKE_PREFIX_PATH=<qt-6.8.2>`) before pushing.
- `tst_perf.qml` is registered in optimised builds only; `LOGVIEWER_TEST_THREADED=1` parses off the UI thread like the app.
- The real keychain is tested only with `LOGVIEWER_TEST_KEYCHAIN=1`; Linux builds need `libsecret-1-dev`.
- Intended differences from the 2.x golden output are listed in `tests/fixtures/characterization/README.md`.
- As in 2.8: the histogram, its legend and patterns cover WARN and ERROR only (ERROR includes fatal / crit / critical / panic / alert / emerg / emergency / severe); one-off messages aren't patterns; an entry's raw view is `{timestamp, message, fields}` in that order.
- Linux ships as AppImage only: distribution Qt is older than 6.8, so no PPA / DEB.
- The 2.x migration keeps 2.x's own settings keys.
