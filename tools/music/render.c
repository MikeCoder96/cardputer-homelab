// Renders one pass of a tracker module (XM, MOD, IT, S3M, ...) to raw 16-bit mono PCM with libxmp.
//   render <module> <sample-rate> <out.raw>
#include <stdio.h>
#include <stdlib.h>
#include <xmp.h>

int main(int argc, char** argv) {
    if (argc != 4) {
        fprintf(stderr, "usage: %s <module> <sample-rate> <out.raw>\n", argv[0]);
        return 2;
    }
    xmp_context ctx = xmp_create_context();
    if (xmp_load_module(ctx, argv[1]) < 0) {
        fprintf(stderr, "cannot load %s\n", argv[1]);
        return 1;
    }
    const int rate = atoi(argv[2]);
    xmp_set_player(ctx, XMP_PLAYER_INTERP, XMP_INTERP_SPLINE);
    xmp_start_player(ctx, rate, XMP_FORMAT_MONO);
    FILE* out = fopen(argv[3], "wb");
    struct xmp_frame_info frame;
    long bytes = 0;
    // One pass: stop as soon as the player wraps round to the start.
    while (xmp_play_frame(ctx) == 0) {
        xmp_get_frame_info(ctx, &frame);
        if (frame.loop_count > 0) {
            break;
        }
        fwrite(frame.buffer, 1, frame.buffer_size, out);
        bytes += frame.buffer_size;
    }
    fclose(out);
    fprintf(stderr, "rendered %.1f s at %d Hz\n", bytes / 2.0 / rate, rate);
    xmp_end_player(ctx);
    xmp_release_module(ctx);
    xmp_free_context(ctx);
    return 0;
}
