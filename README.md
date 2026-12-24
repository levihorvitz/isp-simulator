# isp-simulator

A camera ISP (Image Signal Processor) pipeline simulator: it takes raw Bayer
sensor data from a camera RAW file and produces an sRGB image, block by block,
the way an ISP in a phone or camera chip does, and writes it as NV12, the
YCbCr 4:2:0 format an ISP hands to the video and JPEG encoders.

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
  ->  1. black level correction + normalization
  ->  2. defect pixel correction (hot and dead pixels)
  ->  3. Bayer denoise (edge-preserving sigma filter)
  ->  4. lens shading correction (gain grid, bilinear interpolation)
  ->  5. white balance + highlight clipping
  ->  6. demosaic (bilinear)
  ->  7. color correction matrix (camera RGB -> linear sRGB)
  ->  8. gamma (sRGB curve; interpolated LUT in fixed point)   -> 8-bit sRGB
  ->  9. color space conversion (RGB -> YCbCr, BT.601 full range)
  -> 10. sharpening (unsharp mask on Y, with coring)
  -> 11. chroma subsampling (4:2:0)                           -> NV12
```

Blocks 1-5 work on the Bayer mosaic (one color per pixel), blocks 6-8 on
full RGB, blocks 9-11 on YCbCr.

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
- No division by a variable anywhere: the denoise average multiplies by a
  reciprocal from a table, and the lens shading grid uses power-of-two cells,
  so its interpolation weights are shifts.
- Neighborhood blocks mirror the image at the borders, which keeps the Bayer
  color of every mirrored neighbor.

## Test vector

`tools/export_test_vector.py` reads a RAW file once and writes what the
bit-exact models consume, so both see exactly the same input and registers:

- `out/bayer.bin`: raw sensor values, uint16 little-endian, black level included.
- `out/params.txt`: all registers as integers (black level, thresholds,
  gains, lens shading grid, matrices, gamma LUT, sharpening). All
  float-to-integer conversion happens here, as a camera driver or tuning tool
  would do it.

Both bit-exact models write the output of every block as a stage dump
(`fixed_01_blc.bin` ... `fixed_11_chroma_subsample.bin` from Python,
`cpp_01_blc.bin` ... `cpp_11_chroma_subsample.bin` from C++), so a mismatch
can be traced to the block where it starts.

## C++ model

`bitexact/cpp/` implements the same spec in C++17, with no dependencies beyond
the standard library.

- Every block implements one interface, `IBlock` (`name()`, `process()`), and
  gets its registers in its constructor: `BlackLevelCorrection`,
  `DefectPixelCorrection`, `BayerDenoise`, `LensShadingCorrection`,
  `WhiteBalance`, `Demosaic`, `ColorCorrection`, `Gamma`,
  `ColorSpaceConversion`, `Sharpening`, `ChromaSubsampling`.
- Registers are grouped per block (`registers.h`) and loaded from
  `params.txt` with range checks (`config.cpp`).
- `Pipeline` runs the blocks in order and writes each block's stage dump, as
  int16 or uint8, as the block declares.
- Images are `int32` samples, row-major, channels interleaved.

## Results

**C++ model vs. Python model:** every stage dump, from block 1 to block 11,
is bit-exact on synthetic frames in all four Bayer layouts (RGGB, BGGR, GRBG,
GBRG).

**Python bit-exact model vs. float model,** synthetic full-size frame
(6022 x 4024, with noise, vignetting and defect pixels):

| Output | Identical | Differ by 1 code | Differ by 2 or more |
|---|---|---|---|
| stage 8, sRGB | 96.4 % | 3.5 % | 0.05 % |
| stage 11, NV12 | 81.5 % | 17.8 % | 0.7 % |

The differences come from rounding after every block, from threshold
decisions (a neighbor within rounding of the denoise threshold is counted by
one model and not by the other), and from the 8-bit input of the YCbCr
blocks, whose 1-code differences sharpening amplifies. The spec lists them in
detail.

## Usage

Requires Python 3.9+. RAW decoding uses [rawpy](https://github.com/letmaik/rawpy)
(LibRaw); RGGB-type Bayer sensors are supported. Run every command from the
repository root.

```
python -m venv .venv
.venv\Scripts\activate               # Windows (Linux / macOS: source .venv/bin/activate)
python -m pip install -r requirements.txt

python -m tools.inspect_raw data/photo.CR3          # sensor layout and metadata
python -m algorithm.isp_float data/photo.CR3        # float model -> out/float_*.png
python -m tools.export_test_vector data/photo.CR3   # -> out/bayer.bin, out/params.txt
python -m bitexact.python.isp_fixed --dump          # -> out/fixed_*.bin, out/fixed_08_gamma.png
python -m tools.compare out/float_08_gamma.png out/fixed_08_gamma.png
python -m tools.compare out/float_11_chroma_subsample.bin out/fixed_11_chroma_subsample.bin --dtype u1
```

The C++ model needs CMake 3.16+ and a C++17 compiler (GCC 8+, Clang or MSVC):

```
cmake -S bitexact/cpp -B bitexact/cpp/build -DCMAKE_BUILD_TYPE=Release
cmake --build bitexact/cpp/build
bitexact/cpp/build/isp_sim                          # reads out/, writes out/cpp_*.bin
python -m tools.compare out/fixed_07_ccm.bin out/cpp_07_ccm.bin
python -m tools.compare out/fixed_11_chroma_subsample.bin out/cpp_11_chroma_subsample.bin --dtype u1
```

On Windows with MinGW, add `-G "MinGW Makefiles"` to the first command. With
Visual Studio, the executable is in `bitexact/cpp/build/Release/`.

Stages 1-7 are int16 dumps, stages 8-11 uint8 (`--dtype u1`). The float model
also writes `out/float_11_chroma_subsample.png`, the NV12 output converted
back to RGB for viewing.

`tools/compare.py` compares PNG images or raw stage dumps (`--dtype`, default
int16) and exits with code 0 only when the inputs are bit-exact, so it can be
used in an automated check.

No test image is included in the repository. Sample RAW files for many
cameras are available from camera review sites.
