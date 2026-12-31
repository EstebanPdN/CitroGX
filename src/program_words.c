/* Compile this file with the libctru enum size. */
#include "program_words.h"
#include "scene_paths.inc"
#include "n64_paths.inc"
#include <stdlib.h>
#include <string.h>

unsigned citrogxProgramWords(const void* file, unsigned size, unsigned number, int paths, u32* out,
                             unsigned room, u32* entry) {
    if (!file || size < 8 || !out || !room || !entry || memcmp(file, "DVLB", 4)) {
        return 0;
    }
    u32 count;
    memcpy(&count, (const unsigned char*)file + 4, sizeof count);
    if (number >= count || count > (size - 8) / sizeof(u32)) {
        return 0;
    }

    DVLB_s* all = DVLB_ParseFile((u32*)file, size);
    if (!all) {
        return 0;
    }
    u32 used = 0;
    u32* original = all->DVLP.codeData;
    const u32 originalSize = all->DVLP.codeSize;
    u32* expanded = paths == 2 ? n64VertexCode : vertexCode;
    const u32 base = paths == 2 ? n64OriginalWords : originalWords;
    if (!all->DVLE || number >= all->numDVLE || !original ||
        (paths && (originalSize != base || memcmp(original, expanded, base * sizeof(u32))))) {
        goto done;
    }

    /* Give libctru the full upload buffer even if the caller has less space. */
    enum { uploadWords = 2048 };
    u32* buffer = room < uploadWords ? malloc(uploadWords * sizeof(u32)) : out;
    if (!buffer) {
        goto done;
    }

    /* All entries use the same code and operand descriptors. */
    if (paths) {
        all->DVLP.codeData = expanded;
        all->DVLP.codeSize = (paths == 2 ? sizeof n64VertexCode : sizeof vertexCode) / sizeof(u32);
    }
    shaderProgram_s program;
    if (R_FAILED(shaderProgramInit(&program))) {
        goto restore;
    }
    if (R_FAILED(shaderProgramSetVsh(&program, &all->DVLE[number]))) {
        goto release;
    }

    u32 *kept, keptSize, keptOffset;
    GPUCMD_GetBuffer(&kept, &keptSize, &keptOffset);
    GPUCMD_SetBuffer(buffer, buffer == out ? room : uploadWords, 0);
    Result result = shaderProgramUse(&program);
    GPUCMD_GetBuffer(0, 0, &used);
    GPUCMD_SetBuffer(kept, keptSize, keptOffset);
    if (R_FAILED(result) || used > room) {
        used = 0;
    }
    if (used) {
        if (buffer != out) {
            memcpy(out, buffer, used * sizeof(u32));
        }
        *entry = 0x7FFF0000 | (all->DVLE[number].mainOffset & 0xFFFF);
    }

release:
    shaderProgramFree(&program);
restore:
    all->DVLP.codeData = original;
    all->DVLP.codeSize = originalSize;
    if (buffer != out) {
        free(buffer);
    }
done:
    DVLB_Free(all);
    return used;
}
