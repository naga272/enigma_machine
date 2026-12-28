#include "utilities/audio/audio.h"
#include "utilities/video/kprintf.h"
#include "utilities/memory/heap/malloc.h"


MODULE_LICENSE("GPL-3.0");
MODULE_AUTHOR("naga272");
MODULE_DESCRIPTION(
    "modulo per gestire il comando BEEP da terminale."
    " Con QEMU viene generato un file .wav leggibile quando chiuso l'os"
);


// istanti al secondo
#define RATE    48000

#define FREQ_DO4   262
#define FREQ_RE4   294
#define FREQ_MI4   330
#define FREQ_FA4   349
#define FREQ_SOL4  392
#define FREQ_LA4   440
#define FREQ_SI4   494
#define FREQ_DO5   523

// spostamento membrana
#define VOLUME  8000

#define MS_NOTA 500                      // durata di una nota
#define ISTANTI (RATE * MS_NOTA / 1000)  // istanti di una nota
#define TOT     (ISTANTI * 2)            // caselle di una nota, 2 casse

static i16* buf = NULL;

static const u32 note[] = {
    FREQ_DO4, FREQ_RE4, FREQ_MI4,
    FREQ_FA4, FREQ_SOL4, FREQ_LA4,
    FREQ_SI4, FREQ_DO5
};

#define NUM_NOTE (sizeof(note) / sizeof(note[0]))


/*
buf:  [ LA: 1 s ][ SOL: 1 s ][ DO5: 1 s ]
      ^          ^           ^
      buf        buf + TOT   buf + 2 * TOT
*/

O3 ainline void fill_tone(i16* samples, u32 frequenza_nota)
{
    for (u32 i = 0; i < ISTANTI; i++) {

        // quante mezze onde sono passate
        u32 mezza_onda = i * frequenza_nota * 2 / RATE;

        // pari = avanti, dispari = indietro
        i16 v = (mezza_onda & 1) ? -VOLUME : VOLUME;

        samples[i * 2]     = v;     // sinistra
        samples[i * 2 + 1] = v;     // destra
    }
}


O3 u8 beep(void)
{
    kprintf("\n");

    // riuso dello stesso buffer allocato
    if (!buf) {
        buf = (i16*) kmalloc(NUM_NOTE * TOT * sizeof(i16));
        if (!buf) {
            kprintf("beep: memoria insufficiente\n");
            return 1;
        }

        for (u32 n = 0; n < NUM_NOTE; n++)
            fill_tone(buf + n * TOT, note[n]);
    }

    if (vplay_audio(buf, NUM_NOTE * TOT) < 0)
        kprintf("beep: scheda audio non disponibile\n");

    kprintf(">>> ");
    return 1;
}
