"""Every shell script a PCM-Forge stick runs on the PCM calls only commands the PCM has.

The PCM 3.1's shell is QNX 6.3's pdksh with a small set of tools. Which tools exist was read from
Porsche's four update discs (software 1.35, 2.47, 3.43 and 4.76) and checked against a live 3.43
unit, folder by folder. Stick scripts run with the PATH the firmware's boot script sets, the same
on all four versions:

    .:/proc/boot:/bin:/sbin:/usr/bin:/usr/sbin:/HBbin:/HBproject:/mnt/data/tools

The firmware's own folders are always there. /mnt/data/tools comes from the update disc's drive
section, so it is missing on units without a drive (and on a blank or rebuilt drive).

The rules this file checks:
- A command missing on every version (MISSING) or on some versions (NOT_EVERYWHERE) may only be
  called with its errors sent to /dev/null, so a missing command is silent and its caller copes
  (``date ... 2>/dev/null || echo nodate``, ``sync 2>/dev/null``). Anything else fails: on the
  PCM it prints "not found" and the step does nothing (``| tail -25`` left the USB Ethernet
  driver log empty on 1.35-3.43; ``netstat`` put "not found" lines in the System Info report).
- A tool that only the drive has (DRIVE_ONLY) must send its errors somewhere (``2>/dev/null`` or
  ``2>&1`` into a log), because a unit without a drive has none of them.
- What no PCM has but forgebox has comes from forgebox: every stick carries bin/forgebox, its run.sh
  copies it to RAM, and the scripts call it as ``"$FB" APPLET`` (``FB=:`` without it, which does
  nothing). The applet must be one forgebox has (tools/sh4-toolchain/forgebox.c).
"""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parents[1]

# On no PCM 3.1 version at all (1.35, 2.47, 3.43, 4.76).
MISSING = {
    "head", "awk", "cut", "wc", "sort", "uniq", "tr", "cmp", "md5", "cksum", "od", "date", "xargs",
    "uname", "netstat", "sync", "dd", "expr", "basename", "dirname", "printf", "tee", "rmdir", "env",
    "seq", "strings", "file", "nc", "telnet", "ftp", "ps", "killall", "reboot", "nawk", "gawk",
    "md5sum", "sha1sum", "sha256sum", "stat", "readlink", "realpath", "mktemp", "timeout",
}
# On some versions only.
NOT_EVERYWHERE = {
    "tail": "4.76 only",
    "shutdown": "not on 4.76",
    "park": "not on 4.76",
    "shmalloc": "not on 1.35",
    "fpgaInfo": "1.35-3.43 drives only",
}
# Only on the drive (/mnt/data/tools); df, du, hogs, motif, showmem and use are in the firmware on
# 4.76, but on the drive on 1.35-3.43.
DRIVE_ONLY = {
    "find", "which", "vi", "ping", "fdisk", "dinit", "mkqnx6fs", "chkqnx6fs", "persdump2",
    "sqlite_console", "qdbc", "mmecli", "mmexplore", "taco", "hbhogs", "ipgrabber", "flashinfo",
    "showmetadata", "upd_history_reader", "NavigationNdrInfo", "rootblk_shle",
    "df", "du", "hogs", "motif", "showmem", "use",
}

# forgebox's applets, from its source: what "$FB" APPLET can call
_FB_SRC = (REPO / "tools" / "sh4-toolchain" / "forgebox.c").read_text(encoding="utf-8")
_FB_TABLE = _FB_SRC[_FB_SRC.index("static const applet_t applets[] = {"):]
APPLETS = set(re.findall(r'\{\s*"(\w+)",\s*ap_', _FB_TABLE[:_FB_TABLE.index("};")]))
# forgebox's own options, which a script may ask too: which applets this copy has, its version
FB_OPTIONS = {"--list", "--version"}
assert all(o in _FB_SRC for o in FB_OPTIONS)
# A call to forgebox, standing as a word of its own: "$FB", $FB, "$FORGEBOX" or "${TMPD}/forgebox".
# _strip turns it into FB_WORD, which no list holds; the word after it is the applet.
FB_CALL = re.compile(r'(?<![^\s;|&(])(?:"\$\{?(?:FB|FORGEBOX)\}?"|\$(?:FB|FORGEBOX)\b|"\$\{TMPD\}/forgebox")(?=\s|$)')
FB_WORD = "FORGEBOX_CALL"

# a case branch's patterns at the start of a line or after ';;': 'tail)', 'a|b)', '*)', '"x")'
CASE_LABEL = re.compile(r"^\s*\(?\s*[^\s()|;&<>]*(?:\s*\|\s*[^\s()|;&<>]*)*\s*\)(?!\))")

KEYWORDS = {"if", "then", "elif", "else", "while", "until", "do", "!", "time", "{", "}", "exec",
            "nice", "command"}


def _strip(line):
    """Drop comments and quoted text; keep the bodies of $(...) and `...` as commands."""
    line = re.sub(r"\$\(\([^()]*(\([^()]*\)[^()]*)*\)\)", " 0 ", line)   # $((arithmetic))
    line = FB_CALL.sub(" %s " % FB_WORD, line)                         # "$FB" APPLET
    out, i, q = [], 0, None
    while i < len(line):
        c = line[i]
        if q == "'":
            if c == "'":
                q = None
            i += 1
            continue
        if q == '"':
            if c == "\\":
                i += 2
                continue
            if c == '"':
                q = None
                out.append(" ")
                i += 1
                continue
            if line.startswith("$(", i):
                depth, j = 1, i + 2
                while j < len(line) and depth:
                    depth += {"(": 1, ")": -1}.get(line[j], 0)
                    j += 1
                out.append(" ; " + _strip(line[i + 2:j - 1]) + " ; ")
                i = j
                continue
            if c == "`":
                j = line.find("`", i + 1)
                j = len(line) if j < 0 else j
                out.append(" ; " + _strip(line[i + 1:j]) + " ; ")
                i = j + 1
                continue
            i += 1
            continue
        if c in "'\"":
            q = c
            out.append(" ")
            i += 1
            continue
        if c == "#" and (i == 0 or line[i - 1] in " \t;|&("):
            break
        if c == "\\":
            out.append(" ")
            i += 2
            continue
        out.append(c)
        i += 1
    return "".join(out)


def simple_commands(text):
    """(line number, first word, the simple command's text) for each simple command in a script.

    Heredoc bodies are skipped. Splits on ; | || && & ( ) and the shell's keywords."""
    lines = text.replace("\r", "").split("\n")
    out, i, cont, start = [], 0, "", 0
    while i < len(lines):
        raw = lines[i]
        if not cont:
            start = i + 1
        line = cont + raw
        i += 1
        if line.rstrip().endswith("\\") and not line.lstrip().startswith("#"):
            cont = line.rstrip()[:-1] + " "
            continue
        cont = ""
        s = _strip(line)
        hd = re.search(r"<<-?\s*\\?(\w+)", s)
        if hd:                                    # skip the heredoc body
            end = hd.group(1)
            while i < len(lines) and lines[i].strip() != end:
                i += 1
            i += 1
        s = s.replace("$(", " ; ").replace("`", " ; ")
        s = re.sub(r">&", ">\x00", s)            # 2>&1 and >&2 are redirections, not '&'
        segs = []
        for part in s.split(";;"):
            part = CASE_LABEL.sub(" ", part)      # 'tail)' or 'date|sync)' at a case branch
            segs += re.split(r"\|\||&&|[;|&(){}]", part)
        for seg in segs:
            seg = seg.replace("\x00", "&")
            words = seg.split()
            while words and (words[0] in KEYWORDS or re.match(r"^[A-Za-z_][A-Za-z0-9_]*=", words[0])):
                words = words[1:]
            if not words or words[0] in ("for", "case", "select", "in", "esac", "done", "fi"):
                continue
            w = words[0]
            if w.endswith(")"):                  # a case label
                continue
            out.append((start, w, seg.strip()))
    return out


def problems(text):
    """The calls in a script that break on some PCM 3.1 version, as 'line: why'."""
    bad = []
    for n, w, seg in simple_commands(text):
        quiet = re.search(r"2>\s*/dev/null", seg)
        if w == FB_WORD:
            words = seg.split()
            k = words.index(FB_WORD) + 1
            app = words[k] if k < len(words) else ""
            if app not in APPLETS | FB_OPTIONS:
                bad.append(f"{n}: forgebox has no applet {app!r}: {seg[:80]}")
        elif w in MISSING and not quiet:
            bad.append(f"{n}: {w} is on no PCM 3.1 version: {seg[:80]}")
        elif w in NOT_EVERYWHERE and not quiet:
            bad.append(f"{n}: {w} is {NOT_EVERYWHERE[w]}: {seg[:80]}")
        elif w in DRIVE_ONLY and not (quiet or re.search(r"2>&1", seg)):
            bad.append(f"{n}: {w} is only on the drive; send its errors somewhere: {seg[:80]}")
    return bad


SCRIPTS = sorted([*(REPO / "payloads").glob("*.sh"), *(REPO / "modules").glob("*/scripts/*.sh")])


@pytest.mark.parametrize("path", SCRIPTS, ids=lambda p: p.relative_to(REPO).as_posix())
def test_script_calls_only_commands_every_pcm_has(path):
    assert problems(path.read_text(encoding="utf-8")) == []


NODE = shutil.which("node")


@pytest.mark.skipif(NODE is None, reason="node is not installed")
def test_toolkit_run_sh_calls_only_commands_every_pcm_has():
    import json
    mods = list(json.loads((REPO / "docs" / "app" / "manifest.json").read_text(encoding="utf-8"))["modules"])
    out = subprocess.run([NODE, str(REPO / "tests" / "gen_toolkit_runsh.js"), str(REPO / "docs" / "index.html"),
                          str(REPO / "docs" / "app" / "manifest.json"), ",".join(mods)],
                         capture_output=True, text=True, encoding="utf-8", check=True).stdout
    assert "forge_splash3" in out and "export FORGEBOX" in out
    assert problems(out) == []
    assert bare_calls_forgebox_has(out) == []


def bare_calls_forgebox_has(text):
    """Calls to a command no PCM has (so it does nothing on any of them) that forgebox has."""
    return [f"{n}: {w} is on no PCM 3.1 version: call \"$FB\" {w}" for n, w, _seg in simple_commands(text)
            if w in MISSING and w in APPLETS]


@pytest.mark.parametrize("path", SCRIPTS, ids=lambda p: p.relative_to(REPO).as_posix())
def test_script_gets_what_no_pcm_has_from_forgebox(path):
    assert bare_calls_forgebox_has(path.read_text(encoding="utf-8")) == []


def test_the_scripts_use_forgebox():
    used = set()
    for path in SCRIPTS:
        for _n, w, seg in simple_commands(path.read_text(encoding="utf-8")):
            if w == FB_WORD:
                words = seg.split()
                used.add(words[words.index(FB_WORD) + 1])
    # run.sh checks that it runs; the stamps on reports and backups; sync after writing; checksums
    # and System Info: --list (does this copy have smart?), then smart under timeout
    assert {"basename", "date", "sync", "md5sum", "timeout", "--list"} <= used <= APPLETS | FB_OPTIONS
    assert len(APPLETS) == 27 and {"reboot", "tail", "head", "sha256sum", "smart"} <= APPLETS


# --- the checker itself ---

@pytest.mark.parametrize("text", [
    'x=$(date +%Y%m%d)',
    'sloginfo | grep asix | tail -25',
    'netstat -rn >> "$LOG" 2>&1',
    'echo "a" | cut -d: -f1',
    'if [ -f x ]; then sync; fi',
    'N=`wc -l < f`',
    'echo "count: $(sort f | uniq | head -1)"',
    'df -k /HBpersistence | sed -n 2p',
    '"$FB" tial -3 f',
    'TS=$("$FB" dat +%Y 2>/dev/null)',
    'x=$("${TMPD}/forgebox" basenam /a/b)',
    '"$FB"',
])
def test_checker_finds(text):
    assert problems(text)


@pytest.mark.parametrize("text", [
    'DTSTAMP=$(date +%Y%m%d_%H%M%S 2>/dev/null || echo nodate)',
    'sync 2>/dev/null',
    'echo "tail and head are not on the PCM"',
    '# head -5 is not used',
    "grep -c '' f; sed -n '$p' f",
    'case "$MODE" in\n  tail) echo t ;;\n  date|sync) echo d ;;\nesac',
    'cat > f <<EOF\nhead -5\ndate\nEOF\necho done',
    'n=$((n - 24)); [ "$n" -gt 25 ] && s=$((n - 24))',
    'set -- $(df -k $P 2>/dev/null | sed -n \'$p\')',
    'df -k >> "$LOG" 2>&1',
    '/HBpersistence/QNXTools/cksum f',
    'for B in date sync head; do echo $B; done',
    '"$FB" sync',
    '$FB tail -3 f',
    'TS=$("$FB" date +%Y%m%d_%H%M%S 2>/dev/null); [ -n "$TS" ] || TS=nodate',
    'FB=:; [ -x "$FORGEBOX" ] && FB="$FORGEBOX"',
    '[ "$("${TMPD}/forgebox" basename /x/ok 2>/dev/null)" = ok ]',
    'echo "log -- $("$FB" date 2>/dev/null)" > "$LOG"',
    'if [ "$SUMS" = md5 ]; then "$FB" md5sum "$@"; else "$CKSUM" "$@"; fi',
    'echo "$FB sync"',
])
def test_checker_lets_pass(text):
    assert problems(text) == []
