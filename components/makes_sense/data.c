#include "makes_sense_data.h"

// The model files, read in place from flash. Not EMBED_FILES, because the engine
// refuses a model that is not aligned to 4 bytes, and that does not align files.
#define EMBED(name, file)                               \
    __asm__(".pushsection .rodata.makes_sense, \"a\"\n" \
            ".balign 4\n"                               \
            ".global " name "\n"                        \
            name ":\n"                                  \
            ".incbin \"" DATA_DIR "/" file "\"\n"       \
            ".popsection\n")

EMBED("ms_model_data", "student.bin");
EMBED("ms_words_data", "words.bin");
EMBED("ms_guard_data", "guard.bin");
