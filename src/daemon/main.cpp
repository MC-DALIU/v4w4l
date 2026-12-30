// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 V4W4L contributors

// v4wd M1 skeleton: virtual sink + FL/FR filter + links to a target sink.
//
// This is deliberately small: it proves the routing architecture before DSP
// is added. It creates:
//   v4w_sink (null-audio-sink, Audio/Sink)
//   v4w_filter (pw_filter, 2 in / 2 out, passthrough)
// and links: v4w_sink monitor -> filter input -> target sink input.
//
// Build:
//   g++ -std=c++20 -O2 -Wall -Wextra $(pkg-config --cflags libpipewire-0.3) \
//       src/daemon/main.cpp $(pkg-config --libs libpipewire-0.3) -o build/v4wd

#include <pipewire/pipewire.h>
#include <pipewire/extensions/metadata.h>
#include <spa/param/props.h>
#include <spa/pod/builder.h>
#include <nlohmann/json.hpp>
#include "core/DspChain.h"
#include "core/VpfPreset.h"
#include "core/MeterHistory.h"
#include "ControlPolicy.h"
#include "RouteRecovery.h"
#include <mutex>
#include <sys/stat.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <thread>
#include <filesystem>
#include <fstream>
#include <sys/socket.h>
#include <sys/file.h>
#include <fcntl.h>
#include <sys/un.h>
#include <unistd.h>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <memory>
#include <map>
#include <string>
#include <vector>

namespace {

struct PortRef {
    uint32_t id = 0;
    uint32_t node_id = 0;
    pw_direction direction = PW_DIRECTION_INPUT;
    std::string channel;
    std::string name;
};

struct NodeRef {
    uint32_t id = 0;
    uint64_t serial = 0;
    std::string name;
    std::string description;
    std::string media_class;
};

struct Demo {
    pw_main_loop *loop = nullptr;
    pw_context *context = nullptr;
    pw_core *core = nullptr;
    pw_registry *registry = nullptr;
    pw_filter *filter = nullptr;
    spa_hook filter_listener{};
    spa_hook registry_listener{};

    uint32_t filter_node_id = SPA_ID_INVALID;
    uint32_t sink_node_id = SPA_ID_INVALID;
    uint32_t target_node_id = SPA_ID_INVALID;

    std::recursive_mutex control_mutex;
    std::recursive_mutex route_mutex;
    static_assert(std::atomic<uint64_t>::is_always_lock_free);
    static_assert(std::atomic<float>::is_always_lock_free);
    static_assert(std::atomic<v4w::StereoConvolver *>::is_always_lock_free);
    std::atomic<uint64_t> parameter_epoch{0};
    std::atomic<uint64_t> control_revision{0};
    std::atomic<uint64_t> applied_revision{0};
    std::atomic<float> input_peak{0}, output_peak{0};
    std::atomic<float> input_peak_l{0}, input_peak_r{0};
    std::atomic<float> output_peak_l{0}, output_peak_r{0};
    v4w::MeterHistory meter_history;
    std::atomic<uint32_t> process_quantum{0};
    std::atomic<float> limiter_reduction_db{0.0f};
    std::atomic<float> limiter_ceiling_db{-1.0f};
    std::atomic<bool> output_safety_enabled{true};
    int active_quantum = 256;
    std::string ir_path;
    std::string preset_label;  // display-only name of the last loaded/saved preset
    std::string preset_path;   // file the current sound was loaded from / saved to
    v4w::Params rt_params;
    uint64_t rt_revision = 0;
    int quantum = 256;
    bool quantum_explicit = false;
    // Configured sample rate (persisted) and the rate the engine/DSP is
    // actually running at (set at daemon start; changing it needs a restart).
    int sample_rate = 48000;
    int active_sample_rate = 48000;
    // Hardware output format preference: 0=AUTO, 1=S16LE, 2=S24LE, 3=S32LE.
    std::atomic<int> output_format_mode{0};
    std::map<uint32_t, pw_node *> node_proxies;
    uint32_t format_applied_node = SPA_ID_INVALID;
    int format_applied_mode = -1;
    std::string format_applied_value;
    std::string graph_allowed_rates_before, graph_force_rate_before;
    bool graph_settings_captured = false;
    std::string sink_name = "v4w_sink";
    std::string target_name;
    // A device named by metadata that is not in the graph yet (USB re-plug,
    // stale configured value). Adopted when its Audio/Sink node appears.
    std::string desired_target;
    std::string target_description;
    bool takeover = false;
    bool stream_route = true;
    bool allow_jdsp = false;
    std::atomic<bool> input_linked{false};
    std::atomic<bool> output_linked{false};
    uint64_t sink_serial = 0;
    std::map<uint32_t, uint64_t> output_streams;

    pw_metadata *metadata = nullptr;
    spa_hook metadata_listener{};
    bool default_set = false;
    bool have_default = false;
    bool have_configured = false;
    std::string original_default;
    std::string original_configured;
    uint64_t frames = 0;
    double peak = 0.0;
    bool jdsp_present = false;
    std::string other_dsp_logged;
    bool sink_volume_set = false;

    std::atomic<float> pre_gain{1.0f};
    std::atomic<float> post_gain{1.0f};
    std::atomic<float> pan{0.0f};
    std::atomic<bool> swap_channels{false};
    std::atomic<bool> bypass{false};
    std::atomic<bool> eq_enabled{false};
    std::array<std::atomic<float>, 18> eq_gain{};
    std::atomic<bool> comp_enabled{false};
    std::atomic<bool> anti_clip{true};
    std::atomic<float> comp_threshold{-20.0f};
    std::atomic<float> comp_ratio{4.0f};
    std::atomic<float> comp_attack{10.0f};
    std::atomic<float> comp_release{100.0f};
    std::atomic<float> comp_makeup{0.0f};
    std::atomic<bool> sv_enabled{false};
    std::atomic<float> sv_target{-18.0f};
    std::atomic<float> sv_max_gain{4.0f};
    std::atomic<float> sv_strength{0.5f};
    std::atomic<bool> bass_enabled{false};
    std::atomic<int> bass_mode{0};
    std::atomic<int> bass_spk{60};
    std::atomic<float> bass_gain{0.0f};
    std::atomic<bool> clarity_enabled{false};
    std::atomic<int> clarity_mode{0};
    std::atomic<float> clarity_gain{0.0f};
    std::atomic<bool> cure_enabled{false};
    std::atomic<int> cure_level{0};
    std::atomic<bool> tube_enabled{false};
    std::atomic<bool> conv_enabled{false};
    std::atomic<float> conv_gain{1.0f};
    std::atomic<v4w::StereoConvolver *> convolver{nullptr};
    std::vector<std::unique_ptr<v4w::StereoConvolver>> convolvers;
    std::atomic<bool> reverb_enabled{false};
    std::atomic<float> reverb_room{0.5f};
    std::atomic<float> reverb_damp{0.5f};
    std::atomic<float> reverb_wet{0.3f};
    std::atomic<float> reverb_width{0.7f};
    std::atomic<bool> spatial_enabled{false};
    std::atomic<float> spatial_width{1.0f};
    std::atomic<bool> vhe_enabled{false};
    std::atomic<int> vhe_room{0};
    v4w::DspChain chain;
    // Internal DSP tuning ("debug"): appended to JSON presets and saved in state.json.
    // Mutated under control_mutex while parameter_epoch is odd; the RT thread
    // copies it inside capture_params under the same epoch guard.
    v4w::DebugTuning debug_tuning;
    std::atomic<bool> quit{false};
    int control_fd = -1;
    int lock_fd = -1;
    std::string control_path;
    std::thread control_thread;
    std::vector<std::thread> client_threads;
    float smooth_pre = 1.0f;
    float smooth_post = 1.0f;
    float smooth_pan = 0.0f;

    std::map<uint32_t, NodeRef> nodes;
    std::map<uint32_t, PortRef> ports;
    std::vector<pw_proxy *> links;
    std::vector<pw_proxy *> out_links;
    spa_source *link_event = nullptr;
    std::thread link_thread;
    struct Binding {
        spa_hook hook{};
        pw_proxy *proxy = nullptr;
    };
    std::vector<std::unique_ptr<Binding>> bindings;
};

Demo g;

// ---------------------------------------------------------------------------
// High-quality output settings: sample rate (PipeWire graph clock) and the
// hardware ALSA node's sample format (bit depth).
// ---------------------------------------------------------------------------
std::string run_capture(const char *command) {
    std::string out;
    if (FILE *pipe = popen(command, "r")) {
        char buffer[4096];
        while (std::fgets(buffer, sizeof(buffer), pipe)) out += buffer;
        if (out.size() > 4 * 1024 * 1024) out.resize(4 * 1024 * 1024);
        pclose(pipe);
    }
    return out;
}

std::string output_format_name(int mode) {
    switch (mode) {
        case 1: return "S16LE";
        case 2: return "S24LE";
        case 3: return "S32LE";
        default: return "AUTO";
    }
}

int output_format_mode_from_name(const std::string &name) {
    if (name == "S16LE") return 1;
    if (name == "S24LE") return 2;
    if (name == "S32LE") return 3;
    return 0;
}

bool supported_sample_rate(int rate) {
    return rate == 44100 || rate == 48000 || rate == 88200 || rate == 96000 ||
           rate == 176400 || rate == 192000 || rate == 352800 || rate == 384000;
}

// Pipeline quantum is measured in frames, so keeping the saved 256 frames at
// 384 kHz would shrink the graph callback to 0.67 ms. Scale the requested
// quantum with the active rate to keep the period near the 48 kHz default
// (~5.3 ms); PipeWire's default clock.max-quantum caps it at 2048 frames.
int effective_quantum(int configured, int sample_rate) {
    const int scale = std::max(1, (sample_rate + 47999) / 48000);
    return std::clamp(configured * scale, 32, 2048);
}

struct OutputFormatInfo {
    std::string sink;
    std::string current_format;
    std::string current_rate;
    std::vector<std::string> formats;
    std::vector<int> rates;
};

// Ask the running PipeWire graph for the target sink's current format and
// supported raw formats. Uses pw-dump so no extra PipeWire client plumbing is
// needed; called from the control thread on demand (never from RT).
OutputFormatInfo query_output_formats(Demo *d) {
    OutputFormatInfo info;
    info.sink = d->target_name;
    if (d->target_name.empty()) return info;
    const std::string dump = run_capture("pw-dump 2>/dev/null");
    if (dump.empty()) return info;
    std::string alsa_card;
    try {
        const auto document = nlohmann::json::parse(dump);
        for (const auto &object : document) {
            if (object.value("type", "") != "PipeWire:Interface:Node") continue;
            const auto &info_json = object.value("info", nlohmann::json::object());
            const auto &props = info_json.value("props", nlohmann::json::object());
            if (props.value("node.name", "") != d->target_name) continue;
            const auto &params = info_json.value("params", nlohmann::json::object());
            auto add_format = [&info](const std::string &value) {
                if (value.size() < 4 || value.front() != 'S' || value.substr(value.size() - 2) != "LE")
                    return;
                if (std::find(info.formats.begin(), info.formats.end(), value) == info.formats.end())
                    info.formats.push_back(value);
            };
            auto add_rate = [&info](int rate) {
                if (!supported_sample_rate(rate)) return;
                if (std::find(info.rates.begin(), info.rates.end(), rate) == info.rates.end())
                    info.rates.push_back(rate);
            };
            auto card_value = [&props](const char *key) -> std::string {
                const auto it = props.find(key);
                if (it == props.end()) return {};
                if (it->is_string()) return it->get<std::string>();
                if (it->is_number_integer()) return std::to_string(it->get<int>());
                return {};
            };
            alsa_card = card_value("api.alsa.pcm.card");
            if (alsa_card.empty()) alsa_card = card_value("alsa.card");
            for (const auto &entry : params.value("EnumFormat", nlohmann::json::array())) {
                if (!entry.is_object()) continue;
                const auto &rate = entry.value("rate", nlohmann::json::object());
                if (rate.is_number_integer()) {
                    add_rate(rate.get<int>());
                } else if (rate.is_object()) {
                    const int lo = rate.value("min", rate.value("default", 0));
                    const int hi = rate.value("max", rate.value("default", 0));
                    if (lo > 0 && hi >= lo) {
                        for (int candidate : {44100, 48000, 88200, 96000, 176400, 192000, 352800, 384000})
                            if (candidate >= lo && candidate <= hi) add_rate(candidate);
                    } else if (rate.contains("default") && rate["default"].is_number_integer()) {
                        add_rate(rate["default"].get<int>());
                    }
                }
                if (!entry.contains("format")) continue;
                const auto &format = entry["format"];
                if (format.is_string()) add_format(format.get<std::string>());
                else if (format.is_object()) {
                    for (const auto &item : format.items())
                        if (item.value().is_string()) add_format(item.value().get<std::string>());
                }
            }
            const auto &current = params.value("Format", nlohmann::json::array());
            if (!current.empty() && current[0].is_object()) {
                const auto &f = current[0];
                if (f.contains("format") && f["format"].is_string())
                    info.current_format = f["format"].get<std::string>();
                if (f.contains("rate") && f["rate"].is_number_integer())
                    info.current_rate = std::to_string(f["rate"].get<int>());
            }
            break;
        }
    } catch (const std::exception &e) {
        std::fprintf(stderr, "[v4wd] output format query failed: %s\n", e.what());
    }
    // For USB/ALSA PCM devices /proc/asound/cardN/stream0 lists every rate
    // the playback altset actually supports. PipeWire's EnumFormat is often
    // constrained to a single rate (or to the current graph rate), so prefer
    // this authoritative list when it is available.
    if (!alsa_card.empty()) {
        std::ifstream stream0("/proc/asound/card" + alsa_card + "/stream0");
        if (stream0) {
            std::vector<int> stream_rates;
            std::string line;
            bool in_playback = false;
            while (std::getline(stream0, line)) {
                if (line.find("Playback:") != std::string::npos) { in_playback = true; continue; }
                if (line.find("Capture:") != std::string::npos) { in_playback = false; continue; }
                if (!in_playback) continue;
                const auto pos = line.find("Rates:");
                if (pos == std::string::npos) continue;
                const std::string rest = line.substr(pos + 6);
                size_t i = 0;
                while (i < rest.size()) {
                    while (i < rest.size() && !std::isdigit(static_cast<unsigned char>(rest[i]))) ++i;
                    if (i >= rest.size()) break;
                    int value = 0;
                    while (i < rest.size() && std::isdigit(static_cast<unsigned char>(rest[i])))
                        value = value * 10 + (rest[i++] - '0');
                    if (supported_sample_rate(value) &&
                        std::find(stream_rates.begin(), stream_rates.end(), value) == stream_rates.end())
                        stream_rates.push_back(value);
                }
            }
            if (!stream_rates.empty()) info.rates = stream_rates;
        }
    }
    if (info.rates.empty() && !info.current_rate.empty()) {
        const int current = std::atoi(info.current_rate.c_str());
        if (supported_sample_rate(current)) info.rates.push_back(current);
    }
    std::sort(info.rates.begin(), info.rates.end());
    // pw-dump omits Format[] while an idle ALSA node is suspended. The Pulse
    // monitor still reports the negotiated sample spec, which is what the UI
    // needs to detect that a newly selected device is actually running at a
    // different rate/format.
    if (info.current_rate.empty() || info.current_format.empty()) {
        const std::string sinks = run_capture("pactl list sinks 2>/dev/null");
        const std::string target_line = "Name: " + d->target_name;
        bool in_target = false;
        size_t start = 0;
        while (start < sinks.size()) {
            const size_t end = sinks.find('\n', start);
            const std::string line = sinks.substr(start, end == std::string::npos ? std::string::npos : end - start);
            if (line.find("Name: ") != std::string::npos)
                in_target = line.find(target_line) != std::string::npos;
            if (in_target && line.find("Sample Specification:") != std::string::npos) {
                const auto colon = line.find(':');
                const std::string spec = colon == std::string::npos ? std::string() : line.substr(colon + 1);
                size_t first = spec.find_first_not_of(" \t");
                size_t last = spec.find_first_of(" \t", first);
                if (first != std::string::npos) {
                    std::string fmt = spec.substr(first, last == std::string::npos ? std::string::npos : last - first);
                    std::string upper;
                    for (char c : fmt) upper += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                    if (info.current_format.empty() &&
                        (upper == "S16LE" || upper == "S24LE" || upper == "S32LE"))
                        info.current_format = upper;
                }
                const auto hz = spec.find("Hz");
                if (info.current_rate.empty() && hz != std::string::npos && hz > 0) {
                    size_t digit = hz;
                    while (digit > 0 && std::isdigit(static_cast<unsigned char>(spec[digit - 1]))) --digit;
                    if (digit < hz) info.current_rate = spec.substr(digit, hz - digit);
                }
                break;
            }
            if (end == std::string::npos) break;
            start = end + 1;
        }
    }
    return info;
}

std::string read_graph_setting(const char *key) {
    const std::string dump = run_capture("pw-metadata -n settings 2>/dev/null");
    const std::string needle = std::string("key:'") + key + "' value:'";
    const auto pos = dump.find(needle);
    if (pos == std::string::npos) return {};
    const auto start = pos + needle.size();
    const auto end = dump.find('\'', start);
    if (end == std::string::npos) return {};
    return dump.substr(start, end - start);
}

// PipeWire's settings metadata controls the graph clock at runtime. Force the
// graph to the daemon's sample rate and allow the full rate set so the DAC can
// run natively at that rate. The previous settings are restored on shutdown.
void apply_graph_rate_settings(int rate) {
    if (!g.graph_settings_captured) {
        g.graph_allowed_rates_before = read_graph_setting("clock.allowed-rates");
        g.graph_force_rate_before = read_graph_setting("clock.force-rate");
        g.graph_settings_captured = true;
    }
    const std::string command =
        "pw-metadata -n settings 0 clock.allowed-rates '[ 44100 48000 88200 96000 176400 192000 352800 384000 ]' >/dev/null 2>&1; "
        "pw-metadata -n settings 0 clock.force-rate " + std::to_string(rate) + " >/dev/null 2>&1";
    if (std::system(command.c_str()) != 0)
        std::fprintf(stderr, "[v4wd] warning: could not set PipeWire graph rate %d\n", rate);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    std::fprintf(stderr, "[v4wd] requested PipeWire graph rate %d\n", rate);
}

void restore_graph_rate_settings() {
    if (!g.graph_settings_captured) return;
    if (g.graph_force_rate_before.empty()) return;
    std::string command = "pw-metadata -n settings 0 clock.force-rate " + g.graph_force_rate_before + " >/dev/null 2>&1";
    if (!g.graph_allowed_rates_before.empty())
        command += "; pw-metadata -n settings 0 clock.allowed-rates '" + g.graph_allowed_rates_before + "' >/dev/null 2>&1";
    std::system(command.c_str());
    g.graph_settings_captured = false;
}

// Change the hardware ALSA sink's preferred sample format (bit depth). The
// ALSA PCM node consumes "audio.format" from its Props params at runtime and
// renegotiates; UNKNOWN restores the device's automatic best format.
void apply_output_format(Demo *d) {
    std::lock_guard route_lock(d->route_mutex);
    if (d->target_node_id == SPA_ID_INVALID) return;
    if (d->target_name.rfind("alsa_output.", 0) != 0) return;
    const auto it = d->node_proxies.find(d->target_node_id);
    if (it == d->node_proxies.end() || !it->second) return;
    const int mode = d->output_format_mode.load();
    if (d->format_applied_node == d->target_node_id && d->format_applied_mode == mode) return;

    // AUTO restores the ALSA node's automatic format selection. Sending
    // "UNKNOWN" clears the constraint that a previous explicit audio.format
    // placed on EnumFormat (which otherwise only lists the chosen format).
    const std::string desired = mode == 0 ? "UNKNOWN" : output_format_name(mode);
    const std::string applied_key = mode == 0 ? "AUTO" : desired;

    uint8_t buffer[256];
    struct spa_pod_builder builder;
    spa_pod_builder_init(&builder, buffer, sizeof(buffer));
    struct spa_pod_frame frames[2];
    spa_pod_builder_push_object(&builder, &frames[0], SPA_TYPE_OBJECT_Props, SPA_PARAM_Props);
    spa_pod_builder_prop(&builder, SPA_PROP_params, 0);
    spa_pod_builder_push_struct(&builder, &frames[1]);
    spa_pod_builder_string(&builder, "audio.format");
    spa_pod_builder_string(&builder, desired.c_str());
    spa_pod_builder_pop(&builder, &frames[1]);
    const struct spa_pod *pod = static_cast<const struct spa_pod *>(spa_pod_builder_pop(&builder, &frames[0]));
    if (pod && pw_node_set_param(it->second, SPA_PARAM_Props, 0, pod) >= 0) {
        d->format_applied_node = d->target_node_id;
        d->format_applied_mode = mode;
        d->format_applied_value = applied_key;
        std::fprintf(stderr, "[v4wd] output format requested -> %s\n", desired.c_str());
    } else {
        std::fprintf(stderr, "[v4wd] warning: could not set output format %s\n", desired.c_str());
    }
}


void set_metadata(Demo *d, const char *key, const std::string &value) {
    if (!d->metadata) return;
    pw_metadata_set_property(d->metadata, 0, key, "Spa:String:JSON", value.c_str());
}

void restore_default(Demo *d) {
    if (!d->default_set || !d->metadata) return;
    set_metadata(d, "default.audio.sink", d->have_default ? d->original_default : "");
    set_metadata(d, "default.configured.audio.sink",
                 d->have_configured ? d->original_configured : "");
    d->default_set = false;
    std::fprintf(stderr, "[v4wd] restored default sink\n");
}

void maybe_takeover(Demo *d);
void retarget(Demo *d, const std::string &name);
void try_link(Demo *d);
void route_all_streams(Demo *d);

std::string link_listing() {
    std::string result;
    if (FILE *pipe = popen("pw-link -l 2>/dev/null", "r")) {
        char buffer[4096];
        while (std::fgets(buffer,sizeof(buffer),pipe)) result += buffer;
        if (pclose(pipe) != 0) result.clear();
    }
    return result;
}

// Run on the PipeWire main loop, never on its realtime processing thread.
// Retry absent pairs even if they have never connected (cold boot / late USB).
void recover_route_links(Demo *d) {
    std::lock_guard route_lock(d->route_mutex);
    if (d->filter_node_id == SPA_ID_INVALID || d->sink_node_id == SPA_ID_INVALID) return;
    using Pair = std::pair<std::string,std::string>;
    const std::vector<Pair> input{{d->sink_name+":monitor_FL","v4w_filter:input_FL"},
                                  {d->sink_name+":monitor_FR","v4w_filter:input_FR"}};
    std::vector<Pair> output;
    if (!d->target_name.empty() && d->target_name != d->sink_name &&
        d->target_node_id != d->sink_node_id && d->target_node_id != d->filter_node_id) {
        output={{"v4w_filter:output_FL",d->target_name+":playback_FL"},
                {"v4w_filter:output_FR",d->target_name+":playback_FR"}};
    }
    const auto listing=link_listing();
    auto missing_input=v4w::routing::missing_links(listing,input);
    auto missing_output=v4w::routing::missing_links(listing,output);
    std::vector<Pair> missing=missing_input;
    missing.insert(missing.end(),missing_output.begin(),missing_output.end());
    bool attempted=false;
    for (const auto &[from,to]:missing) {
        const auto cmd="pw-link "+v4w::routing::shell_quote(from)+" "+v4w::routing::shell_quote(to)+" >/dev/null 2>&1";
        std::system(cmd.c_str());attempted=true;
    }
    const auto verified=attempted?link_listing():listing;
    const bool input_ok=v4w::routing::missing_links(verified,input).empty();
    const bool output_ok=!output.empty()&&v4w::routing::missing_links(verified,output).empty();
    if (input_ok && !d->input_linked) std::fprintf(stderr,"[v4wd] verified input stereo links recovered\n");
    if (output_ok && !d->output_linked) std::fprintf(stderr,"[v4wd] verified output stereo links recovered\n");
    d->input_linked=input_ok;d->output_linked=output_ok;
}

void on_link_event(void *data, uint64_t) {
    auto *d = static_cast<Demo *>(data);
    static int ticks = 0;
    if (++ticks % 8 == 0) recover_route_links(d);
    try_link(d);
    apply_output_format(d);
}

std::string control_socket_path() {
    const char *xdg = std::getenv("XDG_RUNTIME_DIR");
    if (xdg && *xdg) return std::string(xdg) + "/v4w.sock";
    return "/tmp/v4w-" + std::to_string(static_cast<unsigned>(getuid())) + ".sock";
}

std::string state_path() {
    const char *xdg = std::getenv("XDG_CONFIG_HOME");
    std::string base = (xdg && *xdg) ? xdg : (std::string(std::getenv("HOME") ? std::getenv("HOME") : ".") + "/.config");
    return base + "/v4w/state.json";
}

nlohmann::json snapshot(Demo *d) {
    nlohmann::json j;
    j["conv_enabled"] = d->conv_enabled.load();
    j["conv_gain"] = d->conv_gain.load();
    j["ir_path"] = d->ir_path;
    j["preset_label"] = d->preset_label;
    j["preset_path"] = d->preset_path;
    j["quantum"] = d->quantum;
    j["pre"] = d->pre_gain.load();
    j["post"] = d->post_gain.load();
    j["pan"] = d->pan.load();
    j["swap_channels"] = d->swap_channels.load();
    j["bypass"] = d->bypass.load();
    j["eq_enabled"] = d->eq_enabled.load();
    j["eq_gains"] = nlohmann::json::array();
    for (int i = 0; i < 18; ++i) j["eq_gains"].push_back(d->eq_gain[i].load());
    j["comp_enabled"] = d->comp_enabled.load();
    j["anti_clip"] = d->anti_clip.load();
    j["output_ceiling_db"] = d->limiter_ceiling_db.load();
    j["output_safety_enabled"] = d->output_safety_enabled.load();
    j["comp_threshold"] = d->comp_threshold.load();
    j["comp_ratio"] = d->comp_ratio.load();
    j["comp_attack"] = d->comp_attack.load();
    j["comp_release"] = d->comp_release.load();
    j["comp_makeup"] = d->comp_makeup.load();
    j["sv_enabled"] = d->sv_enabled.load();
    j["sv_target"] = d->sv_target.load();
    j["sv_max_gain"] = d->sv_max_gain.load();
    j["sv_strength"] = d->sv_strength.load();
    j["bass_enabled"] = d->bass_enabled.load();
    j["bass_mode"] = d->bass_mode.load();
    j["bass_spk"] = d->bass_spk.load();
    j["bass_gain"] = d->bass_gain.load();
    j["clarity_enabled"] = d->clarity_enabled.load();
    j["clarity_mode"] = d->clarity_mode.load();
    j["clarity_gain"] = d->clarity_gain.load();
    j["cure_enabled"] = d->cure_enabled.load();
    j["cure_level"] = d->cure_level.load();
    j["tube_enabled"] = d->tube_enabled.load();
    j["reverb_enabled"] = d->reverb_enabled.load();
    j["reverb_room"] = d->reverb_room.load();
    j["reverb_damp"] = d->reverb_damp.load();
    j["reverb_wet"] = d->reverb_wet.load();
    j["reverb_width"] = d->reverb_width.load();
    j["spatial_enabled"] = d->spatial_enabled.load();
    j["spatial_width"] = d->spatial_width.load();
    j["vhe_enabled"] = d->vhe_enabled.load();
    j["vhe_room"] = d->vhe_room.load();
    j["sample_rate"] = d->sample_rate;
    j["output_format"] = output_format_name(d->output_format_mode.load());
    j["debug"] = nlohmann::json::object();
    for (const auto &spec : v4w::kDebugSpecs)
        j["debug"][spec.key] = d->debug_tuning.*(spec.member);
    return j;
}

// Restores every effect parameter (including the Advanced/Debug tuning) to its
// default. App-level settings (Quantum, safety limiter switch and ceiling) and
// device routing are intentionally kept.
// The preset name/path are authoritative daemon state: set them as part of the
// load/save transaction so a follow-up get cannot report the previous file.
std::string preset_stem(const std::string &path) {
    const auto slash = path.find_last_of('/');
    const std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    const auto dot = name.find_last_of('.');
    return dot == std::string::npos || dot == 0 ? name : name.substr(0, dot);
}

void remember_preset_identity(Demo *d, const std::string &path) {
    if (path.empty()) return;
    d->preset_path = path;
    d->preset_label = preset_stem(path);
}

void reset_effects(Demo *d) {
    d->pre_gain = 1.0f;
    d->post_gain = 1.0f;
    d->pan = 0.0f;
    d->swap_channels = false;
    d->bypass = false;
    d->eq_enabled = false;
    for (auto &gain : d->eq_gain) gain = 1.0f;
    d->comp_enabled = false;
    d->anti_clip = true;  // deprecated field, kept for old files
    d->comp_threshold = -20.0f;
    d->comp_ratio = 4.0f;
    d->comp_attack = 10.0f;
    d->comp_release = 100.0f;
    d->comp_makeup = 0.0f;
    d->sv_enabled = false;
    d->sv_target = -18.0f;
    d->sv_max_gain = 4.0f;
    d->sv_strength = 0.5f;
    d->bass_enabled = false;
    d->bass_mode = 0;
    d->bass_spk = 60;
    d->bass_gain = 0.0f;
    d->clarity_enabled = false;
    d->clarity_mode = 0;
    d->clarity_gain = 0.0f;
    d->cure_enabled = false;
    d->cure_level = 0;
    d->tube_enabled = false;
    d->conv_enabled = false;
    d->conv_gain = 1.0f;
    d->convolver = nullptr;
    d->ir_path.clear();
    d->reverb_enabled = false;
    d->reverb_room = 0.5f;
    d->reverb_damp = 0.5f;
    d->reverb_wet = 0.3f;
    d->reverb_width = 0.7f;
    d->spatial_enabled = false;
    d->spatial_width = 1.0f;
    d->vhe_enabled = false;
    d->vhe_room = 0;
    d->preset_label.clear();
    d->preset_path.clear();
    for (const auto &spec : v4w::kDebugSpecs)
        d->debug_tuning.*(spec.member) = spec.def;
}

void apply_snapshot(Demo *d, const nlohmann::json &j) {
    if (j.contains("quantum") && !d->quantum_explicit)
        d->quantum = std::clamp(j["quantum"].get<int>(), 32, 2048);
    auto fv = [&](const char *k, std::atomic<float> &a) { if (j.contains(k)) a = j[k].get<float>(); };
    auto bv = [&](const char *k, std::atomic<bool> &a) { if (j.contains(k)) a = j[k].get<bool>(); };
    auto iv = [&](const char *k, std::atomic<int> &a) { if (j.contains(k)) a = j[k].get<int>(); };
    fv("pre", d->pre_gain); fv("post", d->post_gain); fv("pan", d->pan);
    bv("swap_channels", d->swap_channels); bv("bypass", d->bypass);
    bv("eq_enabled", d->eq_enabled);
    if (j.contains("eq_gains") && j["eq_gains"].is_array())
        for (int i = 0; i < 18 && i < (int)j["eq_gains"].size(); ++i)
            d->eq_gain[i] = j["eq_gains"][i].get<float>();
    bv("comp_enabled", d->comp_enabled);
    bv("anti_clip", d->anti_clip);
    fv("output_ceiling_db", d->limiter_ceiling_db);
    if (j.contains("preset_label") && j["preset_label"].is_string())
        d->preset_label = j["preset_label"].get<std::string>();
    if (j.contains("preset_path") && j["preset_path"].is_string())
        d->preset_path = j["preset_path"].get<std::string>();
    bv("output_safety_enabled", d->output_safety_enabled);
    fv("comp_threshold", d->comp_threshold); fv("comp_ratio", d->comp_ratio);
    fv("comp_attack", d->comp_attack); fv("comp_release", d->comp_release);
    fv("comp_makeup", d->comp_makeup);
    bv("sv_enabled", d->sv_enabled); fv("sv_target", d->sv_target);
    fv("sv_max_gain", d->sv_max_gain); fv("sv_strength", d->sv_strength);
    bv("bass_enabled", d->bass_enabled); iv("bass_mode", d->bass_mode);
    iv("bass_spk", d->bass_spk); fv("bass_gain", d->bass_gain);
    bv("clarity_enabled", d->clarity_enabled); iv("clarity_mode", d->clarity_mode);
    fv("clarity_gain", d->clarity_gain);
    bv("cure_enabled", d->cure_enabled); iv("cure_level", d->cure_level);
    bv("tube_enabled", d->tube_enabled);
    bv("reverb_enabled", d->reverb_enabled); fv("reverb_room", d->reverb_room);
    fv("reverb_damp", d->reverb_damp); fv("reverb_wet", d->reverb_wet);
    fv("reverb_width", d->reverb_width);
    bv("spatial_enabled", d->spatial_enabled); fv("spatial_width", d->spatial_width);
    bv("vhe_enabled", d->vhe_enabled); iv("vhe_room", d->vhe_room);
    bv("conv_enabled", d->conv_enabled); fv("conv_gain", d->conv_gain);
    if (j.contains("ir_path")) d->ir_path = j["ir_path"].get<std::string>();
    if (j.contains("sample_rate") && j["sample_rate"].is_number_integer()) {
        const int rate = j["sample_rate"].get<int>();
        if (supported_sample_rate(rate)) d->sample_rate = rate;
    }
    if (j.contains("output_format") && j["output_format"].is_string()) {
        d->output_format_mode = output_format_mode_from_name(j["output_format"].get<std::string>());
    }
    if (j.contains("debug") && j["debug"].is_object()) {
        for (const auto &spec : v4w::kDebugSpecs) {
            if (!j["debug"].contains(spec.key)) continue;
            const auto &value = j["debug"][spec.key];
            if (!value.is_number()) continue;
            d->debug_tuning.*(spec.member) = std::clamp(value.get<float>(), spec.min, spec.max);
        }
    }
}

// Same-directory temporary file + fsync + rename: a failed write never truncates
// the last good configuration. mkstemp supplies a private, unique 0600 file.
void atomic_write_json(const std::string &path, const nlohmann::json &j) {
    if (path.empty()) throw std::runtime_error("empty output path");
    std::string pattern = path + ".tmp.XXXXXX";
    std::vector<char> name(pattern.begin(), pattern.end()); name.push_back(0);
    int fd = mkstemp(name.data());
    if (fd < 0) throw std::runtime_error("cannot create temporary config");
    try {
        const std::string text = j.dump(2) + "\n";
        size_t off = 0;
        while (off < text.size()) {
            ssize_t n = write(fd, text.data() + off, text.size() - off);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) throw std::runtime_error("cannot write config");
            off += static_cast<size_t>(n);
        }
        if (fsync(fd) < 0) throw std::runtime_error("cannot flush config");
        close(fd); fd = -1;
        if (rename(name.data(), path.c_str()) < 0) throw std::runtime_error("cannot replace config");
        auto parent = std::filesystem::path(path).parent_path();
        if (parent.empty()) parent = ".";
        int dirfd = open(parent.c_str(), O_RDONLY | O_DIRECTORY);
        if (dirfd >= 0) { fsync(dirfd); close(dirfd); }
    } catch (...) {
        if (fd >= 0) close(fd);
        unlink(name.data()); // exact unique path returned by mkstemp above
        throw;
    }
}
bool save_state(Demo *d) {
    std::lock_guard lock(d->control_mutex);
    try {
        const std::string path = state_path();
        std::filesystem::create_directories(std::filesystem::path(path).parent_path());
        auto j = snapshot(d);
        j["format"] = "v4w4l-state";
        j["version"] = 2;
        atomic_write_json(path, j);
        return true;
    } catch (const std::exception &e) {
        std::fprintf(stderr, "[v4wd] state save failed: %s\n", e.what());
        return false;
    }
}

void restore_ir(Demo *d) {
    if (d->ir_path.empty()) {
        d->convolver = nullptr;
        d->conv_enabled = false;
        return;
    }
    auto conv = std::make_unique<v4w::StereoConvolver>();
    if (!conv->load_wav(d->ir_path, d->active_sample_rate, 1.0f))
        throw std::runtime_error("cannot load preset IR: " + d->ir_path);
    auto *ptr = conv.get();
    d->convolvers.push_back(std::move(conv));
    d->convolver = ptr;
}

bool send_all(int fd, const std::string &out) {
    size_t off = 0;
    while (off < out.size()) {
        ssize_t n = send(fd, out.data() + off, out.size() - off, MSG_NOSIGNAL);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        off += static_cast<size_t>(n);
    }
    return true;
}

void load_state(Demo *d) {
    const auto before = snapshot(d);
    auto *old_convolver = d->convolver.load();
    try {
        std::ifstream f(state_path());
        if (!f) return;
        auto j = nlohmann::json::parse(f);
        v4w::control::validate_document(j);
        apply_snapshot(d, j);
        // The engine runs at the configured rate from startup. A later set of
        // sample_rate only takes effect after a daemon restart.
        d->active_sample_rate = d->sample_rate;
        if (d->conv_enabled.load() && d->ir_path.empty())
            throw std::runtime_error("saved state enables convolution without an IR path");
        if (j.contains("ir_path")) {
            try {
                restore_ir(d);
            } catch (const std::exception &e) {
                d->convolver = nullptr;
                d->conv_enabled = false;
                std::fprintf(stderr, "[v4wd] saved IR unavailable: %s\n", e.what());
            }
        }
        if (d->conv_enabled.load() && !d->convolver.load())
            throw std::runtime_error("saved state enables convolution without a loaded IR");
        std::fprintf(stderr, "[v4wd] loaded saved state\n");
    } catch (const std::exception &e) {
        apply_snapshot(d, before);
        d->active_sample_rate = d->sample_rate;
        d->convolver = old_convolver;
        std::fprintf(stderr, "[v4wd] state load failed: %s\n", e.what());
    }
}

void handle_client(Demo *d, int c) {
    constexpr size_t max_frame = 64 * 1024;
    timeval timeout{2, 0};
    setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
    char buf[4096];
    std::string pending;
    v4w::MeterHistory::Cursor meter_cursor;
    while (!d->quit.load()) {
        ssize_t n = recv(c, buf, sizeof(buf), 0);
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) continue;
        if (n <= 0) break;
        pending.append(buf, static_cast<size_t>(n));
        if ((pending.find('\n') == std::string::npos && pending.size() > max_frame) ||
            (pending.find('\n') > max_frame && pending.find('\n') != std::string::npos)) {
            send_all(c, "{\"ok\":false,\"error\":\"frame too large\"}\n");
            break;
        }
        size_t nl;
        while ((nl = pending.find('\n')) != std::string::npos) {
            if (nl > max_frame) {
                send_all(c, "{\"ok\":false,\"error\":\"frame too large\"}\n");
                close(c);
                return;
            }
            std::string line = pending.substr(0, nl);
            pending.erase(0, nl + 1);
            nlohmann::json reply, j;
            try {
                j = nlohmann::json::parse(line);
                if (!j.is_object()) throw std::runtime_error("command must be an object");
                // High-frequency meters bypass parameter snapshots, persistence,
                // and control_mutex so a slow resource update cannot stall them.
                if (j.value("cmd", "") == "meters") {
                    const auto window = d->meter_history.read(meter_cursor);
                    reply = {{"ok", true}, {"input_peak", window.input_peak},
                             {"output_peak", window.output_peak},
                             {"input_peak_l", window.input_peak_l},
                             {"input_peak_r", window.input_peak_r},
                             {"output_peak_l", window.output_peak_l},
                             {"output_peak_r", window.output_peak_r},
                             {"meter_sequence", window.meter_sequence},
                             {"has_processed", window.has_processed}, {"sample_rate", d->active_sample_rate},
                             {"limiter_reduction_db", d->limiter_reduction_db.load()}};
                    if (window.meter_overrun) reply["meter_overrun"] = true;
                    if (j.contains("request_id")) reply["request_id"] = j["request_id"];
                    if (!send_all(c, reply.dump() + "\n")) { close(c); return; }
                    continue;
                }
            } catch (const std::exception &e) {
                reply = {{"ok", false}, {"error", e.what()}};
                if (j.is_object() && j.contains("request_id")) reply["request_id"] = j["request_id"];
                reply["control_revision"] = d->control_revision.load();
                reply["applied_revision"] = d->applied_revision.load();
                if (!send_all(c, reply.dump() + "\n")) { close(c); return; }
                continue;
            }
            std::lock_guard lock(d->control_mutex);
            const auto before = snapshot(d);
            auto *old_convolver = d->convolver.load();
            bool transaction = false;
            try {
                const std::string cmd = j.value("cmd", "");
                const bool mutation = cmd == "set" || cmd == "load_preset" || cmd == "load_json" || cmd == "load_ir" || cmd == "set_quantum" || cmd == "reset";
                if (mutation) { d->parameter_epoch.fetch_add(1); transaction = true; }
                if (cmd == "set") {
                    v4w::control::validate_patch(j);
                    if (j.contains("quantum") || j.contains("ir_path"))
                        throw std::runtime_error("use set_quantum or load_ir for resources");
                    if (j.value("conv_enabled", false) && !d->convolver.load())
                        throw std::runtime_error("no IR loaded");
                    apply_snapshot(d, j);
                    reply = {{"ok", true}};
                    if (j.contains("sample_rate") && d->sample_rate != d->active_sample_rate)
                        reply["restart_required"] = true;
                    if (j.contains("output_format") && d->loop && d->link_event)
                        pw_loop_signal_event(pw_main_loop_get_loop(d->loop), d->link_event);
                } else if (cmd == "output_formats") {
                    const auto info = query_output_formats(d);
                    nlohmann::json rates = nlohmann::json::array();
                    for (int rate : info.rates) rates.push_back(rate);
                    reply = {{"ok", true}, {"sink", info.sink},
                             {"current_format", info.current_format},
                             {"current_rate", info.current_rate},
                             {"formats", info.formats}, {"rates", rates}};
                } else if (cmd == "load_preset") {
                    v4w::VpfPreset preset;
                    const std::string path = j.value("path", "");
                    if (!path.empty() && v4w::load_vpf(path, preset)) {
                        d->pre_gain = preset.pre;
                        d->post_gain = preset.post;
                        d->eq_enabled = preset.eq_enabled;
                        for (int i = 0; i < 18; ++i) d->eq_gain[i] = preset.eq_gain[i];
                        d->comp_enabled = preset.comp_enabled;
                        auto c01 = [](float v) { return std::clamp(v, 0.0f, 1.0f); };
                        d->comp_threshold = -60.0f + 60.0f * c01(preset.comp_threshold_raw);
                        d->comp_ratio = 1.0f + 19.0f * c01(preset.comp_ratio_raw);
                        d->comp_attack = 1.0f + 199.0f * c01(preset.comp_attack_raw);
                        d->comp_release = 10.0f + 990.0f * c01(preset.comp_release_raw);
                        d->comp_makeup = 24.0f * c01(preset.comp_gain_raw);
                        d->bass_enabled = preset.bass_enabled;
                        d->bass_mode = preset.bass_mode;
                        d->bass_spk = preset.bass_spk;
                        d->bass_gain = preset.bass_gain;
                        d->clarity_enabled = preset.clarity_enabled;
                        d->clarity_mode = preset.clarity_mode;
                        d->clarity_gain = preset.clarity_gain;
                        d->sv_enabled = preset.sv_enabled;
                        d->sv_target = 20.0f * std::log10(std::clamp(preset.sv_volume, 0.05f, 1.0f));
                        d->sv_max_gain = std::clamp(preset.sv_max_gain, 1.0f, 10.0f);
                        d->sv_strength = std::clamp((preset.sv_ratio - 0.5f) / 4.5f, 0.0f, 1.0f);
                        d->cure_enabled = preset.cure_enabled;
                        d->cure_level = std::clamp(preset.cure_level, 0, 2);
                        d->tube_enabled = preset.tube_enabled;
                        d->reverb_enabled = preset.reverb_enabled;
                        d->reverb_room = preset.reverb_room;
                        d->reverb_damp = preset.reverb_damp;
                        d->reverb_wet = preset.reverb_wet;
                        d->reverb_width = preset.reverb_width;
                        d->spatial_enabled = preset.spatial_enabled;
                        d->spatial_width = std::clamp(preset.spatial_width, 1.0f, 3.0f);
                        d->vhe_enabled = preset.vhe_enabled;
                        d->vhe_room = preset.vhe_room;
                        d->conv_enabled = false;
                        d->convolver = nullptr;
                        d->ir_path.clear();
                        d->conv_gain = preset.conv_gain;
                        if (preset.conv_enabled && !preset.ir_path.empty()) {
                            std::string base = preset.ir_path;
                            const auto slash = base.find_last_of("\\/");
                            if (slash != std::string::npos) base = base.substr(slash + 1);
                            const char *home = std::getenv("HOME");
                            std::vector<std::string> candidates;
                            if (home) {
                                candidates.push_back(std::string(home) + "/.local/share/v4w/irs/" + base);
                                candidates.push_back(std::string(home) + "/.config/v4w/irs/" + base);
                            }
                            candidates.push_back(preset.ir_path);
                            candidates.push_back("/tmp/" + base);
                            for (const auto &cand : candidates) {
                                if (!std::filesystem::exists(cand)) continue;
                                auto conv = std::make_unique<v4w::StereoConvolver>();
                                if (conv->load_wav(cand, d->active_sample_rate, 1.0f)) {
                                    d->ir_path = cand;
                                    d->convolver = conv.get();
                                    d->convolvers.push_back(std::move(conv));
                                    d->conv_enabled = true;
                                    std::fprintf(stderr, "[v4wd] convolver loaded: %s\n", cand.c_str());
                                    break;
                                }
                            }
                        }
                        remember_preset_identity(d, j.value("path", ""));
                        reply = {{"ok", true}, {"mode", preset.mode}, {"eq", preset.eq_enabled},
                                 {"bass", preset.bass_enabled}, {"clarity", preset.clarity_enabled},
                                 {"comp", preset.comp_enabled}, {"sv", preset.sv_enabled},
                                 {"conv", d->conv_enabled.load()}, {"ir", preset.ir_path}};
                        if (preset.conv_enabled && !d->conv_enabled.load()) {
                            reply["warning"] = "preset IR unavailable; convolution disabled";
                            reply["warning_code"] = "ir_missing";
                            reply["warning_detail"] = preset.ir_path;
                        }
                    } else {
                        reply = {{"ok", false}, {"error", "cannot load preset"}};
                    }
                } else if (cmd == "set_quantum") {
                    v4w::control::validate_patch(nlohmann::json{{"quantum", j.at("quantum")}});
                    d->quantum = j.at("quantum").get<int>();
                    reply = {{"ok", true}, {"quantum", d->quantum}, {"restart_required", true}};
                } else if (cmd == "save_json") {
                    const std::string path = j.value("path", "");
                    try {
                        auto out = v4w::control::effects_document(snapshot(d));
                        atomic_write_json(path, out);
                        remember_preset_identity(d, path);
                        reply = {{"ok", true}, {"path", path}};
                    } catch (const std::exception &e) {
                        reply = {{"ok", false}, {"error", e.what()}};
                    }
                } else if (cmd == "load_json") {
                    const std::string path = j.value("path", "");
                    try {
                        std::ifstream f(path);
                        if (!f) throw std::runtime_error("cannot open json");
                        auto document = nlohmann::json::parse(f);
                        // Sample rate and output format are app-level: a
                        // preset must never change them. Debug tuning is part
                        // of the effects preset and is applied below.
                        document.erase("sample_rate");
                        document.erase("output_format");
                        if (document.value("format", "v4w4l-preset") != "v4w4l-preset")
                            throw std::runtime_error("load_json accepts effects presets only");
                        v4w::control::validate_document(document);
                        apply_snapshot(d, document);
                        if (d->conv_enabled.load() && d->ir_path.empty())
                            throw std::runtime_error("preset enables convolution without an IR path");
                        std::string ir_warning;
                        if (document.contains("ir_path")) {
                            try {
                                restore_ir(d);
                            } catch (const std::exception &e) {
                                // Keep the preset loadable: the IR may live on
                                // another machine. Effects load, convolution off.
                                d->convolver = nullptr;
                                d->conv_enabled = false;
                                ir_warning = e.what();
                            }
                        }
                        if (d->conv_enabled.load() && !d->convolver.load())
                            throw std::runtime_error("preset enables convolution without an IR");
                        remember_preset_identity(d, path);
                        reply = {{"ok", true}, {"path", path}};
                        if (!ir_warning.empty()) {
                            reply["warning"] = ir_warning + "; convolution disabled until the IR is available";
                            reply["warning_code"] = "ir_missing";
                            reply["warning_detail"] = ir_warning;
                        }
                    } catch (const std::exception &e) {
                        reply = {{"ok", false}, {"error", e.what()}};
                    }
                } else if (cmd == "save_preset") {
                    v4w::VpfPreset p;
                    p.pre = d->pre_gain.load();
                    p.post = d->post_gain.load();
                    p.eq_enabled = d->eq_enabled.load();
                    for (int i = 0; i < 18; ++i) p.eq_gain[i] = d->eq_gain[i].load();
                    p.comp_enabled = d->comp_enabled.load();
                    p.comp_threshold_raw = std::clamp((d->comp_threshold.load() + 60.0f) / 60.0f, 0.0f, 1.0f);
                    p.comp_ratio_raw = std::clamp((d->comp_ratio.load() - 1.0f) / 19.0f, 0.0f, 1.0f);
                    p.comp_attack_raw = std::clamp((d->comp_attack.load() - 1.0f) / 199.0f, 0.0f, 1.0f);
                    p.comp_release_raw = std::clamp((d->comp_release.load() - 10.0f) / 990.0f, 0.0f, 1.0f);
                    p.comp_gain_raw = std::clamp(d->comp_makeup.load() / 24.0f, 0.0f, 1.0f);
                    p.sv_enabled = d->sv_enabled.load();
                    p.sv_ratio = std::clamp(0.5f + 4.5f * d->sv_strength.load(), 0.5f, 5.0f);
                    p.sv_volume = std::clamp(std::pow(10.0f, d->sv_target.load() / 20.0f), 0.05f, 1.0f);
                    p.sv_max_gain = d->sv_max_gain.load();
                    p.bass_enabled = d->bass_enabled.load();
                    p.bass_mode = d->bass_mode.load();
                    p.bass_spk = d->bass_spk.load();
                    p.bass_gain = d->bass_gain.load();
                    p.clarity_enabled = d->clarity_enabled.load();
                    p.clarity_mode = d->clarity_mode.load();
                    p.clarity_gain = d->clarity_gain.load();
                    p.cure_enabled = d->cure_enabled.load();
                    p.cure_level = d->cure_level.load();
                    p.tube_enabled = d->tube_enabled.load();
                    p.reverb_enabled = d->reverb_enabled.load();
                    p.reverb_room = d->reverb_room.load();
                    p.reverb_damp = d->reverb_damp.load();
                    p.reverb_wet = d->reverb_wet.load();
                    p.reverb_width = d->reverb_width.load();
                    p.spatial_enabled = d->spatial_enabled.load();
                    p.spatial_width = d->spatial_width.load();
                    p.vhe_enabled = d->vhe_enabled.load();
                    p.vhe_room = d->vhe_room.load();
                    p.conv_enabled = d->conv_enabled.load();
                    p.conv_gain = d->conv_gain.load();
                    const std::string path = j.value("path", "");
                    if (!path.empty() && v4w::save_vpf_freestyle(path, p)) {
                        remember_preset_identity(d, path);
                        reply = {{"ok", true}, {"path", path}};
                    }
                    else
                        reply = {{"ok", false}, {"error", "cannot save preset"}};
                } else if (cmd == "load_ir") {
                    const std::string path = j.value("path", "");
                    auto conv = std::make_unique<v4w::StereoConvolver>();
                    const float gain = j.value("gain", 1.0f);
                    v4w::control::validate_patch(nlohmann::json{{"conv_gain", gain}});
                    if (!path.empty() && conv->load_wav(path, d->active_sample_rate, 1.0f)) {
                        d->ir_path = path;
                        d->conv_gain = gain;
                        d->convolver = conv.get();
                        d->convolvers.push_back(std::move(conv));
                        d->conv_enabled = true;
                        reply = {{"ok", true}, {"ir", path}};
                    } else {
                        reply = {{"ok", false}, {"error", "cannot load IR"}};
                    }
                } else if (cmd == "get") {
                    std::lock_guard route_lock(d->route_mutex);
                    reply = snapshot(d);
                    reply["ok"] = true;
                    reply["active_quantum"] = d->active_quantum;
                    reply["process_quantum"] = d->process_quantum.load();
                    reply["has_processed"] = d->process_quantum.load() > 0;
                    reply["sample_rate"] = d->active_sample_rate;
                    reply["configured_sample_rate"] = d->sample_rate;
                    reply["sample_rate_source"] = "daemon-setting";
                    reply["output_format"] = output_format_name(d->output_format_mode.load());
                    reply["output_protection"] = "true-peak-lookahead-always-on";
                    reply["output_ceiling_db"] = d->limiter_ceiling_db.load();
                    reply["output_safety_enabled"] = d->output_safety_enabled.load();
                    reply["output_ceiling_min_db"] = v4w::LookaheadLimiter::kMinCeilingDb;
                    reply["output_ceiling_max_db"] = v4w::LookaheadLimiter::kMaxCeilingDb;
                    reply["limiter_reduction_db"] = d->limiter_reduction_db.load();
                    reply["output_latency_frames"] = static_cast<int>(std::lround(
                        d->active_sample_rate * v4w::LookaheadLimiter::kLookaheadMs / 1000.0));
                    reply["output_latency_ms"] = v4w::LookaheadLimiter::kLookaheadMs;
                    reply["input_peak"] = d->input_peak.load();
                    reply["output_peak"] = d->output_peak.load();
                    reply["input_peak_l"] = d->input_peak_l.load();
                    reply["input_peak_r"] = d->input_peak_r.load();
                    reply["output_peak_l"] = d->output_peak_l.load();
                    reply["output_peak_r"] = d->output_peak_r.load();
                    reply["input_linked"] = d->input_linked.load();
                    reply["output_linked"] = d->output_linked.load();
                    reply["target"] = d->target_name;
                    reply["target_desc"] = d->target_description;
                    reply["sink"] = d->sink_name;
                    std::string other_dsp;
                    for (const auto &[id, n] : d->nodes) {
                        if (n.media_class == "Audio/Sink" &&
                            (n.name == "jamesdsp_sink" || n.name == "easyeffects_sink")) {
                            other_dsp = n.name;
                            break;
                        }
                    }
                    reply["other_dsp_active"] = !other_dsp.empty();
                    reply["other_dsp_sink"] = other_dsp;
                } else if (cmd == "reset") {
                    reset_effects(d);
                    reply = {{"ok", true}};
                } else if (cmd == "quit") {
                    reply = {{"ok", true}};
                    d->quit = true;
                    pw_main_loop_quit(d->loop);
                } else {
                    reply = {{"ok", false}, {"error", "unknown command"}};
                }
            } catch (const std::exception &e) {
                reply = {{"ok", false}, {"error", e.what()}};
            }
            if (transaction) {
                if (reply.value("ok", false)) {
                    try { v4w::control::validate_patch(snapshot(d), false); }
                    catch (const std::exception &e) { reply = {{"ok", false}, {"error", e.what()}}; }
                }
                if (reply.value("ok", false)) {
                    d->control_revision.fetch_add(1);
                    reply["accepted"] = true;
                } else {
                    apply_snapshot(d, before);
                    d->convolver = old_convolver;
                }
                d->parameter_epoch.fetch_add(1);
                if (reply.value("ok", false)) {
                    const bool persisted = save_state(d);
                    reply["persisted"] = persisted;
                    if (!persisted) {
                        const std::string warning = "parameters accepted but automatic state save failed";
                        reply["warning"] = reply.contains("warning")
                            ? reply["warning"].get<std::string>() + "; " + warning : warning;
                        reply["warning_code"] = "state_save_failed";
                    }
                }
            }
            if (j.is_object() && j.contains("request_id")) reply["request_id"] = j["request_id"];
            reply["control_revision"] = d->control_revision.load();
            reply["applied_revision"] = d->applied_revision.load();
            const std::string out = reply.dump() + "\n";
            if (!send_all(c, out)) break;
        }
    }
    close(c);
}

void control_loop(Demo *d) {
    while (!d->quit.load()) {
        int c = accept(d->control_fd, nullptr, nullptr);
        if (c < 0) {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
                continue;
            }
            if (!d->quit.load()) std::this_thread::sleep_for(std::chrono::milliseconds(50));
            continue;
        }
        // Track clients for orderly shutdown; no detached worker can outlive Demo.
        d->client_threads.emplace_back(handle_client, d, c);
    }
}

void start_control(Demo *d) {
    d->control_path = control_socket_path();
    unlink(d->control_path.c_str());
    d->control_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (d->control_fd < 0) return;
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", d->control_path.c_str());
    if (bind(d->control_fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) < 0 ||
        listen(d->control_fd, 4) < 0) {
        std::fprintf(stderr, "[v4wd] control socket failed: %s\n", std::strerror(errno));
        close(d->control_fd);
        d->control_fd = -1;
        return;
    }
    chmod(d->control_path.c_str(), 0600);
    const int flags = fcntl(d->control_fd, F_GETFL, 0);
    if (flags >= 0) fcntl(d->control_fd, F_SETFL, flags | O_NONBLOCK);
    std::fprintf(stderr, "[v4wd] control socket: %s\n", d->control_path.c_str());
    d->control_thread = std::thread(control_loop, d);
}

void ensure_sink_volume(Demo *d) {
    if (d->sink_volume_set || d->sink_node_id == SPA_ID_INVALID) return;
    const std::string id = std::to_string(d->sink_node_id);
    std::string cmd = "wpctl set-volume " + id + " 1.0 >/dev/null 2>&1; "
                      "wpctl set-mute " + id + " 0 >/dev/null 2>&1";
    std::system(cmd.c_str());
    d->sink_volume_set = true;
}


void on_signal(void *data, int) {
    auto *d = static_cast<Demo *>(data);
    save_state(d);
    restore_default(d);
    pw_main_loop_quit(d->loop);
}

float *buf(void *port, uint32_t n) {
    return static_cast<float *>(pw_filter_get_dsp_buffer(port, n));
}

// We need the port userdata pointers; keep them in Demo.
struct FilterPorts {
    void *in_l = nullptr;
    void *in_r = nullptr;
    void *out_l = nullptr;
    void *out_r = nullptr;
};
FilterPorts g_ports;

// One bounded attempt, using atomic fields exclusively. Writers serialize and
// bracket every mutation (including rollback) with an odd epoch. If a writer
// overlaps this read, RT keeps its last complete snapshot and never spins.
bool capture_params(Demo *d, v4w::Params &out, uint64_t &revision_out) {
    const auto epoch = d->parameter_epoch.load();
    if (!(epoch & 1)) {
        v4w::Params p;
        p.conv_enabled = d->conv_enabled.load();
        p.convolver = d->convolver.load();
        p.conv_gain = d->conv_gain.load();
        p.pre = d->pre_gain.load();
        p.post = d->post_gain.load();
        p.pan = d->pan.load();
        p.swap_channels = d->swap_channels.load();
        p.bypass = d->bypass.load();
        p.eq_enabled = d->eq_enabled.load();
        for (int i = 0; i < 18; ++i)
            p.eq_gain[i] = d->eq_gain[i].load();
        p.comp_enabled = d->comp_enabled.load();
        p.anti_clip = d->anti_clip.load();
        p.limiter_ceiling_db = d->limiter_ceiling_db.load();
        p.output_safety = d->output_safety_enabled.load();
        p.comp_threshold = d->comp_threshold.load();
        p.comp_ratio = d->comp_ratio.load();
        p.comp_attack = d->comp_attack.load();
        p.comp_release = d->comp_release.load();
        p.comp_makeup = d->comp_makeup.load();
        p.sv_enabled = d->sv_enabled.load();
        p.sv_target = d->sv_target.load();
        p.sv_max_gain = d->sv_max_gain.load();
        p.sv_strength = d->sv_strength.load();
        p.bass_enabled = d->bass_enabled.load();
        p.bass_mode = d->bass_mode.load();
        p.bass_spk = d->bass_spk.load();
        p.bass_gain = d->bass_gain.load();
        p.clarity_enabled = d->clarity_enabled.load();
        p.clarity_mode = d->clarity_mode.load();
        p.clarity_gain = d->clarity_gain.load();
        p.cure_enabled = d->cure_enabled.load();
        p.cure_level = d->cure_level.load();
        p.tube_enabled = d->tube_enabled.load();
        p.reverb_enabled = d->reverb_enabled.load();
        p.reverb_room = d->reverb_room.load();
        p.reverb_damp = d->reverb_damp.load();
        p.reverb_wet = d->reverb_wet.load();
        p.reverb_width = d->reverb_width.load();
        p.spatial_enabled = d->spatial_enabled.load();
        p.spatial_width = d->spatial_width.load();
        p.vhe_enabled = d->vhe_enabled.load();
        p.vhe_room = d->vhe_room.load();
        p.debug = d->debug_tuning;

        const auto revision = d->control_revision.load();
        if (epoch == d->parameter_epoch.load()) {
            out = p;
            revision_out = revision;
            return true;
        }
    }
    return false;
}

void process(void *userdata, spa_io_position *position) {
    auto *d = static_cast<Demo *>(userdata);
    const uint32_t n = position->clock.duration;
    float *il = buf(g_ports.in_l, n);
    float *ir = buf(g_ports.in_r, n);
    float *ol = buf(g_ports.out_l, n);
    float *or_ = buf(g_ports.out_r, n);
    if (!il || !ir || !ol || !or_) return;

    std::memcpy(ol, il, sizeof(float) * n);
    std::memcpy(or_, ir, sizeof(float) * n);

    float in_peak_l = 0, in_peak_r = 0;
    for (uint32_t i = 0; i < n; ++i) {
        in_peak_l = std::max(in_peak_l, std::abs(il[i]));
        in_peak_r = std::max(in_peak_r, std::abs(ir[i]));
    }
    d->input_peak_l.store(in_peak_l, std::memory_order_relaxed);
    d->input_peak_r.store(in_peak_r, std::memory_order_relaxed);
    d->input_peak.store(std::max(in_peak_l, in_peak_r), std::memory_order_relaxed);
    d->process_quantum.store(n, std::memory_order_relaxed);
    capture_params(d, d->rt_params, d->rt_revision);
    d->chain.process(d->rt_params, ol, or_, n);
    d->applied_revision.store(d->rt_revision);
    d->limiter_reduction_db.store(d->output_safety_enabled.load()
                                      ? static_cast<float>(d->chain.limiter_reduction_db())
                                      : 0.0f,
                                  std::memory_order_relaxed);
    float out_peak_l = 0, out_peak_r = 0;
    for (uint32_t i = 0; i < n; ++i) {
        out_peak_l = std::max(out_peak_l, std::abs(ol[i]));
        out_peak_r = std::max(out_peak_r, std::abs(or_[i]));
    }
    d->output_peak_l.store(out_peak_l, std::memory_order_relaxed);
    d->output_peak_r.store(out_peak_r, std::memory_order_relaxed);
    d->output_peak.store(std::max(out_peak_l, out_peak_r), std::memory_order_relaxed);
    d->meter_history.publish(in_peak_l, in_peak_r, out_peak_l, out_peak_r);

}

void on_filter_state(void *userdata, pw_filter_state old, pw_filter_state state, const char *error) {
    (void)old;
    auto *d = static_cast<Demo *>(userdata);
    std::fprintf(stderr, "[v4wd] filter state: %s%s%s\n", pw_filter_state_as_string(state),
                 error ? " error=" : "", error ? error : "");
    if (state == PW_FILTER_STATE_ERROR) {
        // keep running so the user can see the log
    }
    d->filter_node_id = pw_filter_get_node_id(d->filter);
}

const pw_filter_events kFilterEvents = {
    .version = PW_VERSION_FILTER_EVENTS,
    .destroy = nullptr,
    .state_changed = on_filter_state,
    .io_changed = nullptr,
    .param_changed = nullptr,
    .add_buffer = nullptr,
    .remove_buffer = nullptr,
    .process = process,
    .drained = nullptr,
    .command = nullptr,
};

pw_properties *port_props(const char *name, const char *channel) {
    pw_properties *p = pw_properties_new(nullptr, nullptr);
    pw_properties_set(p, PW_KEY_FORMAT_DSP, "32 bit float mono audio");
    pw_properties_set(p, PW_KEY_PORT_NAME, name);
    pw_properties_set(p, PW_KEY_AUDIO_CHANNEL, channel);
    return p;
}

// --- metadata -------------------------------------------------------------

void destroy_output_links(Demo *d) {
    for (auto *l : d->out_links) pw_proxy_destroy(l);
    d->out_links.clear();
    if (!d->target_name.empty()) {
        const std::string cmd =
            "pw-link -d v4w_filter:output_FL \"" + d->target_name + ":playback_FL\" >/dev/null 2>&1; "
            "pw-link -d v4w_filter:output_FR \"" + d->target_name + ":playback_FR\" >/dev/null 2>&1";
        std::system(cmd.c_str());
    }
    d->output_linked = false;
}

void destroy_links(Demo *d) {
    destroy_output_links(d);
    for (auto *l : d->links) pw_proxy_destroy(l);
    d->links.clear();
    d->input_linked = false;
}

void move_streams_async(const std::string &sink_name) {
    std::thread([sink_name] {
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
        const std::string cmd =
            "for id in $(pactl list short sink-inputs 2>/dev/null | cut -f1); do "
            "pactl move-sink-input \"$id\" \"" + sink_name + "\" >/dev/null 2>&1; done";
        std::system(cmd.c_str());
    }).detach();
}

bool is_other_dsp_sink(const std::string &name) {
    return name == "jamesdsp_sink" || name == "easyeffects_sink";
}

bool sink_available(Demo *d, const std::string &name) {
    if (name.empty() || name == d->sink_name || is_other_dsp_sink(name)) return false;
    for (const auto &[id, n] : d->nodes)
        if (n.name == name && n.media_class == "Audio/Sink") return true;
    return false;
}

// Stale metadata can name a device that is no longer plugged in. Prefer the
// configured/default hardware sink when present, otherwise any present sink.
std::string fallback_sink(Demo *d) {
    if (sink_available(d, d->original_configured)) return d->original_configured;
    if (sink_available(d, d->original_default)) return d->original_default;
    for (const auto &[id, n] : d->nodes)
        if (n.media_class == "Audio/Sink" && n.name != d->sink_name && !is_other_dsp_sink(n.name))
            return n.name;
    return {};
}

void retarget(Demo *d, const std::string &name) {
    std::lock_guard route_lock(d->route_mutex);
    if ((!d->takeover && !d->stream_route) || name.empty() || name == d->sink_name ||
        is_other_dsp_sink(name))
        return;
    if (name == d->target_name) {
        if (d->takeover) {
            const std::string json = "{\"name\":\"" + d->sink_name + "\"}";
            set_metadata(d, "default.audio.sink", json);
            set_metadata(d, "default.configured.audio.sink", json);
        }
        return;
    }
    if (!sink_available(d, name)) {
        // Never link to a vanished device: keep the request and drop the old
        // target so the GUI reports an honest unlinked state.
        if (d->desired_target != name)
            std::fprintf(stderr, "[v4wd] waiting for output device %s\n", name.c_str());
        d->desired_target = name;
        if (!d->target_name.empty()) {
            destroy_output_links(d);
            d->target_name.clear();
            d->target_node_id = SPA_ID_INVALID;
            d->target_description.clear();
        }
        d->output_linked = false;
        return;
    }
    d->desired_target.clear();
    std::fprintf(stderr, "[v4wd] output device changed -> %s\n", name.c_str());
    destroy_output_links(d);
    d->target_name = name;
    d->target_node_id = SPA_ID_INVALID;
    d->target_description.clear();
    for (auto &[id, n] : d->nodes) {
        if (n.name == name) {
            d->target_node_id = id;
            d->target_description = n.description;
            break;
        }
    }
    if (d->takeover) {
        const std::string json = "{\"name\":\"" + d->sink_name + "\"}";
        set_metadata(d, "default.audio.sink", json);
        set_metadata(d, "default.configured.audio.sink", json);
        move_streams_async(d->sink_name);
    } else {
        route_all_streams(d);
    }
    std::fprintf(stderr, "[v4wd] retarget target_id=%u\n", d->target_node_id);
    try_link(d);
    apply_output_format(d);
    // The periodic main-loop recovery retries the current target; do not retain
    // a detached one-shot retry for an obsolete device selected 450 ms ago.
}

void maybe_takeover(Demo *d) {
    std::lock_guard route_lock(d->route_mutex);
    if ((!d->takeover && !d->stream_route) || d->default_set || !d->metadata) return;
    if (d->sink_node_id == SPA_ID_INVALID) return;
    if (d->target_name.empty() && d->desired_target.empty()) {
        // Prefer a sink that actually exists; metadata may still name a device
        // that was unplugged while the service was not running.
        const std::string next = fallback_sink(d);
        if (next.empty()) {
            if (d->have_default && !d->original_default.empty() &&
                d->original_default != d->sink_name) {
                std::fprintf(stderr, "[v4wd] waiting for output device %s\n",
                             d->original_default.c_str());
                d->desired_target = d->original_default;
            }
            return;
        }
        std::fprintf(stderr, "[v4wd] target from present sink: %s\n", next.c_str());
        retarget(d, next);
        return;
    }
    if (d->target_name.empty()) return;
    if (d->target_name == d->sink_name) {
        std::fprintf(stderr, "[v4wd] refusing to target our own sink\n");
        return;
    }
    if (d->takeover && d->jdsp_present && !d->allow_jdsp) {
        std::fprintf(stderr,
                     "[v4wd] JamesDSP sink detected; refusing default takeover.\n"
                     "[v4wd] stop JamesDSP first, or pass --allow-jdsp to override.\n");
        d->quit = true;
        pw_main_loop_quit(d->loop);
        return;
    }
    for (auto &[id, n] : d->nodes) {
        if (n.name == d->target_name) {
            d->target_node_id = id;
            d->target_description = n.description;
            break;
        }
    }
    if (d->stream_route) {
        // Keep the hardware sink as the default (KDE wheel controls it).
        // Applications are moved to v4w_sink with per-stream metadata.
        route_all_streams(d);
        std::fprintf(stderr, "[v4wd] stream-route target: %s\n", d->target_name.c_str());
        return;
    }
    const std::string json = "{\"name\":\"" + d->sink_name + "\"}";
    set_metadata(d, "default.audio.sink", json);
    set_metadata(d, "default.configured.audio.sink", json);
    d->default_set = true;
    std::fprintf(stderr, "[v4wd] took over default sink -> %s\n", d->sink_name.c_str());
}

int on_metadata_property(void *data, uint32_t subject, const char *key, const char *type,
                         const char *value) {
    (void)type;
    auto *d = static_cast<Demo *>(data);
    if (subject != 0 || !key || !value) return 0;
    std::string name;
    std::string v(value);
    auto pos = v.find("\"name\"");
    if (pos != std::string::npos) {
        auto q1 = v.find('"', pos + 6);
        auto q2 = q1 == std::string::npos ? q1 : v.find('"', q1 + 1);
        if (q1 != std::string::npos && q2 != std::string::npos) name = v.substr(q1 + 1, q2 - q1 - 1);
    }
    const bool is_default = std::strcmp(key, "default.audio.sink") == 0;
    const bool is_configured = std::strcmp(key, "default.configured.audio.sink") == 0;
    if (!is_default && !is_configured) return 0;

    if (d->stream_route) {
        if (is_default) {
            if (name == d->sink_name || is_other_dsp_sink(name)) {
                // Old takeover left our sink as default, or another DSP took
                // default. Follow a real hardware sink instead of chaining DSPs.
                const std::string next = fallback_sink(d);
                if (!next.empty() && next != d->target_name) retarget(d, next);
                return 0;
            }
            if (!name.empty() && (d->target_name.empty() || name != d->target_name))
                retarget(d, name);
        } else {
            if (!is_other_dsp_sink(name) && name != d->sink_name) {
                d->original_configured = name;
                d->have_configured = true;
            }
        }
        maybe_takeover(d);
        return 0;
    }

    if (!d->default_set) {
        if (is_default) {
            d->original_default = name;
            d->have_default = true;
            if (name.find("jamesdsp") != std::string::npos)
                std::fprintf(stderr, "[v4wd] warning: default sink is JamesDSP (%s)\n", name.c_str());
        } else {
            d->original_configured = name;
            d->have_configured = true;
        }
        maybe_takeover(d);
        return 0;
    }

    // While we own the default, a user selecting another device appears as a
    // metadata change. Follow it, then re-assert our virtual sink.
    if (name != d->sink_name && !name.empty()) retarget(d, name);
    return 0;
}

const pw_metadata_events kMetadataEvents = {
    .version = PW_VERSION_METADATA_EVENTS,
    .property = on_metadata_property,
};

// --- registry -------------------------------------------------------------

void try_link(Demo *d);

void set_metadata_prop(Demo *d, uint32_t subject, const char *key, const char *type,
                       const char *value) {
    if (d->metadata) pw_metadata_set_property(d->metadata, subject, key, type, value);
}

void route_stream(Demo *d, uint32_t stream_id) {
    if (!d->stream_route || d->sink_node_id == SPA_ID_INVALID || d->sink_serial == 0) return;
    const std::string id = std::to_string(d->sink_node_id);
    const std::string serial = std::to_string(d->sink_serial);
    set_metadata_prop(d, stream_id, "target.node", "Spa:Id", id.c_str());
    set_metadata_prop(d, stream_id, "target.object", "Spa:Id", serial.c_str());
    std::fprintf(stderr, "[v4wd] routed stream %u -> %s\n", stream_id, d->sink_name.c_str());
}

void route_all_streams(Demo *d) {
    for (auto &[id, serial] : d->output_streams) route_stream(d, id);
}

void on_node_info(void *data, const pw_node_info *info) {
    auto *d = static_cast<Demo *>(data);
    std::lock_guard route_lock(d->route_mutex);
    // PipeWire info events are incremental: a state-only event has no props.
    // Keep the previous identity rather than replacing it with empty strings.
    const NodeRef previous = d->nodes.contains(info->id) ? d->nodes.at(info->id) : NodeRef{};
    NodeRef n = previous;
    n.id = info->id;
    if (info->props) {
        const char *name = spa_dict_lookup(info->props, PW_KEY_NODE_NAME);
        const char *desc = spa_dict_lookup(info->props, PW_KEY_NODE_DESCRIPTION);
        const char *mc = spa_dict_lookup(info->props, PW_KEY_MEDIA_CLASS);
        const char *serial = spa_dict_lookup(info->props, PW_KEY_OBJECT_SERIAL);
        if (name) n.name = name;
        if (desc) n.description = desc;
        if (mc) n.media_class = mc;
        if (serial) n.serial = std::strtoull(serial, nullptr, 10);
    }
    d->nodes[info->id] = n;
    const bool identity_changed = n.name != previous.name || n.serial != previous.serial ||
                                  n.media_class != previous.media_class;
    if (is_other_dsp_sink(n.name)) {
        if (n.name == "jamesdsp_sink") d->jdsp_present = true;
        if (d->other_dsp_logged != n.name) {
            d->other_dsp_logged = n.name;
            std::fprintf(stderr, "[v4wd] warning: another DSP sink detected (%s)\n",
                         n.name.c_str());
        }
        if (d->default_set && d->takeover && !d->allow_jdsp && n.name == "jamesdsp_sink") {
            std::fprintf(stderr,
                         "[v4wd] JamesDSP appeared after takeover; restoring default and stopping.\n");
            restore_default(d);
            d->quit = true;
            pw_main_loop_quit(d->loop);
        }
    }
    if (n.name == d->sink_name) {
        const bool sink_changed = d->sink_node_id != n.id || d->sink_serial != n.serial;
        d->sink_node_id = n.id;
        d->sink_serial = n.serial;
        if (identity_changed || sink_changed) {
            maybe_takeover(d);
            ensure_sink_volume(d);
            route_all_streams(d);
        }
    }
    if (d->stream_route && n.media_class == "Stream/Output/Audio") {
        d->output_streams[n.id] = n.serial;
        if (identity_changed) route_stream(d, n.id);
    }
    if (!d->target_name.empty() && n.name == d->target_name &&
        n.name != d->sink_name && n.id != d->filter_node_id) {
        d->target_node_id = n.id;
        if (!n.description.empty()) d->target_description = n.description;
    }
    if (!d->desired_target.empty() && n.media_class == "Audio/Sink" &&
        n.name == d->desired_target && n.name != d->sink_name) {
        const std::string wanted = d->desired_target;
        d->desired_target.clear();
        std::fprintf(stderr, "[v4wd] desired output device appeared -> %s\n", wanted.c_str());
        retarget(d, wanted);
    }
    std::fprintf(stderr, "[v4wd] node %u %s (%s)\n", n.id, n.name.c_str(), n.media_class.c_str());
    try_link(d);
    apply_output_format(d);
}

void on_port_info(void *data, const pw_port_info *info) {
    auto *d = static_cast<Demo *>(data);
    std::lock_guard route_lock(d->route_mutex);
    PortRef p = d->ports.contains(info->id) ? d->ports.at(info->id) : PortRef{};
    p.id = info->id;
    p.direction = info->direction;
    if (info->props) {
        const char *node = spa_dict_lookup(info->props, PW_KEY_NODE_ID);
        const char *ch = spa_dict_lookup(info->props, PW_KEY_AUDIO_CHANNEL);
        const char *name = spa_dict_lookup(info->props, PW_KEY_PORT_NAME);
        if (node) p.node_id = static_cast<uint32_t>(std::strtoul(node, nullptr, 10));
        if (ch) p.channel = ch;
        if (name) p.name = name;
    }
    d->ports[info->id] = p;
    try_link(d);
}

const pw_node_events kNodeEvents = {
    .version = PW_VERSION_NODE_EVENTS,
    .info = on_node_info,
    .param = nullptr,
};
const pw_port_events kPortEvents = {
    .version = PW_VERSION_PORT_EVENTS,
    .info = on_port_info,
    .param = nullptr,
};

void on_global(void *data, uint32_t id, uint32_t, const char *type, uint32_t version,
               const spa_dict *props) {
    (void)props;
    auto *d = static_cast<Demo *>(data);
    if (std::strcmp(type, PW_TYPE_INTERFACE_Node) == 0) {
        auto *proxy = static_cast<pw_proxy *>(
            pw_registry_bind(d->registry, id, type, std::min<uint32_t>(version, PW_VERSION_NODE), 0));
        if (!proxy) return;
        auto binding = std::make_unique<Demo::Binding>();
        binding->proxy = proxy;
        d->bindings.push_back(std::move(binding));
        d->node_proxies[id] = reinterpret_cast<pw_node *>(proxy);
        pw_node_add_listener(reinterpret_cast<pw_node *>(proxy), &d->bindings.back()->hook,
                             &kNodeEvents, d);
    } else if (std::strcmp(type, PW_TYPE_INTERFACE_Metadata) == 0) {
        const char *mname = props ? spa_dict_lookup(props, PW_KEY_METADATA_NAME) : nullptr;
        if (mname && std::strcmp(mname, "default") == 0) {
            auto *proxy = static_cast<pw_proxy *>(pw_registry_bind(
                d->registry, id, type, std::min<uint32_t>(version, PW_VERSION_METADATA), 0));
            if (proxy) {
                auto binding = std::make_unique<Demo::Binding>();
                binding->proxy = proxy;
                d->bindings.push_back(std::move(binding));
                d->metadata = reinterpret_cast<pw_metadata *>(proxy);
                pw_metadata_add_listener(d->metadata, &d->metadata_listener, &kMetadataEvents, d);
                maybe_takeover(d);
            }
        }
    } else if (std::strcmp(type, PW_TYPE_INTERFACE_Port) == 0) {
        auto *proxy = static_cast<pw_proxy *>(
            pw_registry_bind(d->registry, id, type, std::min<uint32_t>(version, PW_VERSION_PORT), 0));
        if (!proxy) return;
        auto binding = std::make_unique<Demo::Binding>();
        binding->proxy = proxy;
        d->bindings.push_back(std::move(binding));
        pw_port_add_listener(reinterpret_cast<pw_port *>(proxy), &d->bindings.back()->hook,
                             &kPortEvents, d);
    }
}

void on_global_remove(void *data, uint32_t id) {
    auto *d = static_cast<Demo *>(data);
    std::lock_guard route_lock(d->route_mutex);
    std::string removed_name;
    if (const auto it = d->nodes.find(id); it != d->nodes.end()) removed_name = it->second.name;
    d->nodes.erase(id);
    d->ports.erase(id);
    d->output_streams.erase(id);
    d->node_proxies.erase(id);
    if (d->format_applied_node == id) {
        d->format_applied_node = SPA_ID_INVALID;
        d->format_applied_mode = -1;
        d->format_applied_value.clear();
    }
    bool node_removed = false;
    if (id == d->sink_node_id) {
        d->sink_node_id = SPA_ID_INVALID;
        node_removed = true;
    }
    if (id == d->target_node_id) {
        d->target_node_id = SPA_ID_INVALID;
        node_removed = true;
    }
    if (id == d->filter_node_id) {
        d->filter_node_id = SPA_ID_INVALID;
        node_removed = true;
    }
    // Link removals also arrive here; only node removals invalidate link state.
    if (node_removed) {
        d->input_linked = false;
        d->output_linked = false;
    }
    if (!removed_name.empty() && removed_name == d->target_name) {
        std::fprintf(stderr, "[v4wd] output device removed -> %s\n", removed_name.c_str());
        d->target_name.clear();
        d->target_description.clear();
        d->target_node_id = SPA_ID_INVALID;
        d->desired_target.clear();
        d->output_linked = false;
        const std::string next = fallback_sink(d);
        if (!next.empty()) {
            std::fprintf(stderr, "[v4wd] falling back to present sink %s\n", next.c_str());
            retarget(d, next);
        }
    }
}

const pw_registry_events kRegistryEvents = {
    .version = PW_VERSION_REGISTRY_EVENTS,
    .global = on_global,
    .global_remove = on_global_remove,
};

// --- linking --------------------------------------------------------------

pw_proxy *make_link(Demo *d, uint32_t out_node, uint32_t out_port, uint32_t in_node,
                    uint32_t in_port) {
    pw_properties *p = pw_properties_new(
        PW_KEY_LINK_OUTPUT_NODE, std::to_string(out_node).c_str(),
        PW_KEY_LINK_OUTPUT_PORT, std::to_string(out_port).c_str(),
        PW_KEY_LINK_INPUT_NODE, std::to_string(in_node).c_str(),
        PW_KEY_LINK_INPUT_PORT, std::to_string(in_port).c_str(),
        PW_KEY_LINK_PASSIVE, "false",
        PW_KEY_OBJECT_LINGER, "false",
        nullptr);
    auto *proxy = static_cast<pw_proxy *>(pw_core_create_object(
        d->core, "link-factory", PW_TYPE_INTERFACE_Link, PW_VERSION_LINK, &p->dict, 0));
    pw_properties_free(p);
    return proxy;
}

bool find_port(Demo *d, uint32_t node, pw_direction dir, const char *ch, PortRef *out,
               const char *name_contains = nullptr) {
    for (auto &[id, p] : d->ports) {
        if (p.node_id != node || p.direction != dir || p.channel != ch) continue;
        if (name_contains && p.name.find(name_contains) == std::string::npos) continue;
        *out = p;
        return true;
    }
    return false;
}

void try_link(Demo *d) {
    std::lock_guard route_lock(d->route_mutex);
    if (d->filter_node_id == SPA_ID_INVALID || d->sink_node_id == SPA_ID_INVALID) return;

    if (!d->input_linked) {
        PortRef sink_fl, sink_fr, fin_l, fin_r;
        if (!find_port(d, d->sink_node_id, PW_DIRECTION_OUTPUT, "FL", &sink_fl, "monitor")) return;
        if (!find_port(d, d->sink_node_id, PW_DIRECTION_OUTPUT, "FR", &sink_fr, "monitor")) return;
        if (!find_port(d, d->filter_node_id, PW_DIRECTION_INPUT, "FL", &fin_l)) return;
        if (!find_port(d, d->filter_node_id, PW_DIRECTION_INPUT, "FR", &fin_r)) return;
        d->links.push_back(make_link(d, sink_fl.node_id, sink_fl.id, d->filter_node_id, fin_l.id));
        d->links.push_back(make_link(d, sink_fr.node_id, sink_fr.id, d->filter_node_id, fin_r.id));
        d->input_linked = true;
        std::fprintf(stderr, "[v4wd] input linked sink=%u filter=%u\n", d->sink_node_id,
                     d->filter_node_id);
    }

    if (!d->output_linked && !d->target_name.empty() &&
        d->target_name != d->sink_name && d->target_node_id != SPA_ID_INVALID &&
        d->target_node_id != d->sink_node_id && d->target_node_id != d->filter_node_id) {
        PortRef fout_l, fout_r, tin_l, tin_r;
        if (!find_port(d, d->filter_node_id, PW_DIRECTION_OUTPUT, "FL", &fout_l)) return;
        if (!find_port(d, d->filter_node_id, PW_DIRECTION_OUTPUT, "FR", &fout_r)) return;
        if (!find_port(d, d->target_node_id, PW_DIRECTION_INPUT, "FL", &tin_l) ||
            !find_port(d, d->target_node_id, PW_DIRECTION_INPUT, "FR", &tin_r)) {
            // Device/port enumeration may still be in progress. The periodic
            // recovery retries exact endpoint names and verifies BOTH channels;
            // do not launch a subprocess for every incremental info callback.
            return;
        }
        d->out_links.push_back(make_link(d, d->filter_node_id, fout_l.id, tin_l.node_id, tin_l.id));
        d->out_links.push_back(make_link(d, d->filter_node_id, fout_r.id, tin_r.node_id, tin_r.id));
        d->output_linked = true;
        std::fprintf(stderr, "[v4wd] output linked filter=%u target=%u\n", d->filter_node_id,
                     d->target_node_id);
    }
}

}  // namespace

int main(int argc, char **argv) {
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--target") == 0 && i + 1 < argc) g.target_name = argv[++i];
        else if (std::strcmp(argv[i], "--sink-name") == 0 && i + 1 < argc) g.sink_name = argv[++i];
        else if (std::strcmp(argv[i], "--takeover") == 0) {
            g.takeover = true;
            g.stream_route = false;
        } else if (std::strcmp(argv[i], "--no-takeover") == 0) {
            g.takeover = false;
            g.stream_route = true;
        } else if (std::strcmp(argv[i], "--stream-route") == 0) {
            g.stream_route = true;
            g.takeover = false;
        }
        else if (std::strcmp(argv[i], "--allow-jdsp") == 0) g.allow_jdsp = true;
        else if (std::strcmp(argv[i], "--quantum") == 0 && i + 1 < argc) {
            g.quantum = std::clamp(std::atoi(argv[++i]), 32, 2048);
            g.quantum_explicit = true;
        }
    }
    if (g.target_name.empty() && !g.takeover && !g.stream_route) {
        std::fprintf(stderr,
                     "usage: %s [--stream-route | --takeover] [--target <sink-node-name>]\n",
                     argv[0]);
        return 2;
    }

    for (auto &g : g.eq_gain) g = 1.0f;

    // Single instance: two daemons would fight over the same sink and leave
    // the GUI talking to a different state than the one producing audio.
    const std::string lock_path = control_socket_path() + ".lock";
    g.lock_fd = open(lock_path.c_str(), O_CREAT | O_RDWR, 0600);
    if (g.lock_fd < 0 || flock(g.lock_fd, LOCK_EX | LOCK_NB) != 0) {
        std::fprintf(stderr, "[v4wd] another v4wd instance is already running\n");
        return 4;
    }

    if (g.takeover && !g.allow_jdsp) {
        const int jdsp = std::system("pactl list short sinks 2>/dev/null | grep -q jamesdsp_sink");
        if (jdsp == 0) {
            std::fprintf(stderr,
                         "[v4wd] JamesDSP sink is present; refusing takeover.\n"
                         "[v4wd] stop JamesDSP or pass --allow-jdsp.\n");
            return 3;
        }
    }

    load_state(&g);
    g.active_quantum = g.quantum;
    g.active_sample_rate = g.sample_rate;
    g.chain.set_sample_rate(g.active_sample_rate);
    apply_graph_rate_settings(g.active_sample_rate);
    const int graph_quantum = effective_quantum(g.quantum, g.active_sample_rate);

    pw_init(&argc, &argv);
    g.loop = pw_main_loop_new(nullptr);
    pw_loop_add_signal(pw_main_loop_get_loop(g.loop), SIGINT, on_signal, &g);
    pw_loop_add_signal(pw_main_loop_get_loop(g.loop), SIGTERM, on_signal, &g);
    g.context = pw_context_new(pw_main_loop_get_loop(g.loop), nullptr, 0);
    g.core = pw_context_connect(g.context, nullptr, 0);
    if (!g.core) {
        std::fprintf(stderr, "cannot connect to PipeWire\n");
        return 1;
    }

    g.registry = pw_core_get_registry(g.core, PW_VERSION_REGISTRY, 0);
    pw_registry_add_listener(g.registry, &g.registry_listener, &kRegistryEvents, &g);
    g.link_event = pw_loop_add_event(pw_main_loop_get_loop(g.loop), on_link_event, &g);

    // Create the virtual sink.
    const std::string latency = std::to_string(graph_quantum) + "/" + std::to_string(g.active_sample_rate);
    const std::string quantum = std::to_string(graph_quantum);
    pw_properties *sp = pw_properties_new(
        PW_KEY_NODE_NAME, g.sink_name.c_str(),
        PW_KEY_NODE_DESCRIPTION, "V4W4L Sink",
        PW_KEY_NODE_VIRTUAL, "true",
        PW_KEY_MEDIA_CLASS, "Audio/Sink",
        "factory.name", "support.null-audio-sink",
        "audio.position", "FL,FR",
        "monitor.channel-volumes", g.stream_route ? "false" : "true",
        PW_KEY_NODE_LATENCY, latency.c_str(),
        PW_KEY_NODE_FORCE_QUANTUM, quantum.c_str(),
        nullptr);
    auto *sink = pw_core_create_object(g.core, "adapter", PW_TYPE_INTERFACE_Node,
                                       PW_VERSION_NODE, &sp->dict, 0);
    pw_properties_free(sp);
    (void)sink;

    // Create the filter.
    pw_properties *fp = pw_properties_new(
        PW_KEY_NODE_NAME, "v4w_filter",
        PW_KEY_NODE_DESCRIPTION, "V4W4L DSP filter",
        PW_KEY_MEDIA_TYPE, "Audio",
        PW_KEY_MEDIA_CATEGORY, "Filter",
        PW_KEY_MEDIA_ROLE, "DSP",
        PW_KEY_NODE_PASSIVE, "true",
        PW_KEY_NODE_LATENCY, latency.c_str(),
        nullptr);
    g.filter = pw_filter_new(g.core, "v4w_filter", fp);
    g_ports.in_l = pw_filter_add_port(g.filter, PW_DIRECTION_INPUT, PW_FILTER_PORT_FLAG_MAP_BUFFERS,
                                      sizeof(PortRef), port_props("input_FL", "FL"), nullptr, 0);
    g_ports.in_r = pw_filter_add_port(g.filter, PW_DIRECTION_INPUT, PW_FILTER_PORT_FLAG_MAP_BUFFERS,
                                      sizeof(PortRef), port_props("input_FR", "FR"), nullptr, 0);
    g_ports.out_l = pw_filter_add_port(g.filter, PW_DIRECTION_OUTPUT, PW_FILTER_PORT_FLAG_MAP_BUFFERS,
                                       sizeof(PortRef), port_props("output_FL", "FL"), nullptr, 0);
    g_ports.out_r = pw_filter_add_port(g.filter, PW_DIRECTION_OUTPUT, PW_FILTER_PORT_FLAG_MAP_BUFFERS,
                                       sizeof(PortRef), port_props("output_FR", "FR"), nullptr, 0);
    pw_filter_add_listener(g.filter, &g.filter_listener, &kFilterEvents, &g);
    if (pw_filter_connect(g.filter, PW_FILTER_FLAG_RT_PROCESS, nullptr, 0) < 0) {
        std::fprintf(stderr, "pw_filter_connect failed\n");
        return 1;
    }

    start_control(&g);
    g.link_thread = std::thread([] {
        while (!g.quit.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
            if (g.link_event) pw_loop_signal_event(pw_main_loop_get_loop(g.loop), g.link_event);
        }
    });
    std::thread watchdog([] {
        while (!g.quit.load()) std::this_thread::sleep_for(std::chrono::milliseconds(100));
        pw_main_loop_quit(g.loop);
    });
    std::fprintf(stderr, "[v4wd] running: sink=%s target=%s\n", g.sink_name.c_str(),
                 g.target_name.c_str());
    pw_main_loop_run(g.loop);
    g.quit = true;
    if (watchdog.joinable()) watchdog.join();
    if (g.link_thread.joinable()) g.link_thread.join();

    save_state(&g);
    restore_default(&g);
    g.quit = true;
    if (g.control_thread.joinable()) g.control_thread.join();
    for (auto &client : g.client_threads) if (client.joinable()) client.join();
    if (g.control_fd >= 0) {
        close(g.control_fd);
        unlink(g.control_path.c_str());
    }
    if (g.link_event) pw_loop_destroy_source(pw_main_loop_get_loop(g.loop), g.link_event);
    if (g.lock_fd >= 0) close(g.lock_fd);
    for (auto *l : g.links) pw_proxy_destroy(l);
    pw_filter_destroy(g.filter);
    pw_context_destroy(g.context);
    pw_main_loop_destroy(g.loop);
    restore_graph_rate_settings();
    pw_deinit();
    return 0;
}
