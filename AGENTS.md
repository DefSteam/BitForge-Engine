# BitForge Engine Foundation Work

## Workspace boundary

- Reading files outside this repository is allowed. Modify files only inside this repository folder or files you create in `/tmp`.
- Before modifying anything outside those locations, ask the user and wait for approval.
- Preserve existing user changes. Do not commit unrelated changes, build outputs, caches, credentials, or machine-specific configuration.

## Project objective and scope

Prepare this cloned Wicked Engine fork as a stable, rebranded BitForge Engine foundation for later BitForge Scripting integration. Complete the authorized implementation work rather than stopping at a plan. Preserve working engine functionality and avoid unnecessary rewrites.

- Do not implement BitForge Scripting or integrate VeyraUI in this preparation work.
- For the Editor UI redesign, use Wicked Engine's native `wi::gui` controls for the shell, panels, dialogs, and graph-workspace controls. Do not use or add VeyraUI to the Editor; keep the graph canvas on its existing engine-rendered path. Document this implementation choice in UI-facing documentation.
- Keep existing Lua functionality and sample scripts until BitForge Scripting is functional in a later task.
- Do not add empty placeholders or claim future scripting features work.
- Use the smallest reliable implementation. Defer destructive, compatibility-breaking, or substantially scope-expanding architectural changes and document them.

## Baseline and repository review

- Inspect repository changes, build configuration, dependencies, documentation, tests, and platform support before editing. Preserve all pre-existing user changes.
- Verify the branch, `origin`, and `upstream` before any push. `origin` must be the user's BitForge fork; preserve an upstream remote for selective future fixes. Do not change an existing remote without verifying its purpose. Never push to Wicked Engine upstream.
- Build the unmodified engine and editor on Linux using an out-of-source CMake build. Run a representative smoke test and record configuration, results, and existing failures. If graphical testing is unavailable, state that limitation and run available headless tests.
- Where practical, record a lightweight startup, frame-time, and memory baseline with an existing sample scene and consistent settings. Never invent measurements.

## Rebranding and attribution

- Rebrand user-facing engine and editor names to **BitForge Engine** and **BitForge Editor**, and identify **Bitmark Systems** as publisher of the fork.
- Update application titles, about dialogs, splash text, executable names, public-facing build targets, package metadata, documentation, examples, and relevant configuration. Keep compatibility aliases where useful.
- If no approved artwork is supplied, use simple neutral BitForge branding; do not invent an official company logo.
- Preserve Wicked Engine's MIT copyright and permission notices, attribution, third-party notices, and asset licenses. Clearly identify the project as derived from Wicked Engine. Do not imply Bitmark Systems authored upstream code or owns upstream trademarks.
- Avoid mass-renaming internal namespaces, filenames, serialized identifiers, or APIs merely for branding. Preserve scene and asset compatibility unless a necessary change is explicitly documented and migrated.

## Build and platform foundation

- Adopt C++20 for BitForge-owned code and migrate the engine build to C++20 where compatible. Resolve real compatibility issues without gratuitous refactoring. Keep third-party dependencies on supported standards as necessary.
- Prioritize Linux and Vulkan. Evaluate the existing SDL3 option and prefer it for Linux if validation passes; preserve SDL2 fallback if needed. Keep Windows, Metal, and other existing platform paths intact, and never claim untested support.
- Maintain clear Debug, Development (`RelWithDebInfo` or equivalent), and Release configurations. Preserve static linking by default where practical and existing optional shared-library support. Keep optional LTO and sanitizer configurations usable.
- Review global exception/RTTI and release security flags. Do not weaken security; allow future scripting targets to use exceptions independently of legacy engine targets.
- Document reproducible build prerequisites and CMake options. Pin dependencies where applicable. Avoid unnecessary dependency upgrades, network downloads, and changes to bundled third-party source.
- Retain existing rendering, physics, ECS, jobs, animation, terrain, audio, importers, resource management, editor, and Lua functionality. Do not replace working systems solely to match a greenfield design.

## Scripting-readiness architecture

Audit and document engine initialization/shutdown, application and scene update order, ECS entity lifetime and storage, component ownership, serialization, job scheduling, threading, native API exposure, and existing Lua integration. Identify exact files and interfaces relevant to later scripting work.

On top of the existing ECS, establish a small engine-owned gameplay/reflection foundation, not a competing ECS:

- Provide generation-checked runtime object handles or a validated adapter to existing handles, with explicit ownership and lifetime rules.
- Add minimal actor/component lifecycle entry points suitable for future gameplay code; do not build a full gameplay framework.
- Add a minimal native type/property/function registration mechanism with stable identifiers, type metadata, and explicit registration. Demonstrate it with a small native component and function, including safe object lookup and basic property access. Reuse existing mechanisms where suitable.
- Define narrow integration boundaries for future script lifecycle events, registered C++ calls, object ownership, serialization, and scheduling. Keep the foundation independent of Lua and editor-specific UI.
- Document thread-safety and invalidation rules. Avoid speculative abstraction layers and do not design a full language type system, garbage collector, compiler, VM, graph format, or graph editor.

Audit coordinate handedness, up axis, units, transform conventions, precision, import/export, and Jolt/rendering boundaries. The BitForge target is right-handed, Z-up, centimeters, and double-precision world coordinates with camera-relative GPU floats. Do not perform a sweeping coordinate or precision conversion now. Document current conventions, incompatibilities, migration options, and recommended boundaries; do not silently change this target specification.

Document future scripting build separation: Debug may contain bytecode interpretation and native hot swapping; Development and Release must use ahead-of-time native code only, with no BitForge interpreter or patch infrastructure. Do not implement these mechanisms now.

## Testing and performance

- Work in small, coherent changes. After significant changes or related groups, use incremental builds and focused tests. Avoid full rebuilds and exhaustive suites after trivial edits.
- Validate the rebranded editor, sample scene loading, rendering, input, physics, asset importing, and existing Lua behavior with representative smoke tests where available.
- Add focused automated tests for new handle/lifetime and registration functionality.
- Perform a final Linux build and representative regression pass, including Debug and Release where practical. Compare with the baseline under the same settings and investigate material regressions.
- Report failures, untested platforms, and environmental limitations explicitly. Never claim a test passed unless it was run successfully.

### Linux Editor UI smoke workflow

- Run full-width Editor shell, embedded graph, panel-restore, main-layout-reset, main-layout-recovery, **main-layout-migration**, output-log, scene-overflow, center-docking and edge-docking workflows with both the Xvfb screen and Editor window configured to **1600x900**. Keep `main-shell-compact` and `main-shell-browser-restore` at their intentional 960x760 window size to cover the compact responsive layout; running Xvfb itself at 1600x900 is fine. `main-shell-graph-embedded` opens a scene, toggles GraphWorkspace with F8, opens a real graph through its native controls, verifies node selection, mouse-wheel zoom and zoom restoration, pans the canvas, opens Content Browser from the shared Window menu, switches between scene and graph document tabs, and exercises the dirty marker plus native Save/Discard/Cancel and Escape-cancel close paths before returning to the scene. `main-shell-scene-overflow` creates enough scenes to trigger the native scene picker and verifies switching to hidden and visible scene tabs. Layout recovery seeds malformed dock data and verifies fallback; layout migration seeds the legacy Components dock tree and verifies Details is inserted and persisted. `main-shell` also verifies Outliner selection populates Details and a mixed-case query filters component sections by title. Output Log checks native pointer and Ctrl+Tab/Ctrl+Shift+Tab switching, reorder preview/commit, Escape cancellation, order restore after closing/reopening the stack, bottom-split resizing and persistence, and clipboard output with `xclip`. `main-shell-center-docking` checks Scene Outliner preview/cancel, center-tab docking into the viewport, tab activation and process-restart restore. `main-shell-docking` checks viewport edge preview and Escape/focus-loss cancellation, committed nested split, splitter Escape/focus-loss cancellation, resize, saved split fraction, and layout restore after process restart.
- Use Wicked Engine's native `wi::gui` for Editor menus, panels and controls. Do not use or link VeyraUI in the Editor. Scene Outliner and Details share the existing scene-selection and inspector services but are separate dock panels; test their visibility and saved state independently. The default right rail places Outliner above Details, and `Window > Reset Main Layout` restores that split.
- Pass a stable, warm shader folder to `Scripting/Tests/editor_workflow_linux.py` (for example `Build/Debug/Editor/shaders`). The driver symlinks its temporary workspace's `shaders` directory to that supplied folder. Reuse the same folder across smoke runs instead of copying shader files into each temporary workspace.
- Run the embedded graph check with `xvfb-run -a -s '-screen 0 1600x900x24' python3 Scripting/Tests/editor_workflow_linux.py Build/Debug/Editor/BitForgeEditor . Build/Debug/Editor/shaders main-shell-graph-embedded`.
- Avoid concurrent Editor smoke processes that write into the same shader cache. Do not use a cache nested inside a temporary smoke workspace as the shared cache.

## Git workflow

- Commit at meaningful checkpoints with descriptive messages (for example, baseline documentation, branding, build changes, foundation interfaces, and tests). Push coherent checkpoints to the verified fork branch when access permits.
- Review diffs before committing. Do not commit build outputs, caches, credentials, machine-specific configuration, or unrelated user changes. Do not force-push, rewrite shared history, delete branches, or push to upstream.
- If authentication or branch protection blocks a push, continue with safe local commits and report the blocker.
- Keep the branch buildable at major checkpoints. Do not knowingly push broken changes as completed work; document unresolved blockers.

## Documentation and completion

- Update the README with BitForge identity, upstream attribution, Linux build/run instructions, and supported build options.
- Add a concise architecture and scripting-readiness document covering retained engine systems, new foundations, integration points, coordinate/precision audit, known limitations, and recommended next steps for BitForge Scripting.
- Record baseline/final test results, available benchmark results, outstanding issues, and a short retain/extend/replace/implement assessment of major Wicked Engine systems for future BitForge development.
- At completion, leave a clean working tree except for pre-existing user changes, with meaningful commits and pushes where possible. Summarize changes, test results, commit hashes, and blockers.

## Acceptance criteria

- BitForge-branded engine and editor build and run on Linux, subject to explicitly reported environment blockers.
- Representative Wicked Engine functionality and asset compatibility are preserved.
- C++20 build preparation is complete or remaining compatibility blockers are documented.
- Minimal native object/lifetime and registration foundations are implemented and tested, with clear future scripting integration points.
- No BitForge Scripting compiler, interpreter, hot swapping, visual graph editor, or VeyraUI integration is added. Existing Lua remains functional.
- Required license notices remain intact, documentation is updated, and meaningful commits have been pushed to the verified fork where possible.
