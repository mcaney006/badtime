#include "badtime.h"

#include <stdio.h>
#include <string.h>

int bt_cmd_analyze(int argc, char **argv)
{
        const char *csv = NULL;
        const char *wav_path = NULL;
        const char *save = NULL;
        bt_scan_plan plan;
        bt_wav wav;
        bt_board_profile profile;
        int i;
        int rc;

        for (i = 0; i < argc; i++) {
                if (strcmp(argv[i], "--save") == 0 && i + 1 < argc) {
                        save = argv[++i];
                } else if (csv == NULL) {
                        csv = argv[i];
                } else if (wav_path == NULL) {
                        wav_path = argv[i];
                }
        }
        if (csv == NULL || wav_path == NULL || save == NULL) {
                fprintf(stderr,
                        "usage: badtime analyze scan.csv take.wav --save "
                        "board.csv\n");
                return BT_ERR_ARGS;
        }

        if (bt_scan_read_csv(csv, &plan) != BT_OK) {
                fprintf(stderr, "failed to read %s\n", csv);
                return BT_ERR_IO;
        }
        if (bt_wav_read_file(wav_path, &wav) != BT_OK) {
                fprintf(stderr, "failed to read WAV %s\n", wav_path);
                return BT_ERR_IO;
        }

        rc = bt_analyze(&plan, &wav, &profile);
        if (rc != BT_OK) {
                bt_wav_free(&wav);
                return rc;
        }

        if (profile.valid) {
                printf("Recommended octave shift: %+d\n", profile.best_octave);
                printf("%s\n", profile.message);
                {
                        size_t k;
                        printf("Evidence pitches:");
                        for (k = 0; k < profile.pitch_count; k++) {
                                printf(" MIDI %d (%.2f Hz, score=%.2f)%s",
                                       (int)profile.pitches[k].midi,
                                       profile.pitches[k].freq_hz,
                                       profile.pitches[k].score,
                                       profile.pitches[k].repeatable ? ""
                                                                     : " [weak]");
                        }
                        printf("\n");
                }
        } else {
                printf("%s\n", profile.message[0] ? profile.message
                                                  : "No repeatable pitch "
                                                    "response detected.");
        }

        if (bt_profile_save(save, &profile) != BT_OK) {
                bt_wav_free(&wav);
                return BT_ERR_IO;
        }
        printf("wrote %s\n", save);
        bt_wav_free(&wav);
        return BT_OK;
}
