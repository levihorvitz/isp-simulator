#include "isp/config.h"

#include <array>
#include <cstddef>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace isp {
namespace {

using ParamMap = std::map<std::string, std::vector<std::string>>;

ParamMap parse_file(const std::string& path) {
    std::ifstream file(path);
    if (!file) {
        throw std::runtime_error("cannot open config file: " + path);
    }
    ParamMap params;
    std::string line;
    while (std::getline(file, line)) {
        line = line.substr(0, line.find('#'));  // drop comments
        std::istringstream tokens(line);
        std::string key;
        if (!(tokens >> key)) {
            continue;  // empty or comment-only line
        }
        std::vector<std::string> values;
        for (std::string v; tokens >> v;) {
            values.push_back(v);
        }
        params[key] = values;
    }
    return params;
}

const std::vector<std::string>& values_of(const ParamMap& params, const std::string& key,
                                          std::size_t expected_count) {
    const auto it = params.find(key);
    if (it == params.end()) {
        throw std::runtime_error("config: missing key '" + key + "'");
    }
    if (expected_count != 0 && it->second.size() != expected_count) {
        throw std::runtime_error("config: key '" + key + "' expects " +
                                 std::to_string(expected_count) + " values, got " +
                                 std::to_string(it->second.size()));
    }
    return it->second;
}

int32_t to_int(const std::string& text, const std::string& key) {
    try {
        std::size_t used = 0;
        const long value = std::stol(text, &used);
        if (used != text.size()) {
            throw std::invalid_argument(text);
        }
        return static_cast<int32_t>(value);
    } catch (const std::exception&) {
        throw std::runtime_error("config: key '" + key + "' has a non-integer value: " + text);
    }
}

int32_t get_int(const ParamMap& params, const std::string& key) {
    return to_int(values_of(params, key, 1)[0], key);
}

template <std::size_t N>
std::array<int32_t, N> get_array(const ParamMap& params, const std::string& key) {
    const auto& values = values_of(params, key, N);
    std::array<int32_t, N> out{};
    for (std::size_t i = 0; i < N; ++i) {
        out[i] = to_int(values[i], key);
    }
    return out;
}

std::vector<int32_t> get_vector(const ParamMap& params, const std::string& key) {
    std::vector<int32_t> out;
    for (const auto& v : values_of(params, key, 0)) {
        out.push_back(to_int(v, key));
    }
    return out;
}

// Ranges that keep every intermediate value of the newer blocks inside int32
// (worst cases in docs/FIXED_POINT_SPEC.md).
void validate_new_blocks(const IspConfig& cfg) {
    if (cfg.dpc.threshold < 0 || cfg.denoise.threshold < 0 || cfg.sharpen.coring < 0) {
        throw std::runtime_error("config: thresholds must not be negative");
    }
    if (cfg.denoise.strength < 0 || cfg.denoise.strength > 256) {
        throw std::runtime_error("config: denoise_strength must be in 0..256");
    }
    if (cfg.sharpen.amount < 0 || cfg.sharpen.amount > 1024) {
        throw std::runtime_error("config: sharpen_amount must be in 0..1024");
    }
    const LensShadingRegs& lsc = cfg.lsc;
    if (lsc.cell_bits < 1 || lsc.cell_bits > 9) {
        throw std::runtime_error("config: lsc_cell_bits must be in 1..9");
    }
    if (lsc.grid_width != ((cfg.width - 1) >> lsc.cell_bits) + 2 ||
        lsc.grid_height != ((cfg.height - 1) >> lsc.cell_bits) + 2) {
        throw std::runtime_error("config: LSC grid size does not cover the image");
    }
    const std::size_t nodes = std::size_t{4} * lsc.grid_width * lsc.grid_height;
    if (lsc.gain.size() != nodes) {
        throw std::runtime_error("config: lsc_gain must have " + std::to_string(nodes) +
                                 " entries");
    }
    for (const int32_t g : lsc.gain) {
        if (g < 0 || g > 2047) {
            throw std::runtime_error("config: lsc_gain values must be in 0..2047");
        }
    }
    for (const int32_t off : cfg.csc.offset) {
        if (off < 0 || off > 255) {
            throw std::runtime_error("config: csc_offset values must be in 0..255");
        }
    }
}

}  // namespace

IspConfig load_config(const std::string& path) {
    const ParamMap params = parse_file(path);
    IspConfig cfg;

    cfg.width = get_int(params, "width");
    cfg.height = get_int(params, "height");
    cfg.cfa_pattern = values_of(params, "cfa_pattern", 1)[0];
    cfg.data_frac_bits = get_int(params, "data_frac_bits");

    cfg.blc.black_level = get_array<4>(params, "black_level");
    cfg.blc.norm_gain = get_array<4>(params, "norm_gain");
    cfg.blc.norm_frac_bits = get_int(params, "norm_frac_bits");

    cfg.dpc.threshold = get_int(params, "dpc_threshold");

    cfg.denoise.threshold = get_int(params, "denoise_threshold");
    cfg.denoise.strength = get_int(params, "denoise_strength");

    cfg.lsc.cell_bits = get_int(params, "lsc_cell_bits");
    cfg.lsc.grid_width = get_int(params, "lsc_grid_width");
    cfg.lsc.grid_height = get_int(params, "lsc_grid_height");
    cfg.lsc.gain = get_vector(params, "lsc_gain");

    cfg.wb.gain = get_array<4>(params, "wb_gain");
    cfg.wb.frac_bits = get_int(params, "wb_frac_bits");
    cfg.wb.clip_max = int32_t{1} << cfg.data_frac_bits;

    cfg.ccm.coeff = get_array<9>(params, "ccm");
    cfg.ccm.frac_bits = get_int(params, "ccm_frac_bits");
    cfg.ccm.clip_max = int32_t{1} << cfg.data_frac_bits;

    cfg.gamma.lut = get_vector(params, "gamma_lut");
    cfg.gamma.step_bits = get_int(params, "gamma_step_bits");
    cfg.gamma.out_frac_bits = get_int(params, "gamma_out_frac_bits");

    cfg.csc.coeff = get_array<9>(params, "csc_coeff");
    cfg.csc.offset = get_array<3>(params, "csc_offset");

    cfg.sharpen.amount = get_int(params, "sharpen_amount");
    cfg.sharpen.coring = get_int(params, "sharpen_coring");

    if (cfg.width <= 0 || cfg.height <= 0 || cfg.width % 2 != 0 || cfg.height % 2 != 0) {
        throw std::runtime_error("config: width and height must be positive and even");
    }
    if (cfg.cfa_pattern.size() != 4 ||
        cfg.cfa_pattern.find_first_not_of("RGB") != std::string::npos) {
        throw std::runtime_error("config: cfa_pattern must be 4 letters of R, G, B");
    }
    for (int phase = 0; phase < 4; ++phase) {
        cfg.demosaic.channel_at_phase[phase] =
            static_cast<int>(std::string("RGB").find(cfg.cfa_pattern[phase]));
    }
    if (cfg.data_frac_bits < 1 || cfg.data_frac_bits > 30 || cfg.gamma.step_bits < 0 ||
        cfg.gamma.step_bits >= cfg.data_frac_bits) {
        throw std::runtime_error("config: data_frac_bits or gamma_step_bits out of range");
    }
    for (const int bits :
         {cfg.blc.norm_frac_bits, cfg.wb.frac_bits, cfg.ccm.frac_bits, cfg.gamma.out_frac_bits}) {
        if (bits < 1 || bits > 30) {
            throw std::runtime_error("config: a *_frac_bits value is out of range 1..30");
        }
    }
    const std::size_t lut_size = (std::size_t{1} << (cfg.data_frac_bits - cfg.gamma.step_bits)) + 1;
    if (cfg.gamma.lut.size() != lut_size) {
        throw std::runtime_error("config: gamma_lut must have " + std::to_string(lut_size) +
                                 " entries");
    }
    validate_new_blocks(cfg);
    return cfg;
}

}  // namespace isp
