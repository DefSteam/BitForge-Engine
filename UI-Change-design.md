# BitForge Editor UI Change Design

**Document status: In progress.** Each status describes the work required for this overhaul, not a claim that an existing feature is complete. Update statuses and link evidence as work proceeds.

**Status key:** Planned = not yet implemented for this design; In progress = work started but acceptance is unmet; Blocked = an identified external dependency prevents progress; Complete = acceptance criteria have been met and recorded. A part is complete only when its behavior, integration, and required checks pass.

## 1. Purpose and scope

**Status: In progress.** Give BitForge Editor a coherent, highly familiar Unreal Engine 5–inspired layout and interaction model: top menus and toolbar, central scene viewport or document, hierarchy, Details, Content Browser, output, and configurable windows. Match the organization, density, and behavior closely while retaining BitForge names, original icons and artwork, and Wicked Engine attribution. Create original assets and do not copy Unreal branding, proprietary icons, artwork, or code. A two-row main-editor menu shell and graph-workspace layout persistence are now partial implementations; the majority of the shared shell and panel migration remains open.

The overhaul covers the main editor, graph workspace, asset editors, dialogs, menus, panels, window management, and shared input and theme. Preserve working scene, content, Lua, graph, play, and debugging workflows. The existing scripting design remains authoritative for graph and runtime semantics. This document defines the UI target and migration plan; it does not authorize new scripting language features or change engine coordinates.

**Acceptance:** A user can move between scene editing, content management, graph authoring, play, and debugging in a consistent shell, customize the layout, restart and restore it, and recover the default layout. Functionality currently available in the editor remains reachable.

## 2. Current repository baseline

**Status: In progress — inventory and verification required.** The following is an initial source review, not a complete behavior audit:

- `Editor/Editor.cpp` and `Editor/Editor.h` own the main editor loop, scene viewport, selection, legacy top bar, `ComponentsWindow`, and `ContentBrowserWindow`. Their existing `wi::gui` windows and callbacks remain essential during migration.
- `Editor/ComponentsWindow.*` contains the existing entity tree and component editors; `Editor/ContentBrowserWindow.*` contains content browsing and project integration. Their services and operations should be reused, with UI representation migrated in stages.
- **UI implementation decision:** use Wicked Engine's native `wi::gui` for the main editor shell, graph-workspace controls, hierarchy and future editor panels. Do not use or extend VeyraUI in the Editor. The graph canvas remains a separate engine-rendered component, with its existing graph semantics and editing operations.
- `Editor/VeyraRuntime` is no longer built, linked, or referenced by the Editor. Its source snapshot remains in the checkout as an inert reference; it is not part of the Editor binary. Resolve its recorded provenance and license gap before redistributing that snapshot or reintroducing it as an Editor dependency. The root `VeyraUI/` reference directory is not a runtime dependency and remains untouched.
- `progress.md` records earlier build and smoke evidence, including Xvfb/NVIDIA shutdown problems. Establish a fresh baseline before modifying UI and preserve uncommitted and untracked user files.

**Acceptance:** Inventory every visible editor window and action, its source, owner, dependencies, input and scene effects; capture current Linux/Vulkan screenshots and workflow results; list gaps and existing failures in `progress.md`.

The menu and graph workspace workflows below are initial Xvfb evidence, not the required full window/action inventory or real-display validation. Current screenshots are retained in the temporary workflow directories reported by `editor_workflow_linux.py`.

## 3. Target layout and visual language

**Status: Planned.** Default scene layout:

**Visual reference:** [BitForge Editor UI concept](Content/Documentation/Images/bitforge-editor-ui-reference.png)

![Concept of the proposed BitForge Editor layout, showing the viewport, Scene Outliner, Details panel, and Content Browser](Content/Documentation/Images/bitforge-editor-ui-reference.png)

This generated concept illustrates the intended layout, visual density, and dark blue palette. It is not a screenshot of implemented features. Its scene, asset names, labels, and decorative mark are illustrative; the mark is not an approved Bitmark Systems logo. Docking, floating windows, and other interactions remain governed by the requirements and acceptance criteria below.

```text
┌─ BitForge Editor ───────────────────────────────────────────────┐
│ File  Edit  Window  Tools  Help                    project/status │
│ Save  selection/transform tools  snapping  Build  Play/Stop      │
├────────────────────────────────────────┬─────────────────────────┤
│ Viewport / open document tabs          │ Scene Outliner          │
│ viewport controls and overlays         │ search, hierarchy       │
│                                        ├─────────────────────────┤
│                                        │ Details                 │
│                                        │ search, components      │
├────────────────────────────────────────┴─────────────────────────┤
│ Content Browser | Output Log | other docked tabs                 │
├──────────────────────────────────────────────────────────────────┤
│ status, tasks, notifications                                    │
└──────────────────────────────────────────────────────────────────┘
```

The diagram specifies placement, not fixed geometry. Use a dense dark blue and charcoal palette, subtle glass-like surfaces where contrast remains clear, fine separators, small rounded corners, restrained shadows, and bright blue for selection and focus. Define shared semantic tokens for text, surfaces, borders, hover, active, selection, disabled, warning and error. Establish typography, spacing, icon sizing, tooltips and accessible contrast for all surfaces. Use original BitForge iconography, with text labels where helpful; support themes without relying on color alone. Validate at normal and enlarged UI scales, with narrow window fallback and no unreadable compressed controls.

**Acceptance:** Screenshots of each major surface show a consistent hierarchy and familiar layout; active, focused, selected, disabled and error states remain distinguishable at supported scales.

## 4. Docking, windows, and layout persistence

### 4.1 Dock model

**Status: In progress.** `Editor/Workspace/DockLayout` models stable panel IDs, tab stacks and nested splits; it validates candidate trees, applies panel moves transactionally, and calculates stack and divider rectangles subject to supplied minimum sizes. In the graph workspace, the model drives visible tab stacks in a nested right rail. Tabs can reorder, move to center/edge split targets with a preview, close and reopen; measured splitters resize and Escape cancels active tab or split drags. In the main scene editor, the viewport, Scene Outliner, Details, Content Browser and Output Log use native `wi::gui` tab bars over a persisted dock tree. The existing `ComponentsWindow` retains the entity tree, search, filters, selection and specialized inspectors; its tree is hosted by the Scene Outliner and its inspector widgets by a separate Details window. Both bind to the same scene and selection state. The old `scene.components` panel ID remains the Outliner ID, and saved legacy trees are migrated by adding `scene.details` below it; Xvfb `main-shell-layout-migration` verified that migration and its persisted custom-layout state. The default right rail places Scene Outliner above Details. Tabs can reorder within a stack or move to another stack's center or edge with a preview; Escape cancels. Scene Outliner can be center-docked into the viewport, and the viewport can be split beside Content Browser. Custom splitters resize by drag and restore their prior fraction on Escape or window focus loss. Dock drags cancel on Escape or focus loss. Native window resize handles update the Outliner width and height and active bottom-panel height in the default layout; the viewport render size, offset and hitbox follow its measured rectangle, and viewport tools stay within the active viewport bounds. Bottom tabs retain Ctrl+Tab and Ctrl+Shift+Tab switching when the native GUI does not own input. The native Window menu shows and hides Scene Outliner and Details independently. Linux Debug Xvfb main-shell docking, center docking, Output Log, panel restore, layout reset, layout recovery and layout migration workflows passed at 1600x900 with a shared shader cache; the compact visibility workflow also passed with its 960x760 Editor window on a 1600x900 Xvfb display. Cross-workspace moves, floating windows and docking every standard panel through every target remain unverified. There is no shared panel registry, keyboard resizing/reordering, graph-workspace drag focus-loss cancellation or floating support. Broader layout migration and integration remain open. Preserve preview-before-drop, transactional moves, split constraints, and usable central document space as more hosts are added.

Use a transactional drag state: a canceled drag, Esc, focus loss, invalid drop, or window destruction restores the prior layout and content ownership. A panel must never be duplicated, orphaned, or destroyed while a drag is pending. Offer keyboard access to select tabs, move focus, resize splits, move/dock panels and cancel. Docking must not mutate scenes or graph data.

**Acceptance:** Move every standard panel through center and edge docks, reorder tabs, resize, close and reopen, cancel drags, and handle minimum sizes without overlap, lost panels or unintended editor actions. Include nested splits and undo-free layout changes.

### 4.2 Floating windows and platform integration

**Status: Planned.** Dragging a panel outside a dock can create a resizable floating native window; support dragging it back, moving across monitors and snapping to dock targets. Native windows need independent focus, DPI, input routing, rendering surfaces and close handling while sharing the same editor process and document state. A closed floating window follows each panel's close policy; dirty documents prompt before any destructive closure. Dialog modality and clipboard behavior must be well-defined across windows.

Prototype native `wi::gui`, SDL3, and engine graphics/swapchain behavior first on Linux/Vulkan. Determine per-window event IDs, pointer capture, multi-window presentation, lifetime, compositor limitations and DPI behavior; use platform adapters for Windows and other targets, retaining existing paths. Floating native windows are a required target; an in-process overlay is only a temporary development step and must not be reported as satisfying detached-window behavior. Document any platform-specific constraint and do not claim untested support.

**Acceptance:** Detach, resize, focus, close, redock and restore panels across monitors; verify no lost input, leaked graphics resources or premature document destruction. Record compositor, display server, GPU and tested platforms.

### 4.3 Save, restore, and recovery

**Status: In progress.** The graph workspace persists its versioned dock tree and right-rail width in a per-user settings file outside project content. It writes via a temporary file and atomic replacement, validates before loading, prunes unknown panel IDs and falls back to a safe default on malformed data. The graph Window menu can reset the layout, close the active panel and show individual panels. Debug Xvfb `layout-persistence` verified split creation, close/reopen, process restart restoration and reset. The main scene editor stores its validated dock tree as single-line hex in the per-user layout config because the engine config parser is line-based; it accepts legacy one-line values and safely falls back on malformed data. The config stores active tabs, independent `outliner.visible` and `details.visible` flags, their legacy combined `components.visible` compatibility value, panel geometry, Content Browser/Output Log heights and bottom-tab order. The five-panel default tree contains the viewport, Scene Outliner, Details, Content Browser and Output Log; old trees without `scene.details` are migrated while preserving the Outliner layout. `Window > Reset Main Layout` restores the 338-pixel inspector width, 280-pixel Outliner panel height, independent visibility defaults, bottom-panel visibility and preferred heights. Xvfb `main-shell-panel-restore`, `main-shell-layout-reset`, `main-shell-layout-recovery`, `main-shell-layout-migration`, `main-shell-docking`, `main-shell-center-docking` and `main-shell-output-log` passed at 1600x900, including independent panel restore/hide, reset after visibility changes, malformed `main_dock` fallback with all five panel IDs, legacy Components-tree migration, tab switching/reordering, center-dock activation and restore, Escape cancellation, order restore after closing/reopening, resize, search, severity filtering, clipboard copy, clear and close. The docking workflows verify customized layouts after process restart. Named layouts, floating geometry, display/DPI recovery, other corrupt settings and version migration remain open; full acceptance is unmet.

**Acceptance:** Restart and restore across resize, DPI/monitor changes, missing displays, unknown panels, corrupt files, and version changes; reset must always recover a usable default without modifying project assets.

## 5. Menus, toolbar, and commands

### 5.1 Menu bar

**Status: In progress.** The main editor uses native `wi::gui` for File, Edit, Window, Tools and Help above the existing toolbar and scene tabs. They route New/Open/Save/Save As/project creation, recent files, Undo/Redo, existing panel visibility, 2D mode, Theme Editor, About and issue reporting through current editor services. Window exposes independent Scene Outliner and Details visibility controls; both show `[x]` or `[ ]` and persist in the per-user layout config. Content Browser and Output Log retain their own menu controls. Recent entries update from the existing per-user list and open through `EditorComponent::Open()`. Save and Undo/Redo display their existing shortcuts. Linux Xvfb `main-shell` at 1600x900 opened Content Browser by pointer, opened About with Alt+H/Down/Enter, closed it using F10/Left/Right/Down/Enter, and loaded a seeded recent Suzanne scene. The shared `wi::gui::ComboBox` gained Up/Down/Enter selection while its popup is active; Escape remains supported. The top menus also have Alt+F/E/W/T/H mnemonics. At logical widths below 1040, the header grows to a third row, scene tabs occupy their own row, and toolbar actions move into a native `More` menu, which can also open with Alt+M. The compact 960x760 Xvfb window opened `More`, resized Content Browser and hid Scene Outliner and Details independently under a 1600x900 display; the 1600x900 restore workflow reopened a saved Outliner-hidden/Details-visible state, and Reset Main Layout restored both defaults. When the scene strip exceeds its free width, a native scene picker lists every open scene, disambiguates duplicate labels, and keeps the active scene tab in the visible strip. `main-shell-scene-overflow` passed at 1600x900 with 13 open scenes, opening the picker and switching between the first and last scene. The Editor uses native `wi::gui` throughout; VeyraUI is not an Editor runtime or build dependency. Save All, import/export, selection and preferences commands, disabled-command reasons, complete dirty-document auditing and full focus/accessibility checks remain open.

**Acceptance:** Every migrated menu action reaches the existing service, displays valid state, respects focused document and unsaved changes, and works by keyboard and pointer.

### 5.2 Toolbar and status

**Status: In progress.** The existing actions and scene tabs have moved to a second row below the new menus, preserving their existing callbacks. At logical widths below 1040, actions move into a native `More` menu on a third row while scene tabs use the second row. The scene strip now reserves the toolbar region at wide widths and uses a native scene picker when its remaining space fills; the active scene tab stays visible, and picker items use stable scene IDs. The actions have not yet been grouped into the target save/selection/transform/snapping/build/play sections, and no task/status area is implemented. Preserve actual engine settings and scene state, show active modes and play state, and expose descriptions in tooltips. Graph compilation remains manual; package/build actions perform required AOT compilation. The status area reports tasks, errors, source control state only if available, and actionable notifications without masking errors.

**Acceptance:** Controls and shortcuts invoke the same underlying actions as existing workflows, reflect state changes made elsewhere, and remain usable at small widths.

## 6. Central viewport and document workspaces

### 6.1 Scene viewport

**Status: In progress.** The existing scene render path now follows the measured dock rectangle for render-target size, viewport offset and pointer hit testing. The native Scene Viewport tab can be dragged to another stack's center or edge with a preview, and custom splitters resize the viewport with minimum-size constraints. A 1600x900 Xvfb workflow verifies center-docking Components into the viewport stack; another verifies an edge split beside Content Browser, splitter resizing, cancellation, and restore after restart. Camera/view modes, projection, show flags, overlays and viewport options still need migration into the target toolbar. Preserve camera navigation, selection, gizmos, transforms, snapping, drag/drop, picking and play-in-editor. Route coordinates through the actual panel rectangle and per-window DPI scale; clip and resize render targets correctly. Focus and mouse capture determine whether viewport shortcuts apply. Multiple views, if added, must have explicit camera and rendering ownership and not disrupt the existing scene.

**Acceptance:** Open a representative scene, navigate, select, transform, undo/redo, import/place content, play/stop, resize/dock, and save/reopen with correct input and rendering.

### 6.2 Document and graph workspace

**Status: Planned.** Use central document tabs for scene, graph and supported asset editors, with dirty indicators, close/save prompts, tab reorder and explicit active document. Integrate graph controls into the shared shell while retaining `GraphDocument` transactions, the dedicated GPU canvas, source/layout separation, compiler and debug behavior. Graph pan, zoom, wires, selection and shortcuts operate only when the canvas owns appropriate focus. Preserve play-session isolation and manual compile; no silent compilation on layout edits.

**Acceptance:** Open, switch, edit, save, close and reopen scene and graph documents; validate canvas clipping, zoom and pointer mapping after docking/resizing, undo/redo and live Debug play behavior.

## 7. Standard panels

### 7.1 Scene Outliner / hierarchy

**Status: In progress.** The main editor now exposes the existing `ComponentsWindow` entity tree, search and component filters through a separate native `wi::gui` Scene Outliner dock panel. It keeps the existing scene selection and entity operations. The right rail places it above Details, and its stable dock ID remains `scene.components` so older saved layouts can migrate. The graph workspace also has a native `wi::gui::TreeList` backed by the active scene, with single selection sent to existing editor selection and history. Its native search applies case-insensitive name filtering and keeps matching entities' ancestor paths visible. Debug Xvfb `struct-field` passed both an empty-result query (which did not select a hidden row) and a matching query, then selected the actor, completed Play/Stop, saved through the main editor's native File menu and verified Ctrl+S quicksave. Main-editor Xvfb `main-shell` at 1600x900 now also selects Suzanne in the Scene Outliner and verifies its Details component list updates. `main-shell-layout-reset` independently hides and restores Scene Outliner and Details, and `main-shell-panel-restore` restarts with Outliner hidden and Details visible. Multi-selection, focus/frame, rename, visibility actions, reparenting, large-scene virtualization, keyboard navigation and bidirectional selection/edit synchronization remain open. Present actual scene entities in a searchable, sortable, expandable parent/child tree with selection synchronized to the existing editor selection and Details panel. Support selection modifiers and existing safe context actions. Reparent only through existing scene/undo mechanisms with cycle checks and clear feedback. Refresh for scene changes without losing expansion, selection or scroll unnecessarily; handle stale/deleted entities and large scenes. All Editor surfaces use native `wi::gui`; VeyraUI is not used or linked.

**Acceptance:** Verify hierarchy and selection in both directions, rename/reparent/undo, deletion, filtering, collapsed branches and stale entities on a populated scene. Review the existing uncommitted hierarchy experiment against these requirements.

### 7.2 Details and inspectors

**Status: In progress.** A separate native `wi::gui::Window` with stable dock ID `scene.details` now hosts the existing specialized component inspectors and add-component control. The `ComponentsWindow` continues to own entity tree, search, filters and scene selection; its inspector widgets use the new Details host, so current selection and scene editing services remain the shared source of truth. Details can be hidden, restored and docked independently, and older dock trees receive a Details stack below the existing Components/Outliner stack. The 1600x900 `main-shell` smoke selected Suzanne in Scene Outliner and verified that Details populated its Name, Layer, Transform, Material, Mesh and Object component sections. A native Details text field filters component sections by case-insensitive title match; the mixed-case Transform workflow verifies this, while individual property labels are not searched. VeyraUI is not used or linked for these controls. Property-level search/grouping, multi-selection, richer identity/component summaries and automated representative property edits remain open. Preserve current validation, units, tooltips, asset pickers, specialized editors, history and serialization while migrating; cancel/focus loss must not leave partial invalid data. Show mixed values and read-only/unsupported state honestly. Apply the same native `wi::gui` conventions to graph nodes, pins and assets without conflating their selection models.

**Acceptance:** Edit representative transforms, render, physics and script properties; verify multi-selection, invalid inputs, undo/redo, scene reload and selection changes.

### 7.3 Content Browser

**Status: In progress.** The main editor's existing Content Browser and Output Log share a native `wi::gui` bottom tab stack in the default scene layout. `DockLayout` places the stack below the viewport; selecting a tab makes that panel active and retains each panel's saved height. Tabs can be reordered within the stack or moved to another stack's center/edge target with a preview; Escape cancels, and custom order/layout persists after restart. Ctrl+Tab and Ctrl+Shift+Tab switch the bottom tabs while the native GUI does not own input. Each window's native top edge resizes its panel, and the resulting height and active-panel visibility are saved in the editor's per-user layout config. The compact 960x760 Xvfb workflow opened Content Browser from the native toolbar overflow, resized it from 213 to about 294 logical pixels and verified the saved setting. Full-width 1600x900 Xvfb workflows verified panel restore, layout reset, Output Log resize and reorder/cancel, plus center-docking Components into the viewport stack and an edge split beside Content Browser. Dragging between scene and graph workspaces is not implemented. The project/source root tree, breadcrumbs, back/forward, list/grid modes, drag/drop into viewport/inspector/graph, filesystem watching and large-directory progress remain open. Preserve safe canonical project boundaries, stable graph/asset IDs and explicit confirmation for destructive operations while migrating the existing create, import, open, rename, duplicate, delete and reveal actions.

**Acceptance:** Exercise nested roots, overlapping roots, search, file changes, asset opening/import, safe rename/reference preservation, drag/drop, undo where supported and external-path rejection. Never claim unsupported operations work.

### 7.4 Output, logs and diagnostics

**Status: In progress.** The main editor provides a native `wi::gui` Output Log in the `DockLayout` bottom tab stack shared with Content Browser. Activating its tab selects it as the sole active bottom panel. The default workspace stores per-panel preferred heights; customized layouts store the bottom split fraction in the dock tree. Closing Output Log returns the stack to Content Browser, and reopening a closed tab restores its saved order. The log reads a thread-safe snapshot of the existing bounded backlog, displays timestamps, filters by severity and message text, and provides clear and copy actions. `Window > Output Log` and the compact `More` menu reopen it, and its active visibility persists in user layout settings. Xvfb `main-shell-output-log` passed at 1600x900, including pointer and keyboard tab switching, reorder preview/commit in both directions, Escape cancellation, order restore after closing/reopening, bottom-split resize, message search, severity filtering, clipboard copy, clear, close and saved visibility checks after shutdown. The latest screenshot is `/tmp/bitforge-workspace-ui.hgfmt2s6/main-output-log.png`; the driver symlinked its shader directory to `Build/Debug/Editor/shaders`. Source navigation, category filters and diagnostics outside the existing backlog remain open. The legacy HOME backlog overlay remains available.

**Acceptance:** Generate representative compiler, import and runtime diagnostics, filter and navigate to their sources, close/reopen the panel, and verify bounded operation under a log burst.

### 7.5 Other editor windows

**Status: Planned.** Inventory and migrate material, terrain, animation, physics, graphics, audio, profiling, preferences and other existing windows into registered panels or document tabs. Preserve specialized controls and non-modal workflows; Window menu reopens closed panels. Keep dialogs and file pickers modal only where appropriate. Each migration requires its own behavior checklist and regression evidence.

**Acceptance:** Every existing user-facing editor window remains discoverable and usable, and its edits, file operations and scene state persist correctly.

## 8. Input, accessibility, DPI and rendering

### 8.1 Focus and interaction

**Status: Planned.** Define one routing order: native modal dialog, active popup/drag, focused widget or panel, focused document, then global commands. Track focus per native window, text input/IME, pointer capture, cursor, hover and drag ownership. Suppress scene and graph shortcuts while text editing or modal interaction consumes them; restore prior valid focus after popup/drag closure. Support keyboard navigation, visible focus, shortcuts, context menus and tooltips throughout. Provide accessible names and control roles where platform support exists; evaluate screen reader support and document limits.

**Acceptance:** Test text entry and IME, shortcuts, tab traversal, selection, focus changes, drag cancellation, modal dialogs, keyboard-only panel use and cross-window focus without accidental scene/graph input.

### 8.2 Scale, performance and visual quality

**Status: Planned.** Use logical layout units and per-window physical pixel conversion. Recompute geometry, hit tests, clip rectangles, font resources and render targets on DPI or viewport changes; support scaling and mixed-DPI monitors. Use retained layout invalidation, bounded panel updates and virtualized long trees/lists where needed. Measure frame time, allocation and memory with a representative large scene and graph, including dock drags and scrolling. Keep the scripting design's 120 FPS graph interaction target as a target until measured; record hardware and percentiles.

**Acceptance:** Test supported scale factors and monitor transitions, clipping and hit positions; compare documented before/after frame time and memory, investigate material regressions and report limits.

## 9. Architecture and migration

**Status: Planned.** Build on native `wi::gui`, the engine graphics abstraction and existing editor services. Introduce a workspace/dock controller, panel registry, layout serializer, command registry, input/focus router and per-window host with explicit ownership and teardown. Panels bind to shared editor state through narrow adapters; preserve one authoritative scene selection, history, asset registry and project state. The graph canvas remains a separate engine-rendered component. Keep UI callbacks on the editor thread; background asset work posts results to a safe UI point. Never let exceptions cross the legacy no-exceptions boundary.

Use `wi::gui` for every Editor surface, including graph-workspace controls. The Editor no longer builds or links `Editor/VeyraRuntime`; its retained source snapshot is inert and the root `VeyraUI/` tree is not used. Keep the graph canvas as an engine-rendered component and maintain its existing command routing and document transactions. Record a concrete behavior matrix before removing any surface. Ensure exactly one input owner for each rectangle and one source of truth for each operation. Prototype native windowing, clipboard/IME and resizing before fixing public interfaces. Maintain Linux/Vulkan first and preserve other platform code paths.

**Acceptance:** Written ownership/lifetime and event-routing diagrams, platform findings, and an action-by-action mapping prove that the shared shell retains all existing functionality. Major checkpoints build and remain usable.

## 10. Implementation sequence and gates

**Status: Planned.** Work in these ordered, reviewable stages; each part requires a status and evidence in `progress.md` before it is considered complete.

1. **Baseline and inventory — In progress.** Audit all windows, actions, input, display/platform behavior, existing uncommitted work and measured scene/graph performance. Capture reference screenshots and smoke results.
2. **Theme, commands and shell prototype — In progress.** The native `wi::gui` shell adds File/Edit/Window/Tools/Help command routing, pointer and keyboard smoke coverage, and a responsive toolbar overflow row. Shared theme tokens, the full command inventory and a shared central workspace remain open. VeyraUI is not the selected shell runtime.
3. **Docking and persistence — In progress.** The graph workspace has nested visible stacks, tab/split drag, splitters, close/reopen, per-user save/restore/reset and an Xvfb restart workflow. The scene editor has a persisted five-panel tree for viewport, Scene Outliner, Details, Content Browser and Output Log; tabs switch, reorder, center/edge dock, resize and cancel. Outliner/Details visibility persists independently, old Components-only trees migrate, and reset restores the default right-rail split. Viewport/Outliner center docking and viewport edge splitting pass at 1600x900. Cross-editor moves, floating native windows, keyboard panel movement, graph-workspace focus-loss cancellation, monitor/DPI transitions and multi-window lifecycle remain open.
4. **Scene workspace — In progress.** The viewport follows measured dock geometry and keeps its controls inside its active dock rectangle. The existing ComponentsWindow continues to own hierarchy, selection and inspector services, while its tree and specialized Details widgets now render in separate native `wi::gui` windows. Both panels can be toggled independently and old layouts are migrated. Details has a native text field that filters component sections by section title, case-insensitively; individual property labels are not searched. A shared panel registry, complete selection/focus improvements and broader scene-layout testing remain open.
5. **Content and output — In progress.** Content Browser and Output Log share the persisted default bottom dock stack and can move to other main-editor dock stacks; project-root navigation, asset drop, diagnostics source navigation and cross-editor docking remain open.
6. **Graph and asset documents — Planned.** Embed graph canvas and controls in document tabs, migrate remaining asset windows, preserve Debug and manual compile workflows.
7. **Hardening and parity — Planned.** Complete keyboard/accessibility, visual consistency, persistence recovery, performance, multi-window and cross-platform checks. Resolve regressions and remaining inventory gaps.
8. **Release gate — Planned.** Perform representative integrated Linux/Vulkan smoke and regression, document actual platform coverage, compare baseline measurements, review licenses, update user documentation and checkpoint changes according to repository workflow.

## 11. Verification matrix

**Status: In progress.** `BitForgeDockLayoutTest` covers dock tree validation, split constraints, panel identity, moves, indexed reopening and order restoration. Xvfb workflows cover graph drag/resize/persistence/reset and main-shell pointer/keyboard menu activation. After the native graph-controls migration, `main-shell`, `main-shell-compact`, `members`, `debug`, `struct-field`, and `struct-reload` completed. The `struct-field` workflow additionally verified empty and matching Scene Outliner searches, hidden-row rejection, native TreeList selection, Play/Stop, File-menu scene save and Ctrl+S quicksave. At 1600x900, `main-shell-panel-restore`, `main-shell-layout-reset`, `main-shell-layout-recovery`, and `main-shell-layout-migration` pass; panel restore covers Outliner hidden with Details visible, reset checks independent toggles and default proportions, recovery seeds malformed dock data and verifies the five-panel fallback tree, and migration converts the old Components layout. `main-shell` selects Suzanne in Scene Outliner and verifies the corresponding Details component list appears; a mixed-case `tRaNsFoRm` query also filters the visible sections to Transform. `main-shell-docking` passed with edge preview/cancel, viewport drop, splitter cancel/resize, and layout restoration after restart. `main-shell-center-docking` passed with Scene Outliner center preview/cancel, viewport tab activation, same-stack serialization and restart restore; both main docking workflows use a shared `Build/Debug/Editor/shaders` cache via temporary-workspace symlink. `main-shell-output-log` passed with pointer and Ctrl+Tab/Ctrl+Shift+Tab switching, tab reorder preview/commit/cancel, order restore after closing/reopening, visibility, bottom-split resize and persistence, search, severity filters, copy and clear. `main-shell-scene-overflow` and `main-shell` passed at 1600x900; all main-shell workflows use the shared shader cache. Other malformed settings, focus routing, full bidirectional selection/property-edit coverage, real display/compositor behavior, detached windows, DPI transitions, large trees and full scene/content/import/graph regression remain open. Use real public behavior and record platform conditions; screenshots alone do not establish interaction success.

Run Linux Debug and Development builds and representative Release checks as appropriate; retain sanitizer checks for ownership and lifecycle. Record commands, actual outputs, hardware, display server and known driver failures. Run Windows/macOS checks only when toolchains and displays are available. Graphical tests on Xvfb do not substitute for a real display when compositor or driver behavior differs. No success is inferred from a screenshot alone.

**Acceptance:** Required scenarios pass or an actual environmental blocker and its impact are explicitly recorded; no existing workflow regresses. The first editor gate requires a representative integrated Linux/Vulkan project/scene and graph smoke with panel focus, keyboard input and graceful shutdown.

## 12. Risks, decisions and completion criteria

**Status: In progress.** Key risks are native multi-window graphics support, focus and capture conflicts between `wi::gui` controls and the engine-rendered graph canvas, lost unsaved work on panel closure, hierarchy/selection divergence, invalid persisted layouts, performance in large scenes and platform compositor differences. Mitigate by prototyping platform boundaries first, using shared editor state, versioned validated layout data, transactional drags and staged migration; keep reproducible evidence and unresolved issues in `progress.md`.

Defaults to validate before implementation: one primary scene workspace, central document tabs, outliner above Details on the right, Content Browser and Output below, per-user layout storage, and native floating windows. Adjust sizes and shortcuts after usability checks without changing the underlying ownership model.

**Completion — Planned:** All sections above have passing evidence, the full window/action inventory is migrated, docking and floating windows behave as specified, layouts survive restart and recovery, representative scene/content/graph/play workflows work, visual and accessibility checks are recorded, and documentation accurately distinguishes verified platforms from untested ones.
