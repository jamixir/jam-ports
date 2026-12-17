/* What SDL uses of libsamplerate, for a machine without floating point. SDL's own resampler takes
   dozens of float operations per sample, in software; this one takes the nearest sample. */
#ifndef JAM_SAMPLERATE_H
#define JAM_SAMPLERATE_H

typedef struct SRC_STATE SRC_STATE;

typedef struct {
    const float *data_in;
    float *data_out;
    long input_frames, output_frames;
    long input_frames_used, output_frames_gen;
    int end_of_input;
    double src_ratio;
} SRC_DATA;

enum { SRC_SINC_BEST_QUALITY, SRC_SINC_MEDIUM_QUALITY, SRC_SINC_FASTEST, SRC_ZERO_ORDER_HOLD, SRC_LINEAR };

SRC_STATE *src_new(int converter_type, int channels, int *error);
SRC_STATE *src_delete(SRC_STATE *state);
int src_process(SRC_STATE *state, SRC_DATA *data);
int src_reset(SRC_STATE *state);
int src_simple(SRC_DATA *data, int converter_type, int channels);
const char *src_strerror(int error);

#endif
