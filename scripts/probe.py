"""Writes src/varies.h from the output of: procs-test <programs> --varies [group]
usage: python scripts/probe.py log [log ...]"""
import sys

rows = {}
for name in sys.argv[1:]:
    for line in open(name, encoding='utf-8', errors='replace'):
        if line.startswith('V|'):
            _, key, bits = line.strip().split('|')
            rows[key] = int(bits)
text = ['// Which knobs take an envelope. Written by scripts/probe.py from procs-test --varies.',
        '#pragma once', '', 'namespace cdp {', '', 'struct Vary {', '    const char *key;',
        '    unsigned long long knobs;', '};', 'const Vary kVaries[] = {']
text += ['    {"%s", %dull},' % (k, v) for k, v in sorted(rows.items())]
text += ['    {"", 0}};', '', '} // namespace cdp', '']
open('src/varies.h', 'w').write('\n'.join(text))
print(len(rows), 'processes,', sum(bin(v).count('1') for v in rows.values()), 'knobs')
