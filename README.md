![GeoSharPlus Logo](.github/logo.png)

<div align="center">
<h1><b>GeoSharPlus</b></h1>
</div>

GeoSharPlus is a small core for Rhino 8 and Grasshopper plugins that have C# components and C++ algorithms. It gives a plugin one call path between C# and C++. It also gives machine checks for that path, so that an AI agent can write the bridge code and a machine can verify it.

Version 2 is a new design. Version 1, the FlatBuffers template, is the tag [`v1.1.0`](https://github.com/xarthurx/GeoSharPlus/tree/v1.1.0). [`core/UPGRADING.md`](core/UPGRADING.md) has the procedure to move a plugin from version 1.

## How it works

```
C# (Rhino, Grasshopper)                      C++ (algorithms)
Bundle --ToBytes--> gsp_call(name, bytes) --> validate -> your function -> validate
Bundle <--Parse---  bytes, then gsp_free  <-- bytes
```

- A plugin has one native library and one .NET assembly.
- The native library exports three C functions: `gsp_call`, `gsp_free` and `gsp_abi_version`.
- Each call sends one bundle and receives one bundle. A bundle is a set of named numeric arrays.
- Each native function declares its inputs and its outputs. This signature is the schema of the function. The core validates each call against it before the function runs, and it validates the result after the function returns.
- A C++ exception does not leave the native library. C# receives a status and a message.
- A function can give warnings with its result, for example if a value is not defined at one vertex. `GspComponent` shows each warning on the component.
- The C# core is source code in the plugin assembly, and the native library has a name that the plugin selects. Two plugins in one Rhino process do not share a file name.

A native function:

```cpp
GSP_FUNCTION("example.transform_points", in, out,
             gsp::input_points("P"),                    // f64, n x 3, finite values
             gsp::input_transform("M"),
             gsp::output_points("P").rows_of("P")) {    // one output point for each input point
  const auto P = gsp::map(in.f64("P", 3));             // Eigen views of the input. No copy.
  const auto M = gsp::map(in.f64("M", 4));
  if (M(3, 0) != 0.0 || M(3, 1) != 0.0 || M(3, 2) != 0.0 || M(3, 3) != 1.0) {
    throw gsp::Error("M is not an affine transformation: its last row must be (0, 0, 0, 1)");
  }
  Eigen::Map<gsp::RowMatrix<double>> Q(out.alloc_f64("P", P.rows(), 3), P.rows(), 3);
  Q.noalias() = P * M.topLeftCorner<3, 3>().transpose();
  Q.rowwise() += M.topRightCorner<3, 1>().transpose();
}
```

The call from a Grasshopper component:

```csharp
NativeApi.TransformPointsResult result = NativeApi.TransformPoints(points, transform);
Point3d[] moved = result.P;
```

`python3 core/tools/gsp.py interface` writes the class `NativeApi` (`plugin/NativeApi.g.cs`) from the signatures. A wrong function name, input name or output name is thus a compile error.

You do not write `extern "C"`, `DllImport`, marshalling code or code that releases memory.

A mesh is one declaration. The core then validates the two arrays and each vertex index of each face before the function reads them:

```cpp
GSP_FUNCTION("example.vertex_normals", in, out,
             gsp::input_mesh().triangles(),
             gsp::output_vectors("N").rows_of("V").any_value()) {  // NaN if a vertex has no normal
  const gsp::MeshView mesh = gsp::read_mesh(in);
  ...
}
```

[`INTERFACE.md`](INTERFACE.md) lists the signatures of all functions of the plugin. The tool writes it from the native library.

## What a machine checks

One command runs all checks. It is the definition of done for a change.

```
python3 core/tools/gsp.py check
```

| Check | What it proves |
|-------|----------------|
| Signature, at each call | The input and the output of each call agree with the declaration of the function: names, types, shapes, row counts, indices, value ranges, finite values. |
| `gsp.py verify` | The copy of the core in the plugin is not modified. |
| Export test | The native library exports only the three `gsp_` functions. On macOS, the library is arm64 with a minimum OS of 12.4. |
| `gsp.py interface --check` | `INTERFACE.md` and `NativeApi.g.cs` agree with the signatures. Plugin C# files use `NativeApi`. |
| `Replay` | Each recorded call gives the recorded output on this platform, with empty caches and after other calls. |
| `EachFunctionHasACase` | Each native function has one recorded call or more. |
| `ThreadsGiveTheSameOutput` | Concurrent calls give the same output as one call. |
| `BadInputDoesNotCrash` | A changed input gives a result or an error. It does not stop the process. |
| Sanitizer replay on macOS | AddressSanitizer and UndefinedBehaviorSanitizer check the native library with recorded and changed inputs. |
| `SmallInputChangesGiveSmallOutputChanges` | A change of 1 ulp in the floating-point inputs gives only a small change in the output. A result that depends on rounding fails. |
| `gsp.py check-package` | The package has no assembly that Rhino supplies and no version 1 file. Its native library has the correct name and architecture. |

A recorded call is a case file: a small binary file in `tests/cases/` with the input and the output of one call. CI replays the same case files on Windows x64 and on macOS arm64. The macOS job also runs the native library with sanitizers and changed inputs.

The checks have limits:

- A case file records what a function did. It does not prove that the result is correct. A test of yours must assert a result that you know from a different source.
- `NativeApi` makes function, input and output names compile-time checks in plugin components. The check does not prove that the computed result is correct.
- `gsp.py check` does not start Rhino. It compiles the Rhino adapter and the components, and it does not run them. The Rhino test runs them.

## The Rhino test

A second command runs the plugin in Rhino 8. Rhino must be open.

```
python3 core/tools/gsp_rhino.py
```

Rhino runs `tests/rhino_smoke.py`. The script loads the build from `artifacts/plugin/`, solves each component in a Grasshopper document that is not shown, and compares the outputs with known values. You can build the plugin again and run the test again without a restart of Rhino.

Save your work in Rhino first: native code with a defect can stop Rhino. CI does not run this test, because the CI machines have no Rhino. Run it on Windows and on macOS before a release.

With `--start-rhino`, the tool starts a Rhino for the run and closes it at the end. It does this only if no Rhino is open.

## The install test

A third command tests a package that is installed in Rhino 8, before and after a release:

```
python3 core/tools/gsp_install_test.py run --version X.Y.Z
```

Grasshopper loads the plugin with its own plugin loader. Then it opens and solves the `.gh` files in `tests/compat/`, which earlier versions of the plugin saved. The test fails if an object of a file is missing, if a component lost a parameter or a wire, or if a component of the plugin has a runtime error. The `compare` command compares the records of two versions. `core/AGENTS.md` has the procedure.

## Start a plugin

1. Select **Use this template** on GitHub to make your repository.
2. Delete `core-tests/`. It has the tests of the core, which only the upstream repository needs.
3. Set `GspNativeName` in `Directory.Build.props` to a name that no other plugin uses. Set the same name in `native/CMakeLists.txt` and in `.github/workflows/ci.yml`.
4. Run `python3 core/tools/gsp.py check`. All steps must pass before you change code.
5. Replace the example functions in `native/src/`, the components in `plugin/` and the tests in `tests/` with your own.

[`core/AGENTS.md`](core/AGENTS.md) has the rules and the procedure to add a function. An AI agent must read it first.

## Update the core

A plugin repository holds a copy of `core/`. `gsp.lock` records the version and the hash of each file. Do not edit the copy.

```
python3 core/tools/gsp.py update --from https://github.com/xarthurx/GeoSharPlus.git --ref v2.3.1
```

The command replaces `core/`, writes `gsp.lock` and prints the upgrade notes for the new version. It refuses to continue if `core/` has local edits.

## Repository layout

| Path | Content |
|------|---------|
| `core/SPEC.md` | The contract: C ABI, bundle format, conventions, case files, function signatures. |
| `core/AGENTS.md` | Rules and procedures for agents. |
| `core/cpp/` | The C++ side of the core: `gsp/gsp.h`, `gsp/eigen.h`, `gsp/cache.h`, the sources and the CMake helper. |
| `core/cs/` | The C# side of the core: `Bundle`, `Native`, the Rhino adapter, `GspComponent` and the generic tests. |
| `core/tools/gsp.py` | The tool: `check`, `sanitize`, `verify`, `update`, `lock`, `interface`, `check-package`, `inspect`. |
| `core/tools/gsp_csharp.py` | Writes `plugin/NativeApi.g.cs`. `gsp.py interface` calls it. |
| `core/tools/gsp_rhino.py` | Runs the Rhino test in the Rhino 8 that is open, or in a Rhino that it starts and closes (`--start-rhino`). `rhino_harness.py` is its part that runs in Rhino. |
| `core/tools/gsp_install_test.py` | Runs the install test of a plugin, saves sample files and compares the records of two versions. `rhino_install_test.py` is its part that runs in Rhino. |
| `core/tools/rhino_runner.py` | Sends a script to Rhino and collects its report. The two Rhino tools use it. |
| `core-tests/` | Tests of the core. |
| `native/`, `plugin/`, `tests/` | The example plugin: seven C++ functions, their components, their tests and the Rhino test. |
| `INTERFACE.md` | The signatures of the functions of the example plugin. |

## Requirements

- CMake 3.21 or later and a C++20 compiler: Visual Studio 2022 or later on Windows, the Xcode command line tools on macOS
- .NET 8 SDK
- Python 3.9 or later
- Rhino 8, to run a plugin

The core has no third-party dependency. The example functions use Eigen: CMake uses an installed Eigen 3, or it downloads Eigen 3.4.0 into the build folder.

Supported platforms are Windows x64 and macOS arm64. Intel Macs are not supported.

## Projects

- [igMesh](https://github.com/xarthurx/igMesh) - mesh processing in Grasshopper. It uses version 2 since 0.7.0.
- [BeingAliveLanguage](https://beingalivelanguage.arch.ethz.ch) - computational diagrams for living systems. It uses version 2 since 1.1.0.

## License

MIT License. See [LICENSE](LICENSE).
