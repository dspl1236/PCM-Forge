#!/usr/bin/env python3
"""Draw the PCM 3.1 flash map, and how full each slot is, from an update disc.

usage: python flash_map.py <disc root> [--svg-dir DIR] [--unit LABEL=IFS1,EMR,IFS2[,FPGA] ...]

The disc's folder names are flash addresses (`ADR01C0000` holds what goes to 0x01C0000).
For every release folder (`PCM31RDW300`, `PCM31ARB400`, ...) this reads which addresses
it uses and how big each image is, and prints a markdown table. With --svg-dir it also
writes the two pictures in RELEASES.md:

  releases-flash-map.svg   the flash layouts, with the small regions enlarged
  releases-slot-fill.svg   how full the start-up, emergency and application slots are

--unit adds a release that is not on the disc, with the image sizes in bytes as given by
the image headers in a unit's flash, e.g. --unit 4.73=9299780,3792404,33414800,D_13104A.
Standard library only; reads the disc, writes nothing else.
"""
import argparse
import os
import re

MB = 1 << 20
TOP = 0x4000000                     # the 64 MB NOR
BIOSCTRL = 0x3F80000                # last 512 KB; not a disc folder
IFS1, EMR, IFS2 = 0x01C0000, 0x0BC0000, 0x0FC0000
ADDR = re.compile(r'^(ADR|FPG)([0-9A-F]{7})$')
FPGA_ID = re.compile(rb'PL_PORSCHE_PCM3\.1_9600_FPGA_([A-Z0-9_]+)')

RELEASE = {'RDW100': '1.35', 'RDW200': '2.47', 'RDW300': '3.43', 'RDW400': '4.76',
           'ARB300': '3.43 Arabic', 'ARB400': '4.76 Arabic',
           'CHN100': '1.35 China', 'CHN150': '1.51 China', 'CHN200': '2.47 China',
           'CHN250': '2.51 China', 'CHN300': '3.43 China', 'CHN350': '3.51 China',
           'CHN400': '4.76 China', 'LOW400': '4.76 LOW'}
MARKETS = ['Rest of World', 'Arabic', 'China', 'LOW']
NAMES = {0x0000000: ('Boot loader (IPL)', 'IPL'), 0x0040000: ('FPGA bitstream', 'FPGA'),
         0x0100000: ('Emergency FPGA copy', 'EM FPGA'), IFS1: ('Start-up image', 'IFS1'),
         EMR: ('Emergency', 'Emerg.'), IFS2: ('Application image', 'IFS2'),
         0x2B40000: ('Debug', 'Dbg'), 0x2E00000: ('/HBpersistence', 'HBP'),
         0x3000000: ('/HBpersistence', 'HBP'), 0x3F00000: ('Update history', 'UH'),
         BIOSCTRL: ('BIOSCTRL', 'BC')}
COLORS = {'boot': ('#B3B3B3', '#2C2C2C'), 'image': ('#9FE1CB', '#04342C'),
          'fs': ('#CECBF6', '#26215C'), 'debug': ('#AFA9EC', '#26215C')}
FULL = 97                           # slots shown this full (rounded %) are drawn in amber

STYLE = """<style>
.bg{fill:#ffffff;stroke:#d0d7de}
.h{fill:#1f2328;font:500 13px -apple-system,BlinkMacSystemFont,'Segoe UI',Helvetica,Arial,sans-serif}
.s{fill:#59636e;font:12px -apple-system,BlinkMacSystemFont,'Segoe UI',Helvetica,Arial,sans-serif}
.m{fill:#59636e;font:11px ui-monospace,SFMono-Regular,Menlo,Consolas,monospace}
.i{font:500 12px -apple-system,BlinkMacSystemFont,'Segoe UI',Helvetica,Arial,sans-serif}
.tr{fill:#eaeef2}
.tk{stroke:#8c959f;stroke-width:1}
@media (prefers-color-scheme:dark){.bg{fill:#0d1117;stroke:#30363d}.h{fill:#e6edf3}
.s,.m{fill:#9198a1}.tr{fill:#262c36}.tk{stroke:#6e7681}}
</style>"""


def esc(s):
    return s.replace('&', '&amp;').replace('<', '&lt;').replace('>', '&gt;')


def kind_of(addr):
    if addr in (0x0000000, 0x0040000, 0x0100000, BIOSCTRL):
        return 'boot'
    if addr in (IFS1, EMR, IFS2):
        return 'image'
    return 'debug' if addr == 0x2B40000 else 'fs'


def scan(root):
    """{folder key: {'slots': {addr: {file: size}}, 'fpga': build}} for every PCM31* folder."""
    out = {}
    for d in sorted(os.listdir(root)):
        head = os.path.join(root, d, 'HEADUNIT')
        if not d.startswith('PCM31') or not os.path.isdir(head):
            continue
        slots, fpga = {}, ''
        for sub in os.listdir(head):
            m = ADDR.match(sub)
            path = os.path.join(head, sub)
            if not (m and os.path.isdir(path)):
                continue
            files = {f: os.path.getsize(os.path.join(path, f)) for f in os.listdir(path)}
            slots[int(m.group(2), 16)] = files
            if m.group(1) == 'FPG':
                for f in files:
                    if '_D_FPGA' in f:
                        with open(os.path.join(path, f), 'rb') as fh:
                            hit = FPGA_ID.search(fh.read())
                        fpga = hit.group(1).decode() if hit else ''
        out[d[5:]] = {'slots': slots, 'fpga': fpga}
    return out


def ends(slots):
    starts = sorted(slots) + [BIOSCTRL]
    return {a: (starts[i + 1] if i + 1 < len(starts) else TOP) for i, a in enumerate(starts)}


def size_of(files, *names):
    for n in names:
        if n in files:
            return files[n]
    return None


def market_of(label):
    words = label.split()
    return words[1] if len(words) > 1 else 'Rest of World'


def build_rows(disc, units):
    rows = []
    for key, info in disc.items():
        slots = info['slots']
        if IFS1 not in slots or IFS2 not in slots:
            continue
        end, low = ends(slots), 'LOW' in key
        f1, fe = slots[IFS1], slots.get(EMR, {})
        emr = [n for n in sorted(fe) if n.lower().endswith('.ifs') and ('_LOW' in n) == low]
        rows.append(dict(label=RELEASE.get(key, key),
                         ifs1=size_of(f1, 'PCM3_IFS1_MOPF.ifs', 'PCM3_IFS1.ifs'),
                         ifs911=size_of(f1, 'PCM3_IFS1_MOPF_9x1.ifs', 'PCM3_IFS1_9x1.ifs'),
                         emr=fe[emr[0]] if emr else None,
                         ifs2=size_of(slots[IFS2], 'PCM3_IFS2.ifs'),
                         slot1=end[IFS1] - IFS1, slote=end[EMR] - EMR, slot2=end[IFS2] - IFS2,
                         fpga=info['fpga']))
    for spec in units:
        label, vals = spec.split('=', 1)
        v = vals.split(',')
        rows.append(dict(label=label, ifs1=int(v[0]), ifs911=None, emr=int(v[1]),
                         ifs2=int(v[2]), slot1=EMR - IFS1, slote=IFS2 - EMR,
                         slot2=0x3000000 - IFS2, fpga=v[3] if len(v) > 3 else '', unit=True))

    def order(r):
        ver = r['label'].split()[0]
        return (MARKETS.index(market_of(r['label'])) if market_of(r['label']) in MARKETS else 9,
                float(ver) if re.match(r'^\d+(\.\d+)?$', ver) else 99.0, r['label'])
    return sorted(rows, key=order)


def fmt_mb(n, slot):
    s = '%.1f' % (n / MB)
    if float(s) * MB >= slot:        # 9.97 MB of a 10 MB slot must not read as 10.0
        s = '%.2f' % (n / MB)
    return s


def fmt_pct(n, slot):
    p = 100.0 * n / slot
    return '%.1f%%' % p if p >= 99.5 else '%d%%' % int(p + 0.5)


def cell(n, slot, std):
    if n is None:
        return 'none'
    if slot != std:
        return '%s of %s MB (%s)' % (fmt_mb(n, slot), ('%g' % (slot / MB)), fmt_pct(n, slot))
    return '%s MB (%s)' % (fmt_mb(n, slot), fmt_pct(n, slot))


def markdown(rows):
    lines = ['| Release | Start-up image | 911 start-up image | Emergency image | '
             'Application image | FPGA |', '|---|---|---|---|---|---|']
    for r in rows:
        lines.append('| %s | %s | %s | %s | %s | `%s` |' % (
            r['label'], cell(r['ifs1'], r['slot1'], 0xA00000),
            cell(r['ifs911'], r['slot1'], 0xA00000), cell(r['emr'], r['slote'], 0x400000),
            cell(r['ifs2'], r['slot2'], 0x2040000), r['fpga']))
    return '\n'.join(lines)


def svg_doc(w, h, body, title, desc):
    return ('<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" viewBox="0 0 %d %d" '
            'role="img">\n<title>%s</title>\n<desc>%s</desc>\n%s\n'
            '<rect class="bg" x="0.5" y="0.5" width="%d" height="%d" rx="8"/>\n%s\n</svg>\n'
            % (w, h, w, h, esc(title), esc(desc), STYLE, w - 1, h - 1, '\n'.join(body)))


def bar(x0, x1, y, a0, a1, cuts):
    """Segments between consecutive addresses in cuts, drawn to scale between x0 and x1."""
    scale, out = (x1 - x0) / (a1 - a0), []
    for s, e in zip(cuts, cuts[1:]):
        sx, ex = x0 + (s - a0) * scale, x0 + (e - a0) * scale
        w = max(ex - sx - 2, 1)
        fill, ink = COLORS[kind_of(s)]
        out.append('<rect x="%.1f" y="%d" width="%.1f" height="34" rx="3" fill="%s"/>'
                   % (sx + 1, y, w, fill))
        full, short = NAMES.get(s, ('', ''))
        text = full if len(full) * 7 + 12 <= w else (short if len(short) * 6.5 + 6 <= w else '')
        if text:
            out.append('<text class="i" x="%.1f" y="%d" text-anchor="middle" fill="%s">%s</text>'
                       % (sx + 1 + w / 2, y + 22, ink, esc(text)))
    return out


def ticks(x0, x1, y, a0, a1, marks):
    """Address labels under a bar; a label that would touch the one before drops a row."""
    scale, out, last = (x1 - x0) / (a1 - a0), [], [-1e9, -1e9]
    for a in marks:
        x = x0 + (a - a0) * scale
        label = '0x%07X' % a
        w = len(label) * 6.7
        if x - w / 2 < x0:
            anchor, lo, hi = 'start', x, x + w
        elif x + w / 2 > x1:
            anchor, lo, hi = 'end', x - w, x
        else:
            anchor, lo, hi = 'middle', x - w / 2, x + w / 2
        row = 0 if lo > last[0] + 6 else 1
        last[row] = hi
        out.append('<line class="tk" x1="%.1f" y1="%d" x2="%.1f" y2="%d"/>'
                   % (x, y, x, y + 5 + row * 13))
        out.append('<text class="m" x="%.1f" y="%d" text-anchor="%s">%s</text>'
                   % (x, y + 16 + row * 13, anchor, label))
    return out


def layout_label(labels):
    vers = sorted({float(l.split()[0]) for l in labels})
    span = '%.2f' % vers[0] if len(vers) == 1 else '%.2f to %.2f' % (vers[0], vers[-1])
    found = {market_of(l) for l in labels}
    return '%s: %s' % (span, ', '.join(m for m in MARKETS if m in found))


def svg_map(disc):
    groups = {}
    for key, info in disc.items():
        groups.setdefault(tuple(sorted(info['slots'])), []).append(RELEASE.get(key, key))
    L, R, body, y = 20, 840, [], 14
    for cuts, labels in sorted(groups.items(), key=lambda kv: -len(kv[1])):
        body.append('<text class="h" x="%d" y="%d">%s</text>' % (L, y + 14, esc(layout_label(labels))))
        allcuts = list(cuts) + [BIOSCTRL, TOP]
        body += bar(L, R, y + 22, 0, TOP, allcuts)
        marks = [a for a in allcuts if a not in (0x0040000, 0x0100000, BIOSCTRL)]
        body += ticks(L, R, y + 56, 0, TOP, marks)
        y += 104
    body.append('<text class="h" x="%d" y="%d">First 1.75 MB, enlarged</text>' % (L, y + 14))
    body.append('<text class="h" x="%d" y="%d">Last 1 MB, enlarged</text>' % (520, y + 14))
    low = [0x0000000, 0x0040000, 0x0100000, IFS1]
    high = [0x3F00000, BIOSCTRL, TOP]
    body += bar(L, 500, y + 22, 0, IFS1, low) + ticks(L, 500, y + 56, 0, IFS1, low)
    body += bar(520, R, y + 22, 0x3F00000, TOP, high) + ticks(520, R, y + 56, 0x3F00000, TOP, high)
    y += 104
    x = L
    for kind, text in (('boot', 'Boot loader, FPGA copies, BIOSCTRL'), ('image', 'Software images'),
                       ('fs', 'Flash filesystems'), ('debug', 'LOW debug filesystem')):
        body.append('<rect x="%d" y="%d" width="10" height="10" rx="2" fill="%s"/>'
                    % (x, y + 2, COLORS[kind][0]))
        body.append('<text class="s" x="%d" y="%d">%s</text>' % (x + 15, y + 11, esc(text)))
        x += 15 + len(text) * 6.4 + 22
    h = y + 26
    return svg_doc(860, h, body, 'PCM 3.1 flash layouts',
                   'The 64 MB flash of the PCM 3.1 drawn to scale: boot loader and FPGA copies, '
                   'start-up, emergency and application image slots, and the flash filesystems, '
                   'for each layout found on the update disc.')


def svg_fill(rows):
    cols = [(140, 'ifs1', 'slot1', 'Start-up · 10 MB'), (350, 'emr', 'slote', 'Emergency · 4 MB'),
            (560, 'ifs2', 'slot2', 'Application · 32.25 MB')]
    MW, body = 190, []
    for x, _k, _s, title in cols:
        body.append('<text class="h" x="%d" y="30">%s</text>' % (x, esc(title)))
    body.append('<text class="h" x="770" y="30">FPGA</text>')
    y, group = 40, None
    for r in rows:
        g = 'Rest of World' if market_of(r['label']) == 'Rest of World' else 'Arabic, China and LOW'
        if g != group:
            group = g
            body.append('<text class="s" x="20" y="%d">%s</text>' % (y + 20, esc(g)))
            y += 30
        body.append('<text class="h" x="20" y="%d">%s</text>' % (y + 11, esc(r['label'])))
        for x, k, sk, _t in cols:
            n, slot = r[k], r[sk]
            body.append('<rect class="tr" x="%d" y="%d" width="%d" height="8" rx="4"/>' % (x, y + 3, MW))
            if n is None:
                continue
            frac = min(n / slot, 1.0)
            body.append('<rect x="%d" y="%d" width="%.1f" height="8" rx="4" fill="%s"/>'
                        % (x, y + 3, MW * frac,
                           '#BA7517' if int(100.0 * n / slot + 0.5) >= FULL else '#1D9E75'))
            if slot != {'ifs1': 0xA00000, 'emr': 0x400000, 'ifs2': 0x2040000}[k]:
                text = '%s of %g MB · %s' % (fmt_mb(n, slot), slot / MB, fmt_pct(n, slot))
            else:
                text = '%s MB · %s' % (fmt_mb(n, slot), fmt_pct(n, slot))
            if k == 'ifs1' and r['ifs911']:
                text += ' (911 %s)' % fmt_pct(r['ifs911'], slot)
            body.append('<text class="s" x="%d" y="%d">%s</text>' % (x, y + 27, esc(text)))
        body.append('<text class="m" x="770" y="%d">%s</text>' % (y + 11, esc(r['fpga'])))
        y += 42
    y += 6
    body.append('<rect x="20" y="%d" width="10" height="10" rx="2" fill="#1D9E75"/>' % y)
    body.append('<text class="s" x="35" y="%d">Image size</text>' % (y + 9))
    body.append('<rect x="120" y="%d" width="10" height="10" rx="2" fill="#BA7517"/>' % y)
    body.append('<text class="s" x="135" y="%d">97%% or more of its slot</text>' % (y + 9))
    if any(r.get('unit') for r in rows):
        names = ', '.join(r['label'] for r in rows if r.get('unit'))
        body.append('<text class="s" x="320" y="%d">%s: not on the disc, sizes from units\' flash</text>'
                    % (y + 9, esc(names)))
    return svg_doc(860, y + 26, body, 'How full each PCM 3.1 flash slot is',
                   'For every release and market on the update disc: the start-up, emergency '
                   'and application image sizes against their flash slots, and the FPGA build.')


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('disc', help='disc root holding the PCM31* folders')
    ap.add_argument('--svg-dir', help='write releases-flash-map.svg and releases-slot-fill.svg here')
    ap.add_argument('--unit', action='append', default=[], metavar='LABEL=IFS1,EMR,IFS2[,FPGA]',
                    help='a release that is not on the disc (sizes in bytes)')
    a = ap.parse_args()
    disc = scan(a.disc)
    rows = build_rows(disc, a.unit)
    print(markdown(rows))
    if a.svg_dir:
        for name, text in (('releases-flash-map.svg', svg_map(disc)),
                           ('releases-slot-fill.svg', svg_fill(rows))):
            with open(os.path.join(a.svg_dir, name), 'w', encoding='utf-8', newline='\n') as f:
                f.write(text)
            print('wrote', os.path.join(a.svg_dir, name))


if __name__ == '__main__':
    main()
