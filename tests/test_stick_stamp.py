"""pcm-forge-stick.txt: every stick says which build made it, so the logs that
come back on it can be matched to it. The CLI, the offline app and the web app
write the same keys; none of them ever puts the VIN or a code in it."""
import json
import os
import re
import shutil
import subprocess
import sys

import pytest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, ROOT)

import generate_codes as gc          # noqa: E402
import pcm_forge_offline as app      # noqa: E402

VIN = "WP1AA2A29ELA00000"
WEBAPP = os.path.join(ROOT, "docs", "index.html")
NODE = shutil.which("node")


def cli(*args):
    subprocess.run([sys.executable, os.path.join(ROOT, "generate_codes.py"), *args],
                   check=True, capture_output=True)


def stamp_lines(path):
    with open(os.path.join(path, gc.STAMP_NAME), encoding="utf-8") as f:
        return f.read()


def test_activation_stick_names_its_features_and_builder(tmp_path):
    cli("-q", "-m", "cayenne-se", VIN, str(tmp_path))
    text = stamp_lines(tmp_path)
    assert text.splitlines()[0] == "PCM-Forge stick"
    st = gc.read_stamp(str(tmp_path))
    assert st["kind"] == "activation"
    assert st["builder"].startswith("generate_codes.py")
    assert re.fullmatch(r"\d{4}-\d\d-\d\d \d\d:\d\d UTC", st["built"])
    with open(os.path.join(tmp_path, "PagSWAct.002"), "rb") as f:
        assert st["features"].split(", ") == gc.pagswact_feature_names(f.read())


def test_diagnostic_stick_has_no_features(tmp_path):
    cli("--diag", str(tmp_path))
    st = gc.read_stamp(str(tmp_path))
    assert (st["kind"], st["features"]) == ("diagnostic", "-")


def test_the_stamp_never_holds_the_vin_its_hash_or_a_code(tmp_path):
    cli("-q", "-m", "911", VIN, str(tmp_path))
    text = stamp_lines(tmp_path)
    assert VIN not in text
    assert "%08x" % gc.vin_to_number(VIN) not in text.lower()
    for _swid, rec in gc.load_records(os.path.join(tmp_path, "PagSWAct.002")):
        assert rec[:16].decode("ascii") not in text


def test_a_stick_without_a_stamp_reads_as_unknown(tmp_path):
    assert gc.read_stamp(str(tmp_path)) == {}
    assert app.stamp_text(str(tmp_path)).startswith("Built by: unknown")


def test_the_offline_reader_shows_who_built_a_stick(tmp_path):
    app.build_activation(VIN, "cayenne-se", {"ENGINEERING", "UMS"}, str(tmp_path))
    line = app.stamp_text(str(tmp_path))
    assert line.startswith("Built by: %s on " % app.BUILDER)
    assert "activation stick (" in line and "ENGINEERING" in line and "UMS" in line


def web_stamp_js():
    with open(WEBAPP, encoding="utf-8") as f:
        html = f.read()
    start = html.index("const STICK_STAMP_NAME")
    end = html.index("// The activation / diagnostic stick's stamp")
    return html, html[start:end]


def test_the_web_app_writes_the_stamp_on_every_stick():
    html, js = web_stamp_js()
    assert "const STICK_STAMP_NAME = '%s';" % gc.STAMP_NAME in js
    # usbSaveFiles (and its download fallback) and tkBuild.
    assert "getFileHandle(STICK_STAMP_NAME" in html
    assert "usbDownloadStamp(isDiag, feats)" in html
    assert "path: STICK_STAMP_NAME" in html
    # The Read Stick tab reads it back (tests/test_read_stick.py runs that part).
    assert "S.stamp=parseStickStamp(texts[STICK_STAMP_NAME])" in html
    assert "pcm-forge-stick\\.txt" in html


@pytest.mark.skipif(NODE is None, reason="node not installed")
@pytest.mark.parametrize("kind,items", [("activation", ["FeatureLevel", "ENGINEERING"]),
                                        ("diagnostic", []),
                                        ("toolkit", ["sysinfo", "service-reset"])])
def test_the_web_stamp_has_the_cli_keys(tmp_path, kind, items):
    _html, js = web_stamp_js()
    script = tmp_path / "stamp.js"
    script.write_text("const location = {host: 'example.test'};\n" + js +
                      "\nconst t = stickStamp(%s, %s);\n"
                      "process.stdout.write(JSON.stringify({text: t, parsed: parseStickStamp(t)}));\n"
                      % (json.dumps(kind), json.dumps(items)), encoding="utf-8")
    r = subprocess.run([NODE, str(script)], capture_output=True, text=True, check=True)
    web = json.loads(r.stdout)
    ours = gc.stick_stamp(kind, items, "x", built="y").splitlines()
    theirs = web["text"].splitlines()
    # Same lines in the same order; only the build time and builder differ.
    assert [l.split(": ")[0] for l in theirs] == [l.split(": ")[0] for l in ours]
    assert theirs[0] == ours[0] and theirs[3:] == ours[3:]
    assert web["parsed"]["builder"] == "web (example.test)"
    assert web["parsed"]["kind"] == kind
    # The read-back lines are there and never parse as keys.
    assert theirs[-len(gc.STAMP_READ_BACK):] == list(gc.STAMP_READ_BACK)
    assert set(web["parsed"]) == {"built", "builder", "kind",
                                  "modules" if kind == "toolkit" else "features"}


def test_the_stamp_says_where_to_read_the_stick_back(tmp_path):
    cli("--diag", str(tmp_path))
    text = stamp_lines(tmp_path)
    assert text.endswith("\n\n" + "\n".join(gc.STAMP_READ_BACK) + "\n")
    assert "Read Stick tab" in text and "Open returned stick" in text
    # None of the read-back lines is taken for a key.
    assert all(": " not in line for line in gc.STAMP_READ_BACK)
    assert set(gc.read_stamp(str(tmp_path))) == {"built", "builder", "kind", "features"}
    assert app.stamp_text(str(tmp_path)).startswith("Built by: generate_codes.py")


def test_both_web_builds_point_to_the_read_stick_tab():
    html, _js = web_stamp_js()
    # The hint links the Read Stick tab, which switchTab knows as 'backup'.
    hint = html[html.index("const READ_STICK_HINT"):]
    hint = hint[:hint.index("\n\n")]
    assert "switchTab(\\'backup\\')" in hint and ">Read Stick</a> tab" in hint
    assert "onclick=\"switchTab('backup')\"><span class=\"tab-icon\">&#128194;</span>Read Stick</button>" in html
    # USB tab: saved to a folder, and the download fallback.
    assert "${totalKB}KB)`, true);" in html
    assert "usbSetStatus('ok', 'Check your downloads and copy the files to the root of a FAT32 USB stick.', true);" in html
    assert "el.insertAdjacentHTML('beforeend', READ_STICK_HINT)" in html
    # Toolkit tab: both endings.
    tk = html[html.index("async function tkBuild()"):html.index("// ===== TAB 5: Maps =====")]
    assert tk.count("<br>' + READ_STICK_HINT;") == 2
