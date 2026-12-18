# ZhiChangSim

ZhiChangSim (知常仿真) is a cross-platform system dynamics modeling and simulation application written in C++17 with Qt 5 Widgets and CMake.

## Name and Purpose

“ZhiChang” (知常) comes from the Tao Te Ching: “知常曰明，不知常，妄作凶。” — understanding enduring patterns brings clarity; acting blindly without that understanding leads to harm.

For a system dynamics tool, this idea means helping users understand the structure, feedback, and long-term behavior of a system before intervening in it. Modeling and simulation are used to expose assumptions and examine consequences rather than to justify arbitrary changes.

[中文说明](README_CN.md)

## Features

- Stock-and-flow diagram editing with variables, clouds, comments, causal arrows, and flow valves.
- Undo/redo, clipboard operations, alignment, routing, inline editing, property panels, and model diagnostics.
- Native `.qds` documents, uncompressed XMILE 1.1 import/export, and import of compatible `.mdl` model files.
- Scalar and array models with Euler and Runge–Kutta 4 integration.
- Model Parameters, numeric/Lookup Parameter Panels, Live simulation, Interactive interventions, and immutable snapshots.
- Named `.qdsrun` persistence, result tables, multi-run charts, Causes Strip, and Current Run parameter comparison.
- Causes/Uses graphs with PNG export, causal chains, loop analysis, and unit checking.
- Monte Carlo distributions and numeric/categorical Sensitivity analysis with reproducible seeds.
- Built-in functions for time inputs, random distributions, lookups, arrays, delays, queues, finance, and constrained algebraic solvers.
- Raw, derived, and external time-series Data from CSV/TAB/TXT and DAT files.
- Offline bilingual user/reference documentation and Simplified Chinese/English user interfaces.

See [requirement.md](requirement.md) for the current requirements and `docs/design/` for architecture and module designs.

## Requirements

- CMake 3.16 or newer
- A C++17 compiler
- Qt 5.12 or newer with Widgets, Svg, Charts, and LinguistTools
- Eigen 3.4.0, included as a pinned git submodule

## Build

```bash
git submodule update --init --recursive
cmake -S . -B build-zhichangsim-qt5-release \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH=<QT_PREFIX>
cmake --build build-zhichangsim-qt5-release --parallel
```

Set `CMAKE_PREFIX_PATH` to the Qt installation prefix if CMake cannot locate Qt automatically. Eigen is provided by the `3rdparty/eigen` submodule; no system installation is required.

### Static Windows Setup

On Windows, use Bash with a MinGW-w64 toolchain, static Qt 5, NSIS, and Python to build both applications, generate the MkDocs bilingual offline site, and create one Setup.exe. Install the pinned documentation tools with `python -m pip install -r docs/requirements.txt` before packaging.

```bash
scripts/msys/build-static.sh \
  --qt-dir <STATIC_QT_PREFIX> \
  --mingw-dir <MINGW_PREFIX> \
  --makensis <MAKENSIS_EXECUTABLE> \
  --python <PYTHON_EXECUTABLE> \
  --clean
```

The default output is `dist/ZhiChangSim-<version>-win64-setup.exe`. The installer offers Simplified Chinese or English and includes both applications, a user-facing README, bilingual documentation, runnable examples with companion data, and the AI modeling skill. The script checks actual PE imports and rejects Qt, GCC, libstdc++, or winpthread runtime DLL dependencies. It stages files through `cmake --install`, but never executes the generated installer. `--build-dir`, `--output-dir`, and `--jobs` override other defaults. Tools are not downloaded or installed automatically.

The SDXorg test models are included as ordinary project files under `3rdparty/test-models` and do not require a separate submodule or upstream download.

## Tests

```bash
cmake --build build-zhichangsim-qt5-release --target all-test-targets --parallel
ctest --test-dir build-zhichangsim-qt5-release --output-on-failure
```

To run one suite or test function, use the domain executable and its Qt Test class name:

```bash
build-zhichangsim-qt5-release/tests/core/test-simulation --suite=TestSimulation dataVariables
build-zhichangsim-qt5-release/tests/io/test-io --suite=TestExternalData directArraysAndMissingValues
```

For XMILE import changes, configure with `QDS_ENABLE_XMILE_CORPUS_TESTS=ON` and run the complete `io-xmile-corpus` test. Profile tools and their commands are indexed in `docs/profile/README.md`.

## Examples

The `examples/` directory contains runnable native QDS models with business backgrounds, operating instructions, and expected results. Start with `teacup.qds` for interactive parameter controls or `workforce-inventory.qds` for the complete modeling and analysis workflow. See [examples/README.md](examples/README.md).

## AI Modeling App

Build the `zhichangsim-ai` target to create the headless MCP stdio server. Start it with an explicit authorized workspace:

```bash
zhichangsim-ai --workspace-root /path/to/workspace
```

The server supports MCP `2025-11-25` and `2026-07-28`, and exposes tools to create, open, inspect, edit, validate, save, and close native QDS documents, run ordinary simulations and what-if inputs, query immutable scalar/array results, perform Monte Carlo, sensitivity, causal, loop, and unit analyses, and export static QDS View diagrams as PNG/JPEG. It never displays a traditional UI or saves implicitly. See `docs/design/ai-editing-protocol.md` and the distributable Agent Skill at `skills/zhichangsim-modeling/SKILL.md`, which can be installed in any compatible AI/MCP host.

## Source Layout

```text
src/app/                 Qt Widgets application and diagram editor
src/core/                UI-independent model and simulation core
src/io/                  QtCore-based document and external-data I/O
src/document/            Shared DocumentEditor, history, and file lifecycle
src/analysis/            Shared ordinary-run coordination and cancellation
src/render/              Shared static QDS View image renderer
src/ai/                  Headless AI MCP application and document tools
cmake/                   Windows install staging rules
packaging/               Distribution README and NSIS installer sources
scripts/msys/            MinGW static Release and NSIS build entry point
scripts/docs/            MkDocs site generation and offline-package link checks
examples/                Runnable QDS models and operating instructions
docs/design/             Architecture and module designs
docs/guide/              Bilingual user guide and modeling-language reference sources
translations/            Qt Linguist sources; QM files are embedded at build time
3rdparty/test-models/    Fixed SDXorg test-model snapshot
3rdparty/eigen/          Pinned Eigen 3.4.0 submodule
.github/workflows/       Cross-platform CI
```

## License

ZhiChangSim is distributed under the [GNU General Public License v3](LICENSE).
