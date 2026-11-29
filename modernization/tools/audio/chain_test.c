/* Standalone check of the filter chain spatialaudio.cpp builds per sound:
   sound -> [high-pass] -> [low shelf] -> low-pass -> group, with the low-pass re-tuned
   while playing and everything torn down in the same order the game uses.
   Runs on miniaudio's null device, so it makes no noise. */
#define MA_ENABLE_ONLY_SPECIFIC_BACKENDS
#define MA_ENABLE_NULL
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_MP3
#define MA_NO_FLAC
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
#include <stdio.h>

typedef struct {
    ma_sound snd; ma_lpf_node lpf; ma_hpf_node hpf; ma_loshelf_node shelf;
    int has_lpf, has_hpf, has_shelf, real;
} voice;

static int make(ma_engine * engine, ma_sound_group * group, voice * v, const char * file, int with_hpf, int with_shelf, int loop)
{
    ma_node_graph * graph = ma_engine_get_node_graph(engine);
    ma_uint32 channels = ma_engine_get_channels(engine);
    ma_uint32 rate = ma_engine_get_sample_rate(engine);
    ma_node * next = (ma_node *)group;
    ma_lpf_node_config lpf;
    if (ma_sound_init_from_file(engine, file, MA_SOUND_FLAG_DECODE, group, NULL, &v->snd) != MA_SUCCESS) return 0;
    ma_sound_set_attenuation_model(&v->snd, ma_attenuation_model_none);
    ma_sound_set_looping(&v->snd, loop ? MA_TRUE : MA_FALSE);
    v->has_lpf = v->has_hpf = v->has_shelf = 0;
    lpf = ma_lpf_node_config_init(channels, rate, 18000.0, 2);
    if (ma_lpf_node_init(graph, &lpf, NULL, &v->lpf) == MA_SUCCESS) {
        v->has_lpf = 1;
        ma_node_attach_output_bus(&v->lpf, 0, next, 0);
        next = (ma_node *)&v->lpf;
    }
    if (with_shelf) {
        ma_loshelf_node_config shelf = ma_loshelf_node_config_init(channels, rate, 4.0, 0.707, 160.0);
        if (ma_loshelf_node_init(graph, &shelf, NULL, &v->shelf) == MA_SUCCESS) {
            v->has_shelf = 1;
            ma_node_attach_output_bus(&v->shelf, 0, next, 0);
            next = (ma_node *)&v->shelf;
        }
    }
    if (with_hpf) {
        ma_hpf_node_config hpf = ma_hpf_node_config_init(channels, rate, 180.0, 2);
        if (ma_hpf_node_init(graph, &hpf, NULL, &v->hpf) == MA_SUCCESS) {
            v->has_hpf = 1;
            ma_node_attach_output_bus(&v->hpf, 0, next, 0);
            next = (ma_node *)&v->hpf;
        }
    }
    if (next != (ma_node *)group) ma_node_attach_output_bus(&v->snd, 0, next, 0);
    if (ma_sound_start(&v->snd) != MA_SUCCESS) return 0;
    v->real = 1;
    return 1;
}

static void release(voice * v)
{
    ma_sound_uninit(&v->snd);
    if (v->has_hpf) ma_hpf_node_uninit(&v->hpf, NULL);
    if (v->has_shelf) ma_loshelf_node_uninit(&v->shelf, NULL);
    if (v->has_lpf) ma_lpf_node_uninit(&v->lpf, NULL);
    v->real = 0;
}

int main(int argc, char ** argv)
{
    static voice voices[48];
    ma_engine engine; ma_sound_group group; ma_engine_config config;
    int round, i, made = 0, tuned = 0, failed = 0;
    if (argc < 3) { printf("usage: chain_test loop.wav shot.wav\n"); return 2; }
    config = ma_engine_config_init();
    config.channels = 2;
    if (ma_engine_init(&config, &engine) != MA_SUCCESS) { printf("ENGINE FAILED\n"); return 1; }
    if (ma_sound_group_init(&engine, 0, NULL, &group) != MA_SUCCESS) { printf("GROUP FAILED\n"); return 1; }
    for (round = 0; round < 40; round++) {
        for (i = 0; i < 48; i++) {
            if (make(&engine, &group, &voices[i], (i & 1) ? argv[2] : argv[1], i % 3 == 0, i % 4 == 0, !(i & 1))) made++; else failed++;
        }
        for (i = 0; i < 6; i++) {
            int k;
            ma_sleep(15);
            for (k = 0; k < 48; k++) {
                if (voices[k].real && voices[k].has_lpf) {
                    ma_lpf_config cfg = ma_lpf_config_init(ma_format_f32, ma_engine_get_channels(&engine), ma_engine_get_sample_rate(&engine), 400.0 + 2500.0 * ((round + i + k) % 7), 2);
                    if (ma_lpf_node_reinit(&cfg, &voices[k].lpf) == MA_SUCCESS) tuned++; else failed++;
                    ma_sound_set_volume(&voices[k].snd, 0.2f + 0.1f * (k % 5));
                    ma_sound_set_pitch(&voices[k].snd, 0.8f + 0.05f * (k % 9));
                }
            }
        }
        for (i = 0; i < 48; i++) if (voices[i].real) release(&voices[i]);
    }
    ma_sound_group_uninit(&group);
    ma_engine_uninit(&engine);
    printf("made %d voices, retuned %d times, failures %d\n", made, tuned, failed);
    printf(failed == 0 ? "CHAIN TEST PASSED\n" : "CHAIN TEST FAILED\n");
    return failed == 0 ? 0 : 1;
}
