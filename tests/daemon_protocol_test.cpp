// SPDX-License-Identifier: GPL-3.0-only
// Isolated integration test: never connects to the running PipeWire or GUI.
#define main v4wd_application_main
#include "../src/daemon/main.cpp"
#undef main
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <sys/time.h>

namespace {
void require(bool condition, const std::string &message) {
    if (!condition) throw std::runtime_error(message);
}
struct Client {
    Demo demo;
    int fd = -1;
    std::thread server;
    std::string buffer;
    int id = 0;
    Client() {
        for (auto &gain : demo.eq_gain) gain.store(1.0f);
        int pair[2];
        require(socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0, "socketpair");
        fd = pair[0];
        timeval timeout{3, 0};
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        server = std::thread([this, endpoint = pair[1]] { handle_client(&demo, endpoint); });
    }
    ~Client() {
        shutdown(fd, SHUT_RDWR);
        close(fd);
        if (server.joinable()) server.join();
    }
    nlohmann::json request(nlohmann::json command) {
        const int sequence = ++id;
        command["request_id"] = sequence;
        const std::string line = command.dump() + "\n";
        size_t offset = 0;
        while (offset < line.size()) {
            const auto n = send(fd, line.data() + offset, line.size() - offset, MSG_NOSIGNAL);
            require(n > 0, "send request"); offset += static_cast<size_t>(n);
        }
        while (buffer.find('\n') == std::string::npos) {
            char bytes[4096];
            const auto n = recv(fd, bytes, sizeof(bytes), 0);
            require(n > 0, "receive response/timeout");
            buffer.append(bytes, static_cast<size_t>(n));
        }
        const size_t end = buffer.find('\n');
        auto response = nlohmann::json::parse(buffer.substr(0, end));
        buffer.erase(0, end + 1);
        require(response.value("request_id", -1) == sequence, "request id not echoed");
        return response;
    }
};
}

int main() {
    char temp[] = "/tmp/v4w4l-protocol-test-XXXXXX";
    const char *directory = mkdtemp(temp);
    if (!directory) return 2;
    setenv("XDG_CONFIG_HOME", directory, 1);
    try {
        Client client;
        using nlohmann::json;
        auto initial = client.request({{"cmd", "get"}});
        require(initial.value("ok", false), "initial get");
        const std::vector<std::string> fields{
            "comp_attack", "comp_release", "comp_makeup", "sv_target", "sv_max_gain",
            "sv_strength", "cure_level", "reverb_damp", "reverb_width", "conv_gain",
            "conv_enabled", "ir_path", "quantum", "active_quantum", "input_linked", "output_linked"};
        for (const auto &key : fields) require(initial.contains(key), "missing get field: " + key);
        json patch{{"cmd", "set"}, {"comp_attack", 17.5}, {"comp_release", 321.0},
                   {"comp_makeup", 2.5}, {"sv_target", -16.0}, {"sv_max_gain", 3.5},
                   {"sv_strength", 0.42}, {"cure_level", 2}, {"reverb_damp", 0.66},
                   {"reverb_width", 0.35}, {"bass_gain", 2.7}, {"conv_gain", 0.75}};
        require(client.request(patch).value("ok", false), "full-field set");
        auto current = client.request({{"cmd", "get"}});
        for (const auto &[key, value] : patch.items()) {
            if (key == "cmd") continue;
            require(current.contains(key), "roundtrip absent " + key);
            require(std::abs(current[key].get<double>() - value.get<double>()) < 1e-5,
                    "roundtrip mismatch " + key);
        }
        const auto before = snapshot(&client.demo);
        auto invalid = client.request({{"cmd", "set"}, {"pre", 0.3}, {"comp_ratio", "invalid"}});
        require(!invalid.value("ok", true), "invalid type accepted");
        require(snapshot(&client.demo) == before, "invalid patch partly mutated state");
        invalid = client.request({{"cmd", "set"}, {"eq_gains", json::array({1.0, 1.1})}});
        require(!invalid.value("ok", true), "short EQ array accepted");
        require(snapshot(&client.demo) == before, "short array mutated state");
        invalid = client.request({{"cmd", "set"}, {"unsupported_parameter", 42}});
        require(!invalid.value("ok", true), "unknown set field silently accepted");

        json gains = json::array();
        for (int band = 0; band < 18; ++band) gains.push_back(band == 8 ? 1.5 : 1.0);
        require(client.request({{"cmd", "set"}, {"eq_gains", gains}}).value("ok", false), "EQ-only set");
        auto after_eq = snapshot(&client.demo);
        auto expected = before;
        expected["eq_gains"] = after_eq["eq_gains"];
        require(after_eq == expected, "EQ-only patch changed another parameter");
        const std::string preset = std::string(directory) + "/effects.json";
        require(client.request({{"cmd", "save_json"}, {"scope", "effects"}, {"path", preset}}).value("ok", false), "save effects");
        json saved = json::parse(std::ifstream(preset));
        require(saved.value("version", 0) == 2 && !saved.contains("quantum"), "v2 effects includes quantum/wrong version");
        require(client.request({{"cmd", "set"}, {"bass_gain", 0.1}}).value("ok", false), "change before load");
        require(client.request({{"cmd", "load_json"}, {"path", preset}}).value("ok", false), "reload v2");
        require(std::abs(snapshot(&client.demo)["bass_gain"].get<double>() - 2.7) < 1e-5, "v2 restore");
        const std::string legacy = std::string(directory) + "/legacy.json";
        { std::ofstream file(legacy); file << json{{"format", "v4w4l-preset"}, {"version", 1}, {"post", 0.8}, {"quantum", 512}}; }
        require(client.request({{"cmd", "load_json"}, {"path", legacy}}).value("ok", false), "legacy merge");
        auto merged = snapshot(&client.demo);
        require(std::abs(merged["bass_gain"].get<double>() - 2.7) < 1e-5, "legacy missing fields reset");
        require(merged["quantum"] == 512, "legacy quantum compatibility");
        const std::string eq_file = std::string(directory) + "/eq.json";
        { std::ofstream file(eq_file); file << json{{"format", "v4w4l-eq-preset"}, {"version", 1}, {"eq_gains", gains}}; }
        require(!client.request({{"cmd", "load_json"}, {"path", eq_file}}).value("ok", true), "global loader accepted EQ-only file");
        require(snapshot(&client.demo) == merged, "wrong-format file mutated global state");
        const std::string malformed = std::string(directory) + "/invalid.json";
        { std::ofstream file(malformed); file << json{{"format", "v4w4l-preset"}, {"version", 2}, {"scope", "effects"}, {"pre", 0.1}, {"pan", "bad"}}; }
        require(!client.request({{"cmd", "load_json"}, {"path", malformed}}).value("ok", true), "bad file accepted");
        require(snapshot(&client.demo) == merged, "bad file partly mutated state");
        auto failed_save = client.request({{"cmd", "save_json"}, {"scope", "effects"}, {"path", std::string(directory) + "/absent/preset.json"}});
        require(!failed_save.value("ok", true), "missing-parent save falsely succeeded");
        auto failed_ir = client.request({{"cmd", "load_ir"}, {"path", std::string(directory) + "/missing.wav"}});
        require(!failed_ir.value("ok", true), "missing IR falsely succeeded");
        require(snapshot(&client.demo) == merged, "failed IR changed state");
        // Exercise the exact daemon -> Params path: a loaded IR must reach DSP.
        const std::string impulse_path = std::string(directory) + "/identity.wav";
        SF_INFO info{}; info.samplerate = 48000; info.channels = 1; info.format = SF_FORMAT_WAV | SF_FORMAT_FLOAT;
        SNDFILE *file = sf_open(impulse_path.c_str(), SFM_WRITE, &info);
        require(file != nullptr, "create isolated IR");
        const float impulse[] = {1.0f};
        require(sf_writef_float(file, impulse, 1) == 1, "write isolated IR");
        sf_close(file);
        require(client.request({{"cmd", "load_ir"}, {"path", impulse_path}, {"gain", 0.5}}).value("ok", false), "load identity IR");
        auto ir_state = client.request({{"cmd", "get"}});
        require(ir_state.value("conv_enabled", false) && ir_state.value("ir_path", "") == impulse_path, "IR metadata absent");
        const std::string missing_ir_document = std::string(directory) + "/missing-ir.json";
        { std::ofstream document(missing_ir_document); document << json{{"format", "v4w4l-preset"}, {"version", 2}, {"scope", "effects"}, {"pre", 0.2}, {"ir_path", std::string(directory) + "/missing-again.wav"}, {"conv_enabled", true}}; }
        // A preset may come from another machine whose IR is not here: load its
        // effects, disable convolution and report a warning instead of failing.
        const auto tolerant = client.request({{"cmd", "load_json"}, {"path", missing_ir_document}});
        require(tolerant.value("ok", false), "missing-IR preset should still load its effects");
        require(tolerant.contains("warning"), "missing-IR preset should warn");
        require(tolerant.value("warning_code", "") == std::string("ir_missing"),
                "missing-IR warning needs the ir_missing code so the GUI can localise it");
        const auto after_missing_ir = client.request({{"cmd", "get"}});
        require(!after_missing_ir.value("conv_enabled", true), "convolution left enabled without its IR");
        require(std::abs(after_missing_ir.value("pre", 1.0) - 0.2) < 1e-6, "effects were not applied when the IR was missing");
        require(after_missing_ir.value("preset_label", "") == "missing-ir", "identity not updated for a missing-IR preset");
        require(client.request({{"cmd", "load_ir"}, {"path", impulse_path}, {"gain", 0.5}}).value("ok", false),
                "reload the working IR");
        v4w::Params captured;
        uint64_t revision = 0;
        require(capture_params(&client.demo, captured, revision), "capture stable params");
        require(captured.conv_enabled && captured.convolver != nullptr && std::abs(captured.conv_gain - 0.5f) < 1e-6f,
                "daemon failed to wire loaded convolution into DSP params");
        require(client.request({{"cmd", "set"}, {"conv_gain", 0.25}}).value("ok", false), "live IR gain change");
        require(capture_params(&client.demo, captured, revision) && std::abs(captured.conv_gain - 0.25f) < 1e-6f,
                "live IR gain not captured");
        for (const auto &[rate, expected] : std::initializer_list<std::pair<int, int>>{
                 {44100, 256}, {48000, 256}, {88200, 512}, {96000, 512},
                 {176400, 1024}, {192000, 1024}, {352800, 2048}, {384000, 2048}}) {
            require(effective_quantum(256, rate) == expected,
                    "graph quantum did not scale for " + std::to_string(rate) + " Hz");
        }
        require(effective_quantum(2048, 384000) == 2048, "graph quantum exceeded PipeWire max");
        const auto previous = captured;
        client.demo.parameter_epoch.fetch_add(1);
        require(!capture_params(&client.demo, captured, revision), "odd epoch published partial params");
        require(captured.conv_gain == previous.conv_gain && captured.convolver == previous.convolver,
                "unstable capture replaced last safe block");
        client.demo.parameter_epoch.fetch_add(1);
        captured.eq_enabled = captured.comp_enabled = captured.sv_enabled = captured.bass_enabled = false;
        captured.clarity_enabled = captured.cure_enabled = captured.tube_enabled = captured.reverb_enabled = false;
        captured.spatial_enabled = captured.vhe_enabled = false;
        captured.pre = captured.post = 1.0f; captured.pan = 0; captured.anti_clip = false;
        v4w::DspChain chain; chain.set_sample_rate(48000);
        // Block convolution holds 511 samples (512-frame partition minus one)
        // and the safety lookahead delays 4 ms (192 frames at 48 kHz).
        const int impulse_at = 511 + 192;
        std::vector<float> left(1024, 0.0f), right(1024, 0.0f); left[0] = 0.1f;
        chain.process(captured, left.data(), right.data(), 1024);
        require(std::abs(left[impulse_at] - 0.025f) < 1e-5f,
                "loaded IR not audible through daemon params");
        const std::string invalid_config_root = std::string(directory) + "/not-a-directory";
        { std::ofstream marker(invalid_config_root); marker << "file blocks config directory"; }
        setenv("XDG_CONFIG_HOME", invalid_config_root.c_str(), 1);
        const auto not_persisted = client.request({{"cmd", "set"}, {"post", 0.7}});
        require(not_persisted.value("ok", false) && not_persisted.value("accepted", false), "accepted patch rejected merely for disk failure");
        require(not_persisted.contains("persisted") && !not_persisted["persisted"].get<bool>() && not_persisted.contains("warning"),
                "disk failure falsely reported durable save");
        setenv("XDG_CONFIG_HOME", directory, 1);
        const std::string startup_root = std::string(directory) + "/startup";
        std::filesystem::create_directories(startup_root + "/v4w");
        { std::ofstream invalid_state(startup_root + "/v4w/state.json"); invalid_state << json{{"format", "v4w4l-state"}, {"version", 2}, {"pre", 0.2}, {"conv_enabled", true}}; }
        setenv("XDG_CONFIG_HOME", startup_root.c_str(), 1);
        Demo fresh;
        for (auto &gain : fresh.eq_gain) gain.store(1.0f);
        const auto initial_fresh = snapshot(&fresh);
        load_state(&fresh);
        require(snapshot(&fresh) == initial_fresh && fresh.convolver.load() == nullptr,
                "startup accepted inconsistent enabled convolution or partly applied bad state");
        setenv("XDG_CONFIG_HOME", directory, 1);
        // Loading another file must move the displayed identity with it; the
        // GUI re-reads state right after a load and used to get the old name.
        {
            const std::string second = std::string(directory) + "/second preset.json";
            std::filesystem::copy_file(preset, second, std::filesystem::copy_options::overwrite_existing);
            require(client.request({{"cmd", "load_json"}, {"path", second}}).value("ok", false),
                    "load second preset");
            const auto identity = client.request({{"cmd", "get"}});
            require(identity.value("preset_label", "") == "second preset",
                    "preset label not updated when loading another file");
            require(identity.value("preset_path", "") == second,
                    "preset path not updated when loading another file");
        }
        // Reset must clear effect parameters and preset identity while keeping
        // app-level output settings and the selected Quantum.
        require(client.request({{"cmd", "set"}, {"output_ceiling_db", -6.0},
                                {"output_safety_enabled", false}, {"preset_label", "x"},
                                {"preset_path", "/tmp/x.json"}, {"eq_enabled", true},
                                {"bass_enabled", true}, {"comp_enabled", true}})
                    .value("ok", false), "prepare reset");
        require(client.request({{"cmd", "reset"}}).value("ok", false), "reset rejected");
        auto after_reset = client.request({{"cmd", "get"}});
        require(!after_reset.value("eq_enabled", true), "reset left EQ enabled");
        require(!after_reset.value("bass_enabled", true), "reset left bass enabled");
        require(!after_reset.value("comp_enabled", true), "reset left compressor enabled");
        require(!after_reset.value("conv_enabled", true), "reset left convolution enabled");
        require(after_reset.value("ir_path", "x").empty(), "reset left the IR path");
        require(after_reset.value("preset_label", "x").empty() && after_reset.value("preset_path", "y").empty(),
                "reset left the preset identity");
        require(std::abs(after_reset.value("output_ceiling_db", 0.0) + 6.0) < 1e-6,
                "reset changed the app-level ceiling");
        require(!after_reset.value("output_safety_enabled", true), "reset changed the safety switch");
        require(after_reset.value("quantum", 0) == 512, "reset changed quantum");
        for (const auto &gain : after_reset["eq_gains"])
            require(std::abs(gain.get<double>() - 1.0) < 1e-6, "reset left an EQ gain");

        // Another DSP sink in the graph must never be chosen as fallback target
        // and must surface to the GUI via get.
        client.demo.nodes[901] = NodeRef{901, 901, "jamesdsp_sink", "JamesDSP Sink", "Audio/Sink"};
        client.demo.nodes[902] = NodeRef{902, 902, "alsa_output.pci", "Speakers", "Audio/Sink"};
        require(!sink_available(&client.demo, "jamesdsp_sink"), "other DSP sink treated as output device");
        require(fallback_sink(&client.demo) == "alsa_output.pci", "fallback chose another DSP instead of hardware sink");
        const auto with_other_dsp = client.request({{"cmd", "get"}});
        require(with_other_dsp.value("other_dsp_active", false), "get missed active other DSP");
        require(with_other_dsp.value("other_dsp_sink", "") == "jamesdsp_sink", "get missed other DSP sink name");
        client.demo.nodes.erase(901);
        const auto without_other_dsp = client.request({{"cmd", "get"}});
        require(!without_other_dsp.value("other_dsp_active", true), "get kept stale other DSP flag");

        // High-quality output settings: sample_rate is a restart-required
        // engine setting; output_format is applied live to the ALSA sink.
        {
            require(initial.contains("sample_rate") && initial.value("sample_rate", 0) == 48000 &&
                        initial.value("configured_sample_rate", 0) == 48000,
                    "initial sample rate fields");
            require(initial.value("output_format", "") == std::string("AUTO"), "initial output format");
            require(initial.value("output_latency_frames", 0) == 192, "initial limiter latency frames");
            auto sr = client.request({{"cmd", "set"}, {"sample_rate", 96000}});
            require(sr.value("ok", false) && sr.value("restart_required", false), "sample rate set should request restart");
            auto sr_state = client.request({{"cmd", "get"}});
            require(sr_state.value("configured_sample_rate", 0) == 96000 && sr_state.value("sample_rate", 0) == 48000,
                    "configured/active sample rate after set");
            require(!client.request({{"cmd", "set"}, {"sample_rate", 12345}}).value("ok", true),
                    "unsupported sample rate accepted");
            require(client.request({{"cmd", "set"}, {"output_format", "S24LE"}}).value("ok", false),
                    "output format set rejected");
            require(client.request({{"cmd", "get"}}).value("output_format", "") == std::string("S24LE"),
                    "output format not round-tripped");
            require(!client.request({{"cmd", "set"}, {"output_format", "S48LE"}}).value("ok", true),
                    "unknown output format accepted");
            require(client.request({{"cmd", "reset"}}).value("ok", false), "reset after output settings");
            auto after_output_reset = client.request({{"cmd", "get"}});
            require(after_output_reset.value("configured_sample_rate", 0) == 96000 &&
                        after_output_reset.value("output_format", "") == std::string("S24LE"),
                    "reset changed output settings");
            const std::string state_file = std::string(directory) + "/v4w/state.json";
            require(client.request({{"cmd", "set"}, {"sample_rate", 88200}}).value("ok", false), "save output state");
            std::ifstream state_input(state_file);
            require(state_input.good(), "state.json missing after output settings");
            auto saved_output = json::parse(state_input);
            require(saved_output.value("sample_rate", 0) == 88200 &&
                        saved_output.value("output_format", "") == std::string("S24LE"),
                    "state.json did not persist output settings");
            // A preset carrying these app-level fields must not change them.
            const std::string output_preset = std::string(directory) + "/output-fields.json";
            { std::ofstream file(output_preset);
              file << json{{"format", "v4w4l-preset"}, {"version", 2}, {"scope", "effects"},
                           {"pre", 0.4}, {"sample_rate", 192000}, {"output_format", "S16LE"}}; }
            require(client.request({{"cmd", "load_json"}, {"path", output_preset}}).value("ok", false),
                    "preset with app-level output fields should load (fields ignored)");
            auto unchanged = client.request({{"cmd", "get"}});
            require(unchanged.value("configured_sample_rate", 0) == 88200 &&
                        unchanged.value("output_format", "") == std::string("S24LE"),
                    "preset changed output settings");
        }

        // Debug tuning: app-level internal parameters, visible in get and
        // reachable from RT capture_params but never part of presets or reset.
        require(initial.contains("debug") && std::abs(initial["debug"].value("eq_q", 0.0) - 6.0) < 1e-6,
                "get lacks default debug tuning");
        require(client.request({{"cmd", "set"}, {"debug", {{"eq_q", 2.25}, {"tube_drive", 2.5}}}})
                    .value("ok", false), "debug patch rejected");
        auto debug_state = client.request({{"cmd", "get"}});
        require(std::abs(debug_state["debug"].value("eq_q", 0.0) - 2.25) < 1e-6, "debug eq_q not round-tripped");
        require(std::abs(client.demo.debug_tuning.tube_drive - 2.5f) < 1e-6f, "debug tuning not stored in daemon");
        {
            v4w::Params dbg_captured;
            uint64_t dbg_revision = 0;
            require(capture_params(&client.demo, dbg_captured, dbg_revision), "capture params with debug tuning");
            require(std::abs(dbg_captured.debug.eq_q - 2.25f) < 1e-6f, "debug tuning not reaching RT params");
        }
        require(!client.request({{"cmd", "set"}, {"debug", {{"eq_q", 99.0}}}}).value("ok", true),
                "out-of-range debug value accepted");
        require(!client.request({{"cmd", "set"}, {"debug", {{"unknown_knob", 1.0}}}}).value("ok", true),
                "unknown debug key accepted");
        require(std::abs(client.demo.debug_tuning.eq_q - 2.25f) < 1e-6f, "rejected debug patch mutated state");
        // Debug tuning is part of the effects preset and is applied on load.
        {
            const std::string debug_preset = std::string(directory) + "/debug-carrying.json";
            { std::ofstream file(debug_preset);
              file << json{{"format", "v4w4l-preset"}, {"version", 2}, {"scope", "effects"},
                           {"pre", 0.3}, {"debug", {{"eq_q", 1.0}}}}; }
            require(client.request({{"cmd", "load_json"}, {"path", debug_preset}}).value("ok", false),
                    "preset containing debug should load");
            require(std::abs(client.demo.debug_tuning.eq_q - 1.0f) < 1e-6f,
                    "preset load did not apply debug tuning");
            const auto loaded_debug = client.request({{"cmd", "get"}});
            require(std::abs(loaded_debug["debug"].value("eq_q", 0.0) - 1.0) < 1e-6,
                    "get did not report preset debug tuning");
            const std::string resaved = std::string(directory) + "/debug-resaved.json";
            require(client.request({{"cmd", "save_json"}, {"scope", "effects"}, {"path", resaved}}).value("ok", false),
                    "save preset with debug");
            const auto saved_debug = json::parse(std::ifstream(resaved));
            require(saved_debug.contains("debug") &&
                        std::abs(saved_debug["debug"].value("eq_q", 0.0) - 1.0) < 1e-6,
                    "saved preset lacks debug tuning");
            require(client.request({{"cmd", "reset"}}).value("ok", false), "reset before reload");
            require(client.request({{"cmd", "load_json"}, {"path", resaved}}).value("ok", false),
                    "reload preset with debug");
            require(std::abs(client.demo.debug_tuning.eq_q - 1.0f) < 1e-6f,
                    "reloaded preset did not restore debug tuning");
        }
        // reset() restores debug tuning to its baked defaults with the effects.
        require(client.request({{"cmd", "reset"}}).value("ok", false), "reset rejected");
        require(std::abs(client.demo.debug_tuning.eq_q - 6.0f) < 1e-6f,
                "reset did not restore debug tuning defaults");
        // Persistence still goes through state.json.
        require(client.request({{"cmd", "set"}, {"debug", {{"eq_q", 2.5}}}}).value("ok", false), "debug set before save");
        {
            const std::string state_file = std::string(directory) + "/v4w/state.json";
            std::ifstream f(state_file);
            require(f.good(), "state.json not written");
            auto saved = json::parse(f);
            require(saved.contains("debug") &&
                        std::abs(saved["debug"].value("eq_q", 0.0) - 2.5) < 1e-6,
                    "state.json did not persist debug tuning");
        }

        std::cout << "PASS: isolated daemon protocol, full fields, validation, EQ isolation, v1/v2 JSON, failed saves, real IR wiring, persistence warnings\n";
        // mkdtemp directory intentionally retained for evidence; never delete a computed target.
        std::cout << "isolated evidence directory: " << directory << '\n';
    } catch (const std::exception &error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
