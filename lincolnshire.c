/*
 * lincolnshire.c
 *
 * Generates "The Lincolnshire Poacher" as a WAV file —
 * the melody used by the infamous numbers station E03/E11.
 *
 * Compile:  gcc lincolnshire.c -lm -o lincolnshire
 * Run:      ./lincolnshire
 * Play:     afplay lincolnshire.wav        (macOS)
 *           aplay lincolnshire.wav         (Linux)
 *           start lincolnshire.wav         (Windows)
 */

#include <stdio.h>
#include <math.h>
#include <stdint.h>
#include <string.h>

/* ── Audio config ─────────────────────────────────────── */
#define SAMPLE_RATE 44100
#define AMPLITUDE 28000 /* out of 32767 — loud but not clipping */
#define BPM 280         /* roughly matches the broadcast tempo   */
#define CHANNELS 1
#define BITS 16

/* ── Note helpers ─────────────────────────────────────── */
/* Standard equal-temperament frequency from MIDI note number */
#define MIDI_FREQ(n) (440.0 * pow(2.0, ((n) - 69) / 12.0))

/* Named MIDI notes (octave 5 = middle-C octave is C4=60) */
/* (transposed up one octave +12 semitones) */
#define B3 59
#define D4 62
#define E4 64
#define G4 67
#define C5 72
#define D5 74
#define E5 76
#define F5 77
#define G5 79
#define A5 81
#define B5 83
#define C6 84
#define D6 86
#define E6 88
#define F6 89
#define G6 91
#define A6 93
#define REST 0 /* silence */

/* Note durations in "beats" (floats so we can do dotted notes) */
#define WHOLE 4.0f
#define HALF 2.0f
#define QUARTER 1.0f
#define EIGHTH 0.5f
#define DOTTED_HALF 3.0f
#define DOTTED_QTR 1.5f

/* ── Melody ───────────────────────────────────────────── */
/*
 * The Lincolnshire Poacher — exact transcription from MIDI.
 * Key: G major, ticks_per_beat=96 → durations as beats below.
 *
 * Format: {midi_note, beats}  (REST=0 for silence)
 */
typedef struct
{
    int note;
    float beats;
} Note;

/* Extra MIDI notes not covered by the #defines above */
#define Fs4 66 /* F#4 — the leading tone */
#define A4 69

static const Note melody[] = {
    /* tail pickup from previous loop */
    {D4, QUARTER},

    /* pickup — three short G4s */
    {G4, EIGHTH},
    {REST, EIGHTH},
    {G4, EIGHTH},
    {REST, EIGHTH},
    {G4, EIGHTH},
    {REST, EIGHTH},

    /* main phrase */
    {G4, HALF},
    {Fs4, QUARTER},
    {E4, HALF},
    {D4, QUARTER},
    {B3, HALF},

    /* turnaround */
    {D4, QUARTER},
    {G4, EIGHTH},
    {REST, DOTTED_QTR},

    /* second phrase */
    {G4, QUARTER},
    {A4, HALF},
    {Fs4, QUARTER},
    {G4, DOTTED_HALF},

    /* gap between repeats */
    {REST, HALF},
};

#define MELODY_LEN (sizeof(melody) / sizeof(melody[0]))

/* ── WAV writing ──────────────────────────────────────── */
static void write_u16_le(FILE *f, uint16_t v)
{
    fputc(v & 0xFF, f);
    fputc((v >> 8) & 0xFF, f);
}

static void write_u32_le(FILE *f, uint32_t v)
{
    fputc(v & 0xFF, f);
    fputc((v >> 8) & 0xFF, f);
    fputc((v >> 16) & 0xFF, f);
    fputc((v >> 24) & 0xFF, f);
}

/* Write the 44-byte PCM WAV header */
static void write_wav_header(FILE *f, uint32_t num_samples)
{
    uint32_t data_bytes = num_samples * CHANNELS * (BITS / 8);
    uint32_t chunk_size = 36 + data_bytes;
    uint32_t byte_rate = SAMPLE_RATE * CHANNELS * (BITS / 8);
    uint16_t block_align = CHANNELS * (BITS / 8);

    fwrite("RIFF", 1, 4, f);
    write_u32_le(f, chunk_size);
    fwrite("WAVE", 1, 4, f);

    fwrite("fmt ", 1, 4, f);
    write_u32_le(f, 16); /* PCM sub-chunk size */
    write_u16_le(f, 1);  /* PCM format         */
    write_u16_le(f, CHANNELS);
    write_u32_le(f, SAMPLE_RATE);
    write_u32_le(f, byte_rate);
    write_u16_le(f, block_align);
    write_u16_le(f, BITS);

    fwrite("data", 1, 4, f);
    write_u32_le(f, data_bytes);
}

/* ── Synthesis ────────────────────────────────────────── */
/*
 * Each note is synthesised as a sine wave with a short linear
 * attack + release envelope to avoid ugly clicks between notes.
 * A REST writes silence.
 */
static uint32_t write_note(FILE *f, int midi_note, float beats)
{
    double beat_sec = 60.0 / BPM;
    int n_samples = (int)(beats * beat_sec * SAMPLE_RATE);
    int env_samps = (int)(0.008 * SAMPLE_RATE); /* 8 ms ramp */
    double freq = (midi_note > 0) ? MIDI_FREQ(midi_note) : 0.0;

    for (int i = 0; i < n_samples; i++)
    {
        double t = (double)i / SAMPLE_RATE;
        double env = 1.0;

        /* attack */
        if (i < env_samps)
            env = (double)i / env_samps;
        /* release — last 8 ms */
        if (i > n_samples - env_samps)
            env = (double)(n_samples - i) / env_samps;

        double raw = (freq > 0.0) ? sin(2.0 * M_PI * freq * t) : 0.0;
        int16_t sample = (int16_t)(AMPLITUDE * env * raw);
        fwrite(&sample, sizeof(int16_t), 1, f);
    }
    return (uint32_t)n_samples;
}

/* ── Main ─────────────────────────────────────────────── */
int main(void)
{
    const char *filename = "lincolnshire.wav";

    /* First pass: count total samples so we can write the header */
    double beat_sec = 60.0 / BPM;
    uint32_t total = 0;
    int repeats = 10; /* the broadcast looped this hypnotically */

    for (int r = 0; r < repeats; r++)
        for (size_t i = 0; i < MELODY_LEN; i++)
            total += (uint32_t)(melody[i].beats * beat_sec * SAMPLE_RATE);

    FILE *f = fopen(filename, "wb");
    if (!f)
    {
        perror("fopen");
        return 1;
    }

    write_wav_header(f, total);

    /* Second pass: synthesise */
    for (int r = 0; r < repeats; r++)
        for (size_t i = 0; i < MELODY_LEN; i++)
            write_note(f, melody[i].note, melody[i].beats);

    fclose(f);

    printf("Written: %s\n", filename);
    printf("Duration: ~%.1f seconds\n", (double)total / SAMPLE_RATE);
    printf("\nPlay with:\n");
    printf("  macOS:   afplay %s\n", filename);
    printf("  Linux:   aplay %s\n", filename);
    printf("  Windows: start %s\n", filename);

    return 0;
}