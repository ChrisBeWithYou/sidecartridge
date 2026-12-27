/* Songs as files. The format is specified in docs/design/song-file.md. Shared by the application
 * and by sc_render. Two layers: song_text.c turns a song into text and back in the caller's memory
 * and touches no files; song_disk.c reads and writes them. Control thread only. */
#ifndef SC_SONG_FILE_H
#define SC_SONG_FILE_H

#include "sc/sc.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SONG_FORMAT_MAJOR 1
#define SONG_FORMAT_MINOR 5 /* 1.1: hardware, [kept-chords], melody-frozen; 1.2: plain-drummer; 1.3: arp-rate,
                              * pump and swell, drag; 1.4: style-fills; 1.5: form */
#define SONG_NAME_MAX     64     /* bytes of UTF-8, NUL included */
#define SONG_TEXT_MAX     32768  /* no song file is longer; a full one takes less than half */
#define SONG_LINE_MAX     255

/* The names engines, roles and modes have in files and on the command line. */
extern const char *const song_engine_ids[SC_ENGINE_COUNT];
extern const char *const song_role_ids[SC_SEAT_ROLE_COUNT];
extern const char *const song_mode_ids[SC_MODE_COUNT];

/* ---- A song and what belongs to it ------------------------------------------------- */

#define SONG_AS_STYLE 0xFF  /* not set by hand: the style (or the band) decides */
enum { SONG_SEATED_STYLE = -1, SONG_SEATED_NOBODY = -2 };

/* One chair as it was set by hand, over what the style puts there. */
typedef struct song_chair {
    int8_t  seated;       /* a sc_seat_role, or one of the two above */
    uint8_t pick_role;    /* a sound picked for this role in this chair, SONG_AS_STYLE = none */
    int16_t pick_style;   /* and in this style, -1 = the plain demo */
    uint8_t pick_voice;   /* for sc_seat_set_voice(), or SONG_AS_STYLE */
    uint8_t pick_engine;  /* or SONG_AS_STYLE: the band's */
} song_chair;

/* How the band was put together and left. Apart from the mutes the song sounds the same without any
 * of this; it is what the application needs to rebuild the band when the player goes on changing it. */
typedef struct song_band {
    int16_t    style;       /* index, -1 = none */
    int16_t    progression; /* the built-in progression the chords came from, of the general list or
                               of a style (SC_STYLE_PROG_FIRST up), -1 = the player's own */
    uint8_t    tier;        /* sc_tier */
    uint8_t    engine;      /* the band's; a seat may have another */
    uint8_t    richness;    /* 0..4, or SONG_AS_STYLE */
    uint8_t    drummer;     /* 0: sent home */
    uint8_t    plain_drummer; /* the style's plain one plays (sc_song_plain_drummer), where it has one */
    uint8_t    muted;       /* seats that were muted live when the song was saved, a bit each: for
                               SC_CMD_SEAT_MUTE. Not sc_seat.muted, which is the song's own */
    uint32_t   take;        /* 0 = the first one; the seats' seeds are those of this take */
    float      chords_tone; /* the chords seat's Tone, below 0 = not set by hand */
    uint8_t    set_tone;    /* TONE, SPACE and PUMP set by hand, 0..100, or SONG_AS_STYLE */
    uint8_t    set_space;
    uint8_t    set_pump;
    uint8_t    melody_frozen; /* the melody buttons keep the key's scale; 0 = they follow the chord */
    song_chair chair[SC_MAX_SEATS]; /* by seat */
} song_band;

/* Chords one can go back to that are not the ones playing. The player's own are stored as chords; what is
 * built in only by its id. Not heard. */
typedef struct song_kept {
    uint8_t  count;               /* the player's own chords, 0 = none or a progression */
    uint8_t  key_mode;            /* and their mode; the key is the song's */
    int16_t  progression;         /* or a progression of the general list, -1 = none */
    int16_t  other_style;         /* a progression left over from another style, -1 = none */
    char     song[SONG_NAME_MAX]; /* the song the player's own chords were taken from, may be empty. Without
                                     any here it is that of the chords playing */
    sc_chord chord[SC_MAX_CHORDS];
} song_kept;

typedef struct song_doc {
    char      name[SONG_NAME_MAX]; /* what the player calls it, may be empty */
    sc_song   song;
    song_band band;
    song_kept kept;
} song_doc;

/* What a file that says nothing would give: no chords, nobody seated. */
void song_doc_init(song_doc *d);

/* ---- Text --------------------------------------------------------------------------- */

#define SONG_WARNINGS_MAX 8
typedef struct song_note { int line; char text[116]; } song_note; /* ASCII, fit to show */
typedef struct song_report {
    song_note error;     /* line 0 = the file as a whole; text "" = none */
    bool      newer;     /* refused because the format is newer than this build */
    int       warnings;  /* how many there were; the first few are kept */
    song_note warning[SONG_WARNINGS_MAX];
} song_report;

/* Writes the song as text, NUL-terminated. The same song always gives the same bytes. Values the
 * engine would clamp are written clamped, so what is written can always be read. Returns the length,
 * or 0 when it does not fit; SONG_TEXT_MAX bytes always do. */
size_t song_write(const song_doc *d, char *out, size_t cap);

/* Reads `len` bytes of anything. The song comes back compiled. False with report->error set when it
 * cannot be used, and *d is then untouched. `report` may be NULL. */
bool song_read(song_doc *d, const char *text, size_t len, song_report *report);

/* One chord as a song file has it after "chord =": "5 seventh=dom7". False with the reason in *why. */
bool song_chord_read(const char *text, sc_chord *out, song_note *why);

/* ---- Files -------------------------------------------------------------------------- */

typedef enum {
    SONG_OK = 0,
    SONG_EXISTS,       /* there is a file already and `replace` was not asked for */
    SONG_CANNOT_OPEN,  /* no such file or folder, or no permission */
    SONG_FAILED,       /* the card is full or broken; an older file is still as it was */
    SONG_BAD           /* read, but not usable: see the report */
} song_result;

/* Writes next to `path` first ("path.N.tmp", N is this process), then takes its place in one
 * step. */
song_result song_save(const char *path, const song_doc *d, bool replace);
song_result song_load(const char *path, song_doc *d, song_report *report);

/* The same for any small text. */
song_result song_put(const char *path, const char *text, size_t len, bool replace);
/* Gives a file another name or folder. Never replaces one. */
song_result song_move(const char *from, const char *to);
/* Makes a folder unless it is there. */
bool song_folder(const char *dir);

#define SONG_FILE_EXT ".song"
#define SONG_FILE_MAX 64   /* a file name without its folder, NUL included */
/* A file name from the song's name: lower-case letters, digits and '-', at most 32 of them, and the
 * extension. n > 1 adds "-n". */
void song_file_name(char out[SONG_FILE_MAX], const char *name, int n);
/* Saves under the first such name that is free, making the folder if needed. `path` gets the
 * whole path. */
song_result song_save_new(const char *dir, const song_doc *d, char *path, size_t cap);

/* The last step of a save, here for its test: `from` becomes `to`. Without `replace` a file that is
 * there stays as it is and the answer is SONG_EXISTS; whatever else goes wrong is SONG_FAILED. `from` is
 * still there then. */
song_result song__take_place(const char *from, const char *to, bool replace);

typedef struct song_entry { char file[SONG_FILE_MAX]; } song_entry;
/* The song files in a folder in alphabetical order, at most `max` of them. 0 if there is none or
 * no folder. */
int song_list(const char *dir, song_entry *out, int max);
/* The same, but the newest first (by the time of the last change), and with the files that end in
 * SONG_FILE_SLIP: a computer that hides the ends of names makes those, and they are not songs. When
 * there are more than `max` the oldest are left out. */
#define SONG_FILE_SLIP ".song.txt"
int song_list_newest(const char *dir, song_entry *out, int max);
/* Removes what a crash or a power cut in the middle of a save left in a folder: "NAME.song.N.tmp",
 * the same for one other file `also`, and both without a number, as older builds wrote them. Not this
 * process's own, and nothing else. Returns how many. For a folder that one program writes to. */
int song_sweep(const char *dir, const char *also);
/* Whether a file name ends like this, in capitals or not. */
bool song_file_ends(const char *file, const char *end);

#endif /* SC_SONG_FILE_H */
