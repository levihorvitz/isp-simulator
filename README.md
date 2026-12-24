# isp-simulator

A camera ISP (Image Signal Processor) pipeline simulator: it takes raw Bayer
sensor data from a camera RAW file and produces an sRGB image, block by block,
the way an ISP in a phone or camera chip does.

The project follows the workflow used for hardware ISP models.

The float model answers *"is the algorithm right?"*. The fixed-point models
answer *"does the implementation do exactly what the spec says, bit for bit?"*.
Two implementations can agree bit-exactly and still share the same algorithm
bug, so both checks are needed.

| Model | Arithmetic | Role |
|---|---|---|
| `algorithm/isp_float.py` | floating point (numpy) | **algorithm reference**: what the image should look like |
| `bitexact/python/isp_fixed.py` | integers only, int32 | **fixed-point model** in Python, defined by [`docs/FIXED_POINT_SPEC.md`](docs/FIXED_POINT_SPEC.md) |
| `bitexact/cpp/` | integers only, int32 | **fixed-point model in C++**, same spec, must be bit-exact against `bitexact/python/isp_fixed.py` |

## Repository layout

```
.
|-- algorithm/                   # what the image should look like
|   |-- isp_float.py             # float reference pipeline
|   `-- raw_loader.py            # RAW reader: camera file -> numpy arrays and parameters
|-- bitexact/                    # fixed-point models, bit-exact against each other
|   |-- python/
|   |   `-- isp_fixed.py         # fixed-point model in Python, integers only
|   `-- cpp/                     # fixed-point model in C++ (placeholder, not written yet)
|-- tools/
|   |-- export_test_vector.py    # writes the test vector shared by the fixed-point models
|   |-- compare.py               # compare tool: difference statistics, bit-exact check
|   `-- inspect_raw.py           # metadata tool: prints sensor layout and RAW metadata
|-- docs/
|   `-- FIXED_POINT_SPEC.md      # bit-level specification of the fixed-point pipeline
|-- data/                        # input RAW files (not in git)
|-- out/                         # everything the scripts generate (not in git)
|-- README.md                    # this file
|-- requirements.txt             # Python dependencies
`-- .gitignore                   # keeps data/, out/ and caches out of git
```

Dependencies go one way: `tools` imports from `algorithm`. `algorithm` and
`bitexact` import nothing from the other folders. The fixed-point models get
their input only through the test vector files in `out/`.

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

`tools/export_test_vector.py` reads a RAW file once and writes what the fixed-point
models consume to `out/`, so both see exactly the same input and registers:

- `bayer.bin`: raw sensor values, uint16 little-endian, black level included.
- `params.txt`: all registers as integers (black level, normalization and WB
  gains, CCM, gamma LUT). All float-to-integer conversion happens here, as a
  camera driver or tuning tool would do it.

With `--dump`, `bitexact/python/isp_fixed.py` also writes the output of every block
(`fixed_01_blc.bin` ... `fixed_05_srgb.bin`), so a mismatch can be traced to the
block where it starts.

## Results

Canon EOS R6 Mark II RAW (6022 x 4024, 14-bit), fixed-point model vs. float
reference, final 8-bit sRGB output:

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
(LibRaw); RGGB-type Bayer sensors are supported.

```
python -m venv .venv
.venv\Scripts\activate               # Windows (Linux / macOS: source .venv/bin/activate)
python -m pip install -r requirements.txt

python -m tools.inspect_raw data/photo.CR3      # print sensor layout and metadata
python -m algorithm.isp_float data/photo.CR3    # float pipeline -> out/float_01_blc.png ... out/float_05_srgb.png
python -m tools.export_test_vector data/photo.CR3
python -m bitexact.python.isp_fixed --dump      # fixed-point pipeline -> out/fixed_05_srgb.png
python -m tools.compare out/float_05_srgb.png out/fixed_05_srgb.png
```

Run everything from the repository root: `python -m` finds the packages
there, and `out/` is created in the current directory.

`tools/compare.py` also compares raw stage dumps (`--dtype`, default int16) and
exits with code 0 only when the inputs are bit-exact, so it can be used in an
automated check.

No test image is included in the repository. Sample RAW files for many
cameras are available from camera review sites.

## Files

| File | Purpose |
|---|---|
| `algorithm/raw_loader.py` | read a RAW file into numpy arrays and parameters |
| `algorithm/isp_float.py` | floating-point reference pipeline |
| `tools/export_test_vector.py` | write `bayer.bin` and `params.txt` |
| `bitexact/python/isp_fixed.py` | fixed-point pipeline in Python |
| `bitexact/cpp/` | fixed-point pipeline in C++ |
| `tools/compare.py` | difference statistics, bit-exact check |
| `tools/inspect_raw.py` | print RAW metadata |
| `docs/FIXED_POINT_SPEC.md` | bit-level specification of the fixed-point pipeline |
| `data/` | input RAW files (not in git) |
| `out/` | everything the scripts generate (not in git) |
