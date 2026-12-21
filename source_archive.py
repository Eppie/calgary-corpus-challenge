"""Pack the standalone C++ decoder and its binary input as a second entry."""

import re
import string
import sys
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo


def compact(source):
    # This tokenizer covers the decoder's C++ subset. Keep strings, preprocessor
    # directives, and whitespace between identifiers or adjacent operators.
    tokens = re.compile(
        r'//[^\n]*|\#[^\n]*|"(?:[^"\\]|\\.)*"|\'(?:[^\'\\]|\\.)*\'|'
        r'\s+|\w+|.'
    )
    # Shorten identifiers consistently throughout this one translation unit.
    # Reserve C++ syntax and library names.
    keep = set("""
        namespace size_t uint16_t uint64_t clamp log exp sqrt abs min max
        snprintf memcmp memcpy memset strcmp strncmp fopen fread fwrite fclose getc
        static constexpr inline unsigned int char short bool void auto if else for
        template class struct operator do while continue return break nullptr false
        true sizeof using float double long new delete this public private default
        static_assert const std main stderr EOF UINT32_MAX alignas
    """.split())
    keep.update(re.findall(r'std::(\w+)', source))
    names = dict.fromkeys(
        t for t in tokens.findall(source)
        if t[0].isalpha() and t not in keep
    )
    letters = string.ascii_letters
    # Vary the first character fastest. Repeated suffixes let PPMd
    # learn the punctuation that follows a group of related names.
    options = list(letters) + [b + a for a in letters for b in letters]
    available = (t for t in options if t not in keep and t not in names)
    rename = {name: next(available) for name in names if len(name) >= 2}
    out = []
    space = False
    for item in tokens.findall(source):
        if item.startswith('//'):
            continue
        if item.startswith('#'):
            out.append('\n' + item + '\n')
        elif item.isspace():
            space = True
            continue
        else:
            if space and out and re.fullmatch(
                r'\w\w|\+\+|--|<<|>>|&&|\|\||/\*|//', out[-1][-1] + item[0]
            ):
                out.append(' ')
            out.append(rename.get(item, item))
        space = False
    return ''.join(out).strip() + '\n'


def specialize(source):
    # The archive decoder runs the four networks in a fixed serial loop.
    source = source.replace('#ifdef _OPENMP\n#pragma omp parallel for num_threads(4)\n#endif\n', '')
    # Eliminate encoder-only blocks before minification. Match only blocks
    # ending at the same indentation in the shared header.
    source = re.sub(r'^([ ]*)if constexpr \(encoding\) \{.*?^\1\}(?: else)?',
                    '', source, flags=re.M | re.S)
    source = re.sub(r'if constexpr \(encoding\)\s+for \(.*?\)\s+raw = [^;]+;', '', source)
    source = re.sub(r'encoding \? [^;]*? : 0\)', '0)', source)
    source = re.sub(r'    static int unpack\(unsigned raw\) \{.*?\n    \}', '', source, flags=re.S)
    source = source.replace('int v = unpack(raw);', 'int v = 0;')
    source = source.replace('template <bool encoding, class Coder>', '')
    source = source.replace('template <class Coder>', '')
    source = source.replace('process<encoding>', 'process')
    if 'encoding' in source or 'unpack(' in source:
        raise ValueError('Update source specialization for the new codec layout')

    # Use the aliases in the standalone decoder. The shared header still
    # checks layout and alignment when compiling the full encoder.
    source = re.sub(r'static_assert\(.*?;', '', source)
    source = source.replace('alignas(16)', '')
    source = source.replace('std::uint32_t', 'U').replace('std::uint8_t', 'C')
    source = source.replace('unsigned char', 'C').replace('unsigned int', 'U')
    return re.sub(r'\bunsigned\b', 'U', source).replace('std::', '')


def write_entry(path):
    header = Path('codec.hpp').read_text()
    # The standalone Coder already includes the interval operations.
    header = header[header.index('struct Counts'):]
    header = header.replace('#include "files.inc"', Path('build/files.inc').read_text())
    raw = Path('build/corpus.inc').read_text()
    payload = bytes.fromhex(''.join(re.findall(r'0x([0-9a-f]{2}),', raw)))
    source = Path('source_decoder.cpp').read_text().replace('PAYLOAD_SIZE', str(len(payload)))
    source = source.replace('#include "codec.hpp"', specialize(header))
    source = compact(source)
    with ZipFile(path, 'w') as archive:
        archive.writestr(ZipInfo('d.cpp'), source, compress_type=ZIP_DEFLATED, compresslevel=9)
        # The arithmetic-coded data is already dense. Store it verbatim.
        archive.writestr(ZipInfo('d'), payload)
    print(f'{len(payload):,} coded bytes, {path.stat().st_size:,} bytes in {path}')


if __name__ == '__main__':
    write_entry(Path(sys.argv[1]))
