#include "theoraplay.h"
#include <stddef.h>

THEORAPLAY_Decoder *THEORAPLAY_startDecode(THEORAPLAY_Io *io, const unsigned int maxframes, THEORAPLAY_VideoFormat vidfmt,
                                           unsigned int audio_bitstream)
{
    (void)maxframes; (void)vidfmt; (void)audio_bitstream;
    if (io && io->close)
        io->close(io); // we do not decode: release the file and report failure
    return NULL;
}
void THEORAPLAY_stopDecode(THEORAPLAY_Decoder *decoder) { (void)decoder; }
int THEORAPLAY_isDecoding(THEORAPLAY_Decoder *decoder) { (void)decoder; return 0; }
const THEORAPLAY_AudioPacket *THEORAPLAY_getAudio(THEORAPLAY_Decoder *decoder) { (void)decoder; return NULL; }
void THEORAPLAY_freeAudio(const THEORAPLAY_AudioPacket *item) { (void)item; }
const THEORAPLAY_VideoFrame *THEORAPLAY_getVideo(THEORAPLAY_Decoder *decoder) { (void)decoder; return NULL; }
void THEORAPLAY_freeVideo(const THEORAPLAY_VideoFrame *item) { (void)item; }
