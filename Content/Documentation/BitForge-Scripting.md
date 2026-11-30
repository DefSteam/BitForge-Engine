# BitForge Scripting implementation

See the sample project for build and reproduction commands. [Sample project](../../Samples/BitForgeScripting/README.md)

## Source and compilation

`.bfproj` declares source roots. The project loader finds `.bf` files and checks stable asset IDs. Each source file owns the class or library and its graphs. The individual graph contains stable node and pin IDs. Separate `.bflayout` position files use the same IDs. Canonical writers sort the unordered records. Layout changes leave the semantic fingerprint unchanged.

The shared engine CLI creates a starter project, validates graphs semantically, compiles project graphs to C++20 source, and executes a selected scalar function test with an expected result. The `ir` and native emission commands also run semantic compilation. The test runner verifies bytecode and executes against the registered actor host; it is a development test tool, not a game runtime. The current compiler resolves function and event signatures, validates links and dependencies, and lowers to typed basic blocks. Functions call other functions by asset and graph ID. Scene-bound lifecycle events have a void signature and no parameters. The first executable types are `i32` and `bool`. Checked integer arithmetic and source IDs carry through both backends. Calls with results write initialized frame locals after successful return.

The C++ backend generates direct function calls between ahead-of-time bodies. The sample package links generated code, engine code and the scene lifecycle bridge. Build targets for the script compiler and VM serve tool and test binaries. Development and Release sample audits cover the actual ELF symbols and dependency lists.

## Scene ownership and actor events

`Scene::actor_scripts` is a versioned component manager in the existing scene library. It stores a source asset ID and up to three lifecycle graph IDs for start, update and stop. The scene archive remaps the owning entity just as it does for other components. A scene may load even when its script IDs are unresolved. The play host validates those references against event entries before any actor starts.

`ScriptWorld` is a play-host-owned bridge on the scene update thread. It snapshots current attachments at start and tracks their existing actor components through `ObjectRuntime`. The scene owns all ECS data. Runtime handles are generation-checked, unique to one runtime, and recreated for each start. Each callback reacquires its actor through the handle. Start runs in scene attachment order, update follows the native object runtime update, and stop runs in reverse attachment order. Removing an actor from the scene invalidates its handle and future script events skip it. The registered actor command adapter checks both the handle and expected receiver type. Commands are synchronous, main-thread calls and must not unwind through the legacy engine boundary.

The scene, registry and backend must outlive the play world. Stop script events and release their object runtime before destroying the scene. In Debug, stop the play world and release the scripting session before shutting down engine jobs. The sample creates a separate play scene using the engine archive to demonstrate authored scene isolation.

## Debug publication

Linux Debug uses the engine worker pool and configured native toolchain. Manual compile validates the source snapshot and compares each function's lowered body to the prior version. The owner publishes bytecode at the play update boundary, and affected C++ bodies are compiled in the background. An immutable table held by each invocation keeps its implementation and native modules alive. New calls capture the current table. Native calls within a patch resolve their target through the captured table so an existing native caller can use a bytecode callee.

Native patch modules export the private ABI version, ephemeral generation and entry identities. Only the current generation may publish its exact function set. Superseded jobs are cancelled and use a private temporary workspace. A failed current compilation stops the session. Structural edits that change event kind, function IDs or signatures stop the session with a diagnostic. Active synchronous calls can finish with their original snapshot.

## Graph authoring transactions

`GraphDocument` keeps semantic source and layout in one editor history. It supports graph and node creation, wire edits, defaults, node moves, deletion, undo and redo. Editing checks file structure. Semantic diagnostics come from explicit compilation. Canvas motion can preview a drag and commit its final position as one transaction. The bounded history currently stores snapshots.

The source and layout each save by same-directory replacement. Layout-only edits preserve the logic file, and concurrent external edits detected at save time surface an error. The loader discards obsolete positions that can remain after editing source separately or an interrupted save. The editor hosts this document behind a VeyraUI workspace. Its canvas submits viewport-clipped geometry through the engine vertex-color pipeline. It caches wire curves, indexes nodes by horizontal bounds, and culls the graph to the viewport. The surrounding editor controls use VeyraUI draw commands, with input, font drawing, and clipping supplied by the engine.

## Remaining integration

The integrated editor opens `.bf` and `.bfproj` files from its dialog, command line, or the F8 workspace shortcut. It records opened graph files in the existing recent-file index and exposes them in the Content Browser's All and recent-folder views. Its project index switches between source assets, and it creates event or function graphs. The editor can attach start, update, and stop entries to an existing selected scene entity or a new actor. Play runs in an archive-cloned scene, with manual compilation, Debug bytecode activation, background native compilation and patch activation. A graph compilation failure stops that play session and leaves the editor open. Development validates graphs and does not link the VM or patch loader. Content-addressed engine resource registration is still pending.

The Linux X11 smoke driver exercises Content Browser graph/project access, default editing, undo/redo, save/reopen, Debug play, failure-stop, and a live edit whose value changes first on bytecode and then remains stable after native activation. These checks passed on the SDL3/Vulkan Debug and Development editors using Xvfb and a warm shader cache. A real Wayland run with an uncapped 5000-node, 4901-wire graph sampled 480 frames after 120 warmup frames on an NVIDIA RTX 4070 Laptop: median 4.192 ms, p95 8.286 ms, p99 8.790 ms at 1280×760. The p95 is just below 8.33 ms; p99 exceeds it. A separate X11/Xvfb run measured median 18.269 ms, p95 22.233 ms and p99 32.507 ms, then exited with allocator corruption. X11 numbers are not treated as a passing performance result. Graph-specific peak memory has not been measured.

Remaining work includes engine-wide resource browsing, full graph debugging and advanced editing, structural state migration, suspended-frame lifetime, persistent object/source caches, general-purpose project packaging, the full language, and Windows/macOS validation. The supplied VeyraUI reference tree contained no license or notice file; the retained runtime is copied verbatim and remains separately attributed in `Editor/VeyraRuntime/README.md`. Clarify its distribution terms before redistributing it beyond the user-provided workspace. See the package acceptance checklist and verified configurations in the project log. [Progress](../../progress.md)
