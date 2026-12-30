#include "cea/cea_tts_proto.h"
#include "cea/cea_string.h"
#include <stdio.h>
#include <stdlib.h>

int main() {
    cea::CeaTtsBackend* be = cea::CreateEspeakTtsBackend();
    if (!be->Initialize("/opt/homebrew/share/espeak-ng-data")) {
        fprintf(stderr, "FAIL: Could not initialize host libespeak-ng\n");
        delete be;
        return 1;
    }

    printf("eSpeak NG backend initialized: %s (%d voices)\n",
           be->GetBackendName(), (int)be->GetVoiceCount());

    be->SetRate(55);
    be->SetVolume(85);
    be->SetPitch(50);

    const size_t max_samples = 22050 * 4;
    cea_i16* pcm = new cea_i16[max_samples];
    cea_u32 sr = 0;
    size_t got = be->SynthesizePcm(
        cea::wfrom_ascii("CEAccess ready for Windows CE.").c_str(),
        0, pcm, max_samples, &sr);

    bool has_nonzero = false;
    for (size_t i = 0; i < got; ++i) {
        if (pcm[i] != 0) {
            has_nonzero = true;
            break;
        }
    }

    printf("Synthesized %lu samples at %lu Hz (non-zero=%s)\n",
           (unsigned long)got, (unsigned long)sr, has_nonzero ? "yes" : "no");

    delete[] pcm;
    be->Shutdown();
    delete be;

    if (got == 0 || !has_nonzero || sr == 0) {
        fprintf(stderr, "FAIL: Invalid PCM output\n");
        return 1;
    }
    return 0;
}
