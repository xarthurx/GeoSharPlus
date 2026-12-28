# Rules for agents

Read `core/AGENTS.md` before you change native code, bridge code or tests. It
has the rules and the procedure to add a native function.

## Acceptance command

```
python3 core/tools/gsp.py check
```

A change is done when this command exits with code 0. Run it before you say
that a task is complete. If a step fails, correct the cause. Do not change a
test, a case file or `gsp.lock` to make a step pass.

## This repository

This repository is the upstream of the GeoSharPlus core. It also contains an
example plugin that uses the core.

| Path          | Content                                                        |
|---------------|----------------------------------------------------------------|
| `core/`       | The core. Plugin repositories copy this directory.             |
| `core-tests/` | Tests of the core. Only this repository has them.              |
| `native/`     | Example plugin: C++ functions.                                 |
| `plugin/`     | Example plugin: Grasshopper components.                        |
| `tests/`      | Example plugin: tests, case files and the Rhino test.          |
| `gsp.lock`    | The version and the hashes of `core/`.                         |
| `INTERFACE.md` | The signatures of the example functions. The tool writes it.  |
| `plugin/NativeApi.g.cs` | Typed methods for the native functions. The tool writes it. |

## Rules for a change in `core/`

Only this repository changes `core/`. A plugin repository gets the change with
`gsp.py update`.

1. `core/SPEC.md` is the contract between `core/cpp` and `core/cs`. If you
   change the contract, change the two implementations and their tests in
   `core-tests/` in the same commit.
2. If the bundle format changes, increase the format version in the SPEC and
   in the two implementations. If an exported function changes, increase the
   ABI version.
3. Increase `core/VERSION`. Add a section for the new version to
   `core/UPGRADING.md`. Write it as a procedure that an agent can do.
4. Run `python3 core/tools/gsp.py lock`. Then run the acceptance command.
5. The core has no third-party dependency. `gsp/eigen.h` is the only file
   that includes a library, and it is optional.

## Limits of this machine check

- The acceptance command does not start Rhino. It compiles the Rhino adapter
  in `core/cs/Rhino/` and the components in `plugin/`, and it does not run
  them. On macOS, it also builds the native library with AddressSanitizer and
  UndefinedBehaviorSanitizer and replays the case files with changed inputs.
  The Rhino test runs the components: `python3 core/tools/gsp_rhino.py`, with
  Rhino 8 open. `core/AGENTS.md` has the procedure. Run it on Windows and on
  macOS before a release.
- The install test of a plugin also needs Rhino 8:
  `python3 core/tools/gsp_install_test.py run`. It tests an installed package
  with `.gh` files of earlier plugin versions. `core/AGENTS.md` has the
  procedure.
- Each platform runs its own build. CI runs the command on Windows x64 and on
  macOS arm64.
