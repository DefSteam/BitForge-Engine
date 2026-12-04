# BitForge Scripting sample projects

Build the shared engine CLI from the repository root.

```sh
cmake --build Build --target bitforge
Build/Scripting/bitforge validate Samples/BitForgeScripting/SourceExample.bfproj
Build/Scripting/bitforge validate Samples/BitForgeScripting/Source/Answer.bf Samples/BitForgeScripting/Source/Answer.bflayout
Build/Scripting/bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 200 201 45 10
Build/Scripting/bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 700 840 4294967295 4294967294 1
Build/Scripting/bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 1000 1001 2147483647 2147483647
Build/Scripting/bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 1300 1341 42
Build/Scripting/bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 1700 1780 2.0000000000000004 1.0000000000000002
Build/Scripting/bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 500 540 0.200000003 0.1
Build/Scripting/bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 2000 2321 18446744073709551615 18446744073709551614 1
Build/Scripting/bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 3000 3141 4294967295
Build/Scripting/bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 3300 3301 -17 1e20
Build/Scripting/bitforge compile Samples/BitForgeScripting/NativeDemo.bfproj /tmp/bitforge-native-code
Build/Scripting/bitforge canonicalize Samples/BitForgeScripting/Source/Answer.bf
Build/Scripting/bitforge fingerprint Samples/BitForgeScripting/Source/Answer.bf
Build/Scripting/bitforge search Samples/BitForgeScripting/NativeDemo.bfproj "scale by two"
Build/Scripting/bitforge references Samples/BitForgeScripting/NativeDemo.bfproj 500 graph 540
Build/Scripting/bitforge references Samples/BitForgeScripting/NativeDemo.bfproj 300 member 350
Build/Scripting/bitforge create /tmp/NewBitForgeProject "My Game"
Build/Scripting/bitforge move-asset Project.bfproj 777001 Content/Models/renamed.mesh
Build/Scripting/bitforge --json validate Samples/BitForgeScripting/NativeDemo.bfproj
```

Prefix any CLI command with `--json` to emit structured failure diagnostics on standard output, including path, stable graph/node/pin IDs when available, and the returned exit code. Success output and default text diagnostics are unchanged.

`search` matches asset, graph, member and pin names and node operations. ASCII letters match without case. `references` finds local and cross-asset calls to a graph and accesses to a class member. Both accept a single `.bf` or a `.bfproj`, read saved source without compiling it, and exit successfully with no output when nothing matches. Output is tab-separated with one hit per line. Columns are kind, asset ID, graph ID, node ID, pin ID, member ID, label, and source path. Unused IDs are zero. In labels and paths, backslash, tab, carriage return, and newline use the escapes `\\`, `\t`, `\r`, and `\n`.

`move-asset` moves a referenced project content file and updates its project-relative path while preserving its stable ID. It rejects absolute/traversal paths and destinations outside the file's configured content root. The destination parent directory must already exist.

`Randomized/DifferentialArithmetic.bf` is a deterministic fixture of 24 valid arithmetic graphs used for VM/generated-native differential testing. Regenerate it with `python3 Scripting/Tests/GenerateDifferentialGraphs.py`; the compiler/VM test checks 128 seeded inputs per graph against an independent evaluator.

The project discovers `.bf` source beneath each configured source root. Validation checks semantic compilation, source identities and (when supplied) layout references. `test` compiles the project, verifies its bytecode and executes the selected scalar function with a scalar result expectation and optional arguments. The command accepts decimal `f64` and full-range decimal `i64`, `u64`, and `u32` inputs and outputs. The original `f32` CLI format uses signed decimal bit payloads. The CLI provides the standard registered actor host for native calls. `compile` writes the project-wide generated C++ translation unit and header; it does not link a game executable. `create` writes a starter project with a working function that returns 42.

The source file groups pins under nodes and nodes under graphs. References use decimal IDs. Change the graph name while keeping ID `101` to preserve all layout references. Change a coordinate in `Answer.bflayout` and run the fingerprint command again to verify that the separate layout has no effect on the logic fingerprint. Layout coordinates use 1/1024 of a logical pixel.

`Unsigned/Conversions.bf` demonstrates all six explicit conversions among `i32`, `u32`, and `f32`. In the graph workspace, choose the input type beside the node palette, then choose a **convert to** entry for a different output type. The example CLI call checks the largest signed value converting to unsigned. Use `0 -1` in place of the expected result and argument to see the arithmetic fault at the conversion node. The packaged example also converts `1.75` to unsigned `1`.

`WideInteger/Values.bf` exercises checked arithmetic and signedness changes over the full 64-bit integer range. The unsigned CLI example reaches 18446744073709551615 through a call and a typed local. `WideInteger/Counter.bf` drives signed and unsigned actor fields through native reads and writes, and the packaged demo verifies their scene archive round trips.

`WideInteger/Widen.bf` shows the six permitted implicit conversions. Graph 3141 connects a single `u32` local to `i64` and `u64` call parameters and preserves the value 4294967295.

`WideInteger/Bits.bf` shows fixed-width integer bit operations and shifts. Run `bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 3400 3441 -1 -9223372036854775808 63` to check sign extension on an `i64` right shift. Graph 3401 reports an arithmetic fault for a shift count of 32 on an `i32` value.

`WideInteger/Arithmetic.bf` demonstrates checked integer remainder and signed or floating-point negation. Run `bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 4000 4021 0 -9223372036854775808 -1` to check the remainder at the signed division overflow boundary. Graph 4201 attempts to negate the minimum `i64` and reports an arithmetic fault at that node.

The CLI test runner reads each argument type from the selected function signature. It accepts decimal `f32`/`f64` values, `inf`, `-inf`, or `nan` for floating-point assertions, integers, Booleans, enum case IDs, and strings. Floating results print enough digits to round-trip through their declared precision; the `0.1 * 2.0` `f32` sample prints `0.200000003`.

`ControlFlow/Recover.bf` demonstrates the **try convert** execution node. Graph 3301 returns 42 for input 42.75. For input `1e20` it follows **failure** and returns the negated fallback, -17. Graph 3341 joins both paths at the same return node and uses the unsigned maximum as its fallback.

`Actor/Boost.bf` graph 580 demonstrates `try_native` with the registered `BoostSpeed` binding. The DebugSession compiler/VM test supplies successful and rejected native callbacks and checks that bytecode and generated C++ take the same execution branch.

`ControlFlow/Recover.bf` includes graph 3361, which calls forwarding graph 3401 with `try_call`; graph 3401 makes an ordinary call to division graph 3381. Division by zero unwinds both callee frames and selects the fallback pin. Successful division stores the result before selecting the success pin. `BitForgeScriptCompilerVMTest` compares VM and generated C++ results, checks recovery from the VM frame limit and Debug native dispatch, and rejects malformed bytecode call targets and branches.

`ControlFlow/Predicates.bf` demonstrates Boolean logic and numeric comparisons. Run `bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 3700 3921 true true 2` to evaluate a Boolean AND and a numeric comparison. The CLI accepts `true`, `false`, `1`, and `0` for Boolean arguments and expected results, and prints Boolean results as `1` or `0`. The same graph with arguments `false 0` reports a division fault from the right input.

`ControlFlow/Strings.bf` forwards a quoted UTF-8 default through a function call and a local. Run `bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 4400 4401 'Café' 'Café'` for a string argument and return. The native demo checks the same string storage path using a default containing quotes and a backslash.

Run `bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 4400 4481 'Café λ' 'Café' ' λ'` to join two inputs. Graph 4521 composes concatenation with **string_byte_length** and returns 8.

`ControlFlow/Enums.bf` declares two distinct enum types with overlapping case IDs. Run `bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 4900 4901 18446744073709551615` to forward the full-width case through a cross-asset call and an enum local in `ControlFlow/EnumConsumer.bf`.

`ControlFlow/Defaults.bf` sums a required argument and two default parameters. Graph `1341` passes 30 and uses the defaults 7 and 5 to return 42. Graph `1381` overrides the second argument with a pin literal and uses the third parameter's default to return 43. To edit the default, open **Add three values**, click its **second** entry output, change the value in the inspector, and click **Apply default**, **Save**, and **Compile**. Save controls the CLI-visible source. Compile controls Debug activation.

To author a caller in the editor, open the project and create a function with an entry and a `u32` return. Use **Parameters and calls** to add `seed:u32=22` and a call to **Add three values**. Wire entry to call and call to return. Wire `seed` to `arg0` and the result local to the return value. Leave `arg1` and `arg2` blank to inherit their defaults. The result for input 22 is 34. Save and manually compile the graph to validate the new call.

Canonicalization writes to standard output. To inspect a migrated or reformatted source, redirect it to a separate file.

## Typed graphs and native sample

```sh
Build/Scripting/bitforge ir Samples/BitForgeScripting/NativeDemo.bfproj
cmake --build Build --target BitForgePackageNativeDemo
Build/Scripting/packages/RelWithDebInfo/NativeDemo/bin/BitForgeNativeDemo
ctest --test-dir Build -R 'BitForge(Script|Native)' --output-on-failure
```

The native sample returns 42, sums the integers from 0 to 9, computes 10 factorial, and increments a scene actor's registered move speed at start, update, and stop. Its compiler/VM test also reads and writes a class-local `f32` through VM and generated C++ functions. `Actor/ObjectReferences.bf` demonstrates nullable `object` and `strong_object` actor fields, including a strong reference nested in a value struct, through both backends. Strong fields serialize remapped entity IDs, reattach managed ownership when a play world starts, and release that ownership when cleared. The sample saves event bindings and field values in an engine scene archive, loads a separate play scene, and leaves the authored scene unchanged. Building the package compiles every graph in the sample project. The package contains the headless executable with generated C++ gameplay and license notices. It uses the system SDL runtime. Use the corresponding build tree and configuration directory for Release.

The CLI test host creates a managed actor for strong-reference checks. For `strong_object` inputs, `self` promotes that actor into the invocation's root storage; `null` remains a null strong value. Expected `object` and `strong_object` results are `valid` or `null`:

```sh
Build/Scripting/bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 390 730 valid self
Build/Scripting/bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 390 740 valid self
Build/Scripting/bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 390 740 null null
```

The typed macro sample puts two definitions in `ControlFlow/Macros.bf`. **Choose a path** calls the pure **Add offset** macro and exposes two execution inputs and two execution outputs. **Choose an amount** in `ControlFlow/MacroUse.bf` returns the amount plus the inherited offset on the accepted path, or −1 on either declined path.

```sh
Build/Scripting/bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 6200 6201 42 true true 32
Build/Scripting/bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 6200 6201 -1 false true 9223372036854775807
```

`ControlFlow/GenericMacros.bf` uses a nested chain of numeric-constrained macros and defines the generic `Identity` function. Its `i32` and `f64` callers specialize independently, including an `i32` call nested in a macro. Run `Build/Scripting/bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 6400 6450 28 7`, `Build/Scripting/bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 6400 6470 5.0 1.25`, `Build/Scripting/bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 6400 6490 37 37`, `Build/Scripting/bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 6400 6510 1.0000000000000002 1.0000000000000002`, or `Build/Scripting/bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 6400 6570 83 83`.

The `macro-authoring` Linux editor smoke creates a pure macro with a numeric wildcard and a default, wires it into a typed function, adds a boundary port, refreshes the existing call, and checks the saved graph after native patch activation.

### Project-selected Development and Release packages

`.bfproj` version 2 supports `asset <stable-id> "<project-relative-path>"` records. IDs are nonzero and stable across file moves; update the path while retaining the ID. The engine registry resolves references only under configured `content-root` directories and keeps the corresponding ResourceManager resource alive. Version 1 projects remain readable and migrate to version 2 when written by the CLI. The package target writes `Content/BitForgeContent.bfmanifest`, maps stable IDs to installed content paths, and runs a smoke check that opens the packaged resource through `ProjectContentRegistry`.

The project can select its native game entry point with `game-source`. To configure, compile all project graphs automatically and install a Development package:

```sh
cmake -S . -B /tmp/bitforge-native-demo-dev -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DBITFORGE_PROJECT_FILE="$PWD/Samples/BitForgeScripting/NativeDemo.bfproj"
cmake --build /tmp/bitforge-native-demo-dev --target BitForgePackageProject
/tmp/bitforge-native-demo-dev/packages/RelWithDebInfo/BitForge_native_scripting_example/bin/BitForge_native_scripting_example
```

Repeat with a different build directory and `-DCMAKE_BUILD_TYPE=Release` for Release. The package target compiles every `.bf` below each project `source-root`, fails on graph errors, links generated C++ with the production scene runtime and game entry source, and installs the executable plus license notices. Optional `content-root` directories are copied beneath `Content/`; `output` selects the package base directory. A project `toolchain` file is selected before CMake initializes its compilers, and `target` must match `CMAKE_SYSTEM_NAME`. `module` records select required registrations in the listed order; built-in gameplay and names declared by `native-module` records are supported. With no `module` records, all declared native modules are required. CMake compiles and links only required native-module sources into the configured CLI, editor, and packaged game. Unmatched module names fail configuration. The project-native allowlist maps `native.optimization` to `default`, `speed`, or `size`, and `native.lto` to `on` or `off`; optimization applies to required project modules, generated graph code, and the game entry target, while LTO is enabled only on those targets after a toolchain capability check. `NativeModuleDemo.bfproj` exercises selected module registration, speed optimization, and LTO. Graph-only compilation remains available without linking a game when its project has no unlinked native modules.

### Register project C++ modules

Use a `native-module` project record to name a C++ identifier and a source path relative to the `.bfproj` file. A `module` record selects a required registration. For example:

```text
module "bitforge.gameplay.ActorComponentModule"
module "SampleGameplay"
native-module "SampleGameplay" "ModuleDemo/NativeModule.cpp"
```

The source includes `NativeModule.h` and defines `BITFORGE_NATIVE_MODULE(SampleGameplay)`. Its `noexcept` callback uses `TypeRegistry` to register types, properties, functions, and lifecycle callbacks. Explicit project module records are registered in their listed order; built-in gameplay registrations are already available, while C++ module records must match a declared source. A failed callback rolls back its registry changes. If the project has no `module` records, every declared native module is registered in declaration order. Registered callback code is statically linked and remains loaded for the host lifetime; these are not hot-reloadable plugins. Typed native functions can use bounded Boolean/numeric values, runtime-validated nullable object handles, and host-owned string handles. String signatures use `NativeCallContext::strings` on synchronous scene-thread callbacks. The sample also declares `OptionalGameplay` without selecting it and verifies the game does not register it. The module example exercises a string input and result in both VM and generated native execution. `bitforge test Samples/BitForgeScripting/NativeModuleDemo.bfproj 6187382519971469249 6187382519971469420 'campaign!'` checks the native string result. `bitforge test Samples/BitForgeScripting/NativeModuleDemo.bfproj 6187382519971469249 6187382519971469440 4` checks the `u32` and `i32` `AddCampaignPoints` overloads by stable member ID.

The CLI and editor need to be built with the project whose module sources they will use. Configure and build the module example like this:

```sh
cmake -S . -B /tmp/bitforge-module-demo -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DBITFORGE_PROJECT_FILE="$PWD/Samples/BitForgeScripting/NativeModuleDemo.bfproj"
cmake --build /tmp/bitforge-module-demo --target BitForgeProjectGame BitForgeEditorTarget BitForgePackageProject
ctest --test-dir /tmp/bitforge-module-demo --output-on-failure \
    -R '^(BitForgeProjectNativeModule(VM|PropertyVM|QueryVM|Object(Query|Binding|NullArgument|SelfArgument)VM|StringVM|OverloadVM|Game)|BitForgeProjectGameDependencies)$'
```

For a Linux Debug editor build configured with this same `BITFORGE_PROJECT_FILE`, run the registered function and property authoring smoke under Xvfb:

```sh
xvfb-run -a -s '-screen 0 1600x900x24' python3 -B \
    Scripting/Tests/editor_workflow_linux.py \
    Build/Debug/Editor/BitForgeEditor "$PWD" Build/Debug/Editor/shaders native-authoring
```

`ModuleDemo/NativeActor.bf` calls the game module from event and function graphs, and uses a registered `u32` property to set and read the actor's campaign points. The module registers `AddCampaignPoints` with both `u32` and `i32` signatures. The sample graph selects each overload by stable member ID and checks that adding 7 then applying -3 returns 4. In the editor, the registered native member dropdown shows function signatures and stable IDs, so choose an overload before adding a `native` node. Argument pins follow the registered signature, and a result-returning call uses an existing local of the matching type. The same dropdown lists inherited native properties; `property_get` uses a matching local and `property_set` creates a typed `arg0` pin. `CountCampaignActors` and `FindCampaignActor` call the owner-thread `ObjectRuntime::QueryActors` API through their native context binding and require the scene's transform component. The count graph returns registered actors assignable to the selected native type. The find graph returns a nullable `object` token, and the CLI checks that the token is live while the generated native game resolves it back to the original generation-checked actor handle. `Verify queried campaign actor` passes that object through another registered function; VM and generated-game checks confirm the callback receives the same live actor. `Check supplied campaign actor` takes an object parameter and passes it to the registered type-check function. In `bitforge test`, nullable object arguments use `null`; `self` supplies the test actor, and expected object results use `valid` or `null`. VM and generated-game runs check both live and null arguments. The generated game also checks that setting 3, adding 7, and reading 10 all succeed. Query results use a caller-bounded span and report total matches separately from handles written. C++ callers may also filter actors using up to 32 registered scene component keys in each required/excluded list. Typed C++ binding signatures support up to 32 Boolean/numeric/object/string arguments and optional values of those types. Native functions can share a display name when they use distinct stable member IDs and different signatures; graph calls select by ID, and the compiler validates the chosen signature. Object tokens are runtime-validated; string tokens are opaque handles accessed through the host's current `StringStorage` and `NativeCallContext::strings`. String signatures require context callbacks. Reflected properties remain Boolean/numeric. These module checks pass in Linux Development, Release, and ASan/UBSan Debug builds. If a project requests a module source that was not linked into the configured build, CLI compilation and editor compile report that setup error.

`CountNonActorSceneEntities` exercises `ObjectRuntime::QueryEntities` from a graph native call. It uses all-of transform and none-of gameplay-actor filters, validates the returned runtime-scoped entity handles, and runs in both the CLI VM test and generated native game.

The compiler currently supports function graphs, scene-bound lifecycle event graphs, `i32`, `u32`, `i64`, `u64`, `bool`, nullable runtime-validated `object` references, IEEE-754 binary32 `f32`, and IEEE-754 binary64 `f64`, with single results. Floating-point literals must be finite. Runtime arithmetic follows the corresponding IEEE-754 precision, comparisons use IEEE-754 rules, and division by zero produces the corresponding infinity or NaN instead of an arithmetic fault. Signed and unsigned arithmetic check range errors and division by zero. Integer division rounds toward zero. The `Unsigned/Values.bf` graphs exercise the full unsigned range, including calls that pass high-bit values through a local. Lifecycle event graphs accept no parameters and return no value. Entry data outputs are parameters ordered by their `index` metadata. Execution links can flow back to a branch to form a loop. Each local has a typed initial literal and a data output that reads its current value. A store names its target local by ID. Calls take `arg0`, `arg1`, and subsequent labeled inputs in index order, then commit a returned value to the local named by `result`; the f32 sample checks that transport through a call and typed local. Native nodes use registered type and member IDs. The sample native command uses the current actor as its receiver.

Checked integer arithmetic reports overflow, integer division by zero, and the minimum integer divided by minus one; other integer division rounds toward zero. `f32` uses IEEE-754 binary32 arithmetic and comparisons, including infinities, NaNs, and signed zero from runtime operations. Source literals reject NaN and infinity. Expressions evaluate left to right. Shared pure expressions may reuse a computed value within one execution block. Locals are read again in the next block. `property_get` and `property_set` nodes use registered property IDs and typed accessors; the sample reads and writes the actor's reflected f32 move speed through the engine's generation-checked runtime handle. Integer arithmetic and binding failures carry the graph and node that triggered them.

Class assets may declare stable-ID variables with `i32`, `u32`, `i64`, `u64`, `bool`, `f32`, `f64`, `string`, nullable `object`, or declared enum and struct types with typed defaults. Object defaults must be `null`; per-instance scene values may reference a registered gameplay actor. `member_get` and `member_set` nodes reference a variable ID from the same class asset. The graph workspace's variable dropdown selects the member used by those nodes and by matching locals. Select **New variable**, edit the field using `name:type=value` (for example `bonus:f32=2.75`), then click **Add / save variable**. Selecting an existing variable loads its current text so its name, type, or default can be edited without changing its stable ID. Changes participate in Undo/Redo and still require an explicit **Compile**. Per-instance values live on the scene-owned `actor_scripts` component and serialize with the scene. Debug and native package lifecycle startup initialize missing values from compiled class defaults and preserve compatible saved values. Select an actor in the scene to inspect authored values and, during Debug play, live values from the cloned play scene. Live values are grouped by script asset and list each matching component. Names resolve while the matching project is open in the graph workspace; otherwise the inspector shows stable member IDs and types. During Debug play, manual Compile can apply compatible field additions and removals to the play scene. Native-only sessions apply them at native patch activation if a body build is pending. Existing values keep their stable IDs and types, and new fields receive their defaults. Changing a live field among the numeric types preserves the value if every instance converts exactly. An incompatible change stops play and leaves all instance values intact. The native sample's scene archive omits one instance value, verifies generated default initialization, and preserves a second actor's saved override. The native sample runs `Unsigned/Counter.bf` and `Double/Counter.bf` and checks that an unsigned high-bit value and a double-precision negative zero survive scene archive round trips.

## Debug hot reload test

```sh
cmake --build Build/Debug --target BitForgeScriptDebugTest
ctest --test-dir Build/Debug -R '^BitForgeScriptDebugTest$' --output-on-failure
```

The Linux Debug test uses the configured C++ compiler and the engine worker pool. It starts a scene actor, changes a function, and observes bytecode immediately after manual compilation. An unchanged native caller uses the new function through the Debug dispatch table. The test then waits for native activation, supersedes pending generations, restores source and compiles it again, and checks that graph and compiler errors stop the session. A separate invocation holds a native frame open through replacement and stop to verify module lifetime.

## Work in BitForge Editor

Open a `.bf` or `.bfproj` from the editor's Open dialog, or press **F8** to open the scripting workspace. On Linux the editor also accepts the graph or project path as a command-line argument. Use **Open asset** to switch files within an open project. The graph list switches between event and function graphs in the selected file.

Opening a graph or project through the editor records it in the existing recent-file list. The Content Browser's **All** and recent-folder views show `.bf` and `.bfproj` files with the script icon and open them in the graph workspace.

With a project open, choose **Project Content** to browse supported files from its configured content roots. Open folders to navigate one level at a time, and use **Up one folder** to return. Enter a single path component in the folder field and choose **Create folder** to add a directory in the current location. To rename an indexed project graph or referenced content asset, choose **Rename file**, select the file, edit its filename, and choose **Rename file** again. Graph IDs remain unchanged, and referenced assets keep their stable project IDs and update their project-relative paths. Choose **Duplicate**, select a referenced content asset, then choose **Duplicate** again to create a copy with a fresh stable project ID. Choose **Delete**, select a referenced content asset, and choose **Delete** again to remove the file and its project reference together. Graphs and unindexed files are not deleted by this action. The browser checks the visible directory twice per second and refreshes the list when entries or file timestamps change. Use **Import file** to copy a file into the current folder; existing destination files are preserved. The search field filters the current view by filename or path after Enter; the existing sort menu controls ordering. Right-click a folder to reveal it in the file manager.

- **New actor** creates an asset at the path in the workspace. Add an event or a function, then choose an operation in the node palette and click **Add node**.
- Drag from one pin to another to connect compatible types. Drag across the same two endpoints again to disconnect a wire. Click a data input to edit its default in the inspector, then click **Apply default**.
- Drag a node by its body to reposition it. Drag the background with the middle or right mouse button to pan, and use the wheel to zoom. Up and Down select nodes when the canvas has focus.
- Use **Undo**, **Redo**, and **Save** to manage graph edits. The editor saves logic and layout separately.
- Click **Compile** for semantic validation. A graph-local diagnostic selects and centers its node. Authoring operations can leave a graph temporarily incomplete.
- Use the class-variable dropdown and `name:type=value` field below the play status to add or edit variables. The node palette binds member operations to the selected variable.

For a first play session in a Linux Debug editor, open a copy of `EditorDemo.bfproj` and its `EditorDemo` source directory. Keep its event graph selected, choose **Start**, and click **Place script actor**. Choose **Update** and place again to assign the same event to update on the actor. An existing selected scene entity can receive the attachment. Clear the selection to create an actor or update the existing actor for this asset. Close the workspace to save or reopen the authored scene through the regular editor.

Leave the **Debug** toolbar dropdown on **Hybrid**, compile manually, and click **Play**. To try **Interpreted only** or **Native only**, stop play, change the mode, and compile again. In native-only mode, wait for **Native patch active** before clicking **Play**. The play scene has separate ECS storage, and the inspector shows the current backend and actor speed. Use **Scene / Graph** to switch the center of the workspace between the scene and the graph. Disconnect an execution wire and click Compile to stop play with a graph diagnostic. Restore the wire with Undo, then compile again. For a valid live edit, select the branch’s blue **condition** input and change its default from `true` to `false`. Apply the default, then compile while play continues. Actor speed stops increasing as soon as the new bytecode runs, and remains stable after the native patch activates. The **Stop** button releases the play scene and patch session.

### Automated Linux editor smoke

The optional X11 smoke driver uses Xvfb, XTest, ImageMagick and a warm shader cache. The Output Log workflow also uses `xclip` to verify clipboard output. It creates its own project and scene workspace under `/tmp`, captures the running editor and sends a window-close request at the end. The full-width main-shell workflows use a 1600x900 Xvfb display and Editor window; compact-layout workflows keep a 960x760 Editor window. The driver symlinks the temporary workspace's `shaders` directory to the supplied cache folder, so reuse `Build/Debug/Editor/shaders` across runs rather than creating per-run shader copies.

```sh
xvfb-run -a -s '-screen 0 1600x900x24' python3 -B Scripting/Tests/editor_workflow_linux.py \
    Build/Debug/Editor/BitForgeEditor "$PWD" Build/Debug/Editor/shaders hybrid

xvfb-run -a -s '-screen 0 1600x900x24' python3 -B Scripting/Tests/editor_workflow_linux.py \
    Build/Debug/Editor/BitForgeEditor "$PWD" Build/Debug/Editor/shaders main-shell-panel-restore

xvfb-run -a -s '-screen 0 1600x900x24' python3 -B Scripting/Tests/editor_workflow_linux.py \
    Build/Debug/Editor/BitForgeEditor "$PWD" Build/Debug/Editor/shaders main-shell-layout-reset

xvfb-run -a -s '-screen 0 1600x900x24' python3 -B Scripting/Tests/editor_workflow_linux.py \
    Build/Debug/Editor/BitForgeEditor "$PWD" Build/Debug/Editor/shaders main-shell-output-log
```

Use `main-shell-panel-restore` to check the full 1600x900 editor shell and restored main-panel visibility, `main-shell-layout-reset` to restore the default scene layout from customized settings, `main-shell-output-log` to switch and reorder the native Content Browser and Output Log tabs, cancel a reorder with Escape, verify the order after closing and reopening the stack, resize and verify the saved dock-split fraction, search, filter by severity, copy, clear and close Output Log, and `main-shell` for recent-scene and menu interaction at the same size. `main-shell-compact` and `main-shell-browser-restore` keep a 960x760 Editor window to exercise compact layout. Use `debug` to check compilation failure during play, `hybrid` to check live replacement, `dev` with the Development editor to check editing/undo/redo/reopen, `members` to create and edit a scalar class variable, or `browser` to check graph opening plus the separate Project Content view and opening a graph under a configured content root. The Debug graphical smoke disables leak detection for the full editor. Focused sanitizer tests cover the scripting runtime with leak detection enabled.

`Actor/StringFields.bf` gets the actor’s `message:string` field, appends text, and writes it back. The native demo verifies the UTF-8 class default, writes a saved override containing an embedded NUL, and resumes the event after reopening the scene.

`Actor/EnumFields.bf` uses the state enum from `ControlFlow/Enums.bf`. Its event reads the saved state and changes Idle to Running. The installed native demo saves and reloads the full-width Running case and checks that an unknown saved case fails startup.

`ControlFlow/Structs.bf` declares an `Item` with numeric, string, and enum fields. Its copy example creates an item from a count, copies the value, replaces the original, and reads the old count from the copy.

```sh
Build/Scripting/bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 5200 5301 42 42
```

The CLI accepts struct arguments and expected struct results with explicit nominal and stable field IDs. Every field is required; strings are quoted and nested structs repeat the same format. These check direct and nested value inputs and returns:

```sh
Build/Scripting/bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 5200 5221 42 'struct:5290{2=42,10="Café",27=18446744073709551615}'
Build/Scripting/bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 5200 5501 17 'struct:5292{1=struct:5290{2=17,10="slot",27=18446744073709551615}}'
Build/Scripting/bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 5200 5201 'struct:5290{2=42,10="Café",27=18446744073709551615}' 42
Build/Scripting/bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 5200 5570 'struct:5292{1=struct:5290{2=0,10="",27=18446744073709551615}}' 'struct:5292{1=struct:5290{2=0,10="",27=18446744073709551615}}'
```

In the editor, open the project and choose **Make Item** and **Read Item.Count** from the node palette. Connect the typed value between them and return the count. The Linux smoke driver’s `struct-values` mode authors this graph, saves it, and waits for native patch activation before testing the saved source.

`Actor/StructFields.bf` stores the same `Item` type on an actor. Open the class from `NativeDemo.bfproj`, assign its event to **Start**, and play. The event sets the item’s count to 42, label to Café and state to Running if the count is zero. The native demo verifies a scene archive round trip with an embedded NUL in the label and rejects a saved enum case outside the declared set.

To reproduce live struct migration in the Linux Debug editor, run the smoke command above with `struct-reload` as the mode. It runs a reader from the `StructFields.bf` actor, adds a Boolean leaf to the declaration in another asset, and manually compiles during play. The native patch activates without restarting play.

Use **Replace Item.Count** between a constructor and a field reader to update the count while preserving any existing copies. `Build/Scripting/bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 5200 5381 57` checks the updated value.

The `InventorySlot` example contains an `Item`. It creates defaults for both levels, replaces the nested count through typed field operations, and passes the updated slot to another graph. Run `Build/Scripting/bitforge test Samples/BitForgeScripting/NativeDemo.bfproj 5200 5534 17`. The `nested-values` editor smoke opens the sample and compiles its Debug patch.

Open **Round-trip expanded inventory slot** to see nested fields on a function entry and return. Select a whole struct pin to expand or collapse it in the inspector. The `struct-pins` editor smoke expands the return pin and its child, wires the count, saves the result and compiles a Debug patch. The native demo verifies the round-trip count, and the compiler regression also checks the string and enum.

`Actor/NestedStructFields.bf` stores an inventory slot with an owned item. The event replaces the nested item when its count is zero. The installed native sample serializes the scene, reopens it, and checks the nested count, enum case and string containing an embedded NUL. Use the `nested-field` editor smoke mode to author a slot variable, play the actor event, and save the scene.
