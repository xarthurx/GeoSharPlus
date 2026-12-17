# Upgrade notes

`gsp.py update` prints the sections of this file for each version between the
old core and the new core. Each section is a procedure. Do the steps in the
given sequence.

## 2.0.0

Version 2 is a new design. It is not compatible with version 1. A plugin moves
to version 2 with the procedure in this section. The last version 1 release is
the tag `v1.1.0`.

### What changed

| Version 1 | Version 2 |
|-----------|-----------|
| One `DllImport` pair for each function and platform | One exported function, `gsp_call`. C# calls a function by name. |
| FlatBuffers schemas, `flatc` and generated code | Bundles: named numeric arrays. No schema compiler and no generated code. |
| `GeoSharPlusNET.dll`, `GeoSharPlusCPP.dll` and `Google.FlatBuffers.dll` in each plugin | The C# core is compiled into the plugin assembly. The native library has a name that the plugin selects. |
| A function returns `bool`. It gives no message. | A call returns a status and a message. A C++ exception does not leave the library. |
| C# releases native buffers with `Marshal.FreeCoTaskMem` | The native library releases its buffers. C# code does not see them. |
| The plugin edits its copy of the core files | `core/` is read-only. `gsp.lock` records its hashes. |
| `scripts/sync-upstream.ps1` | `python3 core/tools/gsp.py update` |
| The core needs vcpkg, Eigen, libigl and FlatBuffers | The core has no dependency. The plugin adds its own dependencies. |
| No test of the functions of a plugin | Case files replay each function on Windows and macOS. Generic tests check threads and bad input. |

### Procedure: move a version 1 plugin to version 2

Do the work on a branch. Keep the version 1 folders until step 9.

1. Get a checkout of GeoSharPlus at the tag `v2.0.0`. This procedure calls its
   path `<gsp>`.
2. Install the core. Run this command in the root of the plugin repository:
   `python3 <gsp>/core/tools/gsp.py --root . update --from <gsp>`
   The command creates `core/` and `gsp.lock`.
3. Create `Directory.Build.props` in the root. Set `GspNativeName` to a name
   that no other plugin uses, for example `IgMeshNative`.
4. Copy `<gsp>/native/CMakeLists.txt` and `<gsp>/native/CMakePresets.json` to
   `native/`. Change the target name to the value of `GspNativeName`. Move the
   C++ sources of the plugin to `native/src/`. If the plugin uses vcpkg, move
   `vcpkg.json` to `native/` and remove `flatbuffers` from it.
5. Convert each exported C++ function. Use the first table below.
6. Convert the C# code. Use the second table below. Delete the classes that
   contain `DllImport` declarations.
7. Change the plugin project file:
   - Remove the reference to `GeoSharPlusNET` and to `Google.FlatBuffers`.
   - Set `GspRhino` and `GspGrasshopper` to `true`.
   - Set `GspPackageDir` to `artifacts/plugin/` in the repository root.
   - Add `<Import Project="../core/cs/Gsp.targets" />` as the last element.
   - Remove the build steps and the scripts that copy the native library.
8. Create the test project in `tests/` from `<gsp>/tests/`. Write a test for
   each function and record its case file. `core/AGENTS.md` gives the
   procedure.
9. Delete the version 1 folders and files: `GeoSharPlusCPP/`,
   `GeoSharPlusNET/`, `generated/`, `cppPrebuild/`,
   `scripts/sync-upstream.ps1` and `UPSTREAM_FILES.md`.
10. Run `python3 core/tools/gsp.py check`. All steps must pass.
11. Load the plugin in Rhino 8 on Windows and on macOS. Run the test
    definition of the plugin.

#### C++ changes

| Version 1 | Version 2 |
|-----------|-----------|
| `GSP_API bool GSP_CALL name(const uint8_t* inBuffer, int inSize, uint8_t** outBuffer, int* outSize)` | `GSP_FUNCTION("<plugin>.<name>", in, out)` |
| `GS::deserializeMesh(buffer, size, mesh)` | `in.f64("V", 3)` and `in.i32("F", 3)`. Use `gsp::map` for a view or `gsp::to_eigen<Eigen::MatrixXd>` for a copy. |
| `GS::deserializePointArray(...)` | `in.f64("P", 3)` |
| `GS::deserializeNumberArray(...)` | `in.f64("values")` or `in.i32("indices")` |
| `GS::deserializeNestedIntArray(...)` | `in.ragged_i32("lists")` |
| An added parameter such as `double threshold` | `in.scalar<double>("threshold")` |
| A parameter `const char* filename` | `in.str("path")` |
| `GS::serializeMesh(mesh, *outBuffer, *outSize)` | `gsp::add(out, "V", V)` and `gsp::add(out, "F", F)` |
| Two or more output buffers | Two or more named arrays in `out` |
| `return false;` | `throw gsp::Error("<what is wrong, with the values>")` |

Version 1 functions did not validate the vertex indices of the faces. Add this
validation to each function. The example `native/src/example_mesh.cpp` shows
how.

#### C# changes

| Version 1 | Version 2 |
|-----------|-----------|
| `Wrapper.ToMeshBuffer(mesh)` | `new Bundle().AddMesh(mesh)` |
| `Wrapper.ToPointArrayBuffer(points)` | `bundle.AddPoints("P", points)` |
| `Wrapper.ToDoubleArrayBuffer(values)` | `bundle.Add("values", values)` |
| `Bridge.Function(buffer, buffer.Length, out IntPtr p, out int n)` | `Native.Call("<plugin>.<name>", bundle)` |
| `Marshal.Copy`, `Marshal.FreeCoTaskMem`, `MarshalHelper.CopyAndFree` | Delete these calls. |
| `Wrapper.FromMeshBuffer(bytes)` | `result.GetMesh()` |
| `Wrapper.FromPointArrayBuffer(bytes)` | `result.GetPoints("P")` |
| `if (!success) ...` | `Native.Call` throws `GspException`. `GspComponent` shows it as a component error. |

### Differences in behaviour

Examine each of these differences when you compare results with version 1.

- **Vertex precision.** Version 1 read mesh vertices as single-precision
  values (`mesh.Vertices[i]`). Version 2 reads double-precision values. Results
  can be different after the seventh digit.
- **Quads.** `Wrapper.ToMeshBuffer` changed quads to triangles by default.
  `AddMesh` keeps quads: `F` then has 4 columns, and a triangle is the row
  (a, b, c, c). Use `MeshFaces.Triangles` for a function that needs triangles.
- **Vertex order.** `Wrapper.FromMeshBuffer` called `Mesh.Compact()`, which
  can remove vertices. `GetMesh` keeps each vertex and its index.
- **Errors.** A version 1 function that failed returned `false`. A version 2
  function gives a message. Change the code that tested for `null` results.
- **Package content.** `gsp.py check-package` fails if the package contains an
  assembly that Rhino supplies, for example `Ed.Eto.dll`, or a version 1 file.
