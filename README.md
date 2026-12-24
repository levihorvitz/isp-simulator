# isp-simulator

A camera ISP (Image Signal Processor) pipeline simulator: it takes raw Bayer
sensor data from a camera RAW file and produces an sRGB image, block by block,
the way an ISP in a phone or camera chip does.

The project follows the workflow used for hardware ISP models:

| Model | Location | Arithmetic | Role |
|---|---|---|---|
| float model | `algorithm/` | floating point (numpy) | **algorithm model**: what the image should look like |
| Python bit-exact model | `bitexact/python/` | integers only, int32 | fixed-point pipeline defined by [`docs/FIXED_POINT_SPEC.md`](docs/FIXED_POINT_SPEC.md) |
| C++ bit-exact model | `bitexact/cpp/` | integers only, int32 | same spec in C++17, must match the Python model bit for bit |

The float model answers *"is the algorithm right?"*. The bit-exact models
answer *"does the implementation do exactly what the spec says, bit for bit?"*.
Two implementations can agree bit-exactly and still share the same algorithm
bug, so both checks are needed.

## Repository layout

```
.
|-- algorithm/        # float algorithm model and RAW reader
|-- bitexact/         # fixed-point models that must match bit for bit
|   |-- python/       # Python model
|   `-- cpp/          # C++ model
|-- tools/            # test vector export, output comparison, RAW metadata
|-- docs/             # fixed-point specification
|-- data/             # input RAW files (not in git)
`-- out/              # generated outputs (not in git)
```

## Pipeline

```
RAW (Bayer, 14-bit)
  -> 1. black level correction + normalization
  -> 2. white balance + highlight clipping
  -> 3. demosaic (bilinear)
  -> 4. color correction matrix (camera RGB -> linear sRGB)
  -> 5. gamma (sRGB curve; interpolated LUT in fixed point)
  -> 8-bit sRGB image
```

Blocks 1 and 2 work on the Bayer mosaic (one color per pixel); from block 3
on, every pixel has full RGB.

## Fixed-point design (summary)

Full details, including every rounding step and worst-case bit width, are in
[`docs/FIXED_POINT_SPEC.md`](docs/FIXED_POINT_SPEC.md).

- Internal pixel format Q2.14 (1.0 = 16384), int32 arithmetic throughout.
- Rounding: `(x + 2^(n-1)) >> n`, arithmetic shift, never integer `/`
  (which rounds toward zero and differs from `>>` for negative values).
- White balance gains with 10 fractional bits; CCM with 12 fractional bits,
  quantized so that every row sums to exactly 1.0 and white stays white.
- CCM: the three products are summed at full precision, then rounded once.
- Gamma: 257-entry LUT with linear interpolation (step of 64 input codes),
  output kept with 8 extra fractional bits until the final rounding.

## Test vector

`tools/export_test_vector.py` reads a RAW file once and writes what the
bit-exact models consume, so both see exactly the same input and registers:

- `out/bayer.bin`: raw sensor values, uint16 little-endian, black level included.
- `out/params.txt`: all registers as integers (black level, normalization and
  WB gains, CCM, gamma LUT). All float-to-integer conversion happens here, as
  a camera driver or tuning tool would do it.

Both bit-exact models write the output of every block as a stage dump
(`fixed_01_blc.bin` ... `fixed_05_gamma.bin` from Python, `cpp_01_blc.bin` ...
`cpp_05_gamma.bin` from C++), so a mismatch can be traced to the block where
it starts.

## C++ model

`bitexact/cpp/` implements the same spec in C++17, with no dependencies beyond
the standard library.

- Every block implements one interface, `IBlock` (`name()`, `process()`), and
  gets its registers in its constructor: `BlackLevelCorrection`,
  `WhiteBalance`, `Demosaic`, `ColorCorrection`, `Gamma`.
- Registers are grouped per block (`registers.h`) and loaded from
  `params.txt` with range checks (`config.cpp`).
- `Pipeline` runs the blocks in order and writes each block's stage dump.
- Images are `int32` samples, row-major, channels interleaved.

## Results

Canon EOS R6 Mark II RAW (6022 x 4024, 14-bit).

**C++ model vs. Python model:** every stage dump, from block 1 to block 5,
is bit-exact (also checked on synthetic frames in RGGB, BGGR and GRBG layouts).

**Python bit-exact model vs. float model,** final 8-bit sRGB output:

| | |
|---|---|
| values compared | 72,697,584 |
| identical | 97.68 % |
| differ by 1 code | 2.32 % |
| differ by 2 or more | 0 |

The remaining 1-code differences come from rounding after every block and
from the gamma LUT interpolation (at most 1 code, deep shadows only, checked
over all 16,385 inputs).

## Usage

Requires Python 3.9+. RAW decoding uses [rawpy](https://github.com/letmaik/rawpy)
(LibRaw); RGGB-type Bayer sensors are supported. Run every command from the
repository root.

```
python -m venv .venv
.venv\Scripts\activate               # Windows (Linux / macOS: source .venv/bin/activate)
python -m pip install -r requirements.txt

python -m tools.inspect_raw data/photo.CR3          # sensor layout and metadata
python -m algorithm.isp_float data/photo.CR3        # float model -> out/float_05_srgb.png
python -m tools.export_test_vector data/photo.CR3   # -> out/bayer.bin, out/params.txt
python -m bitexact.python.isp_fixed --dump          # -> out/fixed_*.bin, out/fixed_05_srgb.png
python -m tools.compare out/float_05_srgb.png out/fixed_05_srgb.png
```

The C++ model needs CMake 3.16+ and a C++17 compiler (GCC 8+, Clang or MSVC):

```
cmake -S bitexact/cpp -B bitexact/cpp/build -DCMAKE_BUILD_TYPE=Release
cmake --build bitexact/cpp/build
bitexact/cpp/build/isp_sim                          # reads out/, writes out/cpp_*.bin
python -m tools.compare out/fixed_04_ccm.bin out/cpp_04_ccm.bin
python -m tools.compare out/fixed_05_gamma.bin out/cpp_05_gamma.bin --dtype u1
```

On Windows with MinGW, add `-G "MinGW Makefiles"` to the first command. With
Visual Studio, the executable is in `bitexact/cpp/build/Release/`.

`tools/compare.py` compares PNG images or raw stage dumps (`--dtype`, default
int16) and exits with code 0 only when the inputs are bit-exact, so it can be
used in an automated check.

No test image is included in the repository. Sample RAW files for many
cameras are available from camera review sites.
