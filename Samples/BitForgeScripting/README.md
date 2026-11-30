# Graph source example

Build the shared engine CLI from the repository root.

```sh
cmake --build Build --target bitforge
Build/Scripting/bitforge validate Samples/BitForgeScripting/SourceExample.bfproj
Build/Scripting/bitforge validate Samples/BitForgeScripting/Answer.bf Samples/BitForgeScripting/Answer.bflayout
Build/Scripting/bitforge canonicalize Samples/BitForgeScripting/Answer.bf
Build/Scripting/bitforge fingerprint Samples/BitForgeScripting/Answer.bf
```

The project discovers `.bf` source beneath each configured source root. The sample describes an entry node connected to a return node with a default value of 42. The current CLI validates file structure and asset identities. Compilation and play are pending.

The source file groups pins under nodes and nodes under graphs. References use decimal IDs. Change the graph name while keeping ID `101` to preserve all layout references. Change a coordinate in `Answer.bflayout` and run the fingerprint command again to verify that the separate layout has no effect on the logic fingerprint. Layout coordinates use 1/1024 of a logical pixel.

Canonicalization writes to standard output. To inspect a migrated or reformatted source, redirect it to a separate file.
