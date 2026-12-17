# GeoSharPlus core: rules for agents

Read this file before you change native code, bridge code or tests in a
repository that contains this `core/` directory. `core/SPEC.md` is the exact
contract for the binary format and the C ABI.

## The model

The plugin has one native library and one .NET assembly. The .NET assembly
calls the native library through one exported function, `gsp_call`. Each call
sends one bundle and receives one bundle. A bundle is a set of named numeric
arrays.

You never write `extern "C"`, `DllImport`, marshalling code or code that
releases native memory. You write a C++ function with `GSP_FUNCTION`, and you
call it by name with `Native.Call`.

## Layout of a plugin repository

| Path                    | Owner    | Content                                          |
|-------------------------|----------|--------------------------------------------------|
| `core/`                 | Upstream | This directory. Do not edit it.                  |
| `gsp.lock`              | Tool     | Version and hashes of `core/`.                   |
| `Directory.Build.props` | Plugin   | `GspNativeName`: the name of the native library. |
| `native/`               | Plugin   | C++ functions and `CMakeLists.txt`.              |
| `plugin/`               | Plugin   | The Grasshopper plugin (C#).                     |
| `tests/`                | Plugin   | Tests (C#) and case files in `tests/cases/`.     |
| `artifacts/`            | Build    | Build output. Git ignores it.                    |

`python3 core/tools/gsp.py verify` fails if a file in `core/` is different
from `gsp.lock`. If the core has a defect, correct it in the upstream
repository and then run `gsp.py update`.

## Rules for native functions

1. Define each function with `GSP_FUNCTION("<plugin>.<name>", in, out)`. Use
   lowercase letters, digits and `_` in the name.
2. Read each input through `in` (`gsp::Reader`). Give the column count that
   you expect: `in.f64("V", 3)`. The reader rejects a wrong type or shape.
3. Validate each index before you use it. Validate each count before you
   allocate memory for it.
4. To report a problem to the user, throw `gsp::Error` with a specific
   message. Include the values that are wrong.
5. Do not catch exceptions to hide them. The dispatcher catches all
   exceptions and returns them to C# as an error.
6. Do not use global variables, static variables or caches that a call can
   change. Two threads can run the same function at the same time.
7. Make each function deterministic: the same input gives the same output.
   If a function needs random numbers, take the seed as an input.
8. Do not keep a pointer or a view from `in` after the function returns.
9. Do not call `exit`, `abort` or `std::terminate`. Do not write to `stdout`.
10. If a function needs state from an earlier call, return the state as
    arrays and take the arrays as input in the next call.
11. Use the conventions in `core/SPEC.md` section 4 for scalars, strings,
    points, meshes and lists of integer lists.

Example:

```cpp
#include <gsp/eigen.h>
#include <gsp/gsp.h>

GSP_FUNCTION("example.scale_points", in, out) {
  const auto P = gsp::map(in.f64("P", 3));       // a view of the input, n x 3
  const double factor = in.scalar<double>("factor");
  if (!(factor > 0.0)) {
    throw gsp::Error("factor must be larger than 0, but it is " + std::to_string(factor));
  }
  gsp::add(out, "P", P * factor);
}
```

`native/src/` in the upstream repository has five complete examples.

## Rules for C# code

1. Call native code only with `Gsp.Native.Call(name, bundle)`.
2. Build the input with `Gsp.Bundle`. Read the output from the bundle that
   `Native.Call` returns.
3. Convert Rhino geometry with the Rhino extension methods of `Bundle`:
   `AddMesh`, `GetMesh`, `AddPoints`, `GetPoints`, `AddTransform`.
4. Derive Grasshopper components from `GspComponent` and override `Solve`.
   `GspComponent` shows a `GspException` as a component error.
5. Keep `ExcludeAssets="runtime"` on the `RhinoCommon` and `Grasshopper`
   package references. Rhino supplies these assemblies at run time.
6. Do not change the accessibility of the `Gsp` types. Each plugin compiles
   its own copy of them.

Example:

```csharp
var result = Native.Call("example.mesh_centroid", new Bundle().AddMesh(mesh));
Point3d centroid = result.GetPoint("centroid");
double area = result.GetDouble("area");
```

## Procedure: add a native function

1. Write the function in a `.cpp` file in `native/src/`. If the file is new,
   add it to `native/CMakeLists.txt`.
2. Build the native library. Use the preset `macos` or `windows`.
   `cd native && cmake --preset macos && cmake --build --preset macos`
3. Write a test in `tests/`. Call the function with a small input through
   `GspCase.Call(function, caseName, input)`.
4. Assert a result that you know from a different source: an analytic value,
   an invariant, or a second implementation.
5. Run the test until it passes. Then record the case files.
   `GSP_RECORD_DIR="$PWD/tests/cases" dotnet test tests`
6. Add the new files in `tests/cases/<function name>/` to the commit.
7. Call the function from a component in `plugin/`.
8. Run the acceptance command. All steps must pass.
   `python3 core/tools/gsp.py check`

Keep the input of a case small: some tens of vertices. A case file is in the
repository.

## Tests that run for each function

`dotnet test tests` runs your tests and four generic tests. The generic tests
use the case files in `tests/cases/`.

| Test                       | What it proves                                           |
|----------------------------|----------------------------------------------------------|
| `Replay`                   | Each case file gives the recorded output on this platform. |
| `EachFunctionHasACase`     | Each registered function has one case file or more.      |
| `ThreadsGiveTheSameOutput` | Concurrent calls give the recorded output.               |
| `BadInputDoesNotCrash`     | Changed inputs give a result or an error, not a crash and not a call that does not return. |

CI runs the same case files on Windows x64 and macOS arm64. A difference
between the platforms fails `Replay`.

If native code stops the test process, `dotnet test` waits for about 60
seconds, prints `[FATAL ERROR] Xunit.Sdk.TestPipelineException` and gives no
other reason. The file `gsp-last-call.txt` in the test output folder then
names the function and the changed input of the last call. `gsp.py check`
prints that line.

Limits of these tests:

- A case file records what the function did. It does not prove that the
  result is correct. Record a case only after the test in step 4 passes.
- `Replay` calls each function one time for each case, in a new process. It
  does not find state that changes the output of a later call.
  `ThreadsGiveTheSameOutput` finds that state.
- `BadInputDoesNotCrash` finds a crash. It does not find a wrong result or a
  small read outside an array.
- No test runs the components. They need Rhino.

If you change a function and its output changes on purpose, delete the old
case files of that function and record them again. Say why in the commit
message.

## Definition of done

`python3 core/tools/gsp.py check` exits with code 0. The command runs these
steps and stops at the first step that fails:

1. `gsp.py verify`: `core/` is not modified.
2. Native build and `ctest`: the library exports only the three `gsp_`
   symbols. On macOS, the library is arm64 with a minimum OS of 12.4.
3. `dotnet test tests`.
4. `dotnet build plugin -c Release`. The build puts the package content in
   `artifacts/plugin/`.
5. `gsp.py check-package artifacts/plugin`: the package contains no assembly
   that Rhino supplies and no native library with a wrong name, a wrong
   architecture or more exports.

The command does not start Rhino. Before a release, load the plugin in
Rhino 8 on Windows and on macOS and run the test definition of the plugin.

`Directory.Build.props` can set `GspNativeSourceDir`, `GspTestsDir` and
`GspPluginDir` if the folders have other names.

## C++ dependencies

The core has no dependency. Add your own dependencies (for example libigl)
to `native/` with vcpkg manifest mode:

1. Create `native/vcpkg.json` with the dependencies and a `builtin-baseline`.
2. Add `"CMAKE_TOOLCHAIN_FILE": "$env{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake"`
   to the configure presets.
3. Use the triplets `arm64-osx` and `x64-windows-static-md`. Static
   libraries keep the plugin to one native file.

## Supported platforms

- Rhino 8 with .NET 8 (`net8.0`).
- Windows x64 and macOS arm64. Intel Macs are not supported.
