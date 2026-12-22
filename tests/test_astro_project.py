"""Tests of skills/astro-project/scripts/astro_project.py on a synthetic workspace.

The workspace holds what the Nebulis connector downloads (manifest.json, the stacking plan; FITS lights with real
headers, no pixel data, in lights/<night>/<filter>/), the JSON files nebulis-io.js saves from NebulisAPI (object,
telescopes, site), the agent's research.json and report.json, and a pixinsight-connector call log.

Run: python3 -m unittest discover -s tests
"""
import json
import os
import math
import shutil
import subprocess
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "skills" / "astro-project" / "scripts" / "astro_project.py"
FIX = Path(__file__).parent / "fixtures" / "astro-project"


def fits_bytes(cards: dict) -> bytes:
    lines = ["SIMPLE  =                    T", "BITPIX  =                   16", "NAXIS   =                    0"]
    for k, v in cards.items():
        if isinstance(v, bool):
            val = f"{'T' if v else 'F':>20}"
        elif isinstance(v, (int, float)):
            val = f"{v:>20}"
        else:
            val = "'" + str(v).replace("'", "''") + "'"
        lines.append(f"{k:<8}= {val}")
    lines.append("END")
    raw = "".join(line.ljust(80) for line in lines).encode("ascii")
    return raw + b" " * (-len(raw) % 2880)


def header(night: str, filt: str, i: int) -> dict:
    return {"NAXIS1": 3840, "NAXIS2": 2160, "OBJECT": "Sh2-105", "TELESCOP": "Askar 91F", "INSTRUME": "ZWO ASI585MC Air",
            "FOCALLEN": 609, "XPIXSZ": 2.9, "BAYERPAT": "RGGB", "EXPTIME": 180.0, "GAIN": 200, "XBINNING": 1,
            "SET-TEMP": -8.0, "CCD-TEMP": -8.1, "FILTER": filt, "RA": 303.025, "DEC": 38.35,
            "SITELAT": "+45 30 00", "SITELONG": "+06 18 00", "DATE-OBS": f"{night}T22:{i:02d}:00"}


def write_lights(lights: Path, layout: str = "connector", folders=None) -> None:
    """Two lights per night: lights/<night>/<filter>/ as the Nebulis connector downloads them, or
    Lights/NIGHT_<night>/FILTER_<filter>/ as a Nebulis WBPP export holds them. `folders` renames filter folders."""
    for night, filt, n in (("2026-09-05", "D1", 2), ("2026-09-06", "D2", 2)):
        folder = (folders or {}).get(filt, filt)
        d = lights / night / folder if layout == "connector" else lights / f"NIGHT_{night}" / f"FILTER_{folder}"
        d.mkdir(parents=True)
        for i in range(n):
            (d / f"Light_Sh2-105_180.0s_{filt}_{i:04d}.fit").write_bytes(fits_bytes(header(night, filt, i)))


def make_workspace() -> Path:
    ws = Path(tempfile.mkdtemp()) / "Sh2-105"
    exp = ws / "data" / "Sh2-105"
    write_lights(exp / "lights")
    shutil.copy(FIX / "manifest.json", exp / "manifest.json")
    (ws / "output").mkdir()
    (ws / "agentic" / "logs").mkdir(parents=True)
    shutil.copy(FIX / "connector.jsonl", ws / "agentic" / "logs" / "20261106-100000-1.jsonl")
    neb = ws / "agentic" / "work" / "nebulis"
    neb.mkdir(parents=True)
    # what nebulisSaveContext writes from NebulisAPI.object / telescopes / site
    (neb / "object.json").write_text(json.dumps({"id": "Sh2-105", "name": "Sh2-105", "type": "Emission nebula", "constellation": "Cygnus",
                                                 "ra": "20h 12m 06s", "dec": "+38° 21′ 00″", "aliases": ["NGC 6888"],
                                                 "nicknames": ["Crescent Nebula"], "primaryTelescopeId": "t1"}))
    (neb / "telescopes.json").write_text(json.dumps([{"id": "t1", "name": "Elendil", "model": "Askar 91F", "activeOpticalConfigId": "oc1",
                                                      "opticalConfigs": [{"id": "oc1", "name": "native", "focalLengthMm": 609, "pixelSizeUm": 2.9}],
                                                      "rig": {"sensorType": "color", "filters": ["D1", "D2"]}}]))
    (neb / "site.json").write_text(json.dumps({"name": "Home", "latitude": 45.5, "longitude": 6.3, "bortleClass": 4}))
    return ws


class AstroProjectTest(unittest.TestCase):
    def setUp(self):
        self.ws = make_workspace()
        self.work = self.ws / "agentic" / "work"
        self.neb = self.work / "nebulis"

    def tearDown(self):
        shutil.rmtree(self.ws.parent, ignore_errors=True)

    def run_cli(self, *args):
        return subprocess.run([sys.executable, str(SCRIPT), *map(str, args)], capture_output=True, text=True, timeout=60)

    def scan(self, *extra):
        return self.run_cli("scan", self.ws, "--object", self.neb / "object.json", "--telescope", self.neb / "telescopes.json",
                            "--site", self.neb / "site.json", *extra)

    def test_scan_then_fill(self):
        r = self.scan()
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)  # everything required came from headers and Nebulis
        rig = json.loads((self.ws / "output" / "rig.json").read_text())
        self.assertEqual(rig["telescope"]["focal_length_mm"], 609)
        self.assertEqual(rig["camera"]["resolution_px"], "3840x2160")
        self.assertEqual(rig["capture_location"]["latitude"], 45.5)      # from SITELAT, sexagesimal
        self.assertEqual(rig["capture_location"]["bortle"], 4)            # from the Nebulis site
        self.assertEqual(rig["target"]["common_name"], "Crescent Nebula")
        self.assertEqual(rig["provenance"]["telescope.focal_length_mm"], "fits")
        lights = {s["filter"]: s for s in rig["sequences"]["lights"]}
        self.assertEqual(lights["D1"]["subs"], 2)
        self.assertEqual(lights["D1"]["subs_total"], 3)
        self.assertEqual([d["name"] for d in rig["sequences"]["darks"]], ["Dark_180s_G200_-8C"])
        self.assertIn("filters.D1", r.stdout)                             # descriptions are recommended
        r = self.scan("--set", "telescope.aperture_mm=91", "filters.D1=Askar D1, Ha + OIII, 6 nm", "capture_location.site=Savoie")
        rig = json.loads((self.ws / "output" / "rig.json").read_text())
        self.assertEqual(rig["telescope"]["focal_ratio"], 6.69)
        self.assertEqual(rig["filters"]["D1"], "Askar D1, Ha + OIII, 6 nm")
        r = self.scan()                                                   # a re-scan keeps what the user set
        rig = json.loads((self.ws / "output" / "rig.json").read_text())
        self.assertEqual(rig["capture_location"]["site"], "Savoie")
        self.assertEqual(self.run_cli("validate", self.ws / "output" / "rig.json").returncode, 0)

    def test_missing_fields_exit_2(self):
        r = self.run_cli("scan", self.ws)                                 # no Nebulis files: no site name, no Bortle
        self.assertEqual(r.returncode, 2)
        self.assertIn("capture_location.bortle: required", r.stdout)
        r = self.run_cli("scan", self.ws, "--set", "capture_location.site=Home", "capture_location.bortle=4")
        self.assertEqual(r.returncode, 0, r.stdout)

    def test_scan_layouts(self):
        data = self.ws / "data"
        # a Nebulis WBPP export reads the same
        shutil.rmtree(data / "Sh2-105")
        exp = data / "Sh2-105_2-nights_wbpp"
        write_lights(exp / "Lights", layout="export")
        shutil.copy(FIX / "manifest.json", exp / "manifest.json")
        r = self.scan()
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("4 light headers read", r.stdout)
        self.assertNotIn("warning", r.stdout)
        # the connector names a filter folder after the files' own filter (Halpha) while the plan says Ha:
        # the count is then checked over the night
        shutil.rmtree(exp)
        exp = data / "Sh2-105"
        write_lights(exp / "lights", folders={"D1": "Duo Band 1"})
        manifest = json.loads((FIX / "manifest.json").read_text())
        manifest["groups"][0]["kept"] = 3
        (exp / "manifest.json").write_text(json.dumps(manifest))
        r = self.scan()
        self.assertIn("warning: 2026-09-05: manifest says 3 kept, 2 files on disk", r.stdout)
        # several rigs: one RIG_ folder each, scanned with --export
        shutil.rmtree(exp)
        rig = exp / "RIG_Askar-91F"
        write_lights(rig / "lights")
        shutil.copy(FIX / "manifest.json", rig / "manifest.json")
        shutil.copy(FIX / "manifest.json", exp / "manifest.json")
        r = self.scan("--export", rig)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("data RIG_Askar-91F · 4 light headers read", r.stdout)
        r = self.scan()                                                   # the object folder finds the RIG_ lights
        self.assertIn("4 light headers read", r.stdout)
        # a lights folder renamed in the connector's Settings
        (rig / "lights").rename(rig / "subs")
        r = self.scan("--export", rig)
        self.assertIn("no light found", r.stdout)
        r = self.scan("--export", rig, "--lights", rig / "subs")
        self.assertIn("4 light headers read", r.stdout)

    def test_outputs(self):
        self.scan("--set", "telescope.aperture_mm=91")
        shutil.copy(FIX / "research.json", self.ws / "output" / "research.json")
        shutil.copy(FIX / "report.json", self.ws / "output" / "report.json")
        (self.ws / "output" / "final").mkdir()
        (self.ws / "output" / "final" / "Sh2-105_Foraxx_2026-11-06_web.jpg").write_bytes(b"\xff\xd8\xff")
        for cmd in ("project", "report", "doc", "astrobin"):
            r = self.run_cli(cmd, self.ws)
            self.assertEqual(r.returncode, 0, f"{cmd}: {r.stdout}{r.stderr}")
        project = json.loads((self.ws / "output" / "project.json").read_text())
        self.assertIn("Crescent Nebula", project["description"])
        self.assertEqual(project["ref_alignment"], "")
        self.assertEqual((self.ws / "output" / "project.json").read_text().count("\n"), 1)  # one line
        doc = (self.ws / "output" / "doc" / "index.html").read_text()
        self.assertIn('src="../final/Sh2-105_Foraxx_2026-11-06_web.jpg"', doc)
        self.assertIn("session-report.html", doc)
        self.assertNotIn("http://fonts", doc)                              # self-contained
        rep = (self.ws / "output" / "doc" / "session-report.html").read_text()
        self.assertIn("1 gate failed", rep)
        ab = json.loads((self.ws / "output" / "astrobin.json").read_text())
        self.assertEqual(ab["subject_type"], "NEBULA")
        self.assertEqual(len(ab["acquisition_details"]), 2)               # one row per night and filter
        self.assertEqual(ab["acquisition_details"][0]["darks"], 2)

    def test_reddit(self):
        self.scan("--set", "telescope.aperture_mm=91")
        shutil.copy(FIX / "research.json", self.ws / "output" / "research.json")
        shutil.copy(FIX / "report.json", self.ws / "output" / "report.json")
        final = self.ws / "output" / "final"
        final.mkdir()
        (final / "Sh2-105_Foraxx_2026-11-06.jpg").write_bytes(b"\xff\xd8\xff")
        (final / "Sh2-105_Foraxx_2026-11-06_web.jpg").write_bytes(b"\xff\xd8\xff")
        r = self.run_cli("reddit", self.ws)
        self.assertEqual(r.returncode, 2, r.stdout + r.stderr)            # no mount: rule 5 names it
        self.assertIn("mount", r.stdout)
        self.scan("--set", "mount=ZWO AM3N")
        r = self.run_cli("reddit", self.ws)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        post = json.loads((self.ws / "output" / "reddit.json").read_text())
        self.assertEqual(post["title"], "Crescent Nebula (Sh2-105)")       # object only, no gear or palette
        self.assertEqual(post["image_file"], "final/Sh2-105_Foraxx_2026-11-06.jpg")
        body = post["body"]
        for part in ("**Acquisition**", "Mount: ZWO AM3N", "D1: ", "darks", "**Processing**", "PixInsight 1.9.5",
                     "WBPP stacking", "BlurXTerminator", "Palette: Foraxx"):
            self.assertIn(part, body)
        self.assertNotIn("Log and push", body)
        self.assertNotIn("°N", body)                                        # no coordinates

    def test_project_needs_valid_rig(self):
        r = self.run_cli("project", self.ws)
        self.assertEqual(r.returncode, 2)

    def test_icons_and_xpsm(self):
        r = self.run_cli("icons", self.ws)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        icons = json.loads((self.work / "icons.json").read_text())
        # get_image_stats is a measuring call and the NXT call failed; SXT and Curves come from calls wrapped the
        # way pixinsight-connector 2.5.2 sends them, (function(){ try { ... } })()
        self.assertEqual([i["class"] for i in icons], ["BlurXTerminator", "PixelMath", "StarXTerminator", "CurvesTransformation"])
        self.assertIn(("overlap", "0.5"), [tuple(p) for p in icons[2]["params"]])
        self.assertIn(("sharpen_nonstellar", "0.6"), [tuple(p) for p in icons[0]["params"]])
        js = (self.work / "icons.js").read_text()
        self.assertIn('P.toSource("XPSM 1.0"', js)
        self.assertIn("File.writeTextFile(", js)                       # large results go to icons-result.json
        fake = [{"id": icons[0]["id"], "xml": '<instance class="BlurXTerminator" version="256" id="P_instance">\n'
                                              '      <parameter id="sharpen_nonstellar" value="0.60"/>\n   </instance>'}] + \
               [{"id": ic["id"], "error": "toSource failed"} for ic in icons[1:]]
        (self.work / "res.json").write_text(json.dumps(json.dumps(fake)))  # run_pjsr returns the string
        shutil.copy(FIX / "report.json", self.ws / "output" / "report.json")
        r = self.run_cli("xpsm", self.ws, "--pjsr-result", self.work / "res.json")
        self.assertEqual(r.returncode, 2)                                 # one icon failed: reported
        x = next((self.ws / "output").glob("Sh2-105_Foraxx_*.xpsm")).read_text()
        self.assertIn(f'id="{icons[0]["id"]}_instance"', x)
        self.assertIn(f'<icon id="{icons[0]["id"]}" instance="{icons[0]["id"]}_instance"', x)
        self.assertTrue(x.rstrip().endswith("</xpsm>"))


    def test_icons_filters(self):
        r = self.run_cli("icons", self.ws, "--exclude-view", "^cand_")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        icons = json.loads((self.work / "icons.json").read_text())
        self.assertNotIn("CurvesTransformation", [i["class"] for i in icons])
        r = self.run_cli("icons", self.ws, "--from-seq", "5")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        icons = json.loads((self.work / "icons.json").read_text())
        self.assertEqual([i["class"] for i in icons], ["StarXTerminator", "CurvesTransformation"])

    def test_icons_leave_out_reverted_calls(self):
        log = self.ws / "agentic" / "logs" / "20261106-100000-1.jsonl"
        def call(seq, tool, inp, code=None):
            rows = [{"v": 1, "type": "call_start", "seq": seq, "tool": tool, "input": inp, "ts": "2026-11-06T11:00:00Z"}]
            if code:
                rows.append({"v": 1, "type": "bridge", "seq": seq, "tool": tool, "code": code})
            rows.append({"v": 1, "type": "call_end", "seq": seq, "tool": tool, "result": {"content": [{"type": "text", "text": "ok"}]}})
            return "".join(json.dumps(r) + "\n" for r in rows)
        with log.open("a") as fh:
            fh.write(call(20, "clone_image", {"source_id": "HOO", "clone_id": "HOO_bak"}))
            fh.write(call(21, "run_scnr", {"view_id": "HOO"}, "var P = new SCNR;\nP.amount = 0.8;\nP.executeOn(ImageWindow.windowById('HOO').mainView);"))
            fh.write(call(22, "restore_from_clone", {"target_id": "HOO", "clone_id": "HOO_bak"}))
            fh.write(call(23, "run_scnr", {"view_id": "HOO"}, "var P = new SCNR;\nP.amount = 0.5;\nP.executeOn(ImageWindow.windowById('HOO').mainView);"))
        r = self.run_cli("icons", self.ws)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("left out: 1 call(s) undone by restore_from_clone (#21)", r.stdout)
        icons = json.loads((self.work / "icons.json").read_text())
        self.assertEqual([i["seq"] for i in icons if i["class"] == "SCNR"], [23])
        r = self.run_cli("icons", self.ws, "--exclude-seq", "23", "1")
        icons = json.loads((self.work / "icons.json").read_text())
        self.assertNotIn("SCNR", [i["class"] for i in icons])
        self.assertNotIn("BlurXTerminator", [i["class"] for i in icons])

    def test_xpsm_default_result_file(self):
        r = self.run_cli("icons", self.ws, "--from-seq", "5", "--exclude-view", "^cand_")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        icons = json.loads((self.work / "icons.json").read_text())
        res = [{"id": icons[0]["id"], "xml": '<instance class="StarXTerminator" version="1" id="x">\n'
                                             '   <parameter id="overlap" value="0.50"/>\n</instance>'}]
        (self.work / "icons-result.json").write_text(json.dumps(res))   # what icons.js writes itself
        shutil.copy(FIX / "report.json", self.ws / "output" / "report.json")   # the palette names the file
        env = dict(os.environ, PYTHONIOENCODING="cp1252")  # a Windows console: → cannot be printed (#25)
        r = subprocess.run([sys.executable, str(SCRIPT), "xpsm", str(self.ws)], capture_output=True, timeout=60, env=env)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertNotIn(b"UnicodeEncodeError", r.stderr)

    def test_names(self):
        self.scan("--set", "telescope.aperture_mm=91")
        r = self.run_cli("names", self.ws)
        self.assertEqual(r.returncode, 2)                                 # no palette before report.json
        shutil.copy(FIX / "report.json", self.ws / "output" / "report.json")
        (self.ws / "output" / "final").mkdir()
        (self.ws / "output" / "final" / "Sh2-105_Foraxx_2026-11-06.xisf").write_bytes(b"x")
        r = self.run_cli("names", self.ws, "--json")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        n = json.loads(r.stdout)
        self.assertEqual(n["name"], "Sh2-105_Foraxx_2026-11-06")           # date taken from output/final
        self.assertEqual(n["pxiproject"], "pixinsight/Sh2-105_Foraxx_2026-11-06.pxiproject")
        self.assertEqual(n["archive"], "Sh2-105_Foraxx_2026-11-06_processing.zip")
        n = json.loads(self.run_cli("names", self.ws, "--json", "--palette", "H O O", "--date", "2026-12-01").stdout)
        self.assertEqual(n["name"], "Sh2-105_H-O-O_2026-12-01")
        self.assertEqual(self.run_cli("names", self.ws, "--date", "01/12/2026").returncode, 1)

    def test_bundle(self):
        self.scan("--set", "telescope.aperture_mm=91")
        out = self.ws / "output"
        shutil.copy(FIX / "research.json", out / "research.json")
        shutil.copy(FIX / "report.json", out / "report.json")
        r = self.run_cli("bundle", self.ws)
        self.assertEqual(r.returncode, 2)                                 # nothing processed yet
        self.assertIn("output/PROCESSING.md", r.stdout)
        (out / "final").mkdir()
        for suffix in (".xisf", ".tif", ".jpg", "_web.jpg"):
            (out / "final" / f"Sh2-105_Foraxx_2026-11-06{suffix}").write_bytes(b"x")
        (out / "PROCESSING.md").write_text("# log\n")
        for cmd in ("project", "report", "doc"):
            self.assertEqual(self.run_cli(cmd, self.ws).returncode, 0)
        (out / "Process Icons - Crescent Nebula - Foraxx workflow.xpsm").write_text("<xpsm/>")   # older name
        prj = out / "pixinsight" / "sh2-105.pxiproject"
        (prj / "project.data").mkdir(parents=True)
        (prj / "project.xosm").write_text("<xosm/>")
        (self.work / "astro-session.md").write_text("session")
        (self.work / "call-log.md").write_text("calls")
        (self.work / "icons.js").write_text("scratch")
        (out / "push" / "stale.txt").write_text("old")
        r = self.run_cli("bundle", self.ws)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        push = out / "push"
        files = sorted(str(p.relative_to(push)) for p in push.rglob("*") if p.is_file())
        stem = "Sh2-105_Foraxx_2026-11-06"
        for rel in ("PROCESSING.md", "rig.json", "report.json", "project.json", "research.json", f"{stem}.xpsm",
                    "doc/index.html", "doc/session-report.html", f"final/{stem}.xisf", f"final/{stem}_web.jpg",
                    f"pixinsight/{stem}.pxiproject/project.xosm", "session/astro-session.md", "session/call-log.md"):
            self.assertIn(rel, files)
        self.assertNotIn("stale.txt", files)                              # rebuilt from scratch
        self.assertNotIn("session/icons.js", files)                       # no scratch
        # the zip, and the call that sends it
        archive = (out / f"{stem}_processing.zip").resolve()
        with zipfile.ZipFile(archive) as zf:
            names = zf.namelist()
            self.assertIn("PROCESSING.md", names)                         # no top folder
            self.assertIn("nebulis/report.json", names)
            self.assertEqual(zf.getinfo(f"final/{stem}.xisf").compress_type, zipfile.ZIP_STORED)
            self.assertEqual(zf.getinfo(f"pixinsight/{stem}.pxiproject/project.xosm").compress_type, zipfile.ZIP_STORED)
            self.assertEqual(zf.getinfo("rig.json").compress_type, zipfile.ZIP_DEFLATED)
        self.assertFalse(archive.with_name(archive.name + ".part").exists())
        self.assertIn(f'upload: NebulisAPI.uploadProject("{archive}", "Sh2-105", {{"title": "Foraxx final"', r.stdout)
        # the Nebulis processing report: its paths resolve inside the archive, from its own folder
        rep = json.loads((push / "nebulis" / "report.json").read_text())
        self.assertEqual((rep["format"], rep["version"], rep["tool"]["name"]), ("nebulis-processing-report", 1, "astroagent"))
        self.assertEqual(rep["target"]["name"], "Sh2-105")
        src = json.loads((FIX / "report.json").read_text())
        self.assertEqual(len(rep["stages"]), len(src["stages"]))
        for st in rep["stages"]:
            self.assertIn(st.get("decision"), ("accepted", "adjusted", "rejected", "skipped"))
            for m in st["measurements"]:
                self.assertLessEqual(len(m["label"]), 200)
                self.assertLessEqual(len(str(m["value"])), 200)
        gated = next(st for st in rep["stages"] if st["name"].startswith("9."))
        self.assertTrue(any(m["label"].startswith("G7") and "(fail)" in m["value"] for m in gated["measurements"]))
        self.assertEqual(rep["log"], "../PROCESSING.md")
        self.assertEqual([f["path"] for f in rep["finals"]],
                         [f"../final/{stem}{x}" for x in (".jpg", ".tif", ".xisf", "_web.jpg")])
        for rel in [rep["log"]] + [f["path"] for f in rep["finals"]]:
            self.assertTrue((push / "nebulis" / rel).resolve().is_file(), rel)
        # a preview inside output/doc/ goes in; one outside it is left out
        report = json.loads((out / "report.json").read_text())
        report["stages"][2]["preview"] = "previews/s05.jpg"
        report["stages"][3]["preview"] = "../../agentic/previews/s06.jpg"
        report["stages"][3]["outcome"] = "adjusted"
        (out / "report.json").write_text(json.dumps(report))
        (out / "doc" / "previews").mkdir()
        (out / "doc" / "previews" / "s05.jpg").write_bytes(b"\xff\xd8\xff")
        r = self.run_cli("bundle", self.ws, "--no-zip")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        rep = json.loads((push / "nebulis" / "report.json").read_text())
        self.assertEqual(rep["stages"][2]["preview"], "../doc/previews/s05.jpg")
        self.assertNotIn("preview", rep["stages"][3])
        self.assertEqual(rep["stages"][3]["decision"], "adjusted")
        self.assertNotIn("upload:", r.stdout)


def raw_frame(folder: Path, name: str, cards: dict) -> Path:
    folder.mkdir(parents=True, exist_ok=True)
    p = folder / name
    p.write_bytes(fits_bytes(cards))
    return p


def write_raw(raw: Path, d2_flats: bool = False, dark_temp: float = -8.1) -> None:
    """Files as an ASIAIR or NINA leaves them, outside any Nebulis layout: lights of two nights (one shot after
    midnight UTC), darks with the opaque filter in FILTER (R7), D1 flats two days after the first night, bias."""
    for night, filt in (("2026-09-05", "D1"), ("2026-09-06", "D2")):
        for i in range(2):
            raw_frame(raw / "Light" / "Sh2-105", f"Light_Sh2-105_180.0s_{filt}_{night}_{i:04d}.fit",
                      header(night, filt, i) | {"IMAGETYP": "Light Frame"})
    late = header("2026-09-06", "D1", 0) | {"IMAGETYP": "Light Frame", "DATE-OBS": "2026-09-06T01:30:00"}  # night of 09-05
    raw_frame(raw / "Light" / "Sh2-105", "Light_Sh2-105_180.0s_D1_late.fit", late)
    for i in range(3):
        raw_frame(raw / "Dark", f"Dark_180.0s_{i}.fit", {"IMAGETYP": "Dark Frame", "INSTRUME": "ZWO ASI585MC Air", "EXPTIME": 180.0,
                                                          "GAIN": 200, "XBINNING": 1, "CCD-TEMP": dark_temp, "FILTER": "Dark",
                                                          "DATE-OBS": "2026-08-01T10:00:00"})
        raw_frame(raw / "Flat", f"Flat_D1_{i}.fit", {"IMAGETYP": "Flat Frame", "INSTRUME": "ZWO ASI585MC Air", "EXPTIME": 0.5,
                                                    "GAIN": 200, "XBINNING": 1, "CCD-TEMP": -8.0, "FILTER": "D1",
                                                    "SITELONG": "+06 18 00", "DATE-OBS": "2026-09-07T20:00:00"})
        raw_frame(raw / "Bias", f"Bias_{i}.fit", {"IMAGETYP": "Bias Frame", "INSTRUME": "ZWO ASI585MC Air", "EXPTIME": 0.0001,
                                                  "GAIN": 200, "XBINNING": 1, "CCD-TEMP": -8.0, "DATE-OBS": "2026-08-01T10:05:00"})
        if d2_flats:
            raw_frame(raw / "Flat", f"Flat_D2_{i}.fit", {"IMAGETYP": "Flat Frame", "INSTRUME": "ZWO ASI585MC Air", "EXPTIME": 0.4,
                                                        "GAIN": 200, "XBINNING": 1, "CCD-TEMP": -8.0, "FILTER": "D2",
                                                        "SITELONG": "+06 18 00", "DATE-OBS": "2026-09-06T20:00:00"})


class LocalTest(unittest.TestCase):
    """astro_project.py local: the data without Nebulis."""

    def setUp(self):
        base = Path(tempfile.mkdtemp())
        self.raw = base / "ASIAIR"
        self.ws = base / "Sh2-105"
        (self.ws / "output").mkdir(parents=True)

    def run_cli(self, *args):
        return subprocess.run([sys.executable, str(SCRIPT), *map(str, args)], capture_output=True, text=True, timeout=60)

    def local(self, *extra):
        return self.run_cli("local", self.ws, "--lights", self.raw / "Light", "--calibration", self.raw / "Dark", self.raw / "Flat",
                            self.raw / "Bias", *extra)

    def test_missing_flat_is_an_error(self):
        write_raw(self.raw)
        r = self.local()
        self.assertEqual(r.returncode, 2, r.stdout + r.stderr)
        m = json.loads((self.ws / "data" / "Sh2-105" / "manifest.json").read_text())
        d2 = next(g for g in m["groups"] if g["filter"] == "D2")
        no_flat = next(i for i in d2["issues"] if i["code"] == "no_flat")
        self.assertEqual(no_flat["severity"], "error")
        self.assertIn("filter D1 instead of D2", no_flat["nearest"]["why"])
        self.assertEqual(m["totals"]["errors"], 1)

    def test_layout_scan_and_reject(self):
        write_raw(self.raw, d2_flats=True)
        before = sorted(p.relative_to(self.raw) for p in self.raw.rglob("*"))
        r = self.local()
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        data = self.ws / "data" / "Sh2-105"
        m = json.loads((data / "manifest.json").read_text())
        self.assertEqual(m["source"], "local")
        self.assertEqual(m["nights"], ["2026-09-05", "2026-09-06"])
        g1 = next(g for g in m["groups"] if g["filter"] == "D1")
        self.assertEqual((g1["night"], g1["kept"]), ("2026-09-05", 3))  # the frame shot after midnight UTC belongs to 09-05
        self.assertEqual(g1["dark"]["name"], "Dark_180s_G200_B1_-8C")
        self.assertEqual(g1["dark"]["deltaTempC"], 0.0)
        self.assertIsNone(g1["flatDark"])
        self.assertTrue(g1["bias"])  # flats calibrated with the bias (R6)
        self.assertEqual([(i["code"], i["days"]) for i in g1["issues"]], [("flat_other_night", 2)])
        # the connector's layout, made of links; the user's folders untouched
        lights = sorted(p.relative_to(data / "lights") for p in (data / "lights").rglob("*.fit"))
        self.assertEqual(len(lights), 5)
        self.assertTrue(all((data / "lights" / p).is_symlink() for p in lights))
        self.assertTrue((data / "calibrations" / "darks" / "Dark_180s_G200_B1_-8C").is_dir())
        self.assertEqual(sorted(p.relative_to(self.raw) for p in self.raw.rglob("*")), before)
        # scan reads it as a download
        r = self.run_cli("scan", self.ws)
        self.assertIn(r.returncode, (0, 2), r.stdout + r.stderr)
        self.assertNotIn("warning:", r.stdout)
        rig = json.loads((self.ws / "output" / "rig.json").read_text())
        self.assertEqual({s["filter"]: s["subs"] for s in rig["sequences"]["lights"]}, {"D1": 3, "D2": 2})
        self.assertEqual(rig["sequences"]["darks"][0]["subs"], 3)
        # a previous project's rig fills what the headers do not say, never what they say
        prev = self.ws.parent / "prev-rig.json"
        prev.write_text(json.dumps({"telescope": {"model": "Other scope", "aperture_mm": 91},
                                    "capture_location": {"site": "Backyard", "elevation_m": 750},
                                    "filters": {"D1": "Askar D1, Ha + OIII"}}))
        r = self.run_cli("scan", self.ws, "--from", prev)
        rig = json.loads((self.ws / "output" / "rig.json").read_text())
        self.assertEqual(rig["telescope"]["aperture_mm"], 91)
        self.assertEqual(rig["telescope"]["model"], "Askar 91F")  # from the headers
        self.assertEqual(rig["telescope"]["focal_ratio"], round(609 / 91, 2))
        self.assertEqual((rig["capture_location"]["site"], rig["filters"]["D1"]), ("Backyard", "Askar D1, Ha + OIII"))
        self.assertEqual(rig["provenance"]["capture_location.site"], "previous")
        # a review leaves frames out of the links and the counts, never touches them
        rej = self.ws / "agentic" / "work" / "rejected.txt"
        rej.parent.mkdir(parents=True)
        rej.write_text("Light_Sh2-105_180.0s_D1_late.fit\n")
        r = self.local("--reject", rej)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        m = json.loads((data / "manifest.json").read_text())
        self.assertEqual((m["totals"]["lights"], m["totals"]["excluded"]), (4, 1))
        self.assertEqual(len(list((data / "lights").rglob("*.fit"))), 4)
        self.assertTrue((self.raw / "Light" / "Sh2-105" / "Light_Sh2-105_180.0s_D1_late.fit").is_file())
        self.assertFalse(next(f for f in m["frames"] if f["path"].endswith("_late.fit"))["kept"])

    def test_hard_links_when_symbolic_links_fail(self):
        sys.path.insert(0, str(SCRIPT.parent))
        import astro_project as ap
        src = self.ws.parent / "src"
        src.mkdir()
        for n in ("a.fit", "b.fit"):
            (src / n).write_bytes(b"x")
        dest = self.ws / "data" / "X"
        links = [("lights/2026-09-05/D1/a.fit", str(src / "a.fit")), ("calibrations/darks/d/b.fit", str(src / "b.fit"))]
        real = ap.os.symlink
        def refuse(*a, **k):
            raise OSError("A required privilege is not held by the client")  # Windows without Developer Mode
        ap.os.symlink = refuse
        try:
            ap.link_tree(dest, links)
            p = dest / "lights" / "2026-09-05" / "D1" / "a.fit"
            self.assertTrue(p.is_file() and not p.is_symlink())
            self.assertEqual(os.stat(p).st_ino, os.stat(src / "a.fit").st_ino)
            ap.link_tree(dest, links[:1])  # a rebuild removes the hard links it made, listed in .astroagent-links
            self.assertFalse((dest / "calibrations").exists())
            self.assertTrue((src / "b.fit").is_file())
            (dest / "lights" / "own.fit").write_bytes(b"y")  # a file it did not make: left alone
            with self.assertRaises(SystemExit):
                ap.link_tree(dest, links)
        finally:
            ap.os.symlink = real

    def test_dark_temperature_and_guards(self):
        write_raw(self.raw, d2_flats=True, dark_temp=-15.0)
        r = self.local()
        self.assertEqual(r.returncode, 2)
        m = json.loads((self.ws / "data" / "Sh2-105" / "manifest.json").read_text())
        self.assertTrue(all(any(i["code"] == "dark_temp_far" for i in g["issues"]) for g in m["groups"]))
        # never a folder inside the layout it makes
        r = self.run_cli("local", self.ws, "--lights", self.ws / "data" / "Sh2-105" / "lights")
        self.assertEqual(r.returncode, 1, r.stdout + r.stderr)
        self.assertIn("inside", r.stderr)
        # never over a Nebulis download
        data = self.ws / "data" / "Sh2-105"
        (data / "manifest.json").write_text(json.dumps({"objectId": "Sh2-105", "groups": []}))
        r = self.local()
        self.assertEqual(r.returncode, 2, r.stdout + r.stderr)
        self.assertIn("Nebulis download", r.stderr)
        # nor over real files in an earlier layout
        (data / "manifest.json").write_text(json.dumps({"source": "local", "groups": []}))
        (data / "lights" / "2026-09-05" / "D1" / "real.fit").write_bytes(b"x")
        r = self.local()
        self.assertEqual(r.returncode, 2, r.stdout + r.stderr)
        self.assertIn("real file", r.stderr)
        self.assertTrue((data / "lights" / "2026-09-05" / "D1" / "real.fit").is_file())
        self.assertTrue(all(q.is_symlink() for q in (data / "calibrations").rglob("*.fit")))
        self.assertEqual(len(list((data / "calibrations").rglob("*.fit"))), 9)


def write_mosaic(raw: Path, named: bool = True) -> None:
    """An ASIAIR 2x2 plan on M 31 with panel 2-2 never shot, as Nebulis #92 found it: one folder per panel,
    'M 31_<row>-<col>' in OBJECT and in the file names. Panel 2-1 has fewer frames. With named=False, the same
    pointings under one plain name (panels found by pointing only)."""
    centre = {"1-1": (10.0, 41.0), "1-2": (10.0 + 0.85 / math.cos(math.radians(41.0)), 41.0), "2-1": (10.0, 40.5)}
    count = {"1-1": 4, "1-2": 4, "2-1": 1}
    for pid, (ra, dec) in centre.items():
        target = f"M 31_{pid}" if named else "M 31"
        for i in range(count[pid]):
            cards = header("2026-12-02", "L-Pro", i) | {"IMAGETYP": "Light Frame", "OBJECT": target, "RA": ra, "DEC": dec,
                                                         "EXPTIME": 120.0, "GAIN": 100}
            raw_frame(raw / "Light" / target, f"Light_{target}_120.0s_Bin1_L-Pro_gain100_20261202-21{i:02d}00_-8.0C_{pid}_{i:04d}.fit", cards)
    for i in range(3):
        raw_frame(raw / "Dark", f"Dark_120s_{i}.fit", {"IMAGETYP": "Dark Frame", "INSTRUME": "ZWO ASI585MC Air", "EXPTIME": 120.0,
                                                       "GAIN": 100, "XBINNING": 1, "CCD-TEMP": -8.0, "DATE-OBS": "2026-11-20T10:00:00"})
        raw_frame(raw / "Flat", f"Flat_LPro_{i}.fit", {"IMAGETYP": "Flat Frame", "INSTRUME": "ZWO ASI585MC Air", "EXPTIME": 0.3,
                                                      "GAIN": 100, "XBINNING": 1, "FILTER": "L-Pro", "SITELONG": "+06 18 00",
                                                      "DATE-OBS": "2026-12-02T17:00:00"})
        raw_frame(raw / "Bias", f"Bias_{i}.fit", {"IMAGETYP": "Bias Frame", "INSTRUME": "ZWO ASI585MC Air", "EXPTIME": 0.0001,
                                                 "GAIN": 100, "XBINNING": 1, "DATE-OBS": "2026-11-20T10:05:00"})


class PanelsTest(unittest.TestCase):
    """astro_project.py panels: mosaics, from the names or the pointings."""

    def setUp(self):
        base = Path(tempfile.mkdtemp())
        self.raw = base / "ASIAIR"
        self.ws = base / "M31"
        (self.ws / "output").mkdir(parents=True)

    def run_cli(self, *args):
        return subprocess.run([sys.executable, str(SCRIPT), *map(str, args)], capture_output=True, text=True, timeout=60)

    def local(self, *extra):
        return self.run_cli("local", self.ws, "--lights", self.raw / "Light", "--calibration", self.raw / "Dark", self.raw / "Flat",
                            self.raw / "Bias", *extra)

    def test_panel_names(self):
        sys.path.insert(0, str(SCRIPT.parent))
        import astro_project as ap
        self.assertEqual(ap.panel_of("M 31_1-2"), ("M 31", "1-2"))
        self.assertEqual(ap.panel_of("M 31", "Light_M 31_2-1_120.0s_Bin1_None_gain100_20261202-210634_56.6deg_-8.0C_0012.fit"),
                         ("M 31", "2-1"))
        self.assertEqual(ap.panel_of("NGC 7000 Panel 3"), ("NGC 7000", "P3"))
        self.assertEqual(ap.panel_of("NGC 7000", "NGC 7000_Panel_2_LIGHT_300s_0001.fits"), ("NGC 7000", "P2"))
        for name in ("Sh2-129", "M 2-9", "Hu 1-2", "IC 1396", "NGC 891"):  # dashed designations are not panels
            self.assertEqual(ap.panel_of(name), (name, None), name)
        self.assertEqual(ap.panel_of("M 31_0-1")[1], None)

    def test_mosaic_from_names(self):
        write_mosaic(self.raw)
        r = self.local("--object", "M 31")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        data = self.ws / "data" / "M_31"
        m = json.loads((data / "manifest.json").read_text())
        self.assertEqual(m["totals"]["lights"], 9)
        self.assertEqual(sorted({f["panel"] for f in m["frames"]}), ["1-1", "1-2", "2-1"])
        r = self.run_cli("panels", self.ws, "--link")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("mosaic · 3 panels · 2x2 grid · panels from the names", r.stdout)
        p = json.loads((self.ws / "agentic" / "work" / "panels.json").read_text())
        self.assertEqual([q["id"] for q in p["panels"]], ["1-1", "1-2", "2-1"])
        ov = {(x["a"], x["b"]): x["overlap"] for x in p["pairs"]}
        self.assertAlmostEqual(ov[("1-1", "1-2")], 1 - 0.85 / p["field_deg"][0], delta=0.02)
        self.assertAlmostEqual(ov[("1-1", "2-1")], 1 - 0.5 / p["field_deg"][1], delta=0.02)
        self.assertTrue(any("L-Pro: 0.03 h to 0.13 h per panel" in w for w in p["warnings"]), p["warnings"])
        # the WBPP input: PANEL_<id> folders of links, the calibration alongside
        wb = self.ws / "agentic" / "work" / "wbpp_input"
        self.assertEqual(sorted(q.name for q in (wb / "lights" / "2026-12-02" / "L-Pro").iterdir()), ["PANEL_1-1", "PANEL_1-2", "PANEL_2-1"])
        self.assertEqual(len(list((wb / "lights").rglob("*.fit"))), 9)
        self.assertTrue(all(q.is_symlink() and q.resolve().is_file() for q in wb.rglob("*.fit")))
        self.assertTrue(all(str(q.resolve()).startswith(str(self.raw.resolve())) for q in wb.rglob("*.fit")))
        self.assertEqual(len(list((wb / "calibrations").rglob("*.fit"))), 9)
        self.assertIn('"PANEL", "mode": "post"', r.stdout)
        # rebuilt with a reject; refused over a foreign WBPP input
        rej = self.ws / "agentic" / "work" / "rejected.txt"
        rej.write_text(next((wb / "lights").rglob("*.fit")).name + "\n")
        self.assertEqual(self.run_cli("panels", self.ws, "--link", "--reject", rej).returncode, 0)
        self.assertEqual(len(list((wb / "lights").rglob("*.fit"))), 8)
        (wb / "light").mkdir()
        r = self.run_cli("panels", self.ws, "--link")
        self.assertEqual(r.returncode, 2)
        self.assertIn("earlier WBPP input", r.stderr)
        # rig.json and the descriptions say it is a mosaic
        self.run_cli("scan", self.ws, "--set", "capture_location.site=Backyard", "capture_location.bortle=4",
                     "telescope.aperture_mm=91")
        rig = json.loads((self.ws / "output" / "rig.json").read_text())
        self.assertEqual((rig["mosaic"]["panels"], rig["mosaic"]["layout"]), (3, "2x2"))
        r = self.run_cli("validate", self.ws / "output" / "rig.json")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        r = self.run_cli("project", self.ws)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        desc = json.loads((self.ws / "output" / "project.json").read_text())["description"]
        self.assertIn("Mosaic of 3 panels (2 × 2 grid): 1-1 4 subs; 1-2 4 subs; 2-1 1 subs", desc)
        self.assertIn("one master per filter set and panel, joined by astrometry", desc)

    def test_mosaic_from_pointing_and_single_field(self):
        write_mosaic(self.raw, named=False)
        self.assertEqual(self.local("--object", "M 31").returncode, 0)
        r = self.run_cli("panels", self.ws)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("mosaic · 3 panels · panels from the pointing", r.stdout)
        p = json.loads((self.ws / "agentic" / "work" / "panels.json").read_text())
        self.assertEqual(sorted(q["frames"] for q in p["panels"]), [1, 4, 4])
        # one field: not a mosaic, and rig.json has no mosaic block
        ws2 = self.ws.parent / "Sh2-105"
        (ws2 / "output").mkdir(parents=True)
        raw2 = self.ws.parent / "raw2"
        write_raw(raw2, d2_flats=True)
        self.run_cli("local", ws2, "--lights", raw2 / "Light", "--calibration", raw2 / "Dark", raw2 / "Flat", raw2 / "Bias")
        r = self.run_cli("panels", ws2)
        self.assertIn("not a mosaic", r.stdout)
        self.assertFalse(json.loads((ws2 / "agentic" / "work" / "panels.json").read_text())["mosaic"])


class SessionTest(unittest.TestCase):
    """inputs, recipe, status, log and prefs: the files that make a session deterministic."""

    def setUp(self):
        base = Path(tempfile.mkdtemp())
        self.raw, self.ws, self.root = base / "raw", base / "Sh2-105", base
        (self.ws / "output").mkdir(parents=True)
        write_raw(self.raw, d2_flats=True)
        r = self.run_cli("local", self.ws, "--lights", self.raw / "Light", "--calibration", self.raw / "Dark", self.raw / "Flat", self.raw / "Bias")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    def run_cli(self, *args, stdin=None):
        env = dict(os.environ, ASTROAGENT_ROOT=str(self.root))
        return subprocess.run([sys.executable, str(SCRIPT), *map(str, args)], capture_output=True, text=True, timeout=60,
                              input=stdin, env=env)

    def out(self, name):
        return json.loads((self.ws / "output" / name).read_text())

    def add(self, step):
        r = self.run_cli("recipe", self.ws, "add", stdin=json.dumps(step))
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        return r

    def test_step_outcome_and_preview(self):
        self.run_cli("recipe", self.ws, "init")
        r = self.run_cli("recipe", self.ws, "add", stdin=json.dumps({"n": 1, "outcome": "the user kept 9 nights"}))
        self.assertEqual(r.returncode, 2)
        self.assertIn("outcome is one of accepted, adjusted, rejected", r.stderr)
        scratch = self.ws / "agentic" / "scratch"
        scratch.mkdir(parents=True)
        (scratch / "candidates.jpg").write_bytes(b"\xff\xd8jpeg")
        self.add({"n": 1, "outcome": "adjusted", "decision": "kept 9 nights", "preview": str(scratch / "candidates.jpg")})
        step = self.out("recipe.json")["steps"][0]
        self.assertEqual(step["preview"], "previews/s1_candidates.jpg")
        self.assertTrue((self.ws / "output" / "doc" / "previews" / "s1_candidates.jpg").is_file())
        self.assertEqual(self.out("report.json")["stages"][0]["preview"], "previews/s1_candidates.jpg")
        self.add({"n": 1, "preview": "previews/s1_candidates.jpg"})  # already under output/doc/: kept as it is
        self.assertEqual(self.out("recipe.json")["steps"][0]["preview"], "previews/s1_candidates.jpg")
        r = self.run_cli("recipe", self.ws, "add", stdin=json.dumps({"n": 1, "preview": "nowhere.jpg"}))
        self.assertEqual(r.returncode, 2)

    def test_prefs(self):
        r = self.run_cli("prefs")
        self.assertIn('"mode": "step"', r.stdout)
        self.assertIn("defaults", r.stdout)
        r = self.run_cli("prefs", "--set", "mode=autonomous", "palettes=Foraxx,HOO", "stretch.target_median=0.15", "checkpoints=palette,publish")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        p = json.loads((self.root / "preferences.json").read_text())
        self.assertEqual((p["mode"], p["palettes"], p["stretch"]["target_median"], p["checkpoints"]),
                         ("autonomous", ["Foraxx", "HOO"], 0.15, ["palette", "publish"]))
        r = self.run_cli("prefs", "--set", "mode=fast")
        self.assertEqual(r.returncode, 2)
        self.assertIn("mode: must be one of", r.stderr)
        self.assertEqual(json.loads((self.root / "preferences.json").read_text())["mode"], "autonomous")
        self.assertIn('"intent": "warm"', self.run_cli("prefs").stdout)  # the default look
        r = self.run_cli("prefs", "--set", "look.intent=reference", "look.reference=~/ref/m78.png", "look.strength=0.8")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertEqual(json.loads((self.root / "preferences.json").read_text())["look"],
                         {"intent": "reference", "reference": "~/ref/m78.png", "strength": 0.8})
        self.assertEqual(self.run_cli("prefs", "--set", "look.intent=dramatic").returncode, 2)
        self.assertIn('"previews": "pixinsight"', self.run_cli("prefs").stdout)  # images shown in PixInsight only
        self.assertEqual(self.run_cli("prefs", "--set", "previews=pixinsight+jpeg").returncode, 0)
        self.assertEqual(json.loads((self.root / "preferences.json").read_text())["previews"], "pixinsight+jpeg")
        self.assertEqual(self.run_cli("prefs", "--set", "previews=browser").returncode, 2)

    def test_inputs_lock_and_check(self):
        r = self.run_cli("inputs", self.ws)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("inputs locked:", r.stdout)
        inp = self.out("inputs.json")
        lights = [f for f in inp["frames"] if f["type"] == "light"]
        self.assertEqual(inp["totals"]["lights"], len(lights))
        self.assertTrue(all(f["night"] and f["filter"] and len(f["digest"]) == 64 for f in lights))
        self.assertEqual({f["type"] for f in inp["frames"]} - {"light"}, {"dark", "flat", "bias"})
        self.assertEqual(self.run_cli("validate", self.ws / "output" / "inputs.json").returncode, 0)
        # the same files: the same fingerprint, check passes, a rebuild is allowed
        self.assertEqual(self.run_cli("inputs", self.ws, "--check").returncode, 0)
        self.assertEqual(self.run_cli("inputs", self.ws).returncode, 0)
        self.assertEqual(self.out("inputs.json")["fingerprint"], inp["fingerprint"])
        # a light left out: check says so, a new lock needs --force
        rej = self.ws / "agentic" / "work" / "rejected.txt"
        rej.parent.mkdir(parents=True, exist_ok=True)
        rej.write_text(Path(lights[0]["path"]).name + "\n")
        r = self.run_cli("inputs", self.ws, "--reject", rej)
        self.assertEqual(r.returncode, 2)
        self.assertIn("locked", r.stderr)
        self.assertEqual(self.run_cli("inputs", self.ws, "--reject", rej, "--force").returncode, 0)
        self.assertEqual(self.out("inputs.json")["totals"]["rejected"], 1)
        r = self.run_cli("inputs", self.ws, "--check")
        self.assertEqual(r.returncode, 1)
        self.assertIn("added: 1", r.stdout)

    def test_recipe_phases_status_and_rerun(self):
        (self.root / "preferences.json").write_text(json.dumps({"mode": "autonomous", "checkpoints": ["stretch", "publish"]}))
        r = self.run_cli("recipe", self.ws, "init")
        self.assertIn("mode autonomous", r.stdout)
        self.add({"n": 1, "decision": "9 nights, narrowband"})
        # later stages need the inputs locked
        r = self.run_cli("recipe", self.ws, "add", stdin=json.dumps({"n": 5}))
        self.assertEqual(r.returncode, 2)
        self.assertIn("lock the inputs", r.stderr)
        for n in (0, 2, 3, 4, "4b"):
            self.add({"n": n, "status": "skipped" if n == 4 else "done"})
        self.assertEqual(self.run_cli("inputs", self.ws).returncode, 0)
        self.assertEqual(self.out("recipe.json")["inputs"]["fingerprint"], self.out("inputs.json")["fingerprint"])
        self.assertEqual(self.run_cli("recipe", self.ws, "phase", "prepare").returncode, 0)
        masters = self.ws / "output" / "wbpp" / "master"
        masters.mkdir(parents=True)
        (masters / "masterLight_D1.xisf").write_bytes(b"x" * 10)
        self.add({"n": 5, "params": {"run_wbpp": {"reference": "auto"}}, "gates": [{"id": "G2", "value": "SNR 212", "pass": True}]})
        r = self.run_cli("recipe", self.ws, "phase", "stack")
        self.assertEqual(r.returncode, 2)  # no outputs
        self.assertEqual(self.run_cli("recipe", self.ws, "phase", "stack", "--outputs", "output/wbpp/master/masterLight_D1.xisf").returncode, 0)
        linear = self.ws / "agentic" / "work" / "linear"
        linear.mkdir(parents=True)
        (linear / "Ha.xisf").write_bytes(b"x"); (linear / "OIII.xisf").write_bytes(b"x")
        for n in (6, 7, 8):
            self.add({"n": n})
        self.run_cli("recipe", self.ws, "phase", "linear", "--outputs", "agentic/work/linear/Ha.xisf", "agentic/work/linear/OIII.xisf")
        self.add({"n": 9, "decision": "s2", "rule": {"target_median": 0.18}, "params": {"run_stretch": {"target_median": 0.18}},
                  "auto": False})
        rec = self.out("recipe.json")
        self.assertTrue(next(s for s in rec["steps"] if s["n"] == "8")["auto"])
        self.assertFalse(next(s for s in rec["steps"] if s["n"] == "9")["auto"])
        # report.json is derived, in stage order, with integer stage numbers
        rep = self.out("report.json")
        self.assertEqual([s["n"] for s in rep["stages"]][:7], [0, 1, 2, 3, 4, "4b", 5])
        self.assertEqual(rep["stages"][-1]["decision"], "s2")
        r = self.run_cli("status", self.ws)
        self.assertIn("next: stage 10 (Composition and finishing)", r.stdout)
        self.assertIn("Linear", r.stdout)
        # re-run from the stretch: 9 goes stale, the look phase restarts from the linear files
        r = self.run_cli("recipe", self.ws, "rerun-from", "9")
        self.assertIn("1 later decision(s) marked stale", r.stdout)
        self.assertIn("agentic/work/linear/Ha.xisf", r.stdout)
        self.assertNotIn(9, [s["n"] for s in self.out("report.json")["stages"]])
        r = self.run_cli("status", self.ws)
        self.assertIn("next: stage 9", r.stdout)
        self.assertIn("resume from:", r.stdout)
        self.assertIn("checkpoint at this stage: stretch", r.stdout)
        self.add({"n": 9, "decision": "s1", "params": {"run_stretch": {"target_median": 0.12}}})
        s9 = next(s for s in self.out("recipe.json")["steps"] if s["n"] == "9")
        self.assertEqual((s9["status"], s9["decision"], s9["previous"][0]["decision"]), ("done", "s1", "s2"))
        # mode switch mid-session
        r = self.run_cli("recipe", self.ws, "mode", "step")
        self.assertIn("mode: step from stage 10", r.stdout)
        self.assertEqual(self.out("recipe.json")["modeChanges"][0]["to"], "step")
        self.assertEqual(self.run_cli("recipe", self.ws, "set", "palette=Foraxx", "path=narrowband").returncode, 0)
        self.assertEqual(self.out("report.json")["palette"], "Foraxx")
        self.assertEqual(self.run_cli("recipe", self.ws, "set", "steps=[]").returncode, 2)
        self.assertEqual(self.run_cli("validate", self.ws / "output" / "recipe.json").returncode, 0)
        # PROCESSING.md from the recipe and the inputs
        r = self.run_cli("log", self.ws)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        md = (self.ws / "output" / "PROCESSING.md").read_text()
        for text in ("# Sh2-105 · Foraxx", "## Data", "## Prepare", "## Stack", "| 9 Stars out, stretch | s1 |", "Phase output: `agentic/work/linear/Ha.xisf`",
                     "Mode: step (changed: autonomous → step at stage 10)"):
            self.assertIn(text, md)
        # an unknown stage is refused
        r = self.run_cli("recipe", self.ws, "add", stdin=json.dumps({"n": 13}))
        self.assertEqual(r.returncode, 2)


class ProfileTest(unittest.TestCase):
    """profile: an equipment profile drafted from the headers, completed by the interview, matched and planned."""

    def setUp(self):
        base = Path(tempfile.mkdtemp())
        self.raw, self.ws, self.root = base / "raw", base / "Sh2-105", base / "root"
        (self.ws / "output").mkdir(parents=True)
        self.root.mkdir()

    def run_cli(self, *args):
        env = dict(os.environ, ASTROAGENT_ROOT=str(self.root))
        return subprocess.run([sys.executable, str(SCRIPT), *map(str, args)], capture_output=True, text=True, timeout=60, env=env)

    def interview(self, name="refractor"):
        r = self.run_cli("profile", "detect", self.raw / "Light", "--name", name)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        return r

    def answer(self, name="refractor", *extra):
        return self.run_cli("profile", "set", name, "optics.aperture_mm=91", "optics.rotator=true", "filters.D1.confirmed=true",
                            "filters.D2.confirmed=true", "calibration.dark_validity_days=180", "calibration.flats=campaign",
                            "calibration.flat_calibration=bias", *extra)

    def test_interview_save_match_plan(self):
        write_raw(self.raw, d2_flats=True)
        r = self.interview()
        self.assertIn("camera ZWO ASI585MC Air · osc RGGB · 2.9 µm · 3840×2160 · gains 200 · set to -8 °C", r.stdout)
        self.assertIn("optics Askar 91F · 609 mm", r.stdout)
        self.assertIn("D1 (3 lights, looks like Askar Colour Magic D1)", r.stdout)
        for q in ("optics.aperture_mm", "optics.rotator", "filters.D1: looks like Askar Colour Magic D1 (multiband: Ha 6 nm, OIII 6 nm)",
                  "calibration.flats"):
            self.assertIn(q, r.stdout)
        self.assertNotIn("camera.color", r.stdout)
        self.assertNotIn("camera.cooled", r.stdout)
        # incomplete: refused
        r = self.run_cli("profile", "save", "refractor")
        self.assertEqual(r.returncode, 2)
        self.assertIn("not complete", r.stderr)
        r = self.answer()
        self.assertIn("0 question(s) left", r.stdout)
        self.assertEqual(self.run_cli("profile", "save", "refractor").returncode, 0)
        p = json.loads((self.root / "profiles" / "refractor.json").read_text())
        self.assertNotIn("draft", p)
        self.assertEqual([l["line"] for l in p["filters"][0]["lines"]], ["Ha", "OIII"])
        self.assertEqual(p["sites"][0]["latitude"], 45.5)
        r = self.run_cli("profile", "list")
        self.assertIn("refractor", r.stdout)
        self.assertIn("askar91f-asi585mc", r.stdout)  # the example
        # match: the camera, the focal length and the filters
        self.assertEqual(self.run_cli("local", self.ws, "--lights", self.raw / "Light", "--calibration", self.raw / "Dark",
                                      self.raw / "Flat", self.raw / "Bias").returncode, 0)
        r = self.run_cli("profile", "match", self.ws)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("profile: refractor", r.stdout)
        # inputs records it; plan derives the channels from the lines
        r = self.run_cli("inputs", self.ws)
        self.assertIn("profile refractor", r.stdout)
        self.assertEqual(json.loads((self.ws / "output" / "inputs.json").read_text())["profile"]["name"], "refractor")
        r = self.run_cli("profile", "plan", self.ws)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        plan = json.loads((self.ws / "agentic" / "work" / "channels.json").read_text())
        self.assertEqual(plan["path"], "narrowband")
        self.assertEqual({k: [s["expression"] for s in v] for k, v in plan["channels"].items()},
                         {"Ha": ["D1[0]"], "OIII": ["(D1[1] + D1[2]) / 2", "(D2[1] + D2[2]) / 2"], "SII": ["D2[0]"]})
        self.assertIn("SHO, Foraxx-style dynamic", plan["palettes"])
        # scan fills rig.json from the profile
        r = self.run_cli("scan", self.ws, "--profile", "refractor", "--set", "capture_location.site=Backyard", "capture_location.bortle=4")
        self.assertNotIn("Traceback", r.stderr)  # #25: the profile's filter loop shadowed the scan counts
        self.assertIn("light headers read", r.stdout)
        rig = json.loads((self.ws / "output" / "rig.json").read_text())
        self.assertEqual((rig["telescope"]["aperture_mm"], rig["provenance"]["telescope.aperture_mm"]), (91, "profile"))
        self.assertEqual(rig["filters"]["D1"], "Ha + OIII, 6 nm")
        rig.pop("tec_setpoint_c", None)  # an uncooled camera has no setpoint (#25)
        (self.ws / "output" / "rig.json").write_text(json.dumps(rig))
        r = self.run_cli("validate", self.ws / "output" / "rig.json")
        self.assertNotIn("tec_setpoint_c", r.stdout + r.stderr)
        # another camera: no match
        other = json.loads((self.root / "profiles" / "refractor.json").read_text()) | {"name": "mono"}
        other["camera"] = other["camera"] | {"model": "ZWO ASI2600MM Pro"}
        (self.root / "profiles" / "mono.json").write_text(json.dumps(other))
        self.assertIn("camera zwoasi585mcair is not zwoasi2600mmpro", self.run_cli("profile", "match", self.ws).stdout.replace("-", ""))

    def test_set_lines_and_example(self):
        write_raw(self.raw)
        self.interview("rig")
        r = self.run_cli("profile", "set", "rig", "filters.D1.lines=Ha/7,OIII/7", "filters.Ha.kind=line", "filters.Ha.lines=Ha/3")
        self.assertEqual(r.returncode, 0, r.stderr)
        p = json.loads((self.root / "profiles" / "rig.json").read_text())
        d1 = next(f for f in p["filters"] if f["name"] == "D1")
        self.assertEqual(d1["lines"], [{"line": "Ha", "nm": 656.3, "bandwidth_nm": 7.0}, {"line": "OIII", "nm": 500.7, "bandwidth_nm": 7.0}])
        self.assertNotIn("suggested", d1)
        self.assertEqual(next(f for f in p["filters"] if f["name"] == "Ha")["lines"][0]["bandwidth_nm"], 3.0)
        self.assertEqual(self.run_cli("profile", "set", "rig", "filters.D1.lines=Xy/3").returncode, 2)
        # the example ships complete and read-only; saved under a name it becomes the user's
        self.assertEqual(self.run_cli("profile", "set", "askar91f-asi585mc", "optics.aperture_mm=90").returncode, 2)
        ex = SCRIPT.parent.parent / "reference" / "profiles" / "askar91f-asi585mc.json"
        self.assertEqual(self.run_cli("profile", "save", "mine", "--file", ex).returncode, 0)
        self.assertEqual(self.run_cli("validate", self.root / "profiles" / "mine.json").returncode, 0)
        # detect does not overwrite a profile
        self.assertEqual(self.run_cli("profile", "detect", self.raw / "Light", "--name", "rig").returncode, 2)

    def test_uncooled_camera_matches_darks_without_temperature(self):
        write_raw(self.raw, d2_flats=True, dark_temp=-1.0)
        args = ["local", self.ws, "--lights", self.raw / "Light", "--calibration", self.raw / "Dark", self.raw / "Flat", self.raw / "Bias"]
        r = self.run_cli(*args)
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("dark_temp_far", r.stdout + r.stderr)
        self.interview("dslr")
        self.answer("dslr", "camera.cooled=false")
        self.assertEqual(self.run_cli("profile", "save", "dslr").returncode, 0)
        r = self.run_cli(*args, "--profile", "dslr")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("camera not cooled", r.stdout)

    def test_channel_plans(self):
        sys.path.insert(0, str(SCRIPT.parent))
        import astro_project as ap
        def plan(color, names):
            p = {"camera": {"color": color}, "filters": [dict(name=n, **ap.suggest_filter(n)) for n in names]}
            return ap.channel_plan(p, {n: {"hours": 1} for n in names})
        mono = plan("mono", ["Ha", "OIII", "SII", "L", "R", "G", "B"])
        self.assertEqual(mono["path"], "mixed")
        self.assertEqual(set(mono["channels"]), {"Ha", "OIII", "SII", "L", "R", "G", "B"})
        self.assertTrue({"SHO", "LRGB", "HaRGB"} <= set(mono["palettes"]))
        quad = plan("osc", ["Triad Ultra"])
        self.assertIn("Ha+SII", quad["channels"])
        self.assertIn("HOO with Ha+SII as red", quad["palettes"])
        self.assertEqual(plan("mono", ["L-eXtreme"])["path"], "narrowband")
        self.assertEqual(plan("osc", ["L-Pro"])["path"], "broadband")
        self.assertEqual(plan("osc", ["Mystery"])["unknown_filters"], ["Mystery"])
        # MGC's dual narrowband mode: a colour master through Ha + OIII only, with known bandwidths
        p = json.loads((SCRIPT.parent.parent / "reference" / "profiles" / "askar91f-asi585mc.json").read_text())
        both = ap.channel_plan(p, {"D1": {"hours": 1}, "D2": {"hours": 1}})
        self.assertEqual(both["mgc_dual_narrowband"], {"D1": {"ha": {"nm": 656.3, "bw": 6}, "oiii": {"nm": 500.7, "bw": 6}}})
        self.assertEqual(quad["mgc_dual_narrowband"], {})
        self.assertEqual(plan("mono", ["L-eXtreme"])["mgc_dual_narrowband"], {})
        # IDAS LPS-D1 is a broadband filter, not the Askar D1
        self.assertEqual(ap.suggest_filter("IDAS LPS-D1")["kind"], "broadband")


if __name__ == "__main__":
    unittest.main()
