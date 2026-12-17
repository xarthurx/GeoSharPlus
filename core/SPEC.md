# GeoSharPlus core specification

Core version: 2.0.0. ABI version: 2. Bundle format version: 1.

This file is the contract between the C++ side and the C# side. The two
implementations in `core/cpp` and `core/cs` must agree with it. If you change
this file, you must change both implementations and increase a version number.

## 1. Model

A plugin has one native library and one .NET assembly. The .NET assembly calls
the native library through one door: `gsp_call`. Each call sends one bundle
and receives one bundle. A bundle is a set of named numeric arrays.

```
C# (Rhino, Grasshopper)                      C++ (algorithms)
Bundle --ToBytes--> gsp_call(name, bytes) --> Reader -> function -> Writer
Bundle <--Parse---  bytes, then gsp_free  <-- bytes
```

The native library holds no mutable global state. A call does not depend on
an earlier call. You can call `gsp_call` from many threads at the same time.

## 2. C ABI

The native library exports these three symbols and no other symbol.

```c
int32_t gsp_abi_version(void);

int32_t gsp_call(const char*     name,     /* UTF-8, NUL-terminated */
                 const uint8_t*  in,       /* input bundle, can be NULL if in_len is 0 */
                 uint64_t        in_len,
                 uint8_t**       out,      /* receives a buffer that the library owns */
                 uint64_t*       out_len);

void gsp_free(uint8_t* buffer);            /* accepts NULL */
```

- `gsp_abi_version` returns 2.
- The calling convention is the C default of the platform.
- `gsp_call` never lets a C++ exception leave the library.
- The caller must give each non-NULL `*out` to `gsp_free` exactly one time.
- If `gsp_call` cannot allocate the output, it sets `*out` to NULL and
  `*out_len` to 0.

### Status codes

| Code | Name             | `*out` contains                 |
|------|------------------|---------------------------------|
| 0    | `OK`             | The output bundle               |
| 1    | `FUNCTION_ERROR` | UTF-8 message, no NUL           |
| 2    | `UNKNOWN_FUNCTION` | UTF-8 message, no NUL         |
| 3    | `BAD_INPUT`      | UTF-8 message, no NUL           |
| 4    | `INTERNAL_ERROR` | UTF-8 message, no NUL           |

- `FUNCTION_ERROR`: the function threw `gsp::Error`. The message is for the
  user of the plugin.
- `UNKNOWN_FUNCTION`: no function has this name.
- `BAD_INPUT`: the input bundle is malformed, or an array that the function
  reads is missing or has the wrong type or shape.
- `INTERNAL_ERROR`: all other exceptions, and a registry with a duplicate name.

### Function names

A function name matches `[a-z0-9_]+(\.[a-z0-9_]+)+`, for example
`example.mesh_centroid`. The prefix `gsp.` is reserved for the core.

### Built-in functions

| Name       | Input | Output |
|------------|-------|--------|
| `gsp.list` | none  | `names`: string. All function names, sorted, joined with `\n`. Built-ins are included. |
| `gsp.info` | none  | `core_version`: string. `abi`: i32 scalar. `bundle_format`: i32 scalar. |
| `gsp.echo` | any   | The input bundle, entry for entry. |

## 3. Bundle format

All integers are little-endian. All offsets start at the first byte of the
bundle. The first byte of the bundle is at an address that is a multiple of 8,
or the reader copies the bundle to such an address.

```
offset  size  field
0       4     magic: the bytes 'G' 'S' 'P' 'B'
4       4     u32 format version = 1
8       4     u32 entry count N
12      4     u32 reserved = 0
16      40*N  entry table
...           name bytes (UTF-8, no terminators)
...           zero padding to a multiple of 8
...           data blocks
```

Entry (40 bytes):

```
offset  size  field
0       4     u32 name_off
4       4     u32 name_len   (1 to 255 bytes)
8       4     u32 dtype
12      4     u32 reserved = 0
16      8     u64 rows
24      8     u64 cols
32      8     u64 data_off   (multiple of 8)
```

| dtype | Name  | Element size |
|-------|-------|--------------|
| 1     | `f64` | 8            |
| 2     | `i32` | 4            |
| 3     | `u8`  | 1            |
| 4     | `i64` | 8            |
| 5     | `f32` | 4            |

- A data block has `rows * cols * element size` bytes.
- The element order is row-major: element `(r, c)` is at index `r * cols + c`.
- The writer puts the data blocks in entry order. Each block starts at a
  multiple of 8. The writer fills the gaps with zeros.
- The total length of a bundle is a multiple of 8.
- A bundle with no entries has 16 bytes.
- An array can have 0 rows or 0 columns. Its `data_off` is then a multiple
  of 8 that is not larger than the bundle length.

### Validation

A reader must reject a bundle (`BAD_INPUT`) if one of these conditions is true:

- The length is smaller than 16, or the magic or the format version is wrong.
- `16 + 40 * N` is larger than the length.
- A name is outside the bundle, is empty, or is longer than 255 bytes.
- Two entries have the same name.
- A dtype is not in the table.
- `rows * cols * element size` overflows 64 bits.
- `data_off` is not a multiple of 8, or the data block is outside the bundle.

A reader does not validate UTF-8.

## 4. Conventions

These conventions are not part of the binary format. Both sides use them.

| Value          | Stored as                                              |
|----------------|--------------------------------------------------------|
| Scalar number  | 1 x 1 array of `f64`, `i32`, `i64` or `f32`            |
| Boolean        | 1 x 1 array of `u8`, value 0 or 1                      |
| String         | n x 1 array of `u8`, UTF-8, no terminator              |
| Points, vectors | n x 3 array of `f64`                                  |
| Triangle mesh  | `V`: n x 3 `f64`. `F`: m x 3 `i32`, zero-based         |
| Quad mesh      | `V`: n x 3 `f64`. `F`: m x 4 `i32`, zero-based         |
| List of integer lists | `<name>.values`: `i32`, all values end to end. `<name>.offsets`: `i32`, k + 1 values. List `i` is `values[offsets[i] .. offsets[i+1])`. |

A name does not start with `__`. Names that start with `__` are for case files.

## 5. Case files

A case file records one call. It is a bundle with the extension `.gspb`.

| Entry         | Meaning                                                    |
|---------------|------------------------------------------------------------|
| `__fn`        | String. The function name.                                 |
| `in/<name>`   | One entry of the input bundle.                             |
| `out/<name>`  | One entry of the expected output bundle.                   |
| `__error`     | String, optional. The call must fail, and the message must contain this text. Then there are no `out/` entries. |
| `__rtol`      | `f64` scalar, optional. Default 1e-9.                      |
| `__atol`      | `f64` scalar, optional. Default 1e-12.                     |

A replay calls the function with the `in/` entries and compares the result
with the `out/` entries:

- The two bundles must have the same names, dtypes and shapes.
- `f64` and `f32` values `a` (actual) and `e` (expected) are equal if one of
  these conditions is true:
  - The two values are finite, and `|a - e| <= atol + rtol * |e|`.
  - The two values are NaN.
  - The two values are the same infinity.
- A finite value is not equal to an infinity or to NaN, with each tolerance.
- All other values must be exactly equal.

A case file is at `tests/cases/<function name>/<case name>.gspb`.
