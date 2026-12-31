#!/usr/bin/env python3
"""Generate on-device checks of build-time overlay results from synthetic data."""
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools/snes'))
from overlays import compile_overlay


ENTRY = 0x423000


def block(hex_bytes, offset=0):
    return dict(enumerate(bytes.fromhex(hex_bytes), ENTRY + offset))


def compile_case(code, **options):
    args = dict(first=0x194000, end=0x194020, data_bank=0x19)
    args.update(options)
    return compile_overlay(code, ENTRY, **args)


def samples():
    # Indexed stores, carry out and back in, a fixed call, a tail jump,
    # a read of a known word and a replacement of that word.
    code = block('9d 00 40 20 30 30 99 00 40 4c 40 30 ff')
    code.update(block('a9 ff ff 38 69 00 00 69 00 00 60', 0x30))
    code.update(block('ad 02 40 1a 8f 1e 40 19 9c 02 40 60', 0x40))
    yield compile_case(code, a=0x1234, x=2, y=4)

    # An unaligned store with two complete final words.
    yield compile_case(block('a9 34 12 8d 00 40 a9 78 56 8d 02 40 a9 cd ab 8d 01 40 60'))

    # An empty update, followed by unrelated bytes.
    yield compile_case(block('60 a9 33 22'))

    # Indirect reads can be resolved when all pointer and target bytes
    # have been written earlier in the same overlay.
    yield compile_case(block('a9 04 40 8d 00 40 a9 80 00 8d 04 40 b6 00 '
                             'a9 09 00 9d 02 00 a2 00 40 01 00 8d 08 40 60'),
                       y=0x4000, direct_bank=0x19)


def rejections():
    for source, reason, options in (
        ('ad 04 40 60', 'depends on RAM', {}),
        ('8d 1f 40 60', 'outside output', {}),
        ('8d 01 40 60', 'partial word', {}),
        ('4c 00 30', 'cycle', {}),
        ('20 00 30 60', 'call depth', dict(max_calls=1)),
        ('a9 01', 'missing byte', {}),
        ('d0 fe', 'unsupported byte', {}),
        ('26 04 60', 'direct-page RAM write', {}),
        ('18 60', 'instruction limit', dict(max_steps=1)),
        ('8f 00 30 42 60', 'overlaps instruction', dict(first=ENTRY, end=ENTRY + 32)),
    ):
        try:
            compile_case(block(source), **options)
        except ValueError as error:
            yield int(reason in str(error))
        else:
            yield 0


def generate(path):
    # Keep instruction bytes on the build machine. Only the output table,
    # counts and rejection outcomes go into the application.
    rows = []
    for writes, consumed in samples():
        values = [len(consumed), len(writes)]
        for index, value in writes:
            values.extend((index, value))
        rows.append(values)
    rows.append(list(rejections()))
    generated = '\n'.join('    ' + ', '.join(map(str, row)) + ',' for row in rows)
    path.write_text('''/* Generated from synthetic overlay inputs. */
#include <stdbool.h>
#include <stdint.h>

bool checkSnesOverlays(void) {
    static const volatile uint32_t actual[] = {
%s
    };
    static const uint32_t expected[] = {
        35, 3, 1, 0, 2, 1, 15, 0x1235,
        19, 2, 0, 0xcd34, 1, 0x56ab,
        1, 0,
        29, 4, 0, 0x4004, 2, 0x80, 3, 9, 4, 0x89,
        1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    };
    if (sizeof(actual) != sizeof(expected)) {
        return false;
    }
    for (unsigned i = 0; i < sizeof(expected) / sizeof(*expected); ++i) {
        if (actual[i] != expected[i]) {
            return false;
        }
    }
    return true;
}
''' % generated, encoding='ascii')


if __name__ == '__main__':
    generate(Path(sys.argv[1]))
