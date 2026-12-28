# GCC 13: why the JPEG exporter includes `<cstdint>`

[Documentation and contents](../README.md#documentation-and-contents) · [Build and run](repository-overview.md#5-how-to-build-and-run)

GCC 13 changed which headers its C++ standard library (`libstdc++`) includes internally. **It did not introduce a new C++ rule.** The change exposed a missing include in the simulator's JPEG exporter.

## What failed

In the original source, `DuneSediment::ExportJPG()` allocated a buffer for three 8-bit color channels per pixel:

```cpp
uint8_t* pixels = new uint8_t[nx * ny * 3];
```

On GCC 13.3 in the Ubuntu Codespace, `make -C G++` stopped in `Code/Source/desert.cpp` with:

```text
error: ‘uint8_t’ was not declared in this scope
```

The file used `uint8_t` without including a header that declares it. On toolchains where the build succeeded, the declaration was available indirectly through another header. This is called a *transitive include*.

## Why it surfaced with GCC 13

A standard library header can include other headers for its own implementation. Unless the C++ standard requires that dependency, application code cannot rely on it. GCC 13 removed several such internal includes. Its [porting guide on header dependency changes](https://gcc.gnu.org/gcc-13/porting_to.html#header-dep-changes) specifically lists `<cstdint>` among the headers applications may need to include directly.

C++ has provided `<cstdint>` since C++11. On platforms with an exact 8-bit unsigned integer type, it declares `std::uint8_t`. An implementation may also expose `uint8_t` in the global namespace, but portable C++ code should not depend on that.

## What changed in this repository

Commit `6d656b5` made two changes in [Code/Source/desert.cpp](../Code/Source/desert.cpp):

```diff
+#include <cstdint>
```

```diff
-uint8_t* pixels = new uint8_t[nx * ny * 3];
+std::uint8_t* pixels = new std::uint8_t[nx * ny * 3];
```

The [direct include](../Code/Source/desert.cpp#L4) supplies the declaration. The [qualified name in `ExportJPG()`](../Code/Source/desert.cpp#L155) uses it from the standard namespace. The buffer still occupies three bytes per pixel. The fix changes neither the simulation nor the JPEG encoding, and the Linux build still targets C++14.

## Verify the fix

From the repository root, force a rebuild so existing object files cannot hide a missing include:

```bash
g++ --version
make -C G++ -B
```

The build should produce `G++/Out/Desertscape` without a forced `-include cstdint` flag. You don't need to run the simulation to verify this compile-time fix.
