"""Build a self-contained C++ decoder and its only input."""

import hashlib
import json
import re
import sys
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

# Tokenize the subset used in the decoder. Keep directives and quoted text
# intact. An identifier preceded by a digit can be part of a numeric literal.
TOKENS = re.compile(
    r'//[^\n]*|\#[^\n]*|"(?:[^"\\]|\\.)*"|\'(?:[^\'\\]|\\.)*\'|'
    r'\s+|\w+|.'
)
JOINED = re.compile(r'\w\w|\+\+|--|<<|>>|&&|\|\||/\*|//')


def minify(source):
    parts = []
    space = False
    for item in TOKENS.findall(source):
        if item.startswith('//'):
            continue
        if item.isspace():
            space = True
            continue
        if item.startswith('#'):
            parts.extend(('\n', item, '\n'))
        else:
            if space and parts and JOINED.fullmatch(parts[-1][-1] + item[0]):
                parts.append(' ')
            parts.append(item)
        space = False
    return re.sub(r'\n+', '\n', ''.join(parts).strip()) + '\n'


def digest(text):
    return hashlib.sha256(text.encode('ascii')).hexdigest()


def abbreviate(source, plan):
    # Local variables can share a spelling in disjoint scopes. The map
    # contains either one alias per identifier or aliases in occurrence
    # order. Only apply it to the precise translation unit it was tuned on.
    if digest(source) != plan['source']:
        print('Decoder changed. Skipping tuned identifiers.', file=sys.stderr)
        return source
    symbols = plan['symbols']
    local = {k: iter(v.split()) for k, v in symbols.items() if ' ' in v}
    parts = [next(local[t]) if t in local else symbols.get(t, t)
             for t in TOKENS.findall(source)]
    # Token replacements found by the tuner. Each one was accepted only
    # after GCC produced the same executable.
    for index, replacement in plan.get('edits', []):
        parts[index] = replacement
    text = ''.join(parts)
    if digest(text) != plan['packed']:
        raise ValueError('Unexpected decoder after applying the identifier table')
    return text


def decimal(match):
    # Decimal constants greater than INT_MAX need an explicit unsigned
    # suffix to retain the 32-bit wraparound of the hexadecimal spelling.
    value = int(match[1], 16)
    suffix = 'u' if match[0].endswith('u') or value > 2147483647 else ''
    return str(value) + suffix


def specialize(source):
    # The complete header shares one implementation between both directions.
    # Remove encoder-only blocks ending at the same indentation as the if.
    source = re.sub(r'//[^\n]*', '', source)
    source = re.sub(r'^([ ]*)if constexpr \(encoding\) \{.*?^\1\}(?: else)?',
                    '', source, flags=re.M | re.S)
    source = re.sub(r'if constexpr \(encoding\)\s+for \(.*?\)\s+raw = [^;]+;', '', source)
    source = re.sub(r'    static int unpack\(unsigned raw\) \{.*?\n    \}', '', source, flags=re.S)
    source = source.replace('int v = unpack(raw);', '').replace('v = value(lo);', 'int v = value(lo);')
    source = re.sub(r'template <(?:bool encoding, )?class Coder>\s*', '', source)
    source = source.replace('process<encoding>', 'process')
    source = re.sub(r'static_assert\(.*?;', '', source)
    source = source.replace('alignas(16)', '')
    source = source.replace('std::uint32_t', 'U').replace('std::uint8_t', 'C')
    source = source.replace('unsigned char', 'C').replace('unsigned int', 'U')
    source = re.sub(r'\bunsigned\b', 'U', source).replace('std::', '')

    # The standalone decoder has a single global Coder. Only the encoder
    # needs the target bit, raw sample or input byte at the call site.
    source = re.sub(r'(?:model|geo)\.process\(coder, [^)]*\)',
                    lambda m: m[0].split('(')[0] + '()', source)
    source = re.sub(r'process\(Coder &coder, U (?:raw|input = 0)\)', 'process()', source)
    source = source.replace('Coder &coder, ', '').replace('coder, ', '')
    source = source.replace('input = remap(input);', '')
    source = source.replace('bit(p0, v > value(mid))', 'bit(p0)')
    source = source.replace('bit(p0, (input >> s) & 1)', 'bit(p0)')
    source = source.replace('65535), value);', '65535));')
    source = source.replace('U section, U value)', 'U section)')
    source = re.sub(r',\s*marker != 0\)\)', '))', source)
    source = re.sub(r'\),\s*\(marker - 1\) >> k & 1\);', '));', source)
    source = re.sub(r'^ +U (?:raw|w|marker) = 0;\n', '', source, flags=re.M)
    if re.search(r'\b(?:encoding|input|raw|unpack|marker|Coder)\b', source):
        raise ValueError('Update the decoder specialization for the new codec layout')

    # Each model is a singleton with static storage. It starts zeroed.
    # Free the old recurrent rows when switching to binary input. Other
    # allocations live for the entire lifetime of the standalone program.
    source = re.sub(r'^ +~(?:Model|RNN)\(\) \{ delete\[\] \w+; \}', '', source, flags=re.M)
    source = source.replace('if (rows) {\n            delete[] rows;\n            rows = nullptr;',
                            '{\n            delete[] rows;')
    source = source.replace('Row *rows = nullptr;', 'Row *rows;')
    source = re.sub(r'^    (?:U|bool|int) (?:pos |clean\[|lower4 |skip |cursor |header |tokens |'
                    r'prev2line |after\[|target |pic |fields |limit |active\[|pool\[|t )[^;]+;',
                    lambda m: re.sub(r' = (?:0|\{\}|false)', '', m[0]), source, flags=re.M)
    source = re.sub(r'^static (Model model|Breaks breaks);', r'\1;', source, flags=re.M)
    source = re.sub(r'constexpr U corpus_size\(\) \{.*?\n\}', 'constexpr U fileBytes = 3141622;',
                    source, flags=re.S)
    source = source.replace('corpus_size()', 'fileBytes')
    # A constant in the directive keeps it independent of renaming.
    # Train four byte predictors in parallel and use two threads for images.
    source = re.sub(r'#ifdef _OPENMP\n(#pragma omp [^\n]+)\n#endif', r'\1', source)
    source = source.replace('num_threads(networks)', 'num_threads(4)')
    return source


def generate(length):
    header = Path('codec.hpp').read_text()
    header = header[header.index('struct Counts'):]
    header = header.replace('#include "files.inc"', Path('build/files.inc').read_text())
    source = Path('source_decoder.cpp').read_text().replace('PAYLOAD_SIZE', str(length))
    source = source.replace('corpus_size()', 'fileBytes')
    return source.replace('#include "codec.hpp"', specialize(header))


def spelling(s, zero='0'):
    s = re.sub(r'\b0x([0-9a-fA-F]+)u?\b', decimal, s)
    s = re.sub(r'\b0\.(?=\d)', '.', s)
    s = s.replace('return false;', 'return 0;').replace('return true;', 'return 1;')
    s = s.replace('=false;', '=0;').replace('=true;', '=1;')
    if zero == '{}':
        s = s.replace('return 0;', 'return{};')
    # Qualifiers that do not change the single translation unit's behavior.
    s = re.sub(r'\binline |alignas\(\d+\)', '', s)
    s = re.sub(r'\b(?:nullptr|false)\b', '0', s)
    s = re.sub(r'\btrue\b', '1', s)
    s = re.sub(r'\bconst (?=(?:float|U|Frame|bool|int|void) ?\*?)', '', s)
    s = s.replace('const auto&history', 'auto&history').replace(')const{', '){')
    s = re.sub(r'(?<![\w ])constexpr (?=(?:U|int) \w+\[)', '', s)
    s = re.sub(r'(?<![\w ])constexpr (?=(?:U|int) \w+=)', 'const ', s)
    s = re.sub(r'static (?=(?:float tanh1|float sig|void forward_mat|int quant)\()', '', s)
    return s


def write_entry(path):
    raw = Path('build/corpus.inc').read_text()
    payload = bytes.fromhex(''.join(re.findall(r'0x([0-9a-f]{2}),', raw)))
    plan = json.loads(Path('decoder_names.json').read_text())
    source = spelling(minify(generate(len(payload))), plan['zero'])
    text = abbreviate(source, plan)
    with ZipFile(path, 'w') as archive:
        archive.writestr(ZipInfo('d.cpp'), text, compress_type=ZIP_DEFLATED, compresslevel=9)
        archive.writestr(ZipInfo('d'), payload)
    print(f'{len(payload):,} coded bytes, {path.stat().st_size:,} bytes in {path}')


if __name__ == '__main__':
    write_entry(Path(sys.argv[1]))
