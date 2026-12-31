/* Optional build tool for a matching Lua 5.0 source tree. Parse only.
 * Write one trusted source file as a preorder prototype tree. Constants
 * stay separate from the structural keys so bodies can be shared.
 */
#include "lua.h"
#include "lauxlib.h"
#include "lobject.h"
#include "lstate.h"
#include "lopcodes.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if SIZE_A != 8 || SIZE_B != 9 || SIZE_C != 9 || SIZE_OP != 6 || MAXSTACK != 250
#error "Use the Lua 5.0 instruction and register layout"
#endif

#if POS_A != 24 || POS_B != 15 || POS_C != 6 || MAXUPVALUES != 32 || LFIELDS_PER_FLUSH != 32
#error "Unexpected Lua 5.0 register, upvalue or list field layout"
#endif

static int separator;
static void emit(const Proto* p, int data) {
    if (separator++) putchar(',');
    if (!data) {
        printf("[%d,%d,%d,%d,%d,%d,%d", p->nups, p->numparams, p->is_vararg,
               p->maxstacksize, p->sizek, p->sizep, p->sizecode);
        for (int i = 0; i < p->sizecode; ++i) printf(",%u", (unsigned)(uint32_t)p->code[i]);
    } else {
        putchar('[');
        for (int i = 0; i < p->sizek; ++i) {
            const TObject* k = &p->k[i];
            if (i) putchar(',');
            if (ttisnil(k)) fputs("null", stdout);
            else if (ttisboolean(k)) fputs(k->value.b ? "true" : "false", stdout);
            else if (ttisnumber(k)) printf("{\"number\":\"%a\"}", (double)k->value.n);
            else if (ttisstring(k)) {
                const TString* s = tsvalue(k);
                const unsigned char* bytes = (const unsigned char*)getstr(s);
                fputs("{\"bytes\":\"", stdout);
                for (size_t j = 0; j < s->tsv.len; ++j) printf("%02x", (unsigned)bytes[j]);
                fputs("\"}", stdout);
            } else exit(2);
        }
    }
    putchar(']');
    for (int i = 0; i < p->sizep; ++i) emit(p->p[i], data);
}

int main(int argc, char** argv) {
    if (argc != 2 || sizeof(Instruction) < 4 || OP_RETURN != 27 || OP_CLOSURE != 34) {
        fprintf(stderr, "Usage with Lua 5.0: lua50_export source.lua\n");
        return 2;
    }
    FILE* f = fopen(argv[1], "rb");
    if (!f) return 2;
    if (fseek(f, 0, SEEK_END)) {
        fclose(f);
        return 2;
    }
    long size = ftell(f);
    if (size < 0 || size > 64 * 1024 * 1024 || fseek(f, 0, SEEK_SET)) {
        fclose(f);
        return 2;
    }
    char* text = malloc((size_t)size + 1);
    if (!text || fread(text, 1, (size_t)size, f) != (size_t)size || (size && text[0] == 27)) {
        free(text);
        fclose(f);
        return 2;
    }
    text[size] = 0;
    fclose(f);
    lua_State* L = lua_open();
    if (!L) {
        free(text);
        return 2;
    }
    int failed = luaL_loadbuffer(L, text, (size_t)size, argv[1]);
    free(text);
    if (failed) {
        fprintf(stderr, "%s\n", lua_tostring(L, -1));
        lua_close(L);
        return 1;
    }
    const Proto* p = clvalue(L->top - 1)->l.p;
    fputs("{\"format\":\"lua50-shapes-v1\",\"shapes\":[", stdout);
    emit(p, 0);
    fputs("],\"constants\":[", stdout);
    separator = 0;
    emit(p, 1);
    puts("]}");
    lua_close(L);
    return ferror(stdout) ? 1 : 0;
}
