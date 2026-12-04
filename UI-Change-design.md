# BitForge Editor UI Change Design

**Document status: In progress.** Each status describes the work required for this overhaul, not a claim that an existing feature is complete. Update statuses and link evidence as work proceeds.

**Status key:** Planned = not yet implemented for this design; In progress = work started but acceptance is unmet; Blocked = an identified external dependency prevents progress; Complete = acceptance criteria have been met and recorded. A part is complete only when its behavior, integration, and required checks pass.

## 1. Purpose and scope

**Status: Planned.** Give BitForge Editor a coherent, highly familiar Unreal Engine 5–inspired layout and interaction model: top menus and toolbar, central scene viewport or document, hierarchy, Details, Content Browser, output, and configurable windows. Match the organization, density, and behavior closely while retaining BitForge names, original icons and artwork, and Wicked Engine attribution. Create original assets and do not copy Unreal branding, proprietary icons, artwork, or code.

The overhaul covers the main editor, graph workspace, asset editors, dialogs, menus, panels, window management, and shared input and theme. Preserve working scene, content, Lua, graph, play, and debugging workflows. The existing scripting design remains authoritative for graph and runtime semantics. This document defines the UI target and migration plan; it does not authorize new scripting language features or change engine coordinates.

**Acceptance:** A user can move between scene editing, content management, graph authoring, play, and debugging in a consistent shell, customize the layout, restart and restore it, and recover the default layout. Functionality currently available in the editor remains reachable.

## 2. Current repository baseline

**Status: In progress — inventory and verification required.** The following is an initial source review, not a complete behavior audit:

- `Editor/Editor.cpp` and `Editor/Editor.h` own the main editor loop, scene viewport, selection, legacy top bar, `ComponentsWindow`, and `ContentBrowserWindow`. Their existing `wi::gui` windows and callbacks remain essential during migration.
- `Editor/ComponentsWindow.*` contains the existing entity tree and component editors; `Editor/ContentBrowserWindow.*` contains content browsing and project integration. Their services and operations should be reused, with UI representation migrated in stages.
- `Editor/GraphWorkspace/GraphWorkspace.*` hosts VeyraUI controls around `GraphCanvas`; graph rendering and interaction remain engine-rendered and independent of VeyraUI. The workspace currently takes over editor update/input while active. Its tabbed rail and initial scene list provide partial integration; see section 7.1 for validation and remaining work.
- `Editor/VeyraRuntime` is the tracked retained UI runtime. Its public API includes roots, canvas/box/scroll layouts, widgets, reparenting, focus and scaling. Docking and detached native windows must be investigated and implemented or integrated as needed; their availability is not assumed. The root `VeyraUI/` reference directory is not a runtime dependency.
- The runtime snapshot's README records missing provenance/license terms. Resolve distribution terms before shipping that snapshot; do not infer permission from its presence.
- `progress.md` records earlier build and smoke evidence, including Xvfb/NVIDIA shutdown problems. Establish a fresh baseline before modifying UI and preserve uncommitted and untracked user files.

**Acceptance:** Inventory every visible editor window and action, its source, owner, dependencies, input and scene effects; capture current Linux/Vulkan screenshots and workflow results; list gaps and existing failures in `progress.md`.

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

**Status: In progress.** `Editor/Workspace/DockLayout` models stable panel IDs, tab stacks and nested splits; it validates candidate trees, applies panel moves transactionally, and calculates stack and divider rectangles subject to supplied minimum sizes. The graph rail uses the model for its single-stack rectangle and active panel identity, and supports dragging tabs to reorder within that rail, with a drop marker and Escape cancellation. The Debug Xvfb `unsigned` workflow exercised reordering, cancellation, resize and subsequent graph authoring. The existing graph workspace rail also has a draggable, bounded divider. The host is not yet connected to visual split placement or movement between dock areas; panel metadata, keyboard resizing, focus-loss handling and persistence remain open. Each panel needs a title, icon, minimum/preferred size, capabilities, content owner and close policy. Drag a tab or group to a highlighted center/edge target to tab or split; show a preview before dropping. Support reorder, activate, close, reopen, split, drag to another dock, collapse empty containers and resize via splitters. Clamp split sizes to available space; preserve a usable central document area. Double-click tab behavior and splitter reset should be consistent and documented.

Use a transactional drag state: a canceled drag, Esc, focus loss, invalid drop, or window destruction restores the prior layout and content ownership. A panel must never be duplicated, orphaned, or destroyed while a drag is pending. Offer keyboard access to select tabs, move focus, resize splits, move/dock panels and cancel. Docking must not mutate scenes or graph data.

**Acceptance:** Move every standard panel through center and edge docks, reorder tabs, resize, close and reopen, cancel drags, and handle minimum sizes without overlap, lost panels or unintended editor actions. Include nested splits and undo-free layout changes.

### 4.2 Floating windows and platform integration

**Status: Planned.** Dragging a panel outside a dock can create a resizable floating native window; support dragging it back, moving across monitors and snapping to dock targets. Native windows need independent focus, DPI, input routing, rendering surfaces and close handling while sharing the same editor process and document state. A closed floating window follows each panel's close policy; dirty documents prompt before any destructive closure. Dialog modality and clipboard behavior must be well-defined across windows.

Prototype SDL3, engine graphics/swapchain and VeyraUI support first on Linux/Vulkan. Determine per-window event IDs, pointer capture, multi-window presentation, lifetime, compositor limitations and DPI behavior; use platform adapters for Windows and other targets, retaining existing paths. Floating native windows are a required target; an in-process overlay is only a temporary development step and must not be reported as satisfying detached-window behavior. Document any platform-specific constraint and do not claim untested support.

**Acceptance:** Detach, resize, focus, close, redock and restore panels across monitors; verify no lost input, leaked graphics resources or premature document destruction. Record compositor, display server, GPU and tested platforms.

### 4.3 Save, restore, and recovery

**Status: Planned.** Persist versioned per-user workspace layouts outside project content: stable panel IDs, tab order/active tab, split ratios, floating geometry and monitor/DPI hints. Save atomically and validate before loading. Clamp off-screen windows to available displays, tolerate removed or unknown panels, reject malformed/cyclic layouts, and provide a safe default on failure. Separate scene and graph workspace defaults, allow named layouts, reset, and reopen from the Window menu. Do not serialize transient popups, pointer capture or object pointers.

**Acceptance:** Restart and restore across resize, DPI/monitor changes, missing displays, unknown panels, corrupt files, and version changes; reset must always recover a usable default without modifying project assets.

## 5. Menus, toolbar, and commands

### 5.1 Menu bar

**Status: Planned.** Provide File, Edit, Window, Tools and Help menus at the top, with appropriate project/scene open, save/save all, recent files, import/export, undo/redo, selection, preferences, panel visibility, layouts, diagnostics and about actions. Organize existing actions by intent, keep shortcuts visible, gray unavailable commands with a reason where useful, and preserve dirty-document prompts. Menus support pointer and keyboard navigation, mnemonic access, submenus, dismissal on Esc/outside click and correct focus restoration. Audit existing actions before deciding exact placement so none disappear.

**Acceptance:** Every migrated menu action reaches the existing service, displays valid state, respects focused document and unsaved changes, and works by keyboard and pointer.

### 5.2 Toolbar and status

**Status: Planned.** Group save, selection/transform mode, local/world space, snapping and increments, viewport options, build/compile, and play controls. Preserve actual engine settings and scene state, show active modes and play state, and expose descriptions in tooltips. Graph compilation remains manual; package/build actions perform required AOT compilation. The status area reports tasks, errors, source control state only if available, and actionable notifications without masking errors. Overflow handles small widths without hiding commands permanently.

**Acceptance:** Controls and shortcuts invoke the same underlying actions as existing workflows, reflect state changes made elsewhere, and remain usable at small widths.

## 6. Central viewport and document workspaces

### 6.1 Scene viewport

**Status: Planned.** Embed the existing scene render path in a dockable central viewport with camera/view mode, projection, show flags, overlays and viewport options. Preserve camera navigation, selection, gizmos, transforms, snapping, drag/drop, picking and play-in-editor. Route coordinates through the actual panel rectangle and DPI scale; clip and resize render targets correctly. Focus and mouse capture determine whether viewport shortcuts apply. Multiple views, if added, must have explicit camera and rendering ownership and not disrupt the existing scene.

**Acceptance:** Open a representative scene, navigate, select, transform, undo/redo, import/place content, play/stop, resize/dock, and save/reopen with correct input and rendering.

### 6.2 Document and graph workspace

**Status: Planned.** Use central document tabs for scene, graph and supported asset editors, with dirty indicators, close/save prompts, tab reorder and explicit active document. Integrate graph controls into the shared shell while retaining `GraphDocument` transactions, the dedicated GPU canvas, source/layout separation, compiler and debug behavior. Graph pan, zoom, wires, selection and shortcuts operate only when the canvas owns appropriate focus. Preserve play-session isolation and manual compile; no silent compilation on layout edits.

**Acceptance:** Open, switch, edit, save, close and reopen scene and graph documents; validate canvas clipping, zoom and pointer mapping after docking/resizing, undo/redo and live Debug play behavior.

## 7. Standard panels

### 7.1 Scene Outliner / hierarchy

**Status: In progress.** The graph workspace has an initial scrollable, sorted and indented scene list backed by the active scene, with single selection sent to the existing editor selection and history. Its Debug `struct-field` Xvfb workflow selected an authored actor and completed play and graceful shutdown. This is an initial integration: filtering, expandable branches, multiselection, scene editing actions, large-scene virtualization and full Details synchronization remain open. Present actual scene entities in a searchable, sortable, expandable parent/child tree with selection synchronized to the existing editor selection and Details panel. Support multi-selection, selection modifiers, focus/frame, rename, visibility where supported, and existing safe context actions. Reparent only through existing scene/undo mechanisms with cycle checks and clear feedback. Refresh for scene changes without losing expansion, selection or scroll unnecessarily; handle stale/deleted entities and large scenes. Indicate filtered descendants and provide keyboard navigation.

**Acceptance:** Verify hierarchy and selection in both directions, rename/reparent/undo, deletion, filtering, collapsed branches and stale entities on a populated scene. Review the existing uncommitted hierarchy experiment against these requirements.

### 7.2 Details and inspectors

**Status: Planned.** Show the current selection's identity, component list, searchable grouped properties and actions using existing component editors and native reflection where appropriate. Preserve current specialized editors, validation, units, tooltips, asset pickers and multi-selection behavior. Changes use existing scene history and serialization; cancel/focus loss cannot leave partial invalid data. Show mixed values and read-only/unsupported state honestly. The same inspector conventions apply to graph nodes, pins and assets without conflating their selection models.

**Acceptance:** Edit representative transforms, render, physics and script properties; verify multi-selection, invalid inputs, undo/redo, scene reload and selection changes.

### 7.3 Content Browser

**Status: Planned.** Provide dockable folder tree and content area with project/source/content roots, breadcrumbs, back/forward, search/filter, sorting, list/grid views, thumbnails or type icons, and clear project versus external/recent context. Support existing create, import, open, rename, duplicate, delete and reveal actions according to permissions; use safe canonical project boundaries, stable graph/asset IDs and explicit confirmation for destructive operations. Support refresh on filesystem changes and drag assets into valid viewport, inspector and graph targets. Expose `.bfproj`, `.bf`, scenes, models, textures, audio and supported content through their actual handlers. Show loading/errors and large-directory progress.

**Acceptance:** Exercise nested roots, overlapping roots, search, file changes, asset opening/import, safe rename/reference preservation, drag/drop, undo where supported and external-path rejection. Never claim unsupported operations work.

### 7.4 Output, logs and diagnostics

**Status: Planned.** Add a dockable output panel using existing backlog and diagnostics, with severity/category filters, search, clear/copy, timestamps and navigation to graph/source locations where available. Include compile, import and runtime errors. Bound retained entries and avoid blocking the frame loop; preserve accessible error state when the panel is closed. Existing profiler and diagnostics remain reachable.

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

**Status: Planned.** Build on tracked `Editor/VeyraRuntime`, the engine graphics abstraction and existing editor services. Introduce a workspace/dock controller, panel registry, layout serializer, command registry, input/focus router and per-window host with explicit ownership and teardown. Panels bind to shared editor state through narrow adapters; preserve one authoritative scene selection, history, asset registry and project state. The graph canvas remains a separate engine-rendered component. Keep UI callbacks on the editor thread; background asset work posts results to a safe UI point. Never let exceptions cross the legacy no-exceptions boundary.

Incrementally migrate legacy `wi::gui` controls to VeyraUI, choosing a tested bridge or replacement per panel. Record a concrete compatibility matrix before removing any legacy surface. During migration ensure exactly one input owner for each rectangle and one source of truth for each operation; do not claim the overall UI uses VeyraUI until migration is verified. Prototype render composition, native windows, clipboard/IME and resizing before fixing public interfaces. Maintain Linux/Vulkan first and preserve other platform code paths.

**Acceptance:** Written ownership/lifetime and event-routing diagrams, platform findings, and an action-by-action mapping prove that the shared shell retains all existing functionality. Major checkpoints build and remain usable.

## 10. Implementation sequence and gates

**Status: Planned.** Work in these ordered, reviewable stages; each part requires a status and evidence in `progress.md` before it is considered complete.

1. **Baseline and inventory — In progress.** Audit all windows, actions, input, display/platform behavior, existing uncommitted work and measured scene/graph performance. Capture reference screenshots and smoke results.
2. **Theme, commands and shell prototype — Planned.** Establish shared design tokens, menus, toolbars, command routing and a central workspace on VeyraUI. Prove legacy integration and focus without removing working features.
3. **Docking and persistence — In progress.** Implement tab stacks, splitters, drag/drop, keyboard operations, save/restore/reset and native floating window prototype; validate lifecycle and monitor/DPI transitions. The graph workspace rail splitter is an initial local interaction; it is not a shared docking system.
4. **Scene workspace — Planned.** Embed viewport, migrate outliner and Details, synchronize selection and preserve scene history, tools and play.
5. **Content and output — Planned.** Dock project-aware browser and output; integrate file operations, asset drop and diagnostics.
6. **Graph and asset documents — Planned.** Embed graph canvas and controls in document tabs, migrate remaining asset windows, preserve Debug and manual compile workflows.
7. **Hardening and parity — Planned.** Complete keyboard/accessibility, visual consistency, persistence recovery, performance, multi-window and cross-platform checks. Resolve regressions and remaining inventory gaps.
8. **Release gate — Planned.** Perform representative integrated Linux/Vulkan smoke and regression, document actual platform coverage, compare baseline measurements, review licenses, update user documentation and checkpoint changes according to repository workflow.

## 11. Verification matrix

**Status: Planned.** Add focused automated coverage for dock tree validation, split constraints, panel identity, drag cancel/restore, serialization/migration, missing panels/monitors, command/focus routing, selection synchronization and path-safe content operations. Use meaningful tests against real public behavior. Add integration workflows for project and scene opening, viewport interaction, content import/open, graph authoring, panel focus and keyboard, detach/redock, resize, restart/restore, play, compile diagnostics and graceful exit. Validate narrow windows, multiple DPI settings, large trees and multiple displays where available.

Run Linux Debug and Development builds and representative Release checks as appropriate; retain sanitizer checks for ownership and lifecycle. Record commands, actual outputs, hardware, display server and known driver failures. Run Windows/macOS checks only when toolchains and displays are available. Graphical tests on Xvfb do not substitute for a real display when compositor or driver behavior differs. No success is inferred from a screenshot alone.

**Acceptance:** Required scenarios pass or an actual environmental blocker and its impact are explicitly recorded; no existing workflow regresses. The first editor gate requires a representative integrated Linux/Vulkan project/scene and graph smoke with panel focus, keyboard input and graceful shutdown.

## 12. Risks, decisions and completion criteria

**Status: Planned.** Key risks are native multi-window graphics support, focus and capture conflicts between legacy and VeyraUI, lost unsaved work on panel closure, hierarchy/selection divergence, invalid persisted layouts, performance in large scenes, platform compositor differences, and unconfirmed VeyraUI distribution terms. Mitigate by prototyping platform boundaries first, using shared editor state, versioned validated layout data, transactional drags and staged migration; keep reproducible evidence and unresolved issues in `progress.md`.

Defaults to validate before implementation: one primary scene workspace, central document tabs, outliner above Details on the right, Content Browser and Output below, per-user layout storage, and native floating windows. Adjust sizes and shortcuts after usability checks without changing the underlying ownership model.

**Completion — Planned:** All sections above have passing evidence, the full window/action inventory is migrated, docking and floating windows behave as specified, layouts survive restart and recovery, representative scene/content/graph/play workflows work, visual and accessibility checks are recorded, and documentation accurately distinguishes verified platforms from untested ones.
