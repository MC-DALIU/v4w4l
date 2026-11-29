// Minimal PipeWire filter-node demo for V4W4L.
//
// Creates a 2-in / 2-out filter node and copies input to output. It is meant
// to be linked with `pw-link` (see run-demo.sh) and is the M0 proof that the
// pw_filter + DSP callback architecture works on this machine.

#include <pipewire/pipewire.h>

#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstring>

namespace {

struct Port {
    float *buf = nullptr;
};

struct Demo {
    pw_main_loop *loop = nullptr;
    pw_filter *filter = nullptr;
    spa_hook listener{};
    Port *in_l = nullptr;
    Port *in_r = nullptr;
    Port *out_l = nullptr;
    Port *out_r = nullptr;
    uint64_t frames = 0;
    double peak = 0.0;
};

Demo g_demo;

void on_signal(void *data, int signal_number) {
    (void)signal_number;
    auto *demo = static_cast<Demo *>(data);
    pw_main_loop_quit(demo->loop);
}

void on_process(void *userdata, spa_io_position *position) {
    auto *demo = static_cast<Demo *>(userdata);
    const uint32_t n_samples = position->clock.duration;

    auto *in_l = static_cast<float *>(pw_filter_get_dsp_buffer(demo->in_l, n_samples));
    auto *in_r = static_cast<float *>(pw_filter_get_dsp_buffer(demo->in_r, n_samples));
    auto *out_l = static_cast<float *>(pw_filter_get_dsp_buffer(demo->out_l, n_samples));
    auto *out_r = static_cast<float *>(pw_filter_get_dsp_buffer(demo->out_r, n_samples));

    if (in_l == nullptr || in_r == nullptr || out_l == nullptr || out_r == nullptr) {
        return;
    }

    for (uint32_t i = 0; i < n_samples; ++i) {
        out_l[i] = in_l[i];
        out_r[i] = in_r[i];
        const double a = std::fabs(static_cast<double>(out_l[i]));
        const double b = std::fabs(static_cast<double>(out_r[i]));
        if (a > demo->peak) demo->peak = a;
        if (b > demo->peak) demo->peak = b;
    }

    demo->frames += n_samples;
    if ((demo->frames % (48000u * 2u)) < n_samples) {
        std::fprintf(stderr, "[v4w-demo] frames=%llu peak=%.6f\n",
                     static_cast<unsigned long long>(demo->frames), demo->peak);
        demo->peak = 0.0;
    }
}

void on_state_changed(void *userdata, pw_filter_state old, pw_filter_state state,
                      const char *error) {
    (void)userdata;
    (void)old;
    if (state == PW_FILTER_STATE_ERROR) {
        std::fprintf(stderr, "[v4w-demo] filter error: %s\n", error ? error : "?");
    } else {
        std::fprintf(stderr, "[v4w-demo] state: %s\n", pw_filter_state_as_string(state));
    }
}

const pw_filter_events kFilterEvents = {
    .version = PW_VERSION_FILTER_EVENTS,
    .destroy = nullptr,
    .state_changed = on_state_changed,
    .io_changed = nullptr,
    .param_changed = nullptr,
    .add_buffer = nullptr,
    .remove_buffer = nullptr,
    .process = on_process,
    .drained = nullptr,
    .command = nullptr,
};

pw_properties *port_props(const char *name, const char *channel) {
    pw_properties *props = pw_properties_new(nullptr, nullptr);
    pw_properties_set(props, PW_KEY_FORMAT_DSP, "32 bit float mono audio");
    pw_properties_set(props, PW_KEY_PORT_NAME, name);
    pw_properties_set(props, "audio.channel", channel);
    return props;
}

}  // namespace

int main(int argc, char **argv) {
    pw_init(&argc, &argv);

    g_demo.loop = pw_main_loop_new(nullptr);
    if (!g_demo.loop) {
        std::fprintf(stderr, "pw_main_loop_new failed\n");
        return 1;
    }

    pw_loop_add_signal(pw_main_loop_get_loop(g_demo.loop), SIGINT, on_signal, &g_demo);
    pw_loop_add_signal(pw_main_loop_get_loop(g_demo.loop), SIGTERM, on_signal, &g_demo);

    pw_context *context = pw_context_new(pw_main_loop_get_loop(g_demo.loop), nullptr, 0);
    if (!context) {
        std::fprintf(stderr, "pw_context_new failed\n");
        return 1;
    }

    pw_core *core = pw_context_connect(context, nullptr, 0);
    if (!core) {
        std::fprintf(stderr, "pw_context_connect failed\n");
        return 1;
    }

    pw_properties *filter_props = pw_properties_new(
        PW_KEY_NODE_NAME, "v4w-demo",
        PW_KEY_NODE_DESCRIPTION, "V4W4L PipeWire passthrough demo",
        PW_KEY_MEDIA_TYPE, "Audio",
        PW_KEY_MEDIA_CATEGORY, "Filter",
        PW_KEY_MEDIA_ROLE, "DSP",
        PW_KEY_NODE_PASSIVE, "true",
        nullptr);

    g_demo.filter = pw_filter_new(core, "v4w-demo", filter_props);
    if (!g_demo.filter) {
        std::fprintf(stderr, "pw_filter_new failed\n");
        return 1;
    }

    g_demo.in_l = static_cast<Port *>(pw_filter_add_port(
        g_demo.filter, PW_DIRECTION_INPUT, PW_FILTER_PORT_FLAG_MAP_BUFFERS,
        sizeof(Port), port_props("input_FL", "FL"), nullptr, 0));
    g_demo.in_r = static_cast<Port *>(pw_filter_add_port(
        g_demo.filter, PW_DIRECTION_INPUT, PW_FILTER_PORT_FLAG_MAP_BUFFERS,
        sizeof(Port), port_props("input_FR", "FR"), nullptr, 0));
    g_demo.out_l = static_cast<Port *>(pw_filter_add_port(
        g_demo.filter, PW_DIRECTION_OUTPUT, PW_FILTER_PORT_FLAG_MAP_BUFFERS,
        sizeof(Port), port_props("output_FL", "FL"), nullptr, 0));
    g_demo.out_r = static_cast<Port *>(pw_filter_add_port(
        g_demo.filter, PW_DIRECTION_OUTPUT, PW_FILTER_PORT_FLAG_MAP_BUFFERS,
        sizeof(Port), port_props("output_FR", "FR"), nullptr, 0));

    pw_filter_add_listener(g_demo.filter, &g_demo.listener, &kFilterEvents, &g_demo);

    if (pw_filter_connect(g_demo.filter, PW_FILTER_FLAG_RT_PROCESS, nullptr, 0) < 0) {
        std::fprintf(stderr, "pw_filter_connect failed\n");
        return 1;
    }

    std::fprintf(stderr, "[v4w-demo] running; link with pw-link, Ctrl-C to quit\n");
    pw_main_loop_run(g_demo.loop);

    pw_filter_destroy(g_demo.filter);
    pw_context_destroy(context);
    pw_main_loop_destroy(g_demo.loop);
    pw_deinit();
    return 0;
}
