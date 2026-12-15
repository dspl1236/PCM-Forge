"""What each PCM 3.1 update definition (*.def) installs on each hardware ID.

    python def_matrix.py DEF_FOLDER [--json OUT.json] [--md OUT.md]

Reads every *.def in DEF_FOLDER (the root of Porsche's update disc, or a folder of copies;
the discs themselves are not in this repo) and prints, per release and hardware ID, the
module versions and the files that matter for telling variants apart: the IFS1 build,
the emergency image, the I/O-controller firmware and the FPGA bitstreams.

A .def is a plain-text tree:

    # PAG_UpdateCD_FeldUpdate_0114181A
    DISCID = 28-APR-2014-R;
    SYSTEMRELEASEID = PCM31_V343_RDW;
    CONTENTS
    {
       PCMS01XX0920=                      <- hardware ID
       {
          REQUIREDNAVDB=...;
          PCM31EMR0110196E=               <- module name + 8-character version
          {
             CRCFILE=...; BASEDIR=...;
             FILES=
             {
                .\\ADR0BC0000\\PCM31_Emergency.ifs;   <- ADRxxxxxxx = flash address
             };
          };
       };
    };

A module version is a build date: `01` + year + ISO week + weekday (1 = Monday) + a
variant letter. `0114181A` = Monday 2014-04-28, which is the 3.43 disc's DISCID
(28-APR-2014) and the build time in its IFS1's version.txt; `0115245A` = Friday
2015-06-12, the 4.76 disc's. The same number on two releases therefore means "built the
same day", not "same software": 1.35 and 2.47 both ship APP 0114183A.

Stdlib only. Read-only: nothing is written except the --json / --md outputs.
"""
import argparse
import datetime
import json
import os
import re
import sys

VERSIONED = re.compile(r'^(?P<name>[A-Z][A-Z0-9_]*?)(?P<ver>\d{6}[0-9A-Z]{2})$')
BUILD = re.compile(r'^01(\d\d)(\d\d)([1-7])[0-9A-Z]$')


def build_date(version):
    """'0114181A' -> datetime.date(2014, 4, 28), or None when it is not a build date."""
    m = BUILD.match(version or '')
    if not m:
        return None
    try:
        return datetime.date.fromisocalendar(2000 + int(m.group(1)), int(m.group(2)),
                                             int(m.group(3)))
    except ValueError:
        return None
SHORT = {'PCM31APP': 'APP', 'PCM31EMR': 'EMR', 'PCM31IOC': 'IOC', 'PCM31HDD': 'HDD',
         'PCM31CFG': 'CFG', 'HDDCHECK': 'HDDCHECK'}


def parse(path):
    """One .def -> {header, keys, devices: {hwid: {keys, modules: {name: {...}}}}}."""
    text = open(path, 'rb').read().decode('latin-1').replace('\r', '')
    out = {'file': os.path.basename(path), 'header': None, 'keys': {}, 'devices': {}}
    stack = []          # open blocks: [kind, name, dict]
    pending = None
    for raw in text.split('\n'):
        s = raw.strip()
        if not s:
            continue
        if s.startswith('#'):
            if out['header'] is None:
                out['header'] = s.lstrip('#').strip()
            continue
        if s == '{':
            depth = len(stack)
            if pending == 'CONTENTS' or depth == 0:
                block = {}
                stack.append(['contents', pending, block])
            elif depth == 1:
                block = {'keys': {}, 'modules': {}}
                out['devices'][pending] = block
                stack.append(['device', pending, block])
            elif pending == 'FILES':
                block = []
                stack[-1][2]['files'] = block
                stack.append(['files', pending, block])
            else:
                m = VERSIONED.match(pending or '')
                block = {'name': m.group('name') if m else pending,
                         'version': m.group('ver') if m else '', 'keys': {}, 'files': []}
                if stack[-1][0] == 'device':          # a module of this hardware ID
                    stack[-1][2]['modules'][pending] = block
                stack.append(['module', pending, block])
            pending = None
        elif s in ('};', '}'):
            if stack:
                stack.pop()
        elif s.endswith('=') or s == 'CONTENTS':
            pending = s.rstrip('=').strip()
        elif s.endswith(';'):
            body = s[:-1].strip()
            top = stack[-1] if stack else None
            if top and top[0] == 'files':
                top[2].append(body)
            elif '=' in body:
                k, v = (x.strip() for x in body.split('=', 1))
                if top is None:
                    out['keys'][k] = v
                elif top[0] in ('device', 'module'):
                    top[2]['keys'][k] = v
    return out


def folder_file(files, folder):
    """The file under .\\FOLDER\\ in a module's list (first one), or ''."""
    for f in files:
        parts = [p for p in f.replace('/', '\\').split('\\') if p not in ('', '.')]
        if len(parts) >= 2 and parts[0].upper() == folder.upper():
            return '\\'.join(parts[1:])
    return ''


def summary(device):
    """The parts of one hardware ID's entry that tell the variants apart."""
    row = {}
    for full, mod in device['modules'].items():
        short = SHORT.get(mod['name'], mod['name'])
        row[short] = mod['version'] or full
        files = mod['files']
        if mod['name'] == 'PCM31APP':
            base = [p for p in mod['keys'].get('BASEDIR', '').split('\\') if p]
            row['Folder'] = base[0] if base else ''     # which release folder it installs from
            row['IFS1'] = folder_file(files, 'ADR01C0000')
            row['IFS2'] = folder_file(files, 'ADR0FC0000')
        elif mod['name'] == 'PCM31EMR':
            row['Emergency'] = folder_file(files, 'ADR0BC0000')
            row['EM FPGA'] = folder_file(files, 'ADR0100000')
        elif mod['name'] == 'PCM31IOC':
            ioc = [f for f in files if '\\IOC' in f.upper() and f.lower().endswith('.bin')]
            row['IOC file'] = ioc[0].lstrip('.\\') if ioc else ''
            row['FPGA'] = folder_file(files, 'FPG0040000') or row.get('FPGA', '')
        elif mod['name'] == 'HDDCHECK':
            fp = folder_file(files, 'FPG0040000')
            if fp and not row.get('FPGA'):
                row['FPGA'] = fp + ' (in HDDCHECK)'
    return row


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('folder')
    ap.add_argument('--json')
    ap.add_argument('--md')
    a = ap.parse_args(argv)
    defs = sorted(f for f in os.listdir(a.folder) if f.lower().endswith('.def'))
    result = []
    for name in defs:
        d = parse(os.path.join(a.folder, name))
        d['rows'] = {hw: summary(dev) for hw, dev in d['devices'].items()}
        result.append(d)
    if a.json:
        with open(a.json, 'w', encoding='utf-8') as f:
            json.dump(result, f, indent=1)
    cols = ['Folder', 'APP', 'IFS1', 'EMR', 'Emergency', 'EM FPGA', 'IOC', 'IOC file', 'FPGA',
            'HDD', 'CFG', 'HDDCHECK']
    lines = []
    for d in result:
        lines.append('### %s: %s (%s, disc ID %s)' % (
            d['file'], d['keys'].get('SYSTEMRELEASEID', '?'), d['header'] or '?',
            d['keys'].get('DISCID', '?')))
        lines.append('')
        lines.append('| Hardware ID | ' + ' | '.join(cols) + ' |')
        lines.append('|' + '---|' * (len(cols) + 1))
        for hw, row in d['rows'].items():
            lines.append('| `%s` | ' % hw + ' | '.join(
                ('`%s`' % row[c]) if row.get(c) else '' for c in cols) + ' |')
        lines.append('')
    built = {}                                  # every module version -> where it appears
    for d in result:
        for dev in d['devices'].values():
            for mod in dev['modules'].values():
                if mod['version']:
                    built.setdefault((mod['version'], mod['name']), set()).add(
                        d['keys'].get('SYSTEMRELEASEID', d['file']))
    rows = {}                                   # one row per version + release set
    for (ver, name), rels in built.items():
        rows.setdefault((ver, tuple(sorted(rels))), []).append(SHORT.get(name, name))
    lines += ['### Build dates', '', '| Version | Built | Modules | Releases |', '|---|---|---|---|']
    for (ver, rels), mods in sorted(rows.items(), key=lambda kv: (str(build_date(kv[0][0])), kv[0])):
        day = build_date(ver)
        lines.append('| `%s` | %s | %s | %s |' % (
            ver, day.strftime('%a %Y-%m-%d') if day else '?', ', '.join(sorted(mods)),
            ', '.join(rels)))
    lines.append('')
    md = '\n'.join(lines)
    if a.md:
        with open(a.md, 'w', encoding='utf-8') as f:
            f.write(md + '\n')
    else:
        sys.stdout.write(md + '\n')
    return 0


if __name__ == '__main__':
    sys.exit(main())
