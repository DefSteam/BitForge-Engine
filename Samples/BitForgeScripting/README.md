# Graph source example

Build the shared engine CLI from the repository root.

```sh
cmake --build Build --target bitforge
Build/Scripting/bitforge validate Samples/BitForgeScripting/SourceExample.bfproj
Build/Scripting/bitforge validate Samples/BitForgeScripting/Source/Answer.bf Samples/BitForgeScripting/Source/Answer.bflayout
Build/Scripting/bitforge canonicalize Samples/BitForgeScripting/Source/Answer.bf
Build/Scripting/bitforge fingerprint Samples/BitForgeScripting/Source/Answer.bf
```

The project discovers `.bf` source beneath each configured source root. The sample describes an entry node connected to a return node with a default value of 42. The current CLI validates file structure and asset identities. Compilation and play are pending.

The source file groups pins under nodes and nodes under graphs. References use decimal IDs. Change the graph name while keeping ID `101` to preserve all layout references. Change a coordinate in `Answer.bflayout` and run the fingerprint command again to verify that the separate layout has no effect on the logic fingerprint. Layout coordinates use 1/1024 of a logical pixel.

Canonicalization writes to standard output. To inspect a migrated or reformatted source, redirect it to a separate file.

## Typed graphs and native sample

```sh
Build/Scripting/bitforge ir Samples/BitForgeScripting/NativeDemo.bfproj
cmake --build Build --target BitForgePackageNativeDemo
Build/Scripting/packages/RelWithDebInfo/NativeDemo/bin/BitForgeNativeDemo
ctest --test-dir Build -R 'BitForge(Script|Native)' --output-on-failure
```

The native sample returns 42, sums the integers from 0 to 9, computes 10 factorial, and increments a scene actor's registered move speed at start, update, and stop. The native sample saves the actor's event bindings in an engine scene archive, loads a separate play scene, and leaves the authored scene unchanged. Building the package compiles every graph in the sample project. The package contains the headless executable with generated C++ gameplay and license notices. It uses the system SDL runtime. Use the corresponding build tree and configuration directory for Release.

The compiler currently supports function graphs, scene-bound lifecycle event graphs, `i32` and `bool`, and single results. Lifecycle event graphs accept no parameters and return no value. Entry data outputs are parameters ordered by their `index` metadata. Execution links can flow back to a branch to form a loop. Each local has a typed initial literal and a data output that reads its current value. A store names its target local by ID. Calls take `arg0`, `arg1`, and subsequent labeled inputs in index order, then commit a returned value to the local named by `result`. Native nodes use registered type and member IDs. The sample native command uses the current actor as its receiver.

Arithmetic checks signed overflow, including the minimum integer divided by minus one. Division by zero fails and other integer division rounds toward zero. Expressions evaluate left to right. Shared pure expressions may reuse a computed value within one execution block. Locals are read again in the next block. Arithmetic and binding failures carry the graph and node that triggered them.

## Debug hot reload test

```sh
cmake --build Build/Debug --target BitForgeScriptDebugTest
ctest --test-dir Build/Debug -R '^BitForgeScriptDebugTest$' --output-on-failure
```

The Linux Debug test uses the configured C++ compiler and the engine worker pool. It starts a scene actor, changes a function, and observes bytecode immediately after manual compilation. An unchanged native caller uses the new function through the Debug dispatch table. The test then waits for native activation, supersedes pending generations, restores source and compiles it again, and checks that graph and compiler errors stop the session. A separate invocation holds a native frame open through replacement and stop to verify module lifetime.
