#!/usr/bin/env python3
"""astro_project.py: describe and document one processed campaign. Standard library only (Python 3.9+).

Every file goes into the processing workspace laid out by the astro-processing skill:

  <workspace>/data/<OBJECT>/      the lights and calibration the Nebulis connector downloaded (read-only;
                                  manifest.json, lights/<night>/<filter>/, calibrations/, RIG_<rig>/ with
                                  several rigs), or a Nebulis WBPP export (manifest.json, Lights/, Darks/...),
                                  or the same layout made of links to the user's own folders, without Nebulis (local)
  <workspace>/output/rig.json     target, site, optics, camera, filters, sequences      (scan)
  <workspace>/output/research.json  object research written by the agent (schema: reference/research.md)
  <workspace>/output/report.json  the session report written by the agent (schema: reference/report.md)
  <workspace>/output/project.json PixInsight project description, one line            (project)
  <workspace>/output/doc/index.html            documentation page                     (doc)
  <workspace>/output/doc/session-report.html   what was done, stage by stage          (report)
  <workspace>/output/astrobin.json             AstroBin form fields, optional         (astrobin)
  <workspace>/output/reddit.json               r/astrophotography post, optional      (reddit)
  <workspace>/output/<NAME>.xpsm                process icons                          (icons, then xpsm)
  <workspace>/output/push/                     the project archive's content, standard layout (bundle)
  <workspace>/output/<NAME>_processing.zip     the project archive for Nebulis                 (bundle)

<NAME> is <OBJECT>_<PALETTE>_<YYYY-MM-DD>: the Nebulis object id (rig.json target.name), the palette from
report.json and the processing day. Every run names its PixInsight project, final files, icons and archive
from it (see the names command), so the archives pushed to Nebulis all share one layout.

Commands:
  local WS --lights DIR ... [--calibration DIR ...] [--object NAME] [--camera NAME] [--longitude DEG]
        [--reject FILE] [--precalibrated] [--no-links]
        without Nebulis: read the FITS headers of the user's folders, group the lights per night x filter x
        exposure (nights turn at local noon), match darks, flats, flat-darks and bias with the setup's rules, and
        write data/<OBJECT>/manifest.json (Nebulis' stacking-plan format, "source": "local", with the issues) and
        lights/<night>/<filter>/ + calibrations/<type>/<set>/ as links to the files. --reject leaves the lights of
        a sub review out. Exit 2 when the plan has errors. Never writes next to the user's files.
  panels WS [--export DIR] [--lights DIR ...] [--reject FILE] [--by-pointing] [--link]
        a mosaic's panels, from the names (ASIAIR <target>_<row>-<col>, NINA <target> Panel <n>) or the pointings:
        agentic/work/panels.json (panels, frames and hours per filter, centres, overlaps estimated from the pointings,
        warnings); --link builds agentic/work/wbpp_input with lights/<night>/<filter>/PANEL_<id>/ (links only) for
        WBPP's PANEL keyword. scan then adds the mosaic to rig.json.
  scan WS [--export DIR] [--lights DIR ...] [--object F] [--telescope F] [--site F] [--from RIG_JSON] [--set KEY=VALUE ...]
        build or update output/rig.json from the download's manifest.json, the FITS headers and the
        Nebulis JSON files (NebulisAPI.object, telescopes, site, saved by nebulis-io.js), when there are some;
        --from fills what is still empty from a previous project's rig.json; --set fills or corrects a field
        (dotted path, e.g. capture_location.elevation_m=750, filters.D1="Askar D1, Ha + OIII, 6 nm").
        Prints what is still missing. Exit 0 when rig.json is valid, 2 when fields are missing.
  validate FILE                   check rig.json, inputs.json, recipe.json or preferences.json against its schema
  inputs WS [--reject FILE] [--check] [--force]
        lock the frames of phase 1 in output/inputs.json (path, size, header digest of every light and calibration
        file, rejects, a fingerprint); --check compares the files on disk with it; a different set needs --force
  recipe WS init [--mode step|autonomous] [--object NAME] [--root DIR] [--force]
  recipe WS add [--file STEP.json]  (stdin by default) record a stage's decision; replaces an earlier one
  recipe WS phase prepare|stack|linear|look [--outputs FILE ...]   close a phase on the files the next one reads
  recipe WS mode step|autonomous | set KEY=VALUE ... | rerun-from STAGE
        output/recipe.json, every decision of the session; output/report.json is derived from it on every write
  status WS                       mode, phases, next stage and the files to reopen to resume
  log WS                          write output/PROCESSING.md from inputs.json, recipe.json and the call logs
  prefs [--root DIR] [--set KEY=VALUE ...] [--unset KEY ...]
        $ASTROAGENT_ROOT/preferences.json, the user's taste for every project
  profile detect DIR ... --name NAME [--force]   draft an equipment profile from FITS headers, print the questions left
  profile set NAME KEY=VALUE ...  record answers (filters by name: filters.D1.lines=Ha/6,OIII/6, filters.D1.confirmed=true)
  profile save NAME [--file F]    check and save $ASTROAGENT_ROOT/profiles/NAME.json (--file: start from an example)
  profile list | show NAME        the user's profiles and the shipped examples
  profile match WS|DIR            the profile that fits these lights (camera, focal length, filter names)
  profile plan WS [--profile NAME]   agentic/work/channels.json: path, channels per filter, palettes, from the lines
  project WS                      write output/project.json (needs rig.json; uses research.json, report.json)
  doc WS                          write output/doc/index.html
  report WS                       write output/doc/session-report.html (needs report.json)
  astrobin WS                     write output/astrobin.json
  reddit WS                       write output/reddit.json: title, image and body for r/astrophotography
                                  (exit 2 when a fact its rules require is missing)
  icons WS [--log FILE ...] [--from-seq N] [--exclude-view REGEX] [--exclude-seq N ...]
                                  read the pixinsight-connector call logs and write agentic/work/icons.json and
                                  agentic/work/icons.js, the PJSR to run with run_pjsr_file; --from-seq skips an
                                  earlier attempt, --exclude-view drops rejected candidates and diagnostic views,
                                  --exclude-seq drops calls by number; calls undone by restore_from_clone are left out
  xpsm WS [--pjsr-result FILE]    wrap what icons.js wrote (agentic/work/icons-result.json) into output/<NAME>.xpsm
  names WS [--date D] [--palette P]  print <NAME> and every file name derived from it (--json for a dict)
  bundle WS [--date D] [--add FILE ...] [--zip-dir DIR] [--no-zip]
                                  rebuild output/push/ in the standard layout with nebulis/report.json, zip it into
                                  output/<NAME>_processing.zip and print the NebulisAPI.uploadProject call

Exit codes: 0 ok, 1 usage error, 2 incomplete or invalid data.
"""
from __future__ import annotations

import argparse
import datetime as dt
import json
import math
import os
import posixpath
import re
import shutil
import sys
import zipfile
from collections import Counter, defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
SKILL = HERE.parent
SCHEMA = SKILL / "reference" / "rig.schema.json"
VERSION = "0.10.0"
FITS_EXT = (".fit", ".fits", ".fts")


def die(msg: str, code: int = 1) -> None:
    print(f"error: {msg}", file=sys.stderr)
    sys.exit(code)


# ─── FITS headers (primary HDU only, no pixel data read) ─────────────────────

def read_fits_header(path: Path) -> dict:
    cards: dict = {}
    with open(path, "rb") as fh:
        while True:
            block = fh.read(2880)
            if len(block) < 2880:
                break
            for i in range(0, 2880, 80):
                card = block[i:i + 80].decode("ascii", "replace")
                key = card[:8].strip()
                if key == "END":
                    return cards
                if card[8:10] != "= " or not key:
                    continue
                cards.setdefault(key, parse_fits_value(card[10:]))
    return cards


def parse_fits_value(raw: str):
    raw = raw.strip()
    if raw.startswith("'"):
        out, i = [], 1
        while i < len(raw):
            if raw[i] == "'":
                if i + 1 < len(raw) and raw[i + 1] == "'":
                    out.append("'"); i += 2; continue
                break
            out.append(raw[i]); i += 1
        return "".join(out).rstrip()
    value = raw.split("/", 1)[0].strip()
    if value in ("T", "F"):
        return value == "T"
    try:
        return int(value)
    except ValueError:
        pass
    try:
        return float(value)
    except ValueError:
        return value or None


def fnum(v):
    if v is None or isinstance(v, bool):
        return None
    if isinstance(v, (int, float)):
        return float(v)
    try:
        return float(str(v).strip())
    except ValueError:
        return sexagesimal(str(v))


def sexagesimal(s: str):
    """'+45 30 00' or '45:30:00' -> 45.5; None when it is not a number."""
    m = re.match(r"^\s*([+-]?)(\d+)[\s:dh°]+(\d+)[\s:m']+(\d+(?:\.\d+)?)", s)
    if not m:
        return None
    v = int(m.group(2)) + int(m.group(3)) / 60 + float(m.group(4)) / 3600
    return -v if m.group(1) == "-" else v


def fmt_ra(deg: float) -> str:
    h = (deg / 15) % 24
    hh, rem = int(h), (h - int(h)) * 60
    mm, ss = int(rem), (rem - int(rem)) * 60
    return f"{hh:02d}h {mm:02d}m {ss:04.1f}s"


def fmt_dec(deg: float) -> str:
    sign = "-" if deg < 0 else "+"
    d = abs(deg)
    dd, rem = int(d), (d - int(d)) * 60
    mm, ss = int(rem), (rem - int(rem)) * 60
    return f"{sign}{dd:02d}° {mm:02d}′ {ss:02.0f}″"


# ─── workspace ──────────────────────────────────────────────────────────────

class Workspace:
    def __init__(self, root: str):
        self.root = Path(root).expanduser().resolve()
        if not self.root.is_dir():
            die(f"workspace {self.root} does not exist")
        self.output = self.root / "output"
        self.work = self.root / "agentic" / "work"

    def out(self, name: str) -> Path:
        return self.output / name

    def load(self, name: str, required: bool = False):
        p = self.out(name)
        if not p.is_file():
            if required:
                die(f"{p} not found", 2)
            return None
        try:
            return json.loads(p.read_text(encoding="utf-8"))
        except ValueError as e:
            die(f"{p} is not valid JSON: {e}", 2)

    def save(self, name: str, data, minified: bool = False) -> Path:
        p = self.out(name)
        p.parent.mkdir(parents=True, exist_ok=True)
        text = json.dumps(data, ensure_ascii=False, separators=(",", ":")) if minified else json.dumps(data, ensure_ascii=False, indent=2)
        p.write_text(text + "\n", encoding="utf-8")
        return p

    def exports(self) -> list[Path]:
        data = self.root / "data"
        return sorted((m.parent for m in data.glob("*/manifest.json")), key=lambda p: p.stat().st_mtime) if data.is_dir() else []


# ─── scan ───────────────────────────────────────────────────────────────────

def files_under(folder: Path) -> list[Path]:
    return sorted(p for p in folder.rglob("*") if p.suffix.lower() in FITS_EXT and p.is_file()) if folder.is_dir() else []


def most_common(values):
    vals = [v for v in values if v is not None]
    return Counter(vals).most_common(1)[0][0] if vals else None


def as_int(v):
    return int(round(v)) if isinstance(v, (int, float)) and not isinstance(v, bool) else None


def light_roots(export: Path, extra: list[Path] | None = None) -> list[Path]:
    """The folders holding the lights, as <root>/<night>/<filter>/<file>: Lights/ of a Nebulis WBPP export
    (NIGHT_<date>/FILTER_<filter>), or lights/ of a Nebulis connector download (<date>/<filter>), at the object
    folder or in each RIG_<rig> folder when the object was shot through several rigs."""
    roots = list(extra or [])
    for name in ("Lights", "lights"):
        roots += [export / name] + sorted(export.glob(f"RIG_*/{name}"))
    seen, out = set(), []
    for r in roots:
        if not r.is_dir():
            continue
        st = r.stat()
        key = (st.st_dev, st.st_ino)  # Lights/ and lights/ are one folder on a case-insensitive disk
        if key not in seen:
            seen.add(key)
            out.append(r)
    return out


def folder_key(text: str) -> str:
    """A night or filter folder name compared loosely: no NIGHT_/FILTER_ prefix, case and punctuation ignored."""
    t = re.sub(r"^(NIGHT|FILTER)_", "", str(text))
    return re.sub(r"[^a-z0-9]", "", t.lower())


def scan_export(export: Path, lights_dirs: list[Path] | None = None) -> tuple[dict, dict]:
    """Returns (sequences+nights, header facts) from manifest.json and the FITS headers of the lights.
    `export` is a Nebulis WBPP export or a folder the Nebulis connector downloaded into: both carry the stacking
    plan as manifest.json."""
    manifest = json.loads((export / "manifest.json").read_text(encoding="utf-8"))
    groups = manifest.get("groups") or []
    roots = light_roots(export, lights_dirs)
    lights = [p for r in roots for p in files_under(r)]
    headers = []
    for p in lights:
        try:
            headers.append(read_fits_header(p))
        except OSError:
            continue

    # nights: one row per manifest group, counts checked against the files on disk. A connector download names
    # the filter folder after the files' own filter name (Halpha) while the plan uses the canonical one (Ha):
    # when no folder matches the group's filter, the check is made over the whole night.
    on_disk, per_night = Counter(), Counter()
    for r in roots:
        for p in files_under(r):
            parts = p.relative_to(r).parts
            if len(parts) >= 3:
                on_disk[(folder_key(parts[0]), folder_key(parts[1]))] += 1
                per_night[folder_key(parts[0])] += 1
    kept_per_night = Counter()
    for g in groups:
        kept_per_night[folder_key(g.get("night") or "")] += int(g.get("kept") or 0)
    night_checked = set()
    nights, warnings = [], []
    for g in groups:
        filt = g.get("filter") or "none"
        kept = int(g.get("kept") or 0)
        nk = folder_key(g.get("night") or "")
        found = on_disk.get((nk, folder_key(filt)))
        if not manifest.get("includeNotKept"):
            if found is not None and found != kept:
                warnings.append(f"{g.get('night')} {filt}: manifest says {kept} kept, {found} files on disk")
            elif found is None and per_night.get(nk) and nk not in night_checked:
                night_checked.add(nk)
                if per_night[nk] != kept_per_night[nk]:
                    warnings.append(f"{g.get('night')}: manifest says {kept_per_night[nk]} kept, {per_night[nk]} files on disk")
        nights.append({
            "date": g.get("night"), "filter": filt, "exposure_s": g.get("exposureSec"), "gain": as_int(g.get("gain")),
            "bin": as_int(g.get("binning")), "temp_c": g.get("sensorTempC"), "subs": kept, "subs_total": int(g.get("frames") or kept),
            "darks": (g.get("dark") or {}).get("fileCount"), "flats": (g.get("flat") or {}).get("fileCount"),
            "biases": (g.get("bias") or {}).get("fileCount"), "flat_darks": (g.get("flatDark") or {}).get("fileCount"),
        })

    agg: dict = {}
    for n in nights:
        k = (n["filter"], n["exposure_s"], n["gain"], n["bin"])
        a = agg.setdefault(k, {"filter": n["filter"], "exposure_s": n["exposure_s"], "gain": n["gain"], "bin": n["bin"] or 1,
                               "subs": 0, "subs_total": 0, "temps": [], "dates": set()})
        a["subs"] += n["subs"]; a["subs_total"] += n["subs_total"]
        a["temps"].append(n["temp_c"]); a["dates"].add(n["date"])
    seq_lights = [{"filter": a["filter"], "exposure_s": a["exposure_s"], "gain": a["gain"], "bin": a["bin"], "subs": a["subs"],
                   "subs_total": a["subs_total"], "temp_c": most_common(a["temps"]), "dates": sorted(a["dates"])}
                  for a in sorted(agg.values(), key=lambda a: (a["filter"], a["exposure_s"] or 0))]

    def calib(kind: str, with_filter: bool):
        seen: dict = {}
        for g in groups:
            c = g.get(kind)
            if not c:
                continue
            key = (c.get("name"), g.get("night") if with_filter else None)
            if key in seen:
                continue
            date = (c.get("capturedAt") or "")[:10] or (g.get("night") if with_filter else None)
            seen[key] = {"name": c.get("name"), "filter": c.get("filter"), "exposure_s": c.get("exposureSec"),
                         "gain": as_int(c.get("gain")), "bin": as_int(c.get("binning")), "temp_c": c.get("sensorTempC"),
                         "subs": int(c.get("fileCount") or 0), "source": c.get("source") or "matched",
                         "dates": [date] if date else []}
        # flats of one set used on several nights: merge the dates
        merged: dict = {}
        for (name, _), v in seen.items():
            if name in merged:
                merged[name]["dates"] = sorted(set(merged[name]["dates"]) | set(v["dates"]))
            else:
                merged[name] = v
        return list(merged.values())

    seqs = {"lights": seq_lights, "darks": calib("dark", False), "flats": calib("flat", True),
            "biases": calib("bias", False), "flat_darks": calib("flatDark", True)}

    h0 = headers[0] if headers else {}
    facts = {
        "object": h0.get("OBJECT"),
        "telescope": h0.get("TELESCOP"),
        "camera": h0.get("INSTRUME"),
        "focal_length": most_common(fnum(h.get("FOCALLEN")) for h in headers),
        "pixel_size": most_common(fnum(h.get("XPIXSZ")) for h in headers),
        "width": h0.get("NAXIS1"), "height": h0.get("NAXIS2"),
        "bayer": h0.get("BAYERPAT"),
        "ra": header_ra(h0),
        "dec": header_dec(h0),
        "site_lat": fnum(h0.get("SITELAT")), "site_long": fnum(h0.get("SITELONG")),
        "site_elev": fnum(h0.get("SITEELEV")),
        "set_temp": most_common(fnum(h.get("SET-TEMP")) for h in headers) if any("SET-TEMP" in h for h in headers)
        else most_common(round(fnum(h.get("CCD-TEMP")), 0) for h in headers if fnum(h.get("CCD-TEMP")) is not None),
        "binning": most_common(as_int(h.get("XBINNING")) for h in headers),
        "lights_read": len(headers),
    }
    return {"sequences": seqs, "nights": nights, "warnings": warnings, "nights_list": manifest.get("nights") or []}, facts


def header_ra(h: dict):
    """RA in degrees: numeric RA (degrees, as ASIAIR and NINA write it) or OBJCTRA in hours."""
    if isinstance(h.get("RA"), (int, float)) and not isinstance(h.get("RA"), bool):
        return float(h["RA"])
    v = sexagesimal(str(h.get("OBJCTRA") or ""))
    return v * 15 if v is not None else None


def header_dec(h: dict):
    if isinstance(h.get("DEC"), (int, float)) and not isinstance(h.get("DEC"), bool):
        return float(h["DEC"])
    return sexagesimal(str(h.get("OBJCTDEC") or ""))


def set_path(d: dict, dotted: str, value) -> None:
    keys = dotted.split(".")
    for k in keys[:-1]:
        d = d.setdefault(k, {})
    d[keys[-1]] = value


def get_path(d: dict, dotted: str):
    for k in dotted.split("."):
        if not isinstance(d, dict) or k not in d:
            return None
        d = d[k]
    return d


def coerce(text: str):
    t = text.strip()
    if t.lower() in ("null", "none", ""):
        return None
    if t.lower() in ("true", "false"):
        return t.lower() == "true"
    try:
        return int(t)
    except ValueError:
        pass
    try:
        return float(t)
    except ValueError:
        return t


def load_json_arg(path: str | None):
    if not path:
        return None
    try:
        return json.loads(Path(path).expanduser().read_text(encoding="utf-8"))
    except (OSError, ValueError) as e:
        die(f"cannot read {path}: {e}")


def cmd_scan(args) -> int:
    ws = Workspace(args.workspace)
    exports = [Path(args.export).expanduser().resolve()] if args.export else ws.exports()
    if not exports:
        die(f"no folder with a manifest.json under {ws.root / 'data'}: download the lights with the Nebulis "
            "connector (NebulisAPI.download, dest <workspace>/data/<OBJECT>) first", 2)
    export = exports[-1]
    if len(exports) > 1 and not args.export:
        print(f"note: {len(exports)} downloads in data/, using the newest: {export.name} (choose with --export)")
    lights_dirs = [Path(d).expanduser().resolve() for d in args.lights or []]
    scanned, f = scan_export(export, lights_dirs)
    if not f["lights_read"]:
        print(f"note: no light found under {export} (Lights/, lights/, RIG_*/lights/); pass the lights folder with --lights")
    obj = load_json_arg(args.object) or {}
    tels = load_json_arg(args.telescope)
    site = load_json_arg(args.site) or {}
    tel = None
    if isinstance(tels, list) and tels:
        tel = next((t for t in tels if t.get("model") and f.get("telescope") and t["model"].lower() in str(f["telescope"]).lower()), None)
        tel = tel or next((t for t in tels if obj.get("primaryTelescopeId") == t.get("id")), None) or (tels[0] if len(tels) == 1 else None)
        if tel is None:
            print("note: several Nebulis telescope profiles and none matches the headers; pass the right one with --set telescope.model=...")
    elif isinstance(tels, dict):
        tel = tels
    oc = None
    if tel:
        ocs = tel.get("opticalConfigs") or []
        oc = next((o for o in ocs if o.get("id") == tel.get("activeOpticalConfigId")), None) or (ocs[0] if ocs else None)
        if f.get("focal_length") and ocs:
            oc = min(ocs, key=lambda o: abs((o.get("focalLengthMm") or 0) - f["focal_length"]))

    rig = ws.load("rig.json") or {}
    prov = rig.get("provenance", {})

    def put(path: str, value, source: str):
        if value in (None, "", []):
            return
        if get_path(rig, path) not in (None, "", []) and prov.get(path) == "user":
            return  # never override what the user set
        set_path(rig, path, value)
        prov[path] = source

    # target
    put("target.name", obj.get("id") or f.get("object") or ws.root.name, "nebulis-object" if obj.get("id") else "fits")
    nick = (obj.get("nicknames") or [None])[0]
    put("target.common_name", nick, "nebulis-object")
    put("target.aliases", [a for a in (obj.get("aliases") or []) if a], "nebulis-object")
    put("target.object_type", obj.get("type"), "nebulis-object")
    put("target.constellation", obj.get("constellation"), "nebulis-object")
    if obj.get("ra") and obj.get("dec"):
        put("target.coordinates_j2000", {"ra": obj["ra"], "dec": obj["dec"]}, "nebulis-object")
    elif f.get("ra") is not None and f.get("dec") is not None:
        put("target.coordinates_j2000", {"ra": fmt_ra(f["ra"]), "dec": fmt_dec(f["dec"])}, "fits")
    # site: headers for where it was shot, Nebulis for its name and sky
    put("capture_location.site", site.get("name"), "nebulis-site")
    put("capture_location.latitude", round(f["site_lat"], 4) if f.get("site_lat") is not None else None, "fits")
    put("capture_location.longitude", round(f["site_long"], 4) if f.get("site_long") is not None else None, "fits")
    if get_path(rig, "capture_location.latitude") is None:
        put("capture_location.latitude", site.get("latitude"), "nebulis-site")
        put("capture_location.longitude", site.get("longitude"), "nebulis-site")
    put("capture_location.elevation_m", f.get("site_elev"), "fits")
    put("capture_location.bortle", site.get("bortleClass"), "nebulis-site")
    # optics and camera
    put("telescope.model", (tel or {}).get("model") or f.get("telescope"), "nebulis-telescope" if tel else "fits")
    put("telescope.focal_length_mm", f.get("focal_length") or (oc or {}).get("focalLengthMm"), "fits" if f.get("focal_length") else "nebulis-telescope")
    put("camera.model", f.get("camera"), "fits")
    put("camera.pixel_size_um", f.get("pixel_size") or (oc or {}).get("pixelSizeUm"), "fits" if f.get("pixel_size") else "nebulis-telescope")
    if f.get("width") and f.get("height"):
        put("camera.resolution_px", f"{f['width']}x{f['height']}", "fits")
    put("camera.bayer_pattern", f.get("bayer"), "fits")
    sensor_type = (tel or {}).get("rig", {}).get("sensorType") or ("color" if f.get("bayer") else None)
    put("camera.sensor_type", sensor_type, "nebulis-telescope" if (tel or {}).get("rig", {}).get("sensorType") else "fits")
    put("tec_setpoint_c", f.get("set_temp"), "fits")
    put("binning", f.get("binning") or 1, "fits")
    # filters: keep descriptions already given
    filters = dict(rig.get("filters") or {})
    for s in scanned["sequences"]["lights"]:
        filters.setdefault(s["filter"], "")
    rig["filters"] = filters
    rig["sequences"] = scanned["sequences"]
    rig["nights"] = scanned["nights"]
    prov["sequences"] = prov["nights"] = "manifest"
    panels_file = ws.work / "panels.json"
    panels = json.loads(panels_file.read_text(encoding="utf-8")) if panels_file.is_file() else {}
    if panels.get("mosaic"):
        rig["mosaic"] = {"panels": len(panels["panels"]), "layout": panels.get("layout"),
                         "detail": [{"id": q["id"], "frames": q["frames"], "nights": len(q["nights"]),
                                     "hours": {k: v["hours"] for k, v in q["filters"].items()}} for q in panels["panels"]]}
        prov["mosaic"] = "panels"
    else:
        rig.pop("mosaic", None)

    # a previous project's rig.json fills what is still empty: the rig and the site rarely change between projects
    prev = load_json_arg(args.from_rig)
    if prev:
        def fill(prefix: str, value):
            if isinstance(value, dict):
                for k, v in value.items():
                    fill(f"{prefix}.{k}", v)
            elif get_path(rig, prefix) in (None, "", []) and value not in (None, "", []):
                set_path(rig, prefix, value)
                prov[prefix] = "previous"
        for section in ("capture_location", "telescope", "camera", "mount", "filters"):
            if section in prev:
                fill(section, prev[section])
        for key in ("tec_setpoint_c", "binning"):
            fill(key, prev.get(key))

    # the equipment profile fills the rig fields still empty, and describes each filter from its lines
    if getattr(args, "profile", None):
        prof = load_profile(args.profile, getattr(args, "root", None))
        o, c = prof.get("optics") or {}, prof.get("camera") or {}
        def pfill(key, value):
            if value not in (None, "", []) and get_path(rig, key) in (None, "", []):
                set_path(rig, key, value)
                prov[key] = "profile"
        pfill("telescope.model", o.get("telescope"))
        pfill("telescope.aperture_mm", o.get("aperture_mm"))
        pfill("camera.model", c.get("model"))
        pfill("camera.sensor", c.get("sensor"))
        pfill("camera.sensor_type", {"osc": "color", "mono": "mono"}.get(c.get("color")))
        for pf in prof.get("filters") or []:  # not f: f holds the scan counts printed below
            for n in [pf["name"]] + list(pf.get("aliases") or []):
                if n in (rig.get("filters") or {}) and not rig["filters"][n]:
                    lines = " + ".join(f"{l['line']}" for l in pf.get("lines") or [])
                    bws = {l.get("bandwidth_nm") for l in pf.get("lines") or []} - {None}
                    rig["filters"][n] = ", ".join(x for x in (pf.get("model"), lines, f"{min(bws):g} nm" if len(bws) == 1 else None,
                                                              None if lines else pf["kind"]) if x)
                    prov[f"filters.{n}"] = "profile"
        if c.get("cooled") and rig.get("tec_setpoint_c") is None:
            print("note: the profile says the camera is cooled but no SET-TEMP was read: pass --set tec_setpoint_c=<°C>")

    for item in args.set or []:
        if "=" not in item:
            die(f"--set expects KEY=VALUE, got {item!r}")
        k, v = item.split("=", 1)
        set_path(rig, k.strip(), coerce(v))
        prov[k.strip()] = "user"

    # computed
    fl, ap, px = get_path(rig, "telescope.focal_length_mm"), get_path(rig, "telescope.aperture_mm"), get_path(rig, "camera.pixel_size_um")
    if fl and ap and not get_path(rig, "telescope.focal_ratio"):
        set_path(rig, "telescope.focal_ratio", round(fl / ap, 2)); prov["telescope.focal_ratio"] = "computed"
    if fl and px:
        set_path(rig, "telescope.image_scale_arcsec_px", round(206.265 * px / fl, 3)); prov["telescope.image_scale_arcsec_px"] = "computed"
    rig["provenance"] = dict(sorted(prov.items()))
    order = ["target", "capture_location", "telescope", "camera", "mount", "filters", "tec_setpoint_c", "binning",
             "mosaic", "sequences", "nights", "provenance"]
    rig = {k: rig[k] for k in order if k in rig} | {k: v for k, v in rig.items() if k not in order}
    path = ws.save("rig.json", rig)

    total = sum(s["subs"] * (s["exposure_s"] or 0) for s in rig["sequences"]["lights"])
    print(f"rig.json: {path}")
    print(f"data {export.name} · {f['lights_read']} light headers read · {len(rig['nights'])} night/filter groups · "
          f"{sum(s['subs'] for s in rig['sequences']['lights'])} subs kept · {total / 3600:.1f} h")
    for s in rig["sequences"]["lights"]:
        print(f"  {s['filter']:<8} {s['subs']:>4} × {s['exposure_s']} s  gain {s['gain']}  bin {s['bin']}  "
              f"{len(s['dates'])} night(s)  {s['subs'] * (s['exposure_s'] or 0) / 3600:.1f} h")
    for w in scanned["warnings"]:
        print(f"warning: {w}")
    missing = schema_errors(rig)
    empty_filters = [k for k, v in rig["filters"].items() if not v]
    advisory = [p for p in ("target.common_name", "telescope.aperture_mm", "camera.sensor", "capture_location.elevation_m")
                if get_path(rig, p) in (None, "")]
    if empty_filters:
        advisory.append("filters." + ", filters.".join(empty_filters) + " (vendor, model, passbands)")
    if missing:
        print("missing (required):")
        for m in missing:
            print(f"  - {m}")
    if advisory:
        print("missing (recommended): " + "; ".join(advisory))
    if missing:
        print("fill with: astro_project.py scan WS --set KEY=VALUE ...")
        return 2
    print("rig.json OK")
    return 0


# ─── local: the data without Nebulis ────────────────────────────────────────
#
# Reads the FITS headers of the user's own folders, groups the lights per night x filter x exposure, matches the
# calibration with the setup's rules (astro-processing reference/calibration-rules.md) and lays the data out as the
# Nebulis connector does: data/<OBJECT>/manifest.json, lights/<night>/<filter>/ and calibrations/<type>/<set>/, made
# of symbolic links to the files where they are. Every later step (scan, subframe selection, WBPP, bundle) then reads
# one layout, whatever the source. Nothing is written next to the user's files.

CAL_DIRS = {"dark": "darks", "flat": "flats", "flatDark": "flat-darks", "bias": "bias"}
FILTER_ALIASES = {"halpha": "ha", "h": "ha", "hydrogenalpha": "ha", "o3": "oiii", "oxygen": "oiii", "s2": "sii",
                  "sulfur": "sii", "sulphur": "sii", "l": "lum", "luminance": "lum", "clear": "lum", "r": "red", "g": "green",
                  "b": "blue", "": "none", "noFilter": "none", "nofilter": "none", "na": "none"}
EXPIRY_DAYS = 180
DARK_TEMP_TOLERANCE = 2.0


def filter_key(name) -> str:
    k = folder_key(name or "")
    return FILTER_ALIASES.get(k, k)


def frame_type(h: dict, path: Path) -> str | None:
    """light, dark, flat, flatDark or bias, from IMAGETYP, else from the folder and file names."""
    for text in (str(h.get("IMAGETYP") or h.get("FRAME") or ""), " ".join(p for p in path.parts[-3:])):
        t = re.sub(r"[^a-z]", "", text.lower())
        if not t:
            continue
        if "flat" in t and "dark" in t:
            return "flatDark"
        for word, kind in (("light", "light"), ("flat", "flat"), ("dark", "dark"), ("bias", "bias"), ("offset", "bias"),
                           ("zero", "bias")):
            if word in t:
                return kind
    return None


def obs_time(h: dict):
    raw = str(h.get("DATE-OBS") or h.get("DATE") or "").strip()
    if not raw:
        return None
    raw = raw.replace("Z", "")
    if "." in raw:
        head, frac = raw.split(".", 1)
        raw = head + "." + (re.sub(r"\D", "", frac) + "000000")[:6]
    for fmt in ("%Y-%m-%dT%H:%M:%S.%f", "%Y-%m-%dT%H:%M:%S", "%Y-%m-%d"):
        try:
            return dt.datetime.strptime(raw, fmt)
        except ValueError:
            continue
    return None


def night_of(t, longitude) -> str | None:
    """The night a frame belongs to: the local solar date at the start of the evening (the day before for frames
    taken after midnight), with the night turning at local noon."""
    if t is None:
        return None
    local = t + dt.timedelta(hours=(longitude or 0.0) / 15.0)
    return (local - dt.timedelta(hours=12)).date().isoformat()


def describe_frame(path: Path, longitude):
    try:
        h = read_fits_header(path)
    except OSError:
        return None
    t = obs_time(h)
    lon = longitude if longitude is not None else fnum(h.get("SITELONG"))
    angle = fnum(h.get("ROTATANG")) if h.get("ROTATANG") is not None else fnum(h.get("ROTATOR"))
    temp = fnum(h.get("CCD-TEMP")) if h.get("CCD-TEMP") is not None else fnum(h.get("SET-TEMP"))
    exposure = fnum(h.get("EXPTIME")) if h.get("EXPTIME") is not None else fnum(h.get("EXPOSURE"))
    proc = str(h.get("PROC") or "").strip().lower() in ("true", "t", "1") or h.get("PROC") is True
    base, panel = panel_of(h.get("OBJECT"), path.name)
    return {
        "path": str(path), "type": frame_type(h, path), "object": h.get("OBJECT"), "base": base, "panel": panel,
        "camera": (str(h.get("INSTRUME")).strip() or None) if h.get("INSTRUME") else None,
        "filter": (str(h.get("FILTER")).strip() or None) if h.get("FILTER") not in (None, "") else None,
        "exposure": exposure, "gain": as_int(fnum(h.get("GAIN"))), "binning": as_int(fnum(h.get("XBINNING"))) or 1,
        "temp": temp, "angle": angle, "time": t, "night": night_of(t, lon), "longitude": lon,
        "focal": fnum(h.get("FOCALLEN")), "bytes": path.stat().st_size,
        "calibrated": proc or bool(re.search(r"_cal(ibrated)?\.", path.name.lower())),
    }


def fmt_num(v) -> str:
    if v is None:
        return "?"
    return f"{v:g}"


def calibration_sets(frames: list) -> dict:
    """Calibration frames grouped into sets: darks by camera, exposure, gain, binning and temperature; flats by
    camera, filter, gain, binning, angle and night; flat-darks by camera, exposure, gain and binning; bias by camera,
    gain and binning."""
    sets: dict = {}
    for f in frames:
        kind = f["type"]
        temp = round(f["temp"]) if f["temp"] is not None else None
        angle = round(f["angle"]) if f["angle"] is not None else None
        exp = round(f["exposure"], 2) if f["exposure"] is not None else None
        if kind == "dark":
            key = (kind, f["camera"], exp, f["gain"], f["binning"], temp)
            name = f"Dark_{fmt_num(exp)}s_G{fmt_num(f['gain'])}_B{f['binning']}_{fmt_num(temp)}C"
        elif kind == "flat":
            key = (kind, f["camera"], filter_key(f["filter"]), f["gain"], f["binning"], angle, f["night"])
            name = f"Flat_{f['filter'] or 'none'}_G{fmt_num(f['gain'])}_B{f['binning']}_{f['night']}" + (f"_{angle}deg" if angle is not None else "")
        elif kind == "flatDark":
            key = (kind, f["camera"], exp, f["gain"], f["binning"])
            name = f"FlatDark_{fmt_num(exp)}s_G{fmt_num(f['gain'])}_B{f['binning']}"
        elif kind == "bias":
            key = (kind, f["camera"], f["gain"], f["binning"])
            name = f"Bias_G{fmt_num(f['gain'])}_B{f['binning']}"
        else:
            continue
        s = sets.setdefault(key, {"type": kind, "name": re.sub(r"[^\w.+-]", "_", name), "camera": f["camera"], "files": [],
                                  "temps": [], "exposures": [], "times": [], "filter": f["filter"] if kind == "flat" else None,
                                  "gain": f["gain"], "binning": f["binning"], "angle": angle if kind == "flat" else None,
                                  "night": f["night"] if kind == "flat" else None, "bytes": 0})
        s["files"].append(f["path"]); s["bytes"] += f["bytes"]
        s["temps"].append(f["temp"]); s["exposures"].append(f["exposure"]); s["times"].append(f["time"])
    names = Counter(s["name"] for s in sets.values())
    seen = Counter()
    out = {}
    for key, s in sets.items():
        if names[s["name"]] > 1:  # two cameras with the same settings
            seen[s["name"]] += 1
            s["name"] = f"{s['name']}_{seen[s['name']]}"
        temps = sorted(t for t in s["temps"] if t is not None)
        exps = sorted(e for e in s["exposures"] if e is not None)
        times = [t for t in s["times"] if t is not None]
        s["sensorTempC"] = round(temps[len(temps) // 2], 1) if temps else None
        s["exposureSec"] = exps[len(exps) // 2] if exps else None
        s["capturedAt"] = max(times).isoformat() if times else None
        for k in ("temps", "exposures", "times"):
            del s[k]
        out[key] = s
    return out


def same(a, b) -> bool:
    """Equal when both are known; an unknown value does not rule a set out."""
    return a is None or b is None or a == b


def close_exposure(a, b, rel: float = 0.01, floor: float = 0.5) -> bool:
    return a is not None and b is not None and abs(a - b) <= max(floor, rel * max(a, b))


def days_between(night: str, set_: dict) -> int | None:
    ref = set_.get("night") or (set_.get("capturedAt") or "")[:10]
    if not ref or not night:
        return None
    try:
        return abs((dt.date.fromisoformat(night) - dt.date.fromisoformat(ref)).days)
    except ValueError:
        return None


def nearest(group: dict, sets: list, kind: str) -> dict | None:
    """The closest set of `kind` and every setting that keeps it out, as Nebulis' plan says it."""
    best = None
    for s in sets:
        if s["type"] != kind:
            continue
        why = []
        if not same(s["camera"], group["camera"]):
            why.append(f"camera {s['camera']} instead of {group['camera']}")
        if kind == "flat" and filter_key(s["filter"]) != filter_key(group["filter"]):
            why.append(f"filter {s['filter']} instead of {group['filter']}")
        if not same(s["gain"], group["gain"]):
            why.append(f"gain {s['gain']} instead of {group['gain']}")
        if s["binning"] != group["binning"]:
            why.append(f"bin {s['binning']} instead of {group['binning']}")
        if kind == "dark":
            if not close_exposure(s["exposureSec"], group["exposureSec"]):
                why.append(f"exposure {fmt_num(s['exposureSec'])} s instead of {fmt_num(group['exposureSec'])} s")
            if s["sensorTempC"] is not None and group["sensorTempC"] is not None and abs(s["sensorTempC"] - group["sensorTempC"]) > DARK_TEMP_TOLERANCE:
                why.append(f"{s['sensorTempC']:g} °C instead of {group['sensorTempC']:g} °C")
        if best is None or len(why) < len(best["why"]):
            best = {"name": s["name"], "why": why}
    return best


def cal_entry(s: dict, source: str = "matched", **extra) -> dict:
    e = {"type": s["type"], "name": s["name"], "folderName": CAL_DIRS[s["type"]], "key": s["name"], "source": source,
         "fileCount": len(s["files"]), "bytes": s["bytes"], "exposureSec": s["exposureSec"], "gain": s["gain"],
         "binning": s["binning"], "sensorTempC": s["sensorTempC"], "filter": s["filter"], "capturedAt": s["capturedAt"],
         "cameraAngleDeg": s["angle"], "isExpired": False}
    e.update(extra)
    return e


def expired(night: str, s: dict) -> int | None:
    if not s.get("capturedAt") or not night:
        return None
    try:
        age = (dt.date.fromisoformat(night) - dt.date.fromisoformat(s["capturedAt"][:10])).days
    except ValueError:
        return None
    return age if age > EXPIRY_DAYS else None


def match_group(g: dict, sets: list) -> None:
    """Fills g's dark, flat, flatDark, bias and issues with the setup's rules R1-R8."""
    issue = lambda code, severity, **d: g["issues"].append({"code": code, "severity": severity, **d})
    if g["exposureSec"] is None:
        issue("unknown_settings", "warning", detail="EXPTIME missing in the lights' headers")
    # dark: same camera, gain, binning and exposure; temperature within 2 °C (R4). The FILTER header of darks is
    # never read (R7).
    darks = [s for s in sets if s["type"] == "dark" and same(s["camera"], g["camera"]) and same(s["gain"], g["gain"])
             and s["binning"] == g["binning"] and close_exposure(s["exposureSec"], g["exposureSec"])]
    def dtemp(s):
        return abs(s["sensorTempC"] - g["sensorTempC"]) if s["sensorTempC"] is not None and g["sensorTempC"] is not None else 0.0
    darks.sort(key=lambda s: (dtemp(s), -(dt.datetime.fromisoformat(s["capturedAt"]).timestamp() if s["capturedAt"] else 0)))
    if darks and dtemp(darks[0]) <= DARK_TEMP_TOLERANCE:
        d = darks[0]
        g["dark"] = cal_entry(d, deltaTempC=round(dtemp(d), 1))
        age = expired(g["night"], d)
        if age:
            g["dark"]["isExpired"] = True
            issue("dark_expired", "warning", set=d["name"], days=age)
    elif darks:
        issue("dark_temp_far", "error", set=darks[0]["name"], deltaTempC=round(dtemp(darks[0]), 1))
    else:
        issue("no_dark", "error", nearest=nearest(g, sets, "dark"))
    # flat: same filter (R2), camera, binning; the same night first, else the closest (R1); the same camera angle
    # (R3) when the headers carry one.
    flats = [s for s in sets if s["type"] == "flat" and filter_key(s["filter"]) == filter_key(g["filter"])
             and same(s["camera"], g["camera"]) and s["binning"] == g["binning"]]
    if flats:
        angle_ok = lambda s: s["angle"] is None or g["cameraAngleDeg"] is None or abs(((s["angle"] - g["cameraAngleDeg"]) + 180) % 360 - 180) <= 1
        flats.sort(key=lambda s: (not angle_ok(s), days_between(g["night"], s) if days_between(g["night"], s) is not None else 9999))
        f = flats[0]
        g["flat"] = cal_entry(f)
        days = days_between(g["night"], f)
        if not angle_ok(f):
            issue("flat_other_angle", "warning", set=f["name"], flatAngleDeg=f["angle"], lightAngleDeg=g["cameraAngleDeg"])
        if days:
            issue("flat_other_night", "warning", bundle=f["name"], days=days)
        # flats are calibrated with a flat-dark of their exposure, else with the bias (R6)
        fds = [s for s in sets if s["type"] == "flatDark" and same(s["camera"], f["camera"]) and same(s["gain"], f["gain"])
               and s["binning"] == f["binning"] and close_exposure(s["exposureSec"], f["exposureSec"], rel=0.1, floor=0.05)]
        if fds:
            g["flatDark"] = cal_entry(fds[0])
    else:
        issue("no_flat", "error", nearest=nearest(g, sets, "flat"))
    biases = [s for s in sets if s["type"] == "bias" and same(s["camera"], g["camera"]) and same(s["gain"], (g["flat"] or g).get("gain"))
              and s["binning"] == g["binning"]]
    if biases and not g["flatDark"]:
        b = max(biases, key=lambda s: s["capturedAt"] or "")
        g["bias"] = cal_entry(b)
        age = expired(g["night"], b)
        if age:
            g["bias"]["isExpired"] = True
            issue("bias_expired", "warning", set=b["name"], days=age)
    if g["flat"] and not g["flatDark"] and not g["bias"]:
        issue("no_flat_calibration", "error", set=g["flat"]["name"])


LINKS_MANIFEST = ".astroagent-links"


def link_tree(dest: Path, links: list) -> None:
    """Creates dest/<rel> -> source for each (rel, source): a symbolic link, or a hard link where symbolic links are
    not allowed (Windows without Developer Mode). An earlier layout of this command is removed first, links only:
    hard links look like real files, so dest/.astroagent-links lists what this command made."""
    manifest = dest / LINKS_MANIFEST
    made = set(manifest.read_text(encoding="utf-8").split("\n")) - {""} if manifest.exists() else set()
    roots = [dest / sub for sub in ("lights", "calibrations") if (dest / sub).exists()]
    for root in roots:  # check everything before removing anything
        for p in root.rglob("*"):
            if not p.is_symlink() and not p.is_dir() and p.relative_to(dest).as_posix() not in made:
                die(f"{p} is a real file, not a link: not a layout this command made; leaving it alone", 2)
    for root in roots:
        for p in sorted(root.rglob("*"), key=lambda p: len(p.parts), reverse=True):
            if p.is_symlink() or p.is_file():
                p.unlink()
            else:
                p.rmdir()
        root.rmdir()
    hard, rels = 0, []
    for rel, src in links:
        p = dest / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        try:
            os.symlink(src, p)
        except OSError as e:
            try:
                os.link(src, p)
                hard += 1
            except OSError as e2:
                die(f"cannot create the link {p} (symbolic: {e}; hard: {e2}). On Windows, turn on Developer Mode "
                    "(or run as administrator), keep the data on the same drive as the workspace, "
                    "or pass --no-links and give WBPP the folders themselves", 2)
        rels.append(Path(rel).as_posix())
    dest.mkdir(parents=True, exist_ok=True)
    manifest.write_text("\n".join(sorted(rels)) + "\n", encoding="utf-8")
    if hard:
        print(f"note: {hard} hard link(s) instead of symbolic links (not allowed here): same files, no copy")


def read_list(path: str | None) -> set:
    if not path:
        return set()
    p = Path(path).expanduser()
    text = p.read_text(encoding="utf-8")
    try:
        data = json.loads(text)
        items = data if isinstance(data, list) else data.get("frames") or data.get("rejected") or []
        items = [i.get("path") or i.get("frame") if isinstance(i, dict) else i for i in items]
    except ValueError:
        items = [line.strip() for line in text.splitlines() if line.strip() and not line.startswith("#")]
    return {str(Path(i).expanduser().resolve()) for i in items if i} | {Path(i).name for i in items if i}


def safe_part(text) -> str:
    return re.sub(r"[^\w.+-]", "_", str(text or "none")).strip("_") or "none"


def apply_profile_calibration(profile: dict | None) -> str | None:
    """The profile's calibration habits replace the reference rig's (R4 temperature, dark and bias validity)."""
    global EXPIRY_DAYS, DARK_TEMP_TOLERANCE
    if not profile:
        return None
    cal, cam = profile.get("calibration") or {}, profile.get("camera") or {}
    EXPIRY_DAYS = cal.get("dark_validity_days") or EXPIRY_DAYS
    if cam.get("cooled") is False:
        DARK_TEMP_TOLERANCE = float("inf")
        return "camera not cooled: darks matched by camera, gain, binning and exposure only"
    if cal.get("dark_temp_tolerance_c") is not None:
        DARK_TEMP_TOLERANCE = float(cal["dark_temp_tolerance_c"])
    return f"darks within {DARK_TEMP_TOLERANCE:g} °C, dark and bias sets valid {EXPIRY_DAYS} days"


def cmd_local(args) -> int:
    ws = Workspace(args.workspace)
    if args.profile:
        note = apply_profile_calibration(load_profile(args.profile, args.root))
        print(f"profile {args.profile}: {note}")
    light_dirs = [Path(d).expanduser().resolve() for d in args.lights]
    cal_dirs = [Path(d).expanduser().resolve() for d in args.calibration or []]
    for d in light_dirs + cal_dirs:
        if not d.is_dir():
            die(f"{d} is not a folder")
    rig = ws.load("rig.json") or {}
    longitude = args.longitude if args.longitude is not None else get_path(rig, "capture_location.longitude")

    frames, unknown = [], []
    for root in dict.fromkeys(light_dirs + cal_dirs):
        for p in files_under(root):
            f = describe_frame(p, longitude)
            if f is None:
                continue
            if f["type"] is None:
                f["type"] = "light" if root in light_dirs and root not in cal_dirs else None
            (frames if f["type"] else unknown).append(f)
    lights = [f for f in frames if f["type"] == "light"]
    if args.object:  # the object itself, or its mosaic's panels (M 31_1-2 is a panel of M 31)
        lights = [f for f in lights if not f["object"] or folder_key(args.object) in (folder_key(f["object"]), folder_key(f["base"] or ""))]
    if args.camera:
        lights = [f for f in lights if folder_key(f["camera"] or "") == folder_key(args.camera)]
    if not lights:
        die("no light found (IMAGETYP Light, or a folder named lights) in " + ", ".join(map(str, light_dirs))
            + (f" for object {args.object}" if args.object else ""), 2)
    objects = Counter(f["base"] or f["object"] for f in lights if f["object"])
    if len(objects) > 1 and not args.object:
        die("lights of several objects: " + ", ".join(f"{o} ({n})" for o, n in objects.most_common()) + "; pick one with --object", 2)
    cameras = Counter(f["camera"] for f in lights if f["camera"])
    if len(cameras) > 1:
        die("lights from several cameras: " + ", ".join(f"{c} ({n})" for c, n in cameras.most_common())
            + "; process one rig at a time with --camera", 2)
    if any(f["night"] is None for f in lights):
        die("some lights have no DATE-OBS: " + ", ".join(Path(f["path"]).name for f in lights if f["night"] is None)[:300], 2)
    if longitude is None and all(f["longitude"] is None for f in lights):
        print("note: no longitude (no SITELONG in the headers, none in rig.json): nights turn at noon UTC; pass --longitude")
    object_id = args.object or (objects.most_common(1)[0][0] if objects else ws.root.name)
    rejected = read_list(args.reject)
    precal = args.precalibrated or all(f["calibrated"] for f in lights)

    groups: dict = {}
    for f in sorted(lights, key=lambda f: (f["night"], f["filter"] or "", f["exposure"] or 0, f["path"])):
        angle = round(f["angle"]) if f["angle"] is not None else None
        key = (f["night"], f["filter"], f["exposure"], f["gain"], f["binning"], angle)
        g = groups.setdefault(key, {"night": f["night"], "filter": f["filter"] or "none", "exposureSec": f["exposure"],
                                    "gain": f["gain"], "binning": f["binning"], "cameraAngleDeg": angle, "camera": f["camera"],
                                    "temps": [], "files": [], "rejected": [], "bytes": 0})
        g["temps"].append(f["temp"])
        out = f["path"] in rejected or Path(f["path"]).name in rejected
        (g["rejected"] if out else g["files"]).append(f["path"])
        if not out:
            g["bytes"] += f["bytes"]
    sets = list(calibration_sets([f for f in frames if f["type"] != "light"]).values())
    plan_groups, used = [], {}
    for i, g in enumerate(groups.values(), 1):
        temps = sorted(t for t in g.pop("temps") if t is not None)
        g["sensorTempC"] = round(temps[len(temps) // 2], 1) if temps else None
        g.update({"id": f"g{i}", "frames": len(g["files"]) + len(g["rejected"]), "kept": len(g["files"]),
                  "dark": None, "flat": None, "flatDark": None, "bias": None, "issues": []})
        if not precal:
            match_group(g, sets)
        for k in ("dark", "flat", "flatDark", "bias"):
            if g[k]:
                used[g[k]["name"]] = g[k]["type"]
        plan_groups.append(g)
    by_name = {s["name"]: s for s in sets}

    dest = ws.root / "data" / safe_part(object_id)
    for d in light_dirs + cal_dirs:
        if d == dest or dest in d.parents:
            die(f"{d} is inside {dest}, the layout this command makes: point at the folders where your files are", 1)
    old = dest / "manifest.json"
    if old.is_file():
        try:
            if json.loads(old.read_text(encoding="utf-8")).get("source") != "local":
                die(f"{dest} holds a Nebulis download; pass another --object name or remove it yourself", 2)
        except ValueError:
            die(f"{old} is not valid JSON", 2)
    links, frames_out = [], []
    panel_by_path = {f["path"]: f["panel"] for f in lights}
    names_taken: set = set()
    def place(folder: str, src: str) -> str:
        name = Path(src).name
        rel, n = f"{folder}/{name}", 1
        while rel in names_taken:
            n += 1
            rel = f"{folder}/{Path(name).stem}_{n}{Path(name).suffix}"
        names_taken.add(rel)
        return rel
    for g in plan_groups:
        folder = f"lights/{g['night']}/{safe_part(g['filter'])}"
        for src in g["files"]:
            rel = place(folder, src)
            links.append((rel, src))
            frames_out.append({"path": src, "localPath": str(dest / rel), "night": g["night"], "filter": g["filter"], "kept": True,
                               "panel": panel_by_path.get(src)})
        for src in g["rejected"]:
            frames_out.append({"path": src, "localPath": None, "night": g["night"], "filter": g["filter"], "kept": False,
                               "panel": panel_by_path.get(src)})
    cal_out = []
    for name, kind in sorted(used.items()):
        s = by_name[name]
        for src in s["files"]:
            links.append((place(f"calibrations/{CAL_DIRS[kind]}/{name}", src), src))
        cal_out.append({k: s[k] for k in ("type", "name", "camera", "filter", "gain", "binning", "exposureSec", "sensorTempC",
                                           "capturedAt", "bytes", "files")})

    errors = sum(1 for g in plan_groups for i in g["issues"] if i["severity"] == "error")
    warnings = sum(1 for g in plan_groups for i in g["issues"] if i["severity"] == "warning")
    groups_json = [{k: v for k, v in g.items() if k not in ("files", "rejected", "camera")} for g in plan_groups]
    manifest = {
        "source": "local", "objectId": object_id, "createdAt": dt.datetime.now(dt.timezone.utc).replace(microsecond=0).isoformat(),
        "tool": {"name": "astroagent", "version": VERSION},
        "nights": sorted({g["night"] for g in plan_groups}), "includeNotKept": False, "precalibrated": precal,
        "groups": groups_json,
        "totals": {"lights": sum(g["kept"] for g in plan_groups), "excluded": sum(len(g["rejected"]) for g in plan_groups),
                   "calibrationFrames": sum(len(s["files"]) for s in cal_out),
                   "bytes": sum(g["bytes"] for g in plan_groups) + sum(s["bytes"] for s in cal_out),
                   "errors": errors, "warnings": warnings},
        "local": {"lights": [str(d) for d in light_dirs], "calibrations": [str(d) for d in cal_dirs],
                  "longitude": longitude, "links": not args.no_links, "camera": next(iter(cameras), None),
                  "unusedCalibration": sorted(s["name"] for s in sets if s["name"] not in used),
                  "unknownFrames": [f["path"] for f in unknown][:50]},
        "frames": frames_out,
        "calibration": cal_out,
    }
    dest.mkdir(parents=True, exist_ok=True)
    if not args.no_links:
        link_tree(dest, links)
    (dest / "manifest.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

    total_h = sum(g["kept"] * (g["exposureSec"] or 0) for g in plan_groups) / 3600
    print(f"manifest: {dest / 'manifest.json'}")
    print(f"{object_id} · {len(manifest['nights'])} night(s) · {manifest['totals']['lights']} lights kept"
          f" ({manifest['totals']['excluded']} left out) · {total_h:.1f} h · errors {errors} · warnings {warnings}"
          + (" · pre-calibrated" if precal else ""))
    for g in plan_groups:
        cal = " ".join(f"{k} {g[k]['name']}" for k in ("dark", "flat", "flatDark", "bias") if g[k])
        print(f"  {g['night']}  {g['filter']:<6} {fmt_num(g['exposureSec'])} s  G{fmt_num(g['gain'])}  {g['kept']}/{g['frames']}"
              + (f"  {cal}" if cal else ""))
        for i in g["issues"]:
            extra = {k: v for k, v in i.items() if k not in ("code", "severity")}
            print(f"    {i['severity']}: {i['code']} {json.dumps(extra, ensure_ascii=False) if extra else ''}".rstrip())
    if manifest["local"]["unusedCalibration"]:
        print("calibration not used: " + ", ".join(manifest["local"]["unusedCalibration"]))
    if unknown:
        print(f"note: {len(unknown)} file(s) of unknown type (no IMAGETYP, no telling folder name), left out")
    if args.no_links:
        print("no links made: give WBPP the folders themselves")
    else:
        print(f"layout: {dest}/lights, {dest}/calibrations (links to your files; nothing copied)")
    return 2 if errors else 0


# ─── panels: mosaics ────────────────────────────────────────────────────────
#
# A mosaic's panels are found in the frame names and the OBJECT header (ASIAIR "<target>_<row>-<col>", NINA
# "<target> Panel <n>"), or by clustering the pointings when the names say nothing. `panels` writes
# agentic/work/panels.json and, with --link, a WBPP input where each light sits in a PANEL_<id> folder, so WBPP
# reads PANEL as a grouping keyword: one registration reference and one master per panel, one calibration.

ASIAIR_PANEL_NAME = re.compile(r"^Light_(?P<base>.+)_(?P<r>\d{1,2})-(?P<c>\d{1,2})_\d+(?:\.\d+)?s_", re.I)
ASIAIR_PANEL_OBJECT = re.compile(r"^(?P<base>.+)_(?P<r>\d{1,2})-(?P<c>\d{1,2})$")
NINA_PANEL = re.compile(r"^(?P<base>.+?)[\s_-]*panel[\s_-]*(?P<n>\d{1,3})$", re.I)
NINA_PANEL_NAME = re.compile(r"[\s_-]panel[\s_-]*(?P<n>\d{1,3})(?=[\s_.-])", re.I)


def panel_of(obj, filename: str = ""):
    """(base object, panel id) from the OBJECT header or the file name; panel None when it is not a panel.
    ASIAIR panels are '<row>-<col>' (the '_' before them is required, so Sh2-129 or M 2-9 stay objects), NINA
    panels 'P<n>'."""
    o = str(obj or "").strip()
    m = ASIAIR_PANEL_OBJECT.match(o) if o else None
    if m and 1 <= int(m["r"]) <= 99 and 1 <= int(m["c"]) <= 99:
        return m["base"].strip(), f"{int(m['r'])}-{int(m['c'])}"
    m = NINA_PANEL.match(o) if o else None
    if m:
        return m["base"].strip(), f"P{int(m['n'])}"
    m = ASIAIR_PANEL_NAME.match(filename or "")
    if m and 1 <= int(m["r"]) <= 99 and 1 <= int(m["c"]) <= 99:
        return (o or m["base"]).strip(), f"{int(m['r'])}-{int(m['c'])}"
    m = NINA_PANEL_NAME.search(filename or "")
    if m:
        return o or None, f"P{int(m['n'])}"
    return (o or None), None


def angular_sep(ra1, dec1, ra2, dec2) -> float:
    r1, d1, r2, d2 = map(math.radians, (ra1, dec1, ra2, dec2))
    c = math.sin(d1) * math.sin(d2) + math.cos(d1) * math.cos(d2) * math.cos(r1 - r2)
    return math.degrees(math.acos(max(-1.0, min(1.0, c))))


def field_deg(h: dict):
    """(long side, short side) of the field in degrees, from FOCALLEN, XPIXSZ, NAXIS1/2 and XBINNING."""
    fl, px, w, hh = fnum(h.get("FOCALLEN")), fnum(h.get("XPIXSZ")), fnum(h.get("NAXIS1")), fnum(h.get("NAXIS2"))
    if not (fl and px and w and hh):
        return None
    scale = 206.265 * px / fl / 3600  # deg/px (XPIXSZ is already binned in ASIAIR and NINA headers)
    return max(w, hh) * scale, min(w, hh) * scale


def cluster_pointings(frames: list, radius: float) -> None:
    """Gives each frame without a panel the panel of the first cluster whose centre is within `radius` degrees."""
    centres: list = []
    for f in frames:
        if f.get("ra") is None or f.get("dec") is None:
            continue
        for k, c in enumerate(centres):
            if angular_sep(f["ra"], f["dec"], c[0], c[1]) <= radius:
                f["panel"] = f"P{k + 1}"
                break
        else:
            centres.append((f["ra"], f["dec"]))
            f["panel"] = f"P{len(centres)}"


def overlap_estimate(a: dict, b: dict, field) -> float | None:
    """Fraction of a panel's area two panels share, from their pointings: the field's long side along RA, the
    camera angle unknown. A first look only: the join measures it again from the plate solutions."""
    if not field or None in (a["ra"], a["dec"], b["ra"], b["dec"]):
        return None
    dec = math.radians((a["dec"] + b["dec"]) / 2)
    dra = (b["ra"] - a["ra"] + 180) % 360 - 180
    dx, dy = abs(dra * math.cos(dec)), abs(b["dec"] - a["dec"])
    return max(0.0, 1 - dx / field[0]) * max(0.0, 1 - dy / field[1])


def cmd_panels(args) -> int:
    ws = Workspace(args.workspace)
    exports = [Path(args.export).expanduser().resolve()] if args.export else ws.exports()
    if not exports:
        die(f"no folder with a manifest.json under {ws.root / 'data'}: download the data or run `local` first", 2)
    export = exports[-1]
    roots = light_roots(export, [Path(d).expanduser().resolve() for d in args.lights or []])
    rejected = read_list(args.reject)
    frames = []
    for r in roots:
        for p in files_under(r):
            if str(p.resolve()) in rejected or p.name in rejected or str(p) in rejected:
                continue
            try:
                h = read_fits_header(p)
            except OSError:
                continue
            parts = p.relative_to(r).parts
            base, panel = panel_of(h.get("OBJECT"), p.name)
            frames.append({"path": p, "rel": parts, "night": parts[0] if len(parts) >= 3 else night_of(obs_time(h), fnum(h.get("SITELONG"))),
                           "filter": parts[1] if len(parts) >= 3 else (h.get("FILTER") or "none"), "base": base, "panel": panel,
                           "ra": header_ra(h), "dec": header_dec(h), "exposure": fnum(h.get("EXPTIME")) or fnum(h.get("EXPOSURE")) or 0,
                           "header": h})
    if not frames:
        die(f"no light found under {export}", 2)
    field = next((fd for fd in (field_deg(f["header"]) for f in frames) if fd), None)
    named = any(f["panel"] for f in frames)
    if args.by_pointing or not named:
        radius = (field[1] * 0.25) if field else 0.25
        for f in frames:
            f["panel"] = None
        cluster_pointings(frames, radius)
    source = "names" if named and not args.by_pointing else "pointing"
    panels: dict = {}
    for f in frames:
        pid = f["panel"] or "P1"
        p = panels.setdefault(pid, {"id": pid, "frames": 0, "filters": {}, "nights": set(), "ras": [], "decs": [], "files": []})
        p["frames"] += 1
        flt = p["filters"].setdefault(f["filter"], {"frames": 0, "seconds": 0.0})
        flt["frames"] += 1; flt["seconds"] += f["exposure"]
        p["nights"].add(f["night"])
        if f["ra"] is not None:
            p["ras"].append(f["ra"]); p["decs"].append(f["dec"])
        p["files"].append(f)

    def order(pid: str):
        m = re.match(r"^(\d+)-(\d+)$", pid)
        return (int(m[1]), int(m[2])) if m else (0, int(re.sub(r"\D", "", pid) or 0))
    out_panels = []
    for pid in sorted(panels, key=order):
        p = panels[pid]
        ras = sorted(p["ras"]); decs = sorted(p["decs"])
        m = re.match(r"^(\d+)-(\d+)$", pid)
        out_panels.append({"id": pid, "row": int(m[1]) if m else None, "col": int(m[2]) if m else None,
                           "frames": p["frames"], "nights": sorted(p["nights"]),
                           "filters": {k: {"frames": v["frames"], "hours": round(v["seconds"] / 3600, 2)} for k, v in sorted(p["filters"].items())},
                           "ra": ras[len(ras) // 2] if ras else None, "dec": decs[len(decs) // 2] if decs else None})
    pairs = []
    for i, a in enumerate(out_panels):
        for b in out_panels[i + 1:]:
            ov = overlap_estimate(a, b, field)
            if ov:
                pairs.append({"a": a["id"], "b": b["id"], "overlap": round(ov, 3)})
    warnings = []
    mosaic = len(out_panels) > 1
    if mosaic:
        rows = {p["row"] for p in out_panels if p["row"]}
        cols = {p["col"] for p in out_panels if p["col"]}
        for p in out_panels:
            near = [x["overlap"] for x in pairs if p["id"] in (x["a"], x["b"])]
            if field and not near:
                warnings.append(f"panel {p['id']}: no overlap with any other panel, from the pointings (it cannot be joined)")
            elif near and max(near) < 0.1:
                warnings.append(f"panel {p['id']}: about {max(near):.0%} overlap at best, from the pointings (10 % or more joins well)")
        all_filters = sorted({k for p in out_panels for k in p["filters"]})
        for flt in all_filters:
            hrs = {p["id"]: p["filters"].get(flt, {}).get("hours", 0) for p in out_panels}
            missing = [k for k, v in hrs.items() if not v]
            if missing:
                warnings.append(f"{flt}: no frame on panel(s) {', '.join(missing)}")
            present = [v for v in hrs.values() if v]
            if present and max(present) > 2 * min(present):
                warnings.append(f"{flt}: {min(present):g} h to {max(present):g} h per panel: the noise will step across the mosaic")
        layout = f"{max(rows)}x{max(cols)}" if rows and cols else None
    else:
        layout = None
    result = {"mosaic": mosaic, "source": source, "layout": layout, "object": next((f["base"] for f in frames if f["base"]), None),
              "field_deg": [round(x, 3) for x in field] if field else None, "panels": out_panels, "pairs": pairs, "warnings": warnings}
    ws.work.mkdir(parents=True, exist_ok=True)
    (ws.work / "panels.json").write_text(json.dumps(result, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

    if not mosaic:
        print(f"not a mosaic: one field ({len(frames)} lights)")
        print(f"panels: {ws.work / 'panels.json'}")
        return 0
    print(f"mosaic · {len(out_panels)} panels" + (f" · {layout} grid" if layout else "") + f" · panels from the {source}"
          + (f" · field {field[0]:.2f}° × {field[1]:.2f}°" if field else ""))
    for p in out_panels:
        flt = ", ".join(f"{k} {v['frames']} ({v['hours']:g} h)" for k, v in p["filters"].items())
        print(f"  {p['id']:<5} {p['frames']:>4} lights · {len(p['nights'])} night(s) · {flt}"
              + (f" · {fmt_ra(p['ra'])} {fmt_dec(p['dec'])}" if p["ra"] is not None else ""))
    for x in pairs:
        print(f"  overlap {x['a']} / {x['b']}: about {x['overlap']:.0%}")
    for w in warnings:
        print(f"warning: {w}")
    print(f"panels: {ws.work / 'panels.json'}")
    if args.link:
        dest = ws.work / "wbpp_input"
        other = [q.name for q in dest.iterdir() if q.name not in ("lights", "calibrations", LINKS_MANIFEST)] if dest.is_dir() else []
        if other:
            die(f"{dest} already holds {', '.join(sorted(other))}: an earlier WBPP input; remove it (links only) and run again", 2)
        links = []
        taken: set = set()
        for f in frames:
            rel = f"lights/{safe_part(f['night'])}/{safe_part(f['filter'])}/PANEL_{f['panel'] or 'P1'}/{f['path'].name}"
            n = 1
            while rel in taken:
                n += 1
                rel = rel.rsplit(".", 1)[0] + f"_{n}." + rel.rsplit(".", 1)[1]
            taken.add(rel)
            links.append((rel, str(f["path"].resolve())))
        cal = export / "calibrations"
        for p in files_under(cal):
            links.append((f"calibrations/{p.relative_to(cal).as_posix()}", str(p.resolve())))
        link_tree(dest, links)
        print(f"wbpp input: {dest} (lights in PANEL_<id> folders, links only): run_wbpp with keywords "
              '[{"name": "PANEL", "mode": "post"}], reference "auto_by_keyword", reference_keyword "PANEL"')
    return 0


# ─── deterministic sessions: inputs.json, recipe.json, preferences.json ─────
#
# The files are the contract of a processing session. inputs.json fixes the frames (locked at the end of phase 1),
# recipe.json records every decision as it is taken (report.json is derived from it), preferences.json holds the
# user's taste for every project. Same inputs and same recipe, same image.

PHASES = [("prepare", "Prepare", ["0", "1", "2", "3", "4", "4b"]), ("stack", "Stack", ["5"]),
          ("linear", "Linear", ["6", "7", "7b", "8"]), ("look", "Look and deliver", ["9", "10", "11", "12"])]
STAGE_NAMES = {"0": "Setup", "1": "Target and nights", "2": "Sub review", "3": "Calibration plan", "4": "Download",
               "4b": "Subframe selection", "5": "Stack (WBPP)", "6": "Masters: open, crop, correct, solve", "7": "Gradient",
               "7b": "Join the panels", "8": "Linear processing", "9": "Stars out, stretch",
               "10": "Composition and finishing", "11": "Export", "12": "Log and publish"}
CHECKPOINTS = {"palette": "10", "stretch": "9", "finish": "10", "crop": "10", "publish": "12"}
DEFAULT_PREFS = {"mode": "step", "checkpoints": ["palette", "stretch", "finish", "crop", "publish"], "teach": True,
                 "look": {"intent": "warm"}, "previews": "pixinsight"}
INPUTS_SCHEMA = SKILL / "reference" / "inputs.schema.json"
RECIPE_SCHEMA = SKILL / "reference" / "recipe.schema.json"
PREFS_SCHEMA = SKILL / "reference" / "preferences.schema.json"


def utc_now() -> str:
    return dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def stage_id(n) -> str:
    s = str(n).strip().lower()
    if s not in STAGE_NAMES:
        die(f"unknown stage {n!r}: one of {', '.join(STAGE_NAMES)}", 2)
    return s


def stage_order(n) -> tuple:
    m = re.match(r"^(\d+)([a-z]?)$", str(n).strip().lower())
    return (int(m[1]), m[2]) if m else (99, str(n))


def phase_of(n) -> str:
    s = str(n).strip().lower()
    return next(p for p, _, stages in PHASES if s in stages) if any(s in st for _, _, st in PHASES) else "look"


def header_digest(path: Path) -> str:
    """sha256 of a frame's FITS header (it carries DATE-OBS, so it tells frames apart without reading the pixels), or
    of the first 64 KiB of a file that is not FITS (an XISF master)."""
    import hashlib
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        first = fh.read(2880)
        if first[:6] != b"SIMPLE":
            h.update(first + fh.read(65536 - 2880))
            return h.hexdigest()
        block = first
        while len(block) == 2880:
            h.update(block)
            if any(block[i:i + 8] == b"END     " for i in range(0, 2880, 80)):
                break
            block = fh.read(2880)
    return h.hexdigest()


def schema_check(data, schema_path: Path, what: str) -> None:
    errs = schema_errors(data, json.loads(schema_path.read_text(encoding="utf-8")))
    if errs:
        die(f"{what} does not follow {schema_path.name}:\n  " + "\n  ".join(errs[:20]), 2)


def gather_inputs(ws: "Workspace", export: Path, rejected: set) -> tuple[list, list]:
    frames, dropped = [], []
    cal_types = {v: k for k, v in CAL_DIRS.items()}
    for root in light_roots(export):
        for p in files_under(root):
            rel = p.relative_to(root).parts
            if str(p.resolve()) in rejected or p.name in rejected or str(p) in rejected:
                dropped.append(os.path.relpath(p, ws.root))
                continue
            frames.append(("light", p, rel))
    cal_roots = [export / "calibrations"] + sorted(export.glob("RIG_*/calibrations"))
    for root in cal_roots:
        if root.is_dir():
            for p in files_under(root):
                rel = p.relative_to(root).parts
                frames.append((cal_types.get(rel[0], rel[0]), p, rel))
    out = []
    for kind, p, rel in frames:
        try:
            h = read_fits_header(p) if p.suffix.lower() in (".fit", ".fits", ".fts") else {}
        except OSError:
            h = {}
        e = {"path": os.path.relpath(p, ws.root).replace(os.sep, "/"), "type": kind, "size": p.stat().st_size,
             "digest": header_digest(p)}
        if kind == "light":
            e["night"] = rel[0] if len(rel) >= 3 else None
            e["filter"] = rel[1] if len(rel) >= 3 else (h.get("FILTER") or None)
            e["panel"] = panel_of(h.get("OBJECT"), p.name)[1]
            e["exposure"] = fnum(h.get("EXPTIME")) or fnum(h.get("EXPOSURE"))
            e["gain"] = fnum(h.get("GAIN"))
            e["temp"] = fnum(h.get("CCD-TEMP"))
        else:
            e["set"] = rel[1] if len(rel) >= 2 else None
        out.append(e)
    out.sort(key=lambda e: e["path"])
    return out, sorted(dropped)


def fingerprint(frames: list) -> str:
    import hashlib
    return hashlib.sha256(json.dumps([[f["path"], f["size"], f["digest"]] for f in frames]).encode()).hexdigest()


def cmd_inputs(args) -> int:
    ws = Workspace(args.workspace)
    exports = [Path(args.export).expanduser().resolve()] if args.export else ws.exports()
    if not exports:
        die(f"no folder with a manifest.json under {ws.root / 'data'}: download the data or run `local` first", 2)
    export = exports[-1]
    manifest = json.loads((export / "manifest.json").read_text(encoding="utf-8")) if (export / "manifest.json").is_file() else {}
    frames, dropped = gather_inputs(ws, export, read_list(args.reject))
    if not any(f["type"] == "light" for f in frames):
        die(f"no light under {export}", 2)
    fp = fingerprint(frames)
    old = ws.load("inputs.json")
    if args.check:
        if not old:
            die("no output/inputs.json yet: run `inputs` at the end of phase 1", 2)
        before = {f["path"]: f for f in old["frames"]}
        now = {f["path"]: f for f in frames}
        added = sorted(set(now) - set(before)); gone = sorted(set(before) - set(now))
        changed = sorted(k for k in set(now) & set(before) if (now[k]["size"], now[k]["digest"]) != (before[k]["size"], before[k]["digest"]))
        if fp == old["fingerprint"]:
            print(f"inputs unchanged: {len(frames)} files match output/inputs.json ({old['lockedAt']})")
            return 0
        for label, lst in (("added", added), ("missing", gone), ("changed", changed)):
            if lst:
                print(f"{label}: {len(lst)}" + "".join(f"\n  {x}" for x in lst[:10]) + ("\n  …" if len(lst) > 10 else ""))
        print("inputs differ from output/inputs.json: the result would not be the same")
        return 1
    if old and old.get("fingerprint") != fp and not args.force:
        die("output/inputs.json is locked and these files differ from it (`inputs --check` lists how). Changing the inputs "
            "means phase 1 again and a new stack: pass --force to lock the new set.", 2)
    panels_file = ws.work / "panels.json"
    panels = json.loads(panels_file.read_text(encoding="utf-8")) if panels_file.is_file() else {}
    lights = [f for f in frames if f["type"] == "light"]
    per_filter: dict = {}
    for f in lights:
        d = per_filter.setdefault(f["filter"] or "none", {"frames": 0, "hours": 0.0})
        d["frames"] += 1; d["hours"] += (f["exposure"] or 0) / 3600
    rig = ws.out("rig.json")
    prof = None
    if getattr(args, "profile", None):
        prof = args.profile
    else:
        d = profiles_dir(getattr(args, "root", None))
        hs = header_sample(light_roots(export), 100)
        scored = sorted(((profile_score(json.loads(q.read_text(encoding="utf-8")), hs)[0], q.stem)
                         for q in (sorted(d.glob("*.json")) if d.is_dir() else []) if not json.loads(q.read_text(encoding="utf-8")).get("draft")), reverse=True)
        if scored and scored[0][0] >= 3 and (len(scored) == 1 or scored[0][0] > scored[1][0]):
            prof = scored[0][1]
    profile_ref = None
    if prof:
        pf = profile_file(prof, getattr(args, "root", None))
        profile_ref = {"name": pf.stem, "digest": header_digest(pf)}
    data = {
        "version": 1, "object": manifest.get("objectId") or manifest.get("object") or export.name,
        "source": manifest.get("source") or "nebulis", "lockedAt": utc_now(),
        "export": os.path.relpath(export, ws.root).replace(os.sep, "/"),
        "rig": {"path": "output/rig.json", "digest": header_digest(rig)} if rig.is_file() else None,
        "profile": profile_ref,
        "mosaic": {"panels": [p["id"] for p in panels["panels"]], "layout": panels.get("layout")} if panels.get("mosaic") else None,
        "totals": {"lights": len(lights), "calibration": len(frames) - len(lights), "rejected": len(dropped),
                   "filters": {k: {"frames": v["frames"], "hours": round(v["hours"], 2)} for k, v in sorted(per_filter.items())}},
        "fingerprint": fp, "rejected": dropped, "frames": frames,
    }
    schema_check(data, INPUTS_SCHEMA, "inputs.json")
    ws.save("inputs.json", data)
    recipe = ws.load("recipe.json")
    if recipe is not None:
        recipe["inputs"] = {"fingerprint": fp, "lockedAt": data["lockedAt"], "mosaic": bool(data["mosaic"])}
        save_recipe(ws, recipe)
    print(f"inputs locked: {len(lights)} lights, {data['totals']['calibration']} calibration files, {len(dropped)} rejected · "
          + ", ".join(f"{k} {v['frames']} ({v['hours']:.2f} h)" for k, v in data["totals"]["filters"].items())
          + (f" · mosaic of {len(data['mosaic']['panels'])} panels" if data["mosaic"] else "")
          + (f" · profile {profile_ref['name']}" if profile_ref else " · no profile (profile match, or --profile)"))
    print(f"inputs: {ws.out('inputs.json')} (fingerprint {fp[:12]})")
    return 0


# preferences.json, shared by every project

def prefs_path(root: str | None) -> Path:
    base = Path(root or os.environ.get("ASTROAGENT_ROOT") or "~/Astro/Processing").expanduser()
    return base / "preferences.json"


def load_prefs(root: str | None = None) -> dict:
    p = prefs_path(root)
    data = dict(DEFAULT_PREFS)
    if p.is_file():
        try:
            data.update(json.loads(p.read_text(encoding="utf-8")))
        except ValueError as e:
            die(f"{p} is not valid JSON: {e}", 2)
    return data


def set_dotted(d: dict, key: str, value) -> None:
    parts = key.split(".")
    for k in parts[:-1]:
        d = d.setdefault(k, {})
        if not isinstance(d, dict):
            die(f"{key}: {k} is not an object", 2)
    if value is None:
        d.pop(parts[-1], None)
    else:
        d[parts[-1]] = value


def parse_value(text: str):
    try:
        return json.loads(text)
    except ValueError:
        if "," in text:
            return [x.strip() for x in text.split(",") if x.strip()]
        return text


def cmd_prefs(args) -> int:
    p = prefs_path(args.root)
    data = json.loads(p.read_text(encoding="utf-8")) if p.is_file() else {}
    if args.set or args.unset:
        for kv in args.set or []:
            if "=" not in kv:
                die(f"--set takes KEY=VALUE, got {kv!r}", 2)
            k, v = kv.split("=", 1)
            set_dotted(data, k.strip(), parse_value(v.strip()))
        for k in args.unset or []:
            set_dotted(data, k, None)
        schema_check(data, PREFS_SCHEMA, "preferences.json")
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        print(f"preferences: {p}")
    merged = dict(DEFAULT_PREFS); merged.update(data)
    print(json.dumps(merged, ensure_ascii=False, indent=2))
    if not p.is_file():
        print(f"(defaults: no {p} yet)")
    return 0


# recipe.json, written at each decision

def save_recipe(ws: "Workspace", recipe: dict) -> None:
    recipe["updatedAt"] = utc_now()
    schema_check(recipe, RECIPE_SCHEMA, "recipe.json")
    ws.save("recipe.json", recipe)
    ws.save("report.json", report_from_recipe(recipe))


def report_from_recipe(r: dict) -> dict:
    """report.json (reference/report.md) from recipe.json: the stages as they stand, stale ones left out."""
    keys = ("n", "name", "status", "auto", "summary", "measured", "proposal", "why", "decision", "outcome", "params", "gates", "preview")
    stages = [{k: s[k] for k in keys if s.get(k) is not None} for s in sorted(r.get("steps", []), key=lambda s: stage_order(s["n"]))
              if s.get("status") != "stale"]
    for s in stages:
        if re.match(r"^\d+$", str(s["n"])):
            s["n"] = int(s["n"])
    out = {k: r[k] for k in ("target", "date", "palette", "path", "summary", "integration", "outputs", "environment", "notes") if r.get(k) is not None}
    out["stages"] = stages
    out["mode"] = r.get("mode")
    return out


def load_recipe(ws: "Workspace") -> dict:
    r = ws.load("recipe.json")
    if r is None:
        die("no output/recipe.json: run `recipe WS init` at Stage 0", 2)
    return r


OUTCOMES = ("accepted", "adjusted", "rejected")


def import_preview(ws: "Workspace", sid: str, value: str) -> str:
    """A step's preview as a path relative to output/doc/: a file elsewhere (agentic/scratch/, an absolute path) is
    copied to output/doc/previews/, so the session report shows it and the archive carries it."""
    doc = ws.output / "doc"
    p = Path(value).expanduser()
    cands = [p] if p.is_absolute() else [doc / p, ws.root / p, Path.cwd() / p]
    src = next((c.resolve() for c in cands if c.is_file()), None)
    if src is None:
        die(f"preview {value} not found (tried {', '.join(str(c) for c in cands)})", 2)
    try:
        return src.relative_to(doc.resolve()).as_posix()
    except ValueError:
        pass
    dest = doc / "previews" / (src.name if src.name.startswith(f"s{sid}_") else f"s{sid}_{src.name}")
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, dest)
    return dest.relative_to(doc).as_posix()


def cmd_recipe(args) -> int:
    ws = Workspace(args.workspace)
    if args.action == "init":
        old = ws.load("recipe.json")
        if old and not args.force:
            print(f"recipe.json exists ({len(old.get('steps', []))} steps, mode {old.get('mode')}): kept; --force starts a new one")
            return 0
        prefs = load_prefs(args.root)
        inputs = ws.load("inputs.json")
        recipe = {"version": 1, "target": args.object or ws.root.name, "date": dt.date.today().isoformat(),
                  "mode": args.mode or prefs["mode"], "checkpoints": prefs.get("checkpoints") or [],
                  "preferences": {k: v for k, v in prefs.items() if k not in ("mode", "checkpoints")},
                  "inputs": {"fingerprint": inputs["fingerprint"], "lockedAt": inputs["lockedAt"], "mosaic": bool(inputs.get("mosaic"))}
                  if inputs else None,
                  "phases": {p: {"status": "todo"} for p, _, _ in PHASES}, "steps": [], "modeChanges": [],
                  "createdAt": utc_now()}
        save_recipe(ws, recipe)
        print(f"recipe: {ws.out('recipe.json')} · mode {recipe['mode']} · checkpoints: {', '.join(recipe['checkpoints']) or 'none'}")
        return 0
    recipe = load_recipe(ws)
    if args.action == "mode":
        if args.value not in ("step", "autonomous"):
            die("mode is step or autonomous", 2)
        recipe["modeChanges"].append({"at": utc_now(), "from": recipe["mode"], "to": args.value,
                                       "stage": next_stage(recipe)})
        recipe["mode"] = args.value
        save_recipe(ws, recipe)
        print(f"mode: {args.value} from stage {next_stage(recipe)}")
        return 0
    if args.action == "set":
        for kv in ([args.value] if args.value else []) + (args.value_list or []):
            if "=" not in kv:
                die(f"set takes KEY=VALUE, got {kv!r}", 2)
            k, v = kv.split("=", 1)
            if k.split(".")[0] in ("steps", "phases", "inputs", "version"):
                die(f"{k}: use add, phase or inputs for that", 2)
            set_dotted(recipe, k, parse_value(v))
        save_recipe(ws, recipe)
        print("recipe updated")
        return 0
    if args.action == "add":
        text = sys.stdin.read() if args.file in (None, "-") else Path(args.file).read_text(encoding="utf-8")
        try:
            step = json.loads(text)
        except ValueError as e:
            die(f"the step is not valid JSON: {e}", 2)
        if not isinstance(step, dict):
            die("the step is a JSON object", 2)
        sid = stage_id(step.get("n", ""))
        step["n"] = sid
        step.setdefault("name", STAGE_NAMES[sid])
        if step.get("outcome") is not None and step["outcome"] not in OUTCOMES:
            die(f"outcome is one of {', '.join(OUTCOMES)} (got {step['outcome']!r}); the user's words go in `decision`", 2)
        if step.get("preview"):
            step["preview"] = import_preview(ws, sid, str(step["preview"]))
        step.setdefault("status", "done")
        step["phase"] = phase_of(sid)
        step["at"] = utc_now()
        if recipe["mode"] == "autonomous" and "auto" not in step:  # a checkpoint stage waited for the user
            step["auto"] = sid not in {CHECKPOINTS[c] for c in recipe.get("checkpoints") or [] if c in CHECKPOINTS}
        if step["phase"] != "prepare" and not recipe.get("inputs"):
            die("phase 1 is not closed: lock the inputs (`inputs WS`) before recording later stages", 2)
        steps = recipe["steps"]
        prev = next((s for s in steps if s["n"] == sid), None)
        if prev:
            history = prev.pop("previous", [])
            if prev.get("status") != "stale" or prev.get("decision"):
                history.append({k: prev.get(k) for k in ("decision", "params", "at") if prev.get(k) is not None})
            step["previous"] = history[-5:]
            steps.remove(prev)
        steps.append(step)
        steps.sort(key=lambda s: stage_order(s["n"]))
        ph = recipe["phases"][step["phase"]]
        if ph["status"] in ("todo", "stale"):
            ph["status"] = "running"
        save_recipe(ws, recipe)
        print(f"stage {sid} ({step['name']}): {step['status']}" + (f" · {step.get('decision')}" if step.get("decision") else "")
              + (" · replaces the earlier decision" if prev else "") + f" · next: {next_stage(recipe) or 'nothing left'}")
        return 0
    if args.action == "phase":
        name = args.value
        if name not in recipe["phases"]:
            die(f"phase is one of {', '.join(recipe['phases'])}", 2)
        if name == "prepare" and not recipe.get("inputs"):
            die("lock the inputs first (`inputs WS`): they are what phase 1 produces", 2)
        outs = []
        for f in args.outputs or []:
            p = (ws.root / f).resolve() if not Path(f).is_absolute() else Path(f)
            if not p.exists():
                die(f"{f}: not found; a phase ends on files that exist", 2)
            outs.append({"path": os.path.relpath(p, ws.root).replace(os.sep, "/"), "size": p.stat().st_size if p.is_file() else None})
        if name != "prepare" and not outs:
            die(f"phase {name} ends on files (masters, linear views saved as .xisf, finals): pass --outputs", 2)
        recipe["phases"][name] = {"status": "done", "at": utc_now(), "outputs": outs}
        save_recipe(ws, recipe)
        print(f"phase {name} done" + (f": {len(outs)} file(s)" if outs else "") + f" · next: {next_stage(recipe) or 'nothing left'}")
        return 0
    if args.action == "rerun-from":
        sid = stage_id(args.value)
        ph = phase_of(sid)
        names = [p for p, _, _ in PHASES]
        stale = 0
        for s in recipe["steps"]:
            if stage_order(s["n"]) >= stage_order(sid) and s["status"] != "stale":
                s["status"] = "stale"; stale += 1
        for p in names[names.index(ph):]:
            if recipe["phases"][p]["status"] != "todo":
                recipe["phases"][p]["status"] = "stale"
        save_recipe(ws, recipe)
        before = names[names.index(ph) - 1] if names.index(ph) else None
        files = recipe["phases"][before].get("outputs", []) if before else []
        print(f"re-run from stage {sid} ({STAGE_NAMES[sid]}, phase {ph}): {stale} later decision(s) marked stale; their "
              "rules stay in recipe.json as the proposals to make again")
        if files:
            print(f"start from the files of phase {before}:" + "".join(f"\n  {f['path']}" for f in files))
        elif before:
            print(f"phase {before} has no recorded outputs: rebuild them first")
        return 0
    die(f"unknown action {args.action}", 2)


def next_stage(recipe: dict) -> str | None:
    done = {s["n"] for s in recipe.get("steps", []) if s.get("status") in ("done", "skipped")}
    mosaic = (recipe.get("inputs") or {}).get("mosaic")
    return next((s for _, _, stages in PHASES for s in stages if s not in done and (s != "7b" or mosaic)), None)


def cmd_status(args) -> int:
    ws = Workspace(args.workspace)
    recipe, inputs = ws.load("recipe.json"), ws.load("inputs.json")
    rig = ws.load("rig.json")
    print(f"{ws.root.name} · {ws.root}")
    if not recipe:
        print("no recipe.json: the session has not started (Stage 0: `recipe WS init`)")
        if ws.exports():
            print(f"data: {', '.join(str(p.relative_to(ws.root)) for p in ws.exports())}")
        return 0
    print(f"mode: {recipe['mode']} · checkpoints: {', '.join(recipe.get('checkpoints') or []) or 'none'}")
    print("inputs: " + (f"locked {inputs['lockedAt']} · {inputs['totals']['lights']} lights · "
                         + ", ".join(f"{k} {v['hours']:g} h" for k, v in inputs["totals"]["filters"].items())
                         if inputs else "not locked yet (end of phase 1)")
          + (" · rig.json" if rig else ""))
    if inputs and recipe.get("inputs") and recipe["inputs"]["fingerprint"] != inputs["fingerprint"]:
        print("warning: recipe.json was made on other inputs than inputs.json: the later stages need running again")
    by_stage = {s["n"]: s for s in recipe["steps"]}
    for p, label, stages in PHASES:
        ph = recipe["phases"][p]
        marks = []
        for st in stages:
            s = by_stage.get(st)
            if s:
                marks.append(f"{st}{'✓' if s['status'] == 'done' else '–' if s['status'] == 'skipped' else '↺' if s['status'] == 'stale' else '·'}")
        print(f"  {label:<17} {ph['status']:<8} {' '.join(marks)}")
        for f in ph.get("outputs", []) if ph["status"] == "done" else []:
            print(f"      {f['path']}")
    nxt = next_stage(recipe)
    print(f"next: stage {nxt} ({STAGE_NAMES[nxt]})" if nxt else "next: nothing left; the session is complete")
    if nxt:
        names = [p for p, _, _ in PHASES]
        i = names.index(phase_of(nxt))
        prev = recipe["phases"][names[i - 1]] if i else None
        if prev and prev.get("outputs") and recipe["phases"][names[i]]["status"] in ("todo", "stale"):
            print("resume from:" + "".join(f"\n  {f['path']}" for f in prev["outputs"]))
        cp = [k for k, v in CHECKPOINTS.items() if v == nxt and k in (recipe.get("checkpoints") or [])]
        if recipe["mode"] == "autonomous" and cp:
            print(f"checkpoint at this stage: {', '.join(cp)} (waits for the user)")
    return 0


# PROCESSING.md from recipe.json, inputs.json and the call log

def read_call_logs(ws: "Workspace", paths=None) -> list[dict]:
    logs = [Path(p) for p in paths] if paths else sorted((ws.root / "agentic").rglob("*.jsonl"))
    calls: dict = {}
    for log in logs:
        for line in log.read_text(encoding="utf-8", errors="replace").splitlines():
            try:
                r = json.loads(line)
            except ValueError:
                continue
            key = (log.name, r.get("seq"))
            if r.get("type") == "call_start":
                calls[key] = {"seq": r.get("seq"), "log": log.name, "tool": r.get("tool"), "input": r.get("input") or {},
                              "codes": [], "ok": True, "ts": r.get("ts"), "text": ""}
            elif r.get("type") == "bridge" and key in calls and isinstance(r.get("code"), str):
                calls[key]["codes"].append(r["code"])
            elif r.get("type") == "call_end" and key in calls:
                res = r.get("result") or {}
                text = json.dumps(res)[:4000]
                calls[key]["ok"] = not (r.get("error") or res.get("isError") or re.search(r"FAILED|REFUSED|BLOCKED|STOPPED BY USER", text))
                calls[key]["text"] = " ".join(c.get("text", "") for c in res.get("content", []) if isinstance(c, dict))[:300] \
                    if isinstance(res.get("content"), list) else str(r.get("error") or "")[:300]
    return [c for _, c in sorted(calls.items(), key=lambda kv: (kv[1].get("ts") or "", kv[0][1] or 0))]


def md_cell(v) -> str:
    if isinstance(v, (dict, list)):
        v = json.dumps(v, ensure_ascii=False)
    return str("" if v is None else v).replace("|", "\\|").replace("\n", " ")


def cmd_log(args) -> int:
    ws = Workspace(args.workspace)
    recipe, inputs = load_recipe(ws), ws.load("inputs.json")
    lines = [f"# {recipe.get('target')} · {recipe.get('palette') or recipe.get('path') or 'processing'} · {recipe.get('date')}", "",
             f"Mode: {recipe['mode']}" + (" (changed: " + "; ".join(f"{m['from']} → {m['to']} at stage {m.get('stage')}" for m in recipe['modeChanges']) + ")"
                                          if recipe.get("modeChanges") else "") + f" · astroagent {VERSION}", ""]
    if inputs:
        lines += ["## Data", "", "| Night | Filter | Panel | Exposure | Gain | Temp | Lights |", "|---|---|---|---|---|---|---|"]
        groups: dict = {}
        for f in inputs["frames"]:
            if f["type"] == "light":
                k = (f.get("night") or "", f.get("filter") or "", f.get("panel") or "", f.get("exposure"), f.get("gain"), f.get("temp"))
                groups[k] = groups.get(k, 0) + 1
        for (night, flt, panel, exp, gain, temp), n in sorted(groups.items(), key=lambda kv: tuple(str(x) for x in kv[0])):
            lines.append(f"| {night} | {flt} | {panel or '–'} | {fmt_num(exp)} s | {fmt_num(gain)} | {fmt_num(temp)} °C | {n} |")
        lines += ["", "Total per filter: " + ", ".join(f"{k} {v['hours']:g} h ({v['frames']} lights)" for k, v in inputs["totals"]["filters"].items()) + ".",
                  f"Calibration files: {inputs['totals']['calibration']}. Lights rejected: {inputs['totals']['rejected']}"
                  + (" (listed in output/inputs.json)." if inputs["totals"]["rejected"] else "."),
                  f"Inputs locked {inputs['lockedAt']}, fingerprint `{inputs['fingerprint'][:16]}`.", ""]
    for p, label, stages in PHASES:
        steps = [s for s in recipe["steps"] if s.get("phase") == p and s.get("status") != "stale"]
        if not steps:
            continue
        lines += [f"## {label}", "", "| Stage | Decision | Parameters | Gates | Measured |", "|---|---|---|---|---|"]
        for s in steps:
            gates = "; ".join(f"{g.get('id')} {g.get('value')} {'pass' if g.get('pass') else 'FAIL'}" for g in s.get("gates") or [])
            dec = s.get("decision") or s["status"]
            if s.get("auto"):
                dec += " (auto)"
            lines.append(f"| {s['n']} {md_cell(s['name'])} | {md_cell(dec)} | {md_cell(s.get('params'))} | {md_cell(gates)} | {md_cell(s.get('measured'))} |")
        outs = recipe["phases"][p].get("outputs") or []
        if outs:
            lines += ["", "Phase output: " + ", ".join(f"`{o['path']}`" for o in outs)]
        lines.append("")
    if recipe.get("outputs"):
        lines += ["## Outputs", ""] + [f"- `{o}`" for o in recipe["outputs"]] + [""]
    if recipe.get("environment"):
        lines += ["## Environment", "", ", ".join(f"{k} {v}" for k, v in recipe["environment"].items()), ""]
    calls = read_call_logs(ws)
    if calls:
        lines += ["## Appendix: call log", "", "| # | Tool | Parameters | Outcome |", "|---|---|---|---|"]
        for i, c in enumerate(calls, 1):
            params = {k: v for k, v in c["input"].items() if k not in ("code", "include")}
            if "code" in c["input"]:
                params["code"] = f"{len(c['input']['code'])} chars"
            lines.append(f"| {i} | {md_cell(c['tool'])} | {md_cell(params)[:300]} | {'ok' if c['ok'] else 'FAILED'}: {md_cell(c['text'])[:160]} |")
        lines.append("")
    out = ws.out("PROCESSING.md")
    out.write_text("\n".join(lines), encoding="utf-8")
    print(f"PROCESSING.md: {out} ({len(recipe['steps'])} stages, {len(calls)} calls)")
    return 0


# ─── equipment profiles ─────────────────────────────────────────────────────
#
# One profile per rig in $ASTROAGENT_ROOT/profiles/<name>.json: optics, camera (colour or mono, cooled or not),
# filters with the lines they pass, capture software, sites, calibration habits. `profile detect` drafts one from
# the FITS headers and lists the questions left; `profile set` records the answers; `profile save` checks it.
# `profile match` picks the profile of a set of lights; `profile plan` derives the channels and palettes from the
# profile's lines and sensor, so the processing path no longer depends on filter names.

LINES = {"Ha": 656.3, "Hb": 486.1, "OIII": 500.7, "SII": 671.6, "NII": 658.4}
OSC_CHANNELS = {"Ha": ["R"], "NII": ["R"], "SII": ["R"], "OIII": ["G", "B"], "Hb": ["B", "G"]}
CHANNEL_INDEX = {"R": 0, "G": 1, "B": 2}
FILTER_KINDS = ("broadband", "luminance", "red", "green", "blue", "line", "multiband", "dark")
# Suggestions only, shown during the interview and confirmed by the user: names differ between brands (IDAS LPS-D1
# is a broadband light-pollution filter, Askar D1 a dual-band one).
KNOWN_FILTERS = [
    (r"askar.*(colou?r ?magic)?.*\bd1\b|^d1$", "Askar Colour Magic D1", "multiband", [("Ha", 6), ("OIII", 6)]),
    (r"askar.*(colou?r ?magic)?.*\bd2\b|^d2$", "Askar Colour Magic D2", "multiband", [("SII", 6), ("OIII", 6)]),
    (r"l-?extreme", "Optolong L-eXtreme", "multiband", [("Ha", 7), ("OIII", 7)]),
    (r"l-?ultimate", "Optolong L-Ultimate", "multiband", [("Ha", 3), ("OIII", 3)]),
    (r"l-?enhance", "Optolong L-eNhance", "multiband", [("Ha", None), ("Hb", None), ("OIII", None)]),
    (r"l-?synergy", "Optolong L-Synergy", "multiband", [("SII", None), ("OIII", None)]),
    (r"alp-?t", "Antlia ALP-T", "multiband", [("Ha", None), ("OIII", None)]),
    (r"duo-?band", "ZWO Duo-Band", "multiband", [("Ha", None), ("OIII", None)]),
    (r"triad", "Radian Triad Ultra", "multiband", [("Ha", None), ("Hb", None), ("OIII", None), ("SII", None)]),
    (r"l-?pro|lps|cls|uv-?ir|ir-?cut|^none$|^no ?filter$|^clear$|^l-?quad", "broadband or light-pollution filter", "broadband", []),
    (r"^(ha|h-?alpha|halpha)\b", "H-alpha", "line", [("Ha", None)]),
    (r"^(oiii|o3|oxygen)\b", "OIII", "line", [("OIII", None)]),
    (r"^(sii|s2|sulfur|sulphur)\b", "SII", "line", [("SII", None)]),
    (r"^(hb|h-?beta)\b", "H-beta", "line", [("Hb", None)]),
    (r"^(l|lum|luminance)$", "Luminance", "luminance", []),
    (r"^(r|red)$", "Red", "red", []), (r"^(g|green)$", "Green", "green", []), (r"^(b|blue)$", "Blue", "blue", []),
    (r"dark|opaque|blank", "Dark (opaque)", "dark", []),
]
PROFILE_SCHEMA = SKILL / "reference" / "profile.schema.json"
EXAMPLE_PROFILES = SKILL / "reference" / "profiles"


def profiles_dir(root: str | None) -> Path:
    return Path(root or os.environ.get("ASTROAGENT_ROOT") or "~/Astro/Processing").expanduser() / "profiles"


def profile_slug(name: str) -> str:
    s = re.sub(r"[^a-z0-9]+", "-", name.lower()).strip("-")
    if not s:
        die(f"{name!r} is not a usable profile name", 2)
    return s


def profile_file(name: str, root: str | None, must_exist: bool = True) -> Path:
    p = profiles_dir(root) / f"{profile_slug(name)}.json"
    if must_exist and not p.is_file():
        ex = EXAMPLE_PROFILES / f"{profile_slug(name)}.json"
        if ex.is_file():
            return ex
        die(f"no profile {name!r} in {profiles_dir(root)} (profile list)", 2)
    return p


def load_profile(name: str, root: str | None) -> dict:
    return json.loads(profile_file(name, root).read_text(encoding="utf-8"))


def suggest_filter(name: str) -> dict:
    k = (name or "").strip().lower()
    for pattern, label, kind, lines in KNOWN_FILTERS:
        if re.search(pattern, k):
            return {"kind": kind, "lines": [{"line": l, "nm": LINES[l], "bandwidth_nm": bw} for l, bw in lines], "suggested": label}
    return {"kind": None, "lines": [], "suggested": None}


def profile_questions(p: dict) -> list[str]:
    """What the interview still has to ask: every field the headers could not give."""
    q = []
    o, c, cal = p.get("optics") or {}, p.get("camera") or {}, p.get("calibration") or {}
    if not o.get("telescope"):
        q.append("optics.telescope: the telescope or lens")
    if not o.get("aperture_mm"):
        q.append("optics.aperture_mm: its aperture")
    if o.get("rotator") is None:
        q.append("optics.rotator: is there a rotator (true/false)? flats then follow the camera angle")
    if not c.get("model"):
        q.append("camera.model: the camera")
    if c.get("color") not in ("osc", "mono"):
        q.append("camera.color: osc (colour, Bayer) or mono")
    if c.get("cooled") is None:
        q.append("camera.cooled: is the sensor cooled (true/false)? an uncooled camera matches darks by exposure and gain only")
    if not c.get("pixel_um"):
        q.append("camera.pixel_um: pixel size in µm")
    for f in p.get("filters") or []:
        if f.get("kind") not in FILTER_KINDS:
            q.append(f"filters.{f['name']}.kind: {', '.join(FILTER_KINDS)}")
        elif f.get("suggested"):
            lines = ", ".join(f"{l['line']}" + (f" {l['bandwidth_nm']:g} nm" if l.get("bandwidth_nm") else "") for l in f.get("lines") or [])
            q.append(f"filters.{f['name']}: looks like {f['suggested']} ({f['kind']}{': ' + lines if lines else ''}); confirm (filters.{f['name']}.confirmed=true) or correct kind and lines")
        elif f["kind"] in ("line", "multiband") and not f.get("lines"):
            q.append(f"filters.{f['name']}.lines: the lines it passes, as Ha/6,OIII/6 (bandwidth in nm, optional)")
    if not p.get("filters"):
        q.append("filters: none found in the headers; add them as filters.<NAME>.kind=…")
    if cal.get("dark_validity_days") is None:
        q.append("calibration.dark_validity_days: how long a dark or bias set stays valid (default 180)")
    if cal.get("flats") not in ("session", "campaign", "angle"):
        q.append("calibration.flats: shot every session, once per campaign while the train stays put, or per camera angle")
    if cal.get("flat_calibration") not in ("flat_darks", "bias"):
        q.append("calibration.flat_calibration: flat-darks or bias for the flats")
    return q


def cmd_profile_cli(args) -> int:
    """Maps the CLI's positional arguments onto each action."""
    if args.action == "detect":
        args.dirs = ([args.name] if args.name else []) + list(args.values or [])
        args.name = args.profile_name
    elif args.action == "plan":
        args.workspace, args.name = args.name, args.profile
    elif args.action in ("set", "save", "show") and not args.name:
        die(f"profile {args.action} takes the profile name", 2)
    return cmd_profile(args)


def cmd_profile(args) -> int:
    root = args.root
    act = args.action
    if act == "list":
        found = sorted(profiles_dir(root).glob("*.json")) if profiles_dir(root).is_dir() else []
        for p in found:
            d = json.loads(p.read_text(encoding="utf-8"))
            print(f"{p.stem:<28} {'draft' if d.get('draft') else 'saved'}  {d.get('optics', {}).get('telescope') or '?'} · "
                  f"{d.get('camera', {}).get('model') or '?'} · {', '.join(f['name'] for f in d.get('filters') or [])}")
        for p in sorted(EXAMPLE_PROFILES.glob("*.json")):
            if not (profiles_dir(root) / p.name).is_file():
                print(f"{p.stem:<28} example (copy it with: profile save {p.stem} --file {p})")
        if not found:
            print(f"no profile yet in {profiles_dir(root)}: profile detect <folders of lights> --name <name>")
        return 0
    if act == "show":
        print(json.dumps(load_profile(args.name, root), ensure_ascii=False, indent=2))
        return 0
    if act == "detect":
        return profile_detect(args)
    if act == "set":
        path = profile_file(args.name, root)
        if path.parent == EXAMPLE_PROFILES:
            die("an example profile is read-only: profile save <name> --file " + str(path), 2)
        p = json.loads(path.read_text(encoding="utf-8"))
        for kv in args.values or []:
            if "=" not in kv:
                die(f"set takes KEY=VALUE, got {kv!r}", 2)
            k, v = kv.split("=", 1)
            profile_set(p, k.strip(), v.strip())
        p["updated"] = utc_now()
        path.write_text(json.dumps(p, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        q = profile_questions(p)
        print(f"profile {path.stem}: {len(q)} question(s) left" + "".join(f"\n  - {x}" for x in q))
        return 0
    if act == "save":
        src = Path(args.file).expanduser() if args.file else profile_file(args.name, root)
        p = json.loads(src.read_text(encoding="utf-8"))
        q = profile_questions(p)
        if q:
            die("the profile is not complete:\n  - " + "\n  - ".join(q), 2)
        p.pop("draft", None)
        p["name"] = args.name
        p["updated"] = utc_now()
        schema_check(p, PROFILE_SCHEMA, "the profile")
        dest = profile_file(args.name, root, must_exist=False)
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_text(json.dumps(p, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        print(f"profile saved: {dest}")
        return 0
    if act == "match":
        return profile_match(args)
    if act == "plan":
        return profile_plan(args)
    die(f"unknown action {act}", 2)


def profile_set(p: dict, key: str, value: str) -> None:
    parts = key.split(".")
    if parts[0] == "filters" and len(parts) >= 2:
        filters = p.setdefault("filters", [])
        f = next((x for x in filters if folder_key(x["name"]) == folder_key(parts[1])), None)
        if f is None:
            f = {"name": parts[1], "aliases": [], "kind": None, "lines": []}
            filters.append(f)
        if len(parts) == 2:
            if value in ("", "null", "none"):
                filters.remove(f)
                return
            die(f"{key}: give a field, as {key}.kind=…", 2)
        field = parts[2]
        if field == "lines":
            lines = []
            for item in [x for x in re.split(r"[,\s]+", value) if x]:
                name, _, bw = item.partition("/")
                ln = next((k for k in LINES if k.lower() == name.lower()), None)
                if not ln:
                    die(f"{name}: unknown line ({', '.join(LINES)})", 2)
                lines.append({"line": ln, "nm": LINES[ln], "bandwidth_nm": float(bw) if bw else None})
            f["lines"] = lines
            f.pop("suggested", None)
        elif field == "confirmed":
            if parse_value(value) is True:
                f.pop("suggested", None)
        elif field == "aliases":
            f["aliases"] = parse_value(value) if isinstance(parse_value(value), list) else [value]
        else:
            f[field] = parse_value(value)
            if field == "kind":
                f.pop("suggested", None)
                if f["kind"] not in ("line", "multiband"):
                    f["lines"] = []
        return
    set_dotted(p, key, parse_value(value))


def header_sample(dirs: list[Path], limit: int = 400) -> list[dict]:
    out = []
    for d in dirs:
        for path in files_under(d):
            if len(out) >= limit:
                return out
            try:
                h = read_fits_header(path)
            except OSError:
                continue
            if frame_type(h, path) in (None, "light"):
                out.append(h)
    return out


def most_common(values):
    c = Counter(v for v in values if v not in (None, ""))
    return c.most_common(1)[0][0] if c else None


def profile_detect(args) -> int:
    dirs = [Path(d).expanduser().resolve() for d in args.dirs or []]
    if not dirs:
        die("profile detect takes the folders of a few recent lights", 2)
    hs = header_sample(dirs)
    if not hs:
        die("no FITS light found in " + ", ".join(map(str, dirs)), 2)
    name = args.name or most_common(str(h.get("INSTRUME") or "").strip() for h in hs) or "my-rig"
    focals = sorted({round(fnum(h.get("FOCALLEN"))) for h in hs if fnum(h.get("FOCALLEN"))})
    main_focal = most_common(round(fnum(h.get("FOCALLEN"))) for h in hs if fnum(h.get("FOCALLEN")))
    bayer = most_common(str(h.get("BAYERPAT") or "").strip() for h in hs)
    setpoint = most_common(fnum(h.get("SET-TEMP")) for h in hs)
    filters = Counter(str(h.get("FILTER")).strip() for h in hs if h.get("FILTER") not in (None, ""))
    lat, lon = most_common(fnum(h.get("SITELAT")) for h in hs), most_common(fnum(h.get("SITELONG")) for h in hs)
    xb = most_common(fnum(h.get("XBINNING")) for h in hs) or 1
    p = {
        "name": name, "draft": True, "created": utc_now(), "updated": utc_now(),
        "optics": {"telescope": most_common(str(h.get("TELESCOP") or "").strip() for h in hs), "aperture_mm": None,
                   "focal_length_mm": main_focal,
                   "reducers": [{"name": None, "focal_length_mm": f} for f in focals if f != main_focal],
                   "rotator": True if any(h.get("ROTATANG") is not None or h.get("ROTATOR") is not None for h in hs) else None},
        "camera": {"model": most_common(str(h.get("INSTRUME") or "").strip() for h in hs), "sensor": None,
                   "pixel_um": (most_common(fnum(h.get("XPIXSZ")) for h in hs) or 0) / xb or None,
                   "width": most_common(as_int(fnum(h.get("NAXIS1"))) for h in hs), "height": most_common(as_int(fnum(h.get("NAXIS2"))) for h in hs),
                   "color": "osc" if bayer else None, "bayer": bayer or None,
                   "cooled": True if setpoint is not None else None, "setpoint_c": setpoint,
                   "gains": sorted({as_int(fnum(h.get("GAIN"))) for h in hs if fnum(h.get("GAIN")) is not None})},
        "filters": [{"name": f, "aliases": [], **suggest_filter(f)} for f, _ in filters.most_common()],
        "capture": {"software": most_common(str(h.get("SWCREATE") or h.get("CREATOR") or h.get("PROGRAM") or "").strip() for h in hs)},
        "sites": [{"name": None, "latitude": round(lat, 2), "longitude": round(lon, 2), "elevation_m": fnum(most_common(h.get("SITEELEV") for h in hs)), "bortle": None}]
                 if lat is not None and lon is not None else [],
        "calibration": {"dark_validity_days": None, "dark_temp_tolerance_c": 2.0 if setpoint is not None else None,
                        "flats": None, "flat_calibration": None},
    }
    for f in p["filters"]:
        if not f["suggested"]:
            f.pop("suggested")
    dest = profile_file(name, args.root, must_exist=False)
    if dest.is_file() and not args.force:
        die(f"{dest} exists: profile show {dest.stem}, or detect again with --force", 2)
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_text(json.dumps(p, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    c, o = p["camera"], p["optics"]
    print(f"draft profile {dest.stem} from {len(hs)} light headers: {dest}")
    print(f"  camera {c['model'] or '?'} · {c['color'] or 'colour or mono?'}{' ' + c['bayer'] if c['bayer'] else ''} · "
          f"{c['pixel_um'] or '?'} µm · {c['width']}×{c['height']} · gains {', '.join(map(str, c['gains'])) or '?'}"
          + (f" · set to {c['setpoint_c']:g} °C" if c["setpoint_c"] is not None else ""))
    print(f"  optics {o['telescope'] or '?'} · {o['focal_length_mm'] or '?'} mm" + "".join(f" · also {r['focal_length_mm']} mm" for r in o["reducers"]))
    print("  filters " + ", ".join(f"{f['name']} ({filters[f['name']]} lights" + (f", looks like {f['suggested']}" if f.get("suggested") else "") + ")" for f in p["filters"]))
    if p["capture"]["software"]:
        print(f"  capture {p['capture']['software']}")
    q = profile_questions(p)
    print(f"{len(q)} question(s) for the user, in one message:" + "".join(f"\n  - {x}" for x in q))
    print(f"then: profile set {dest.stem} KEY=VALUE …, and profile save {dest.stem}")
    return 0


def light_headers_of(target: str, limit: int = 400) -> list[dict]:
    t = Path(target).expanduser().resolve()
    if (t / "data").is_dir() or (t / "output").is_dir():
        ws = Workspace(str(t))
        exports = ws.exports()
        roots = light_roots(exports[-1]) if exports else []
        return header_sample(roots, limit)
    return header_sample([t], limit)


def profile_score(p: dict, hs: list[dict]) -> tuple[float, list[str]]:
    why, score = [], 0.0
    cam = folder_key((p.get("camera") or {}).get("model") or "")
    instr = most_common(folder_key(str(h.get("INSTRUME") or "")) for h in hs)
    if instr and cam:
        if instr == cam or instr in cam or cam in instr:
            score += 2; why.append("camera")
        else:
            return 0.0, [f"camera {instr} is not {cam}"]
    focal = most_common(fnum(h.get("FOCALLEN")) for h in hs)
    optics = p.get("optics") or {}
    fls = [optics.get("focal_length_mm")] + [r.get("focal_length_mm") for r in optics.get("reducers") or []]
    if focal and any(f and abs(f - focal) / f <= 0.03 for f in fls):
        score += 1; why.append(f"focal length {focal:g} mm")
    elif focal:
        why.append(f"focal length {focal:g} mm not in the profile")
    names = {filter_key(f["name"]) for f in p.get("filters") or []} | {filter_key(a) for f in p.get("filters") or [] for a in f.get("aliases") or []}
    data = {filter_key(str(h.get("FILTER") or "none")) for h in hs}
    known = data & names
    if data:
        score += len(known) / len(data)
        why.append(f"filters {len(known)}/{len(data)} known")
    return score, why


def profile_match(args) -> int:
    hs = light_headers_of(args.name)
    if not hs:
        die(f"no light header under {args.name}", 2)
    d = profiles_dir(args.root)
    cands = []
    for path in (sorted(d.glob("*.json")) if d.is_dir() else []):
        p = json.loads(path.read_text(encoding="utf-8"))
        if p.get("draft"):
            continue
        s, why = profile_score(p, hs)
        cands.append((s, path.stem, why))
    cands.sort(key=lambda x: -x[0])
    for s, n, why in cands:
        print(f"  {n:<28} {s:.2f}  {', '.join(why)}")
    good = [c for c in cands if c[0] >= 3]
    if len(good) == 1 or (len(good) > 1 and good[0][0] > good[1][0]):
        print(f"profile: {good[0][1]}")
        return 0
    if good:
        print("several profiles fit: ask the user which one")
        return 1
    print("no profile fits these lights: run the interview (profile detect)")
    return 1


def channel_plan(p: dict, data_filters: dict) -> dict:
    """Channels and palettes from the profile's sensor and lines, for the filters present in the data."""
    color = (p.get("camera") or {}).get("color")
    by_name = {}
    for f in p.get("filters") or []:
        for n in [f["name"]] + list(f.get("aliases") or []):
            by_name[filter_key(n)] = f
    channels: dict = {}
    notes, unknown = [], []
    masters: dict = {}
    dual: dict = {}  # masters MGC can correct in its dual narrowband mode: red = Ha, green and blue = OIII
    def add(ch, source, expr, hours):  # expr: PixelMath on the master's view
        channels.setdefault(ch, []).append({"filter": source, "master": masters[source], "expression": expr, "hours": hours})
    for name, info in sorted(data_filters.items()):
        f = by_name.get(filter_key(name))
        hours = info.get("hours")
        view = re.sub(r"\W+", "_", name).strip("_") or "F"
        if view[0].isdigit():
            view = "F_" + view
        if not f or f.get("kind") not in FILTER_KINDS:
            unknown.append(name)
            continue
        kind, lines = f["kind"], [l["line"] for l in f.get("lines") or []]
        # the master's view: its channel's name when it holds one channel (RGB, L, R, Ha…), else the filter's name
        one = ("RGB" if color == "osc" and kind in ("broadband", "luminance", "red", "green", "blue") else
               None if color == "osc" else "L" if kind in ("luminance", "broadband") else kind[0].upper() if kind in ("red", "green", "blue")
               else lines[0] if len(lines) == 1 else "+".join(lines) if lines else None)
        if one:
            view = one if one not in masters.values() else f"{one}_{view}"
        masters[name] = view
        if kind == "dark":
            continue
        if color == "osc":
            if kind in ("broadband", "luminance"):
                add("RGB", name, view, hours)
                continue
            if kind in ("red", "green", "blue"):
                notes.append(f"{name}: a {kind} filter on a colour camera; treated as broadband")
                add("RGB", name, view, hours)
                continue
            width = {l["line"]: {"nm": l.get("nm") or LINES[l["line"]], "bw": l.get("bandwidth_nm")} for l in f.get("lines") or []}
            if set(lines) == {"Ha", "OIII"} and all(w["bw"] for w in width.values()):
                dual[view] = {"ha": width["Ha"], "oiii": width["OIII"]}
            by_chan: dict = {}
            for ln in lines:
                for c in OSC_CHANNELS[ln][:1]:
                    by_chan.setdefault(c, []).append(ln)
            for ln in lines:
                chans = OSC_CHANNELS[ln]
                if ln == "Hb" and "OIII" in lines:
                    notes.append(f"{name}: Hb and OIII share the blue and green pixels; Hb is left in OIII")
                    continue
                if ln == "NII" and "Ha" in lines:
                    continue
                shared = [o for o in by_chan.get(chans[0], []) if o != ln and not (ln == "Ha" and o == "NII")]
                if shared:
                    mix = "+".join(sorted([ln] + shared))
                    if mix not in channels:
                        add(mix, name, f"{view}[{CHANNEL_INDEX[chans[0]]}]", hours)
                        notes.append(f"{name}: {' and '.join(sorted([ln] + shared))} fall in the same {chans[0]} pixels and cannot be separated")
                    continue
                if ln == "OIII":
                    expr = f"({view}[1] + {view}[2]) / 2"
                else:
                    expr = f"{view}[{CHANNEL_INDEX[chans[0]]}]"
                add(ln, name, expr, hours)
        else:  # mono, one channel per master
            if kind == "luminance" or kind == "broadband":
                add("L", name, view, hours)
            elif kind in ("red", "green", "blue"):
                add(kind[0].upper(), name, view, hours)
            elif len(lines) == 1:
                add(lines[0], name, view, hours)
            else:
                mix = "+".join(lines)
                add(mix, name, view, hours)
                notes.append(f"{name}: a multi-band filter on a mono camera gives one channel with {' and '.join(lines)} together")
    has = set(channels)
    rgb = "RGB" in has or {"R", "G", "B"} <= has
    palettes = []
    if {"Ha", "OIII"} <= has:
        palettes += ["HOO", "HOO, warm green"]
    if {"SII", "Ha", "OIII"} <= has:
        palettes += ["SHO", "SHO, Foraxx-style dynamic"]
    if "Ha+SII" in has and "OIII" in has and "Ha" not in has:
        palettes.append("HOO with Ha+SII as red")
    if rgb:
        palettes.append("RGB")
        if "L" in has:
            palettes.append("LRGB")
        if "Ha" in has:
            palettes.append("HaRGB")
        if "OIII" in has and "Ha" in has:
            palettes.append("HOO blended into RGB")
    line_ch = {c for c in has if set(c.split("+")) & set(LINES)}
    path = "narrowband" if line_ch and not rgb else "broadband" if rgb and not line_ch else "mixed" if rgb and line_ch else "unknown"
    combine = {k: v for k, v in channels.items() if len(v) > 1}
    for k in combine:
        notes.append(f"{k} comes from {len(combine[k])} filters ({', '.join(s['filter'] for s in combine[k])}): fit them to one another and combine them with noise weights")
    if not color:
        notes.append("the profile does not say whether the camera is colour or mono")
    return {"camera": color, "path": path, "masters": masters, "channels": channels, "palettes": palettes, "unknown_filters": unknown,
            "mgc_dual_narrowband": dual, "notes": notes}


def data_filters_of(ws: "Workspace") -> dict:
    inputs = ws.load("inputs.json")
    if inputs:
        return inputs["totals"]["filters"]
    exports = ws.exports()
    if not exports:
        die("no data in the workspace yet", 2)
    out: dict = {}
    for r in light_roots(exports[-1]):
        for path in files_under(r):
            parts = path.relative_to(r).parts
            flt = parts[1] if len(parts) >= 3 else str(read_fits_header(path).get("FILTER") or "none")
            out.setdefault(flt, {"frames": 0, "hours": None})["frames"] += 1
    return out


def profile_plan(args) -> int:
    ws = Workspace(args.workspace)
    inputs = ws.load("inputs.json") or {}
    name = args.name or (inputs.get("profile") or {}).get("name")
    if not name:
        die("which profile? --profile NAME (profile match <workspace> finds it)", 2)
    p = load_profile(name, args.root)
    plan = channel_plan(p, data_filters_of(ws))
    plan["profile"] = name
    ws.work.mkdir(parents=True, exist_ok=True)
    (ws.work / "channels.json").write_text(json.dumps(plan, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"profile {name} · {plan['camera'] or '?'} camera · path {plan['path']}")
    for ch, srcs in plan["channels"].items():
        print(f"  {ch:<10} " + "; ".join(f"{s['filter']}: {s['expression']}" + (f" ({s['hours']:g} h)" if s.get("hours") else "") for s in srcs))
    print("palettes: " + (", ".join(plan["palettes"]) or "none from these channels"))
    if plan["mgc_dual_narrowband"]:
        print(f"MGC dual narrowband (PixInsight 1.9.6): {', '.join(plan['mgc_dual_narrowband'])}")
    for n in plan["notes"]:
        print(f"note: {n}")
    if plan["unknown_filters"]:
        print(f"unknown to the profile: {', '.join(plan['unknown_filters'])}: add them (profile set {name} filters.<NAME>.kind=…)")
        return 1
    print(f"channels: {ws.work / 'channels.json'}")
    return 0


# ─── a small JSON Schema validator (the draft-07 subset rig.schema.json uses) ─

def schema_errors(data, schema: dict | None = None, root: dict | None = None, path: str = "") -> list[str]:
    if schema is None:
        schema = json.loads(SCHEMA.read_text(encoding="utf-8"))
    root = root or schema
    if "$ref" in schema:
        ref = schema["$ref"].split("/")[1:]
        target = root
        for k in ref:
            target = target[k]
        return schema_errors(data, target, root, path)
    errs: list[str] = []
    where = path or "(root)"
    types = schema.get("type")
    if types:
        tl = types if isinstance(types, list) else [types]
        ok = any(_is_type(data, t) for t in tl)
        if not ok:
            return [f"{where}: expected {'/'.join(tl)}, got {json.dumps(data, ensure_ascii=False)[:60] if data is not None else 'nothing'}"]
    if data is None:
        return errs
    if "enum" in schema and data not in schema["enum"]:
        errs.append(f"{where}: must be one of {schema['enum']}")
    if isinstance(data, (int, float)) and not isinstance(data, bool):
        if "minimum" in schema and data < schema["minimum"]:
            errs.append(f"{where}: must be ≥ {schema['minimum']}")
        if "maximum" in schema and data > schema["maximum"]:
            errs.append(f"{where}: must be ≤ {schema['maximum']}")
        if "exclusiveMinimum" in schema and data <= schema["exclusiveMinimum"]:
            errs.append(f"{where}: must be > {schema['exclusiveMinimum']}")
    if isinstance(data, str):
        if "minLength" in schema and len(data) < schema["minLength"]:
            errs.append(f"{where}: must not be empty")
        if "pattern" in schema and not re.search(schema["pattern"], data):
            errs.append(f"{where}: {data!r} does not match {schema['pattern']}")
    if isinstance(data, dict):
        for k in schema.get("required", []):
            if data.get(k) is None:
                errs.append(f"{(path + '.' if path else '')}{k}: required")
        if "minProperties" in schema and len(data) < schema["minProperties"]:
            errs.append(f"{where}: needs at least {schema['minProperties']} entr{'y' if schema['minProperties'] == 1 else 'ies'}")
        props = schema.get("properties", {})
        for k, v in data.items():
            sub = props.get(k, schema.get("additionalProperties") if isinstance(schema.get("additionalProperties"), dict) else None)
            if sub is not None:
                errs += schema_errors(v, sub, root, f"{path}.{k}" if path else k)
    if isinstance(data, list):
        if "minItems" in schema and len(data) < schema["minItems"]:
            errs.append(f"{where}: needs at least {schema['minItems']} item(s)")
        if "items" in schema:
            for i, v in enumerate(data):
                errs += schema_errors(v, schema["items"], root, f"{path}[{i}]")
    return errs


def _is_type(v, t: str) -> bool:
    return {"object": isinstance(v, dict), "array": isinstance(v, list), "string": isinstance(v, str),
            "integer": isinstance(v, int) and not isinstance(v, bool),
            "number": isinstance(v, (int, float)) and not isinstance(v, bool),
            "boolean": isinstance(v, bool), "null": v is None}.get(t, True)


def cmd_validate(args) -> int:
    try:
        data = json.loads(Path(args.file).read_text(encoding="utf-8"))
    except (OSError, ValueError) as e:
        die(f"cannot read {args.file}: {e}", 2)
    name = Path(args.file).name
    schema = {"inputs.json": INPUTS_SCHEMA, "recipe.json": RECIPE_SCHEMA, "preferences.json": PREFS_SCHEMA}.get(name, SCHEMA)
    if Path(args.file).resolve().parent.name == "profiles":
        schema, name = PROFILE_SCHEMA, f"profile {Path(args.file).stem}"
    errs = schema_errors(data, json.loads(schema.read_text(encoding="utf-8")))
    for e in errs:
        print(f"  - {e}")
    print(f"{name if schema != SCHEMA else 'rig.json'} OK" if not errs else f"{len(errs)} problem(s)")
    return 0 if not errs else 2


# ─── shared derived values ──────────────────────────────────────────────────

def hours(seconds: float) -> str:
    h, m = int(seconds // 3600), int(round(seconds % 3600 / 60))
    if m == 60:
        h, m = h + 1, 0
    return f"{h} h {m:02d} min" if h else f"{m} min"


def campaign(rig: dict, research: dict | None, report: dict | None) -> dict:
    """Everything the project, doc, report, astrobin and reddit outputs share."""
    research = research or {}
    report = report or {}
    t = rig["target"]
    lights = rig["sequences"]["lights"]
    total_s = sum(s["subs"] * (s["exposure_s"] or 0) for s in lights)
    dates = sorted({d for s in lights for d in s.get("dates", [])})
    filters_desc = [f"{k}: {v}" if v else k for k, v in rig["filters"].items()]
    scope = rig["telescope"]
    tel = scope["model"] + (f" ({scope['aperture_mm']:g} mm, {scope['focal_length_mm']:g} mm"
                            + (f" f/{scope['focal_ratio']:g}" if scope.get("focal_ratio") else "") + ")"
                            if scope.get("aperture_mm") else f" ({scope['focal_length_mm']:g} mm)")
    cam = rig["camera"]["model"] + (f" ({rig['camera']['sensor']})" if rig["camera"].get("sensor") else "")
    loc = rig["capture_location"]
    lat, lon = loc["latitude"], loc["longitude"]
    coords = f"{abs(lat):.2f}°{'N' if lat >= 0 else 'S'} {abs(lon):.2f}°{'E' if lon >= 0 else 'W'}"
    if loc.get("elevation_m") is not None:
        coords += f" · {loc['elevation_m']:g} m"
    coords += f" · Bortle {loc['bortle']}"
    calib = rig["sequences"]
    calib_parts = [label for key, label in (("darks", "darks"), ("flats", "flats"), ("flat_darks", "flat-darks"), ("biases", "bias"))
                   if calib.get(key)]
    return {
        "id": t["name"], "common_name": research.get("common_name") or t.get("common_name") or "",
        "constellation": research.get("constellation") or t.get("constellation") or "",
        "object_type": research.get("object_type") or t.get("object_type") or "",
        "ra": t["coordinates_j2000"]["ra"], "dec": t["coordinates_j2000"]["dec"],
        "telescope": tel, "camera": cam, "filters": filters_desc, "site": loc["site"], "site_coords": coords,
        "total_s": total_s, "total": hours(total_s), "dates": dates, "nights": len(dates),
        "subs_kept": sum(s["subs"] for s in lights), "subs_total": sum(s.get("subs_total", s["subs"]) for s in lights),
        "calibration": " / ".join(calib_parts).capitalize() if calib_parts else "none",
        "palette": report.get("palette") or "", "path": report.get("path") or "",
        "mosaic": mosaic_text(rig),
        "date": report.get("date") or dt.date.today().isoformat(),
    }


def mosaic_text(rig: dict) -> str:
    """'Mosaic of 3 panels (2 × 2 grid)', or '' for a single field."""
    m = rig.get("mosaic") or {}
    if not m.get("panels"):
        return ""
    grid = f" ({m['layout'].replace('x', ' × ')} grid)" if m.get("layout") else ""
    return f"Mosaic of {m['panels']} panels{grid}"


def per_filter_lines(rig: dict) -> list[str]:
    return [f"{s['filter']}: {s['subs']} × {s['exposure_s']:g} s, gain {s['gain']}, bin {s['bin']} = {hours(s['subs'] * s['exposure_s'])}"
            f" ({len(s.get('dates', []))} night{'s' if len(s.get('dates', [])) != 1 else ''})" for s in rig["sequences"]["lights"]]


# ─── project.json ───────────────────────────────────────────────────────────

def cmd_project(args) -> int:
    ws = Workspace(args.workspace)
    rig = ws.load("rig.json", required=True)
    errs = schema_errors(rig)
    if errs:
        die("rig.json is incomplete; run scan first:\n  " + "\n  ".join(errs), 2)
    research, report = ws.load("research.json"), ws.load("report.json")
    c = campaign(rig, research, report)
    title = f"{c['id']}" + (f" · {c['common_name']}" if c["common_name"] else "")
    lines = [title]
    if c["object_type"] or c["constellation"]:
        lines.append(" · ".join(x for x in (c["object_type"], c["constellation"]) if x))
    lines += [f"RA {c['ra']} · Dec {c['dec']}", "",
              f"Telescope: {c['telescope']}", f"Camera: {c['camera']}", f"Filters: {'; '.join(c['filters'])}",
              f"Site: {c['site']} ({c['site_coords']})", "",
              f"Integration: {c['total']} from {c['subs_kept']} subs kept of {c['subs_total']}, {c['nights']} night(s), "
              f"{c['dates'][0]} to {c['dates'][-1]}" if c["dates"] else f"Integration: {c['total']}"]
    lines += [f"  {x}" for x in per_filter_lines(rig)]
    if c["mosaic"]:
        lines.append(f"{c['mosaic']}: " + "; ".join(f"{q['id']} {q['frames']} subs" for q in rig["mosaic"]["detail"]))
    lines += [f"Calibration: {c['calibration']}",
              "Stacking: WBPP (PixInsight), one master per filter set" + (" and panel, joined by astrometry" if c["mosaic"] else "")]
    if c["palette"]:
        lines.append(f"Palette: {c['palette']}")
    if (research or {}).get("summary"):
        lines += ["", research["summary"]]
    lines += ["", f"Documentation: doc/index.html · Processing log: PROCESSING.md · astroagent {VERSION}"]
    project = {
        "target": c["id"], "common_name": c["common_name"], "constellation": c["constellation"],
        "ra": c["ra"], "dec": c["dec"], "object_type": c["object_type"], "telescope": c["telescope"], "camera": c["camera"],
        "filter": "; ".join(c["filters"]), "site": c["site"], "site_coords": c["site_coords"],
        "session_count": c["nights"], "sessions": per_filter_lines(rig), "stacking": "WBPP (PixInsight)",
        "calibration": c["calibration"], "subs_integrated": f"{c['subs_kept']} / {c['subs_total']}",
        "total_exposure": c["total"], "palette": c["palette"], "ref_alignment": "", "ref_integration": "",
        "notes": (report or {}).get("notes", ""), "description": "\n".join(lines),
    }
    p = ws.save("project.json", project, minified=True)
    print(f"project.json: {p}")
    print("PixInsight project: paste the `description` value into the Description field,"
          " and set the Documentation field to output/doc/index.html")
    return 0


# ─── astrobin.json ──────────────────────────────────────────────────────────

BAND_RE = [("Ha", r"h\s*-?\s*(?:alpha|α|a)\b|hα"), ("OIII", r"o\s*-?\s*iii|o3\b"), ("SII", r"s\s*-?\s*ii\b|s2\b"),
           ("L", r"\blum(?:inance)?\b|^l$"), ("R", r"\bred\b|^r$"), ("G", r"\bgreen\b|^g$"), ("B", r"\bblue\b|^b$")]


def bands(name: str, desc: str) -> list[str]:
    text = f"{name} {desc}".lower()
    found = [b for b, rx in BAND_RE if re.search(rx, text)]
    return found


def subject_type(object_type: str) -> str:
    t = object_type.lower()
    for keys, value in ((("planetary",), "PLANETARY_NEBULA"), (("supernova", "snr"), "SUPERNOVA_REMNANT"),
                        (("globular",), "GLOBULAR_CLUSTER"), (("cluster",), "OPEN_CLUSTER"), (("galax",), "GALAXY"),
                        (("nebula", "hii", "h ii", "emission", "reflection", "dark"), "NEBULA")):
        if any(k in t for k in keys):
            return value
    return "OTHER"


def cmd_astrobin(args) -> int:
    ws = Workspace(args.workspace)
    rig = ws.load("rig.json", required=True)
    research, report = ws.load("research.json") or {}, ws.load("report.json") or {}
    c = campaign(rig, research, report)
    scope = rig["telescope"]
    filters = []
    for name, desc in rig["filters"].items():
        bw = re.search(r"(\d+(?:\.\d+)?)\s*nm", desc or "")
        b = bands(name, desc or "")
        filters.append({"name": name, "description": desc, "bands": b or ["broadband"],
                        "type": b[0] if len(b) == 1 else ("DUAL_BAND" if len(b) == 2 else ("TRI_BAND" if len(b) == 3 else "OTHER")),
                        "bandwidth_nm": float(bw.group(1)) if bw else None})
    software = [{"name": "PixInsight", "version": (report.get("environment") or {}).get("PixInsight", "")},
                {"name": "Nebulis", "version": (report.get("environment") or {}).get("Nebulis", "")},
                {"name": "astroagent", "version": VERSION}]
    details = [{"date": n["date"], "filter": n["filter"], "number": n["subs"], "duration": n["exposure_s"],
                "binning": n.get("bin") or 1, "gain": n.get("gain"), "sensor_cooling": n.get("temp_c"),
                "darks": n.get("darks"), "flats": n.get("flats"), "flat_darks": n.get("flat_darks"), "bias": n.get("biases"),
                "bortle": rig["capture_location"]["bortle"], "mean_sqm": None, "mean_fwhm": None, "temperature": None}
               for n in rig.get("nights", []) if n["subs"]]
    title = f"{c['common_name']} ({c['id']})" if c["common_name"] else c["id"]
    desc = research.get("summary") or ""
    acq = (f"{c['total']} in {c['nights']} night(s) with {scope['model']} and {rig['camera']['model']}"
           f" through {', '.join(rig['filters'])}" + (f"; {c['mosaic'][0].lower() + c['mosaic'][1:]}" if c["mosaic"] else "")
           + (f"; {c['palette']} palette" if c["palette"] else "") + ".")
    out = {
        "title": title, "description": (desc + "\n\n" + acq).strip(), "link": "", "image_file": "",
        "subject_type": subject_type(c["object_type"]), "data_source": "BACKYARD", "remote_source": "",
        "imaging_telescopes": [{"name": scope["model"], "aperture": scope.get("aperture_mm"), "focal_length": scope["focal_length_mm"],
                                "type": "REFRACTOR" if re.search(r"apo|refractor|askar|\bed\b|triplet|doublet", scope["model"], re.I) else "OTHER"}],
        "imaging_cameras": [{"name": rig["camera"]["model"], "type": "CMOS", "color": rig["camera"].get("sensor_type") == "color",
                             "cooled": rig.get("tec_setpoint_c") is not None}],
        "mounts": [{"name": rig["mount"]}] if rig.get("mount") else [],
        "filters": filters, "software": software,
        "location": {"name": rig["capture_location"]["site"], "latitude": rig["capture_location"]["latitude"],
                     "longitude": rig["capture_location"]["longitude"], "altitude": rig["capture_location"].get("elevation_m")},
        "first_acquisition_date": c["dates"][0] if c["dates"] else None,
        "last_acquisition_date": c["dates"][-1] if c["dates"] else None,
        "acquisition_details": details,
        "keywords": [k for k in [c["id"], c["common_name"], *(research.get("catalog_ids") or []), c["constellation"],
                                 c["palette"], "narrowband" if c["path"] == "narrowband" else ""] if k],
    }
    p = ws.save("astrobin.json", out)
    print(f"astrobin.json: {p} · {len(details)} acquisition row(s), one per night and filter")
    return 0


# ─── reddit.json (r/astrophotography) ───────────────────────────────────────

# Connector tools and the PixInsight process (or script) they run, for the processing rundown.
TOOL_PROCESS = {
    "run_wbpp": "WBPP", "run_bxt": "BlurXTerminator", "run_nxt": "NoiseXTerminator", "run_sxt": "StarXTerminator",
    "run_spcc": "SPCC", "run_spfc": "SPFC", "run_mgc": "MGC", "run_gradient_correction": "GradientCorrection",
    "run_abe": "ABE", "run_per_channel_abe": "ABE per channel", "run_background_neutralization": "BackgroundNeutralization",
    "run_curves": "CurvesTransformation", "run_hdrmt": "HDRMultiscaleTransform", "run_lhe": "LocalHistogramEqualization",
    "run_scnr": "SCNR", "run_plate_solve": "ImageSolver", "linear_fit": "LinearFit", "lrgb_combine": "LRGBCombination",
    "combine_channels": "ChannelCombination", "robust_median_stretch": "statistical stretch", "auto_stretch": "STF stretch",
    "stretch_stars": "star stretch", "multi_scale_enhance": "MultiscaleLinearTransform", "run_pixelmath": "PixelMath",
    "continuum_subtract_ha": "continuum subtraction", "dynamic_narrowband_blend": "narrowband blend",
}
REDDIT_TITLE_MAX = 300      # Reddit's limit
REDDIT_COMMENT_MAX = 10000  # a comment; a post body takes 40 000
REDDIT_IMAGE_MAX = 20 << 20  # 20 MB per image


def stage_processes(params) -> list[str]:
    if not isinstance(params, dict):
        return []
    found = []
    for key in params:
        name = TOOL_PROCESS.get(key) or (key if key in ICON_PROCESSES else None)
        if name and name not in found:
            found.append(name)
    return found


def cmd_reddit(args) -> int:
    """The r/astrophotography post: title with the object name only (rule 4), the image to upload in the post
    (rule 1), and a body with acquisition and processing details (rule 5). Facts only: the user writes the
    opening lines in their own words."""
    ws = Workspace(args.workspace)
    rig = ws.load("rig.json", required=True)
    research, report = ws.load("research.json") or {}, ws.load("report.json") or {}
    c = campaign(rig, research, report)
    missing, checks = [], []

    title = f"{c['common_name']} ({c['id']})" if c["common_name"] else c["id"]
    if len(title) > REDDIT_TITLE_MAX:
        title = title[:REDDIT_TITLE_MAX]

    jpgs = sorted(p for p in ws.output.glob("final/*.jpg") if not p.name.endswith("_web.jpg"))
    webs = sorted(ws.output.glob("final/*_web.jpg"))
    image = jpgs[-1] if jpgs else (webs[-1] if webs else None)
    if image and image.stat().st_size > REDDIT_IMAGE_MAX and webs:
        checks.append(f"{image.name} is over 20 MB, Reddit's image limit: {webs[-1].name} is used instead")
        image = webs[-1]
    if not image:
        missing.append("output/final/<NAME>.jpg (Stage 11)")

    acq = [f"- Telescope: {c['telescope']}", f"- Camera: {c['camera']}"
           + (f", cooled to {rig['tec_setpoint_c']:g} °C" if rig.get("tec_setpoint_c") is not None else "")]
    if rig.get("mount"):
        acq.append(f"- Mount: {rig['mount']}")
    else:
        missing.append("mount (rule 5 names it): scan WS --set mount=\"…\"")
    acq.append(f"- Filters: {'; '.join(c['filters'])}")
    acq.append(f"- Site: {c['site']}, Bortle {rig['capture_location']['bortle']}")
    acq.append(f"- Lights: {c['subs_kept']} subs kept of {c['subs_total']}, {c['total']} total, {c['nights']} night"
               f"{'s' if c['nights'] != 1 else ''}" + (f" ({c['dates'][0]} to {c['dates'][-1]})" if len(c["dates"]) > 1
                                                       else (f" ({c['dates'][0]})" if c["dates"] else "")))
    acq += [f"    - {x}" for x in per_filter_lines(rig)]
    if c["mosaic"]:
        acq.append(f"- {c['mosaic']}")
    seqs = rig["sequences"]
    calib = [f"{sum(s['subs'] for s in seqs[key])} {label}" for key, label in
             (("darks", "darks"), ("flats", "flats"), ("flat_darks", "flat-darks"), ("biases", "bias")) if seqs.get(key)]
    acq.append(f"- Calibration: {', '.join(calib)}" if calib else "- Calibration: lights received pre-calibrated")
    if not calib:
        checks.append("no calibration frames: if the lights were shot by a remote or professional service, rule 3 "
                      "(original content you captured yourself) may not allow the post; read the rule first")

    env = report.get("environment") or {}
    soft = ["PixInsight" + (f" {env['PixInsight']}" if env.get("PixInsight") else "")]
    soft += [f"{k} {v}".strip() for k, v in env.items() if k not in ("PixInsight", "Nebulis", "pixinsight-connector", "astroagent")]
    soft += [f"Nebulis {env['Nebulis']}" if env.get("Nebulis") else "Nebulis",
             f"astroagent {env.get('astroagent') or VERSION} (an agent that runs each step in PixInsight)"]
    proc = [f"- Software: {', '.join(soft)}"]
    steps = []
    for s in sorted(report.get("stages") or [], key=lambda s: stage_order(s.get("n", 0))):
        if s.get("status") != "done" or re.search(r"\b(log|push)\b", s.get("name", ""), re.I):
            continue
        text = s.get("summary") or s.get("proposal") or s.get("decision") or ""
        params = s.get("params")
        procs = stage_processes(params)
        if not procs and isinstance(params, dict):     # parameters without a tool name: show the values applied
            procs = [f"{k.replace('_', ' ')} {json.dumps(v) if isinstance(v, bool) else v}"
                     for k, v in params.items() if isinstance(v, (str, int, float, bool))][:4]
        if not text and not procs:
            continue
        line = f"- {s.get('name', 'Stage ' + str(s.get('n', '')))}"
        if text:
            line += f": {text}"
        if procs:
            line += f" ({', '.join(procs)})"
        steps.append(line)
    if c["palette"]:
        steps.append(f"- Palette: {c['palette']}")
    if steps:
        proc += steps
    else:
        missing.append("output/report.json with its stages (rule 5 wants the workflow, not only the program names)")

    body = "\n".join(["[A few lines in your own words: the target, why you chose it, what was hard.]", "",
                      "**Acquisition**", "", *acq, "", "**Processing**", "", *proc, ""])
    if len(body) > REDDIT_COMMENT_MAX:
        checks.append(f"the body is {len(body)} characters: too long for a comment (10 000), fine as the post text (40 000)")
    checks += ["replace the first line of the body with your own words, no emojis",
               "upload the image in the post itself: no link to another site, except AstroBin (rule 1)",
               "the title names the object only: no equipment, palette or integration time (rule 4)",
               "a reprocessing of an image already posted needs a week between the two posts (rule 3)"]
    out = {"subreddit": "r/astrophotography", "title": title,
           "image_file": os.path.relpath(image, ws.output) if image else "", "body": body, "checks": checks}
    p = ws.save("reddit.json", out)
    print(f"reddit.json: {p}")
    print(f"title  {title}")
    print(f"image  {('output/' + out['image_file']) if image else '(none yet)'}")
    for ch in checks:
        print(f"check: {ch}")
    if missing:
        print("missing:")
        for m in missing:
            print(f"  - {m}")
        return 2
    return 0


# ─── process icons from the pixinsight-connector call logs ───────────────────

# Processes worth an icon: what a person would re-run by hand. Helper instances the connector creates for
# measuring, masks or plumbing (Gaia, ChannelExtraction for a preview, Convolution for a mask...) are left out.
ICON_PROCESSES = {
    "BlurXTerminator", "NoiseXTerminator", "StarXTerminator", "GradientCorrection", "MultiscaleGradientCorrection",
    "SpectrophotometricColorCalibration", "SpectrophotometricFluxCalibration", "AutomaticBackgroundExtractor",
    "DynamicBackgroundExtraction", "BackgroundNeutralization", "ColorCalibration", "PixelMath", "CurvesTransformation",
    "HistogramTransformation", "GeneralizedHyperbolicStretch", "LocalHistogramEqualization", "HDRMultiscaleTransform",
    "UnsharpMask", "SCNR", "ColorSaturation", "ChannelCombination", "LRGBCombination", "LinearFit", "MorphologicalTransformation",
    "MultiscaleLinearTransform", "MultiscaleMedianTransform", "ICCProfileTransformation", "Resample", "Crop", "DynamicCrop",
    "ArcsinhStretch", "ExponentialTransformation", "StarAlignment",
}
SKIP_TOOLS = re.compile(r"^(get_|list_|measure|preview|save_preview|scan_|inspect|describe|find_|verify|workspace|pixinsight_info|"
                        r"wbpp_status|compare|set_workspace|resume_bridge|close|open_image|rename|clone_image|restore)")
LITERAL = re.compile(r"""^(?:-?\d+(?:\.\d+)?(?:e-?\d+)?|true|false|null|"(?:[^"\\]|\\.)*"|'(?:[^'\\]|\\.)*'|
                     [A-Z][A-Za-z0-9]*\.[A-Za-z_][A-Za-z0-9_]*|\[[\s\S]*\])$""", re.X)


def split_statements(code: str) -> list[str]:
    """Split PJSR into statements on ; and newlines outside strings, brackets and parentheses.

    Braces are not counted: pixinsight-connector wraps every call in `(function(){ try { ... } })()`,
    so counting them would leave the whole call as one statement and hide every process instance."""
    out, buf, depth, quote, i = [], [], 0, None, 0
    while i < len(code):
        ch = code[i]
        buf.append(ch)
        if quote:
            if ch == "\\":
                buf.append(code[i + 1] if i + 1 < len(code) else ""); i += 2; continue
            if ch == quote:
                quote = None
        elif ch in "\"'`":
            quote = ch
        elif ch in "([":
            depth += 1
        elif ch in ")]":
            depth -= 1
        elif ch in ";\n" and depth <= 0:
            s = "".join(buf).strip().rstrip(";").strip()
            if s:
                out.append(s)
            buf, depth = [], max(depth, 0)
        i += 1
    s = "".join(buf).strip().rstrip(";").strip()
    if s:
        out.append(s)
    return out


IIFE_HEAD = re.compile(r"^\s*\(\s*function\s*\(\s*\)\s*\{\s*(?:try\s*\{)?")
IIFE_TAIL = re.compile(r"\}\s*(?:catch\s*\([^)]*\)\s*\{[\s\S]*\}\s*)?\}\s*\)\s*\(\s*\)\s*;?\s*$")


def unwrap(code: str) -> str:
    """Drop the `(function(){ try { ... } catch (e) { ... } })()` wrapper pixinsight-connector puts around a call."""
    if not IIFE_HEAD.match(code):
        return code
    body = IIFE_HEAD.sub("", code, count=1)
    m = re.search(r"\}\s*catch\s*\(", body)
    return body[:m.start()] if m else IIFE_TAIL.sub("", body)


def instances_in(code: str) -> list[dict]:
    found = []
    stmts = split_statements(unwrap(code))
    for idx, st in enumerate(stmts):
        m = re.match(r"^(?:var|let|const)\s+([A-Za-z_]\w*)\s*=\s*new\s+([A-Z]\w*)\s*(?:\(\s*\))?$", st)
        if not m or m.group(2) not in ICON_PROCESSES:
            continue
        var, cls = m.groups()
        params, dropped, executed, target = [], [], False, None
        for st2 in stmts[idx + 1:]:
            if re.match(rf"^(?:var|let|const)\s+{var}\s*=", st2):
                break
            a = re.match(rf"^{var}\.([A-Za-z_]\w*)\s*=\s*([\s\S]+)$", st2)
            if a:
                (params if LITERAL.match(a.group(2).strip()) else dropped).append((a.group(1), a.group(2).strip()))
                continue
            e = re.search(rf"\b{var}\.execute(?:On|Global)\s*\(\s*([^)]*)\)|\b__run\s*\(\s*{var}\s*(?:,\s*([^)]*))?\)", st2)
            if e:
                executed, target = True, (e.group(1) or e.group(2) or "").strip()
                break
        if executed and not (cls == "PixelMath" and any(k.startswith("expression") for k, _ in dropped)):
            found.append({"class": cls, "params": params, "dropped": [k for k, _ in dropped], "target": target})
    return found


def view_of(call: dict) -> str:
    i = call["input"]
    return i.get("view_id") or i.get("target") or i.get("target_id") or i.get("id") or ""


def reverted_calls(calls: dict) -> set:
    """(log, seq) of the calls undone by a restore_from_clone: those on the restored view between the clone_image
    that saved it and the restore. They were tried, then thrown away, so they are not part of the result."""
    out = set()
    by_log = {}
    for (log, seq), c in calls.items():
        by_log.setdefault(log, []).append((seq or 0, c))
    for log, items in by_log.items():
        items.sort(key=lambda x: x[0])
        clones = {}
        for seq, c in items:
            if not c["ok"]:
                continue
            i = c["input"]
            if c["tool"] == "clone_image" and i.get("clone_id"):
                clones[i["clone_id"]] = (i.get("source_id"), seq)
            elif c["tool"] == "restore_from_clone" and i.get("clone_id") in clones:
                view, start = clones[i["clone_id"]]
                if view and view == i.get("target_id"):
                    out |= {(log, s) for s, x in items if start < s < seq and view_of(x) == view}
    return out


def cmd_icons(args) -> int:
    ws = Workspace(args.workspace)
    if not args.log and not sorted((ws.root / "agentic").rglob("*.jsonl")):
        die(f"no pixinsight-connector call log (*.jsonl) under {ws.root / 'agentic'}; pass --log FILE", 2)
    calls = {(c["log"], c["seq"]): c for c in read_call_logs(ws, args.log)}
    icons, skipped = [], []
    exclude_view = re.compile(args.exclude_view) if args.exclude_view else None
    exclude_seq = set(args.exclude_seq or [])
    reverted = reverted_calls(calls)
    for (logname, seq), c in calls.items():
        if not c["ok"] or not c["tool"] or SKIP_TOOLS.match(c["tool"]):
            continue
        if args.from_seq and (seq or 0) < args.from_seq:
            continue
        if seq in exclude_seq or (logname, seq) in reverted:
            continue
        view = view_of(c)
        if exclude_view and view and exclude_view.search(view):
            continue
        for code in c["codes"]:
            for inst in instances_in(code):
                base = re.sub(r"\W+", "_", f"{inst['class']}_{view}" if view else inst["class"]).strip("_")
                icons.append({"seq": seq, "tool": c["tool"], "view": view, **inst, "base": base})
                if inst["dropped"]:
                    skipped.append(f"#{seq} {inst['class']}: {', '.join(inst['dropped'])} (computed in PixInsight, defaults kept)")
    if not icons:
        die("no processing call with a process instance found in the logs", 2)
    # unique ids, numbered in order: s01_BlurXTerminator_Ha
    used = Counter()
    for i, ic in enumerate(icons, 1):
        name = f"s{i:02d}_{ic['base']}"[:60]
        used[name] += 1
        ic["id"] = name if used[name] == 1 else f"{name}_{used[name]}"
    ws.work.mkdir(parents=True, exist_ok=True)
    (ws.work / "icons.json").write_text(json.dumps(icons, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    js = ["(function(){", "var out = [];"]
    for ic in icons:
        js.append("try {")
        js.append(f"  var P = new {ic['class']};")
        js += [f"  P.{k} = {v};" for k, v in ic["params"]]
        js.append(f"  out.push({{id: {json.dumps(ic['id'])}, xml: P.toSource(\"XPSM 1.0\", {json.dumps(ic['id'] + '_instance')})}});")
        js.append(f"}} catch (e) {{ out.push({{id: {json.dumps(ic['id'])}, error: String(e && e.message ? e.message : e)}}); }}")
    # The result can be large (SpectrophotometricColorCalibration carries its filter and QE curves), so the
    # script writes it next to icons.json and returns only a summary; run it with run_pjsr_file.
    result_path = (ws.work / "icons-result.json").resolve()
    js += [f"File.writeTextFile({json.dumps(str(result_path))}, JSON.stringify(out));",
           "return JSON.stringify(out.map(function (o) { return {id: o.id, ok: !!o.xml, error: o.error || null}; }));",
           "})()"]
    (ws.work / "icons.js").write_text("\n".join(js) + "\n", encoding="utf-8")
    print(f"{len(icons)} process instance(s) from {len({c['log'] for c in calls.values()})} log file(s):")
    for ic in icons:
        print(f"  {ic['id']:<40} {ic['tool']}  {len(ic['params'])} parameter(s)")
    for s in skipped:
        print(f"  note: {s}")
    if reverted:
        print(f"  left out: {len(reverted)} call(s) undone by restore_from_clone (#"
              + ", #".join(str(s) for _, s in sorted(reverted, key=lambda x: (x[0], x[1] or 0))) + ")")
    print(f"next: run_pjsr_file {ws.work / 'icons.js'} (it writes {result_path} and returns a summary),"
          f" then: astro_project.py xpsm {ws.root}")
    return 0


def cmd_xpsm(args) -> int:
    ws = Workspace(args.workspace)
    icons = json.loads((ws.work / "icons.json").read_text(encoding="utf-8"))
    result_file = Path(args.pjsr_result) if args.pjsr_result else ws.work / "icons-result.json"
    if not result_file.is_file():
        die(f"{result_file} not found; run icons.js in PixInsight first (run_pjsr_file)", 2)
    raw = result_file.read_text(encoding="utf-8").strip()
    try:
        result = json.loads(raw)
        if isinstance(result, str):
            result = json.loads(result)
    except ValueError:
        die("the PJSR result is not the JSON array icons.js returns", 2)
    by_id = {r["id"]: r for r in result}
    rig, report, research = ws.load("rig.json") or {}, ws.load("report.json") or {}, ws.load("research.json") or {}
    errors, blocks, icon_rows = [], [], []
    y = 40
    for ic in icons:
        r = by_id.get(ic["id"], {})
        xml = r.get("xml") or ""
        m = re.search(r"<instance\b[\s\S]*?</instance>", xml)
        if not m:
            errors.append(f"{ic['id']}: {r.get('error') or 'PixInsight returned no <instance> element'}")
            continue
        inst = m.group(0)
        inst = re.sub(r'(<instance\b[^>]*\bid=")[^"]*(")', rf'\g<1>{ic["id"]}_instance\2', inst, count=1)
        if 'id="' not in inst.split(">", 1)[0]:
            inst = inst.replace("<instance ", f'<instance id="{ic["id"]}_instance" ', 1)
        blocks.append("   " + inst.strip())
        icon_rows.append(f'   <icon id="{ic["id"]}" instance="{ic["id"]}_instance" xpos="2000" ypos="{y}" workspace="Workspace01"/>')
        y += 40
    if errors:
        print("not converted:")
        for e in errors:
            print(f"  - {e}")
    if not blocks:
        die("no instance could be serialized; PixInsight's toSource(\"XPSM 1.0\") may be unavailable in this build", 2)
    name = research.get("common_name") or (rig.get("target") or {}).get("common_name") or (rig.get("target") or {}).get("name") or ws.root.name
    std = run_names(ws)
    palette = std["palette"]
    now = dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    doc = "\n".join([
        '<?xml version="1.0" encoding="UTF-8"?>',
        "<!--", "PixInsight XML Process Serialization Module - XPSM 1.0",
        f"Generated by astroagent {VERSION} on {now} from the pixinsight-connector call log",
        f"Target: {(rig.get('target') or {}).get('name', '')} {name} · {palette}", "-->",
        '<xpsm version="1.0" xmlns="http://www.pixinsight.com/xpsm" xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance" '
        'xsi:schemaLocation="http://www.pixinsight.com/xpsm http://pixinsight.com/xpsm/xpsm-1.0.xsd">',
        *blocks, *icon_rows, "</xpsm>", ""])
    p = ws.out(std["xpsm"])
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(doc, encoding="utf-8")
    print(f"{p.name}: {len(blocks)} icon(s) · {p}")
    print("in PixInsight: Process → Process Icons → Merge Process Icons keeps the icons already on the workspace (Load replaces them)")
    return 0 if not errors else 2


# ─── Standard names and the project archive ─────────────────────────────────

DATE_RE = r"\d{4}-\d{2}-\d{2}"
SESSION_FILES = ("astro-session.md", "call-log.md", "ss_flagged.txt", "subframeselector*.csv")
ARCHIVE_JSON = ("rig.json", "research.json", "inputs.json", "recipe.json", "report.json", "project.json", "astrobin.json", "reddit.json")


def name_part(text: str) -> str:
    """One file-name-safe token: spaces become '-', anything outside [A-Za-z0-9+.-] is dropped."""
    t = re.sub(r"\s+", "-", str(text).strip())
    return re.sub(r"[^A-Za-z0-9+.\-]", "", t).strip("-.")


def run_names(ws: Workspace, date: str | None = None, palette: str | None = None) -> dict:
    """<OBJECT>_<PALETTE>_<YYYY-MM-DD> and the names derived from it. The date is --date, else the one in
    output/final/<OBJECT>_<PALETTE>_<date>.*, else today."""
    rig, report = ws.load("rig.json") or {}, ws.load("report.json") or {}
    obj = name_part((rig.get("target") or {}).get("name") or ws.root.name)
    pal = name_part(palette or report.get("palette") or "")
    if not obj:
        die("no object id: run scan first (rig.json target.name)", 2)
    if not pal:
        die("no palette: write output/report.json first (its palette field) or pass --palette", 2)
    if date:
        if not re.fullmatch(DATE_RE, date):
            die(f"--date must be YYYY-MM-DD, not {date}", 1)
    else:
        found = sorted({m.group(1) for f in (ws.output / "final").glob("*")
                        for m in [re.match(rf"{re.escape(obj)}_{re.escape(pal)}_({DATE_RE})", f.name)] if m})
        date = found[-1] if found else dt.date.today().isoformat()
    stem = f"{obj}_{pal}_{date}"
    return {
        "object": obj, "palette": pal, "date": date, "name": stem,
        "pxiproject": f"pixinsight/{stem}.pxiproject",
        "final": {"xisf": f"final/{stem}.xisf", "tif": f"final/{stem}.tif", "jpg": f"final/{stem}.jpg",
                  "web": f"final/{stem}_web.jpg"},
        "xpsm": f"{stem}.xpsm",
        "archive": f"{stem}_processing.zip",
        "title": f"{pal} final",
    }


def cmd_names(args) -> int:
    ws = Workspace(args.workspace)
    n = run_names(ws, args.date, args.palette)
    if args.json:
        print(json.dumps(n, indent=2))
        return 0
    print(f"name        {n['name']}")
    print(f"PixInsight  output/{n['pxiproject']}  (File > Save Project As)")
    for k in ("xisf", "tif", "jpg", "web"):
        print(f"final       output/{n['final'][k]}")
    print(f"icons       output/{n['xpsm']}")
    print(f"archive     {n['archive']}  (title \"{n['title']}\")")
    return 0


def copy_into(src: Path, dest: Path) -> None:
    dest.parent.mkdir(parents=True, exist_ok=True)
    if src.is_dir():
        shutil.copytree(src, dest, symlinks=False)
    else:
        shutil.copy2(src, dest)


# ─── bundle: the Nebulis processing report and the zip ─────────────────────

NEBULIS_REPORT = "nebulis/report.json"
# Members stored as they are in the zip: already compressed, or large binary data that DEFLATE barely shrinks
# and spends minutes on. Everything else (text, JSON, HTML) is deflated.
STORED_SUFFIXES = {".xisf", ".tif", ".tiff", ".jpg", ".jpeg", ".png", ".fits", ".fit", ".fts", ".zip"}


def zip_method(rel: Path) -> int:
    if rel.suffix.lower() in STORED_SUFFIXES or any(part.lower().endswith(".pxiproject") for part in rel.parts[:-1]):
        return zipfile.ZIP_STORED
    return zipfile.ZIP_DEFLATED


def zip_folder(src: Path, dest: Path) -> None:
    """Zips the content of src (no top folder) into dest, through a .part file renamed at the end."""
    part = dest.with_name(dest.name + ".part")
    with zipfile.ZipFile(part, "w", zipfile.ZIP_DEFLATED, allowZip64=True) as zf:
        for f in sorted(src.rglob("*")):
            if f.is_file():
                rel = f.relative_to(src)
                zf.write(f, rel.as_posix(), compress_type=zip_method(rel))
    os.replace(part, dest)


def clip(text, n: int) -> str:
    t = re.sub(r"\s+", " ", str(text)).strip()
    return t if len(t) <= n else t[: n - 1].rstrip() + "…"


def nebulis_measurements(stage: dict) -> list[dict]:
    """astroagent's free-text `measured` and its gates as Nebulis measurements (label and value ≤ 200 chars)."""
    out = []
    measured = stage.get("measured")
    if measured:
        parts = [measured] if len(str(measured)) <= 200 else [x for x in re.split(r";\s*", str(measured)) if x.strip()]
        for i, part in enumerate(parts):
            out.append({"label": "Measured" if len(parts) == 1 else f"Measured ({i + 1})", "value": clip(part, 200)})
    for g in stage.get("gates") or []:
        label = clip(" ".join(x for x in (g.get("id"), g.get("measure")) if x) or "Gate", 200)
        verdict = "" if g.get("pass") is None else (" (pass)" if g.get("pass") else " (fail)")
        threshold = f", threshold {g['threshold']}" if g.get("threshold") else ""
        out.append({"label": label, "value": clip(f"{g.get('value', '')}{threshold}{verdict}", 200)})
    return out[:200]


def nebulis_report(n: dict, report: dict, rig: dict, push: Path) -> dict:
    """The run as a Nebulis processing report (format nebulis-processing-report, version 1), written at
    nebulis/report.json in the archive: Nebulis shows its stages, previews, finals and log on the object page.
    astroagent's own report.json stays at the root (Nebulis passes over a report.json without this format)."""
    base = posixpath.dirname(NEBULIS_REPORT)

    def ref(rel_in_archive: str) -> str | None:
        """A path relative to the report's folder, only for a file that is in the archive."""
        rel = posixpath.normpath(rel_in_archive)
        if rel.startswith("..") or not (push / rel).is_file():
            return None
        return posixpath.relpath(rel, base)

    stages = []
    for st in report.get("stages") or []:
        name = clip(" ".join(x for x in (f"{st['n']}." if st.get("n") is not None else "", st.get("name") or "Stage") if x), 200)
        entry = {"name": name, "measurements": nebulis_measurements(st)}
        proposal = "\n".join(x for x in (st.get("proposal"), f"Why: {st['why']}" if st.get("why") else None) if x)
        params = st.get("params")
        if params:
            proposal += ("\n" if proposal else "") + "Applied: " + (params if isinstance(params, str) else json.dumps(params, ensure_ascii=False))
        if proposal:
            entry["proposal"] = proposal[:20000]
        status = st.get("status")
        if status == "skipped":
            entry["decision"] = "skipped"
        elif status == "done":
            entry["decision"] = st.get("outcome") if st.get("outcome") in OUTCOMES else "accepted"
        note = " ".join(x for x in ("Ran without waiting, as the user allowed." if st.get("auto") else None,
                                     str(st["decision"]) if st.get("decision") else None,
                                     "Not run: the session stopped before it." if status == "todo" else None) if x)
        if note:
            entry["decisionNote"] = note[:20000]
        if st.get("preview"):
            pv = ref(posixpath.join("doc", str(st["preview"])))
            if pv:
                entry["preview"] = pv
        stages.append(entry)
    finals = []
    for key, title in (("jpg", "JPEG, quality 95"), ("tif", "TIFF, 16-bit"), ("xisf", "XISF, 32-bit"), ("web", "JPEG for the web")):
        r = ref(n["final"][key])
        if r:
            finals.append({"path": r, "title": f"{n['palette']} final ({title})"})
    target = (rig.get("target") or {}).get("name") or report.get("target") or n["object"]
    out = {"format": "nebulis-processing-report", "version": 1,
           "tool": {"name": "astroagent", "version": str((report.get("environment") or {}).get("astroagent") or VERSION)},
           "target": {"name": str(target)},
           "createdAt": dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")}
    if report.get("summary"):
        out["summary"] = str(report["summary"])[:20000]
    out["stages"] = stages[:500]
    out["finals"] = finals
    log = ref("PROCESSING.md")
    if log:
        out["log"] = log
    return out



def cmd_bundle(args) -> int:
    """Rebuild output/push/ with the same layout for every run:
    PROCESSING.md, the JSON files, <NAME>.xpsm, doc/, final/, pixinsight/<NAME>.pxiproject/, session/."""
    ws = Workspace(args.workspace)
    n = run_names(ws, args.date)
    push = ws.output / "push"
    missing, notes, placed = [], [], []

    def put(src: Path, rel: str) -> None:
        copy_into(src, push / rel)
        placed.append(rel + ("/" if src.is_dir() else ""))

    if push.exists():
        shutil.rmtree(push)
    push.mkdir(parents=True)
    if ws.out("PROCESSING.md").is_file():
        put(ws.out("PROCESSING.md"), "PROCESSING.md")
    else:
        missing.append("output/PROCESSING.md")
    for j in ARCHIVE_JSON:
        if ws.out(j).is_file():
            put(ws.out(j), j)
        elif j in ("rig.json", "report.json", "project.json"):
            missing.append(f"output/{j}")
    xpsm = ws.out(n["xpsm"])
    others = sorted(p for p in ws.output.glob("*.xpsm") if p != xpsm)
    if xpsm.is_file():
        put(xpsm, n["xpsm"])
    elif len(others) == 1:
        put(others[0], n["xpsm"])
        notes.append(f"{others[0].name} stored as {n['xpsm']}")
    else:
        notes.append(f"no output/{n['xpsm']}: no process icons in the archive")
    if (ws.output / "doc").is_dir():
        put(ws.output / "doc", "doc")
    else:
        missing.append("output/doc/")
    final = sorted(p for p in (ws.output / "final").glob("*") if p.is_file()) if (ws.output / "final").is_dir() else []
    for f in final:
        put(f, f"final/{f.name}")
        if not f.name.startswith(n["name"]):
            notes.append(f"final/{f.name} does not start with {n['name']}")
    if not (ws.output / n["final"]["xisf"]).is_file():
        missing.append(f"output/{n['final']['xisf']}")
    projects = sorted(p for p in ws.output.glob("pixinsight/*.pxiproject") if p.is_dir())
    if len(projects) == 1:
        put(projects[0], n["pxiproject"])
        if projects[0].name != Path(n["pxiproject"]).name:
            notes.append(f"pixinsight/{projects[0].name} stored as {n['pxiproject']}; save it under that name next time")
    elif projects:
        missing.append(f"one PixInsight project in output/pixinsight/, found {len(projects)}")
    else:
        notes.append(f"no PixInsight project: save it as output/{n['pxiproject']} to include it")
    for pattern in SESSION_FILES:
        for f in sorted(ws.work.glob(pattern)):
            put(f, f"session/{f.name}")
    for extra in args.add or []:
        f = Path(extra).expanduser()
        if not f.exists():
            die(f"{f} not found", 1)
        put(f, f"session/{f.name}")
    for rel in placed:
        print(f"  {rel}")
    for note in notes:
        print(f"note: {note}")
    if missing:
        print("missing:")
        for m in missing:
            print(f"  - {m}")
        return 2
    report, rig = ws.load("report.json") or {}, ws.load("rig.json") or {}
    nrep = nebulis_report(n, report, rig, push)
    (push / NEBULIS_REPORT).parent.mkdir(parents=True, exist_ok=True)
    (push / NEBULIS_REPORT).write_text(json.dumps(nrep, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"  {NEBULIS_REPORT}  (shown by Nebulis on the object page: {len(nrep['stages'])} stages, "
          f"{len(nrep['finals'])} finals{', the log' if nrep.get('log') else ''})")
    env = report.get("environment") or {}
    software = ", ".join(x for x in (f"PixInsight {env['PixInsight']}" if env.get("PixInsight") else "PixInsight",
                                      f"astroagent {env.get('astroagent') or VERSION}") if x)
    total = sum(f.stat().st_size for f in push.rglob("*") if f.is_file())
    print(f"content: {len(placed) + 1} entries in {push}, {total / (1 << 30):.2f} GB")
    if args.no_zip:
        return 0
    zip_dir = Path(args.zip_dir).expanduser().resolve() if args.zip_dir else ws.output
    if not zip_dir.is_dir():
        die(f"{zip_dir} is not a folder", 1)
    archive = zip_dir / n["archive"]
    free = shutil.disk_usage(zip_dir).free + (archive.stat().st_size if archive.is_file() else 0)
    if free < total + (64 << 20):
        die(f"not enough space in {zip_dir} for {n['archive']}: {total / (1 << 30):.2f} GB needed, "
            f"{free / (1 << 30):.2f} GB free; pass --zip-dir DIR on a disk with room", 1)
    zip_folder(push, archive)
    size = archive.stat().st_size
    print(f"archive: {archive} ({size / (1 << 30):.2f} GB)")
    if size >= 64 << 20:
        print("note: the Nebulis connector sends it in parts (chunked upload, sha256 checked); if the upload stops, "
              "call uploadProject again with the same file: it sends only the missing parts. Never zip again for it.")
    call = {"path": str(archive), "ref": n["object"], "options": {"title": n["title"], "software": software}}
    print("upload: NebulisAPI.uploadProject(" + ", ".join(json.dumps(v, ensure_ascii=False) for v in call.values()) + ")")
    return 0


# ─── HTML pages ─────────────────────────────────────────────────────────────

def cmd_doc(args) -> int:
    from pages import render_doc
    ws = Workspace(args.workspace)
    rig = ws.load("rig.json", required=True)
    research, report = ws.load("research.json"), ws.load("report.json")
    if not research:
        print("note: no output/research.json; the page will only show acquisition and processing")
    c = campaign(rig, research, report)
    final = sorted(ws.output.glob("final/*_web.jpg")) or sorted(ws.output.glob("final/*.jpg"))
    image = os.path.relpath(final[-1], ws.output / "doc") if final else None
    html = render_doc(rig, research or {}, report or {}, c, image, (ws.output / "doc" / "session-report.html").exists() or bool(report),
                      VERSION)
    p = ws.out("doc/index.html")
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(html, encoding="utf-8")
    print(f"doc: {p}")
    return 0


def cmd_report(args) -> int:
    from pages import render_report
    ws = Workspace(args.workspace)
    report = ws.load("report.json", required=True)
    rig = ws.load("rig.json") or {}
    html = render_report(report, rig, VERSION)
    p = ws.out("doc/session-report.html")
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(html, encoding="utf-8")
    print(f"session report: {p}")
    return 0


# ─── CLI ────────────────────────────────────────────────────────────────────

def main(argv: list[str] | None = None) -> int:
    for stream in (sys.stdout, sys.stderr):  # a Windows console (cp1252) cannot print → or °: replace, never fail
        if hasattr(stream, "reconfigure"):
            stream.reconfigure(errors="replace")
    sys.path.insert(0, str(HERE))
    p = argparse.ArgumentParser(prog="astro_project", description="Describe and document a processed campaign (see the module docstring)")
    sub = p.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("scan"); s.add_argument("workspace"); s.add_argument("--export"); s.add_argument("--object")
    s.add_argument("--lights", nargs="+", metavar="DIR", help="lights folder(s) laid out <night>/<filter>/, when not found")
    s.add_argument("--telescope"); s.add_argument("--site"); s.add_argument("--set", nargs="+", metavar="KEY=VALUE")
    s.add_argument("--from", dest="from_rig", metavar="RIG_JSON", help="a previous project's rig.json: fills the rig and site fields still empty")
    s.add_argument("--profile", help="equipment profile: fills the rig fields still empty and describes the filters"); s.add_argument("--root")
    s = sub.add_parser("local"); s.add_argument("workspace"); s.add_argument("--lights", nargs="+", required=True)
    s.add_argument("--calibration", nargs="+"); s.add_argument("--object"); s.add_argument("--camera")
    s.add_argument("--longitude", type=float, help="degrees, east positive: where the nights turn (default SITELONG, rig.json)")
    s.add_argument("--reject", help="file of lights to leave out (one path or file name per line, or a JSON list)")
    s.add_argument("--precalibrated", action="store_true"); s.add_argument("--no-links", action="store_true")
    s.add_argument("--profile", help="equipment profile: its calibration habits (dark validity, temperature tolerance, cooled)")
    s.add_argument("--root", help="ASTROAGENT_ROOT, where the profiles are")
    s = sub.add_parser("panels"); s.add_argument("workspace"); s.add_argument("--export"); s.add_argument("--lights", nargs="+", metavar="DIR")
    s.add_argument("--reject", help="lights to leave out, as for local"); s.add_argument("--by-pointing", action="store_true")
    s.add_argument("--link", action="store_true", help="build agentic/work/wbpp_input with PANEL_<id> folders")
    s = sub.add_parser("inputs"); s.add_argument("workspace"); s.add_argument("--export"); s.add_argument("--reject")
    s.add_argument("--profile", help="the equipment profile of these lights (default: the one profile match finds)"); s.add_argument("--root")
    s.add_argument("--check", action="store_true", help="compare the files with output/inputs.json"); s.add_argument("--force", action="store_true")
    s = sub.add_parser("recipe"); s.add_argument("workspace")
    s.add_argument("action", choices=["init", "add", "phase", "mode", "set", "rerun-from"])
    s.add_argument("value", nargs="?"); s.add_argument("value_list", nargs="*")
    s.add_argument("--file", help="add: the step as JSON (default: stdin)"); s.add_argument("--outputs", nargs="+")
    s.add_argument("--mode", choices=["step", "autonomous"]); s.add_argument("--object"); s.add_argument("--root")
    s.add_argument("--force", action="store_true")
    s = sub.add_parser("status"); s.add_argument("workspace")
    s = sub.add_parser("log"); s.add_argument("workspace")
    s = sub.add_parser("prefs"); s.add_argument("--root"); s.add_argument("--set", nargs="+", metavar="KEY=VALUE")
    s.add_argument("--unset", nargs="+", metavar="KEY")
    s = sub.add_parser("profile"); s.add_argument("action", choices=["detect", "set", "save", "list", "show", "match", "plan"])
    s.add_argument("name", nargs="?", help="profile name; for match, a workspace or a folder of lights; for plan, the workspace")
    s.add_argument("values", nargs="*", help="set: KEY=VALUE ...; detect: folders of lights")
    s.add_argument("--name", dest="profile_name"); s.add_argument("--profile"); s.add_argument("--file"); s.add_argument("--root")
    s.add_argument("--force", action="store_true")
    s = sub.add_parser("validate"); s.add_argument("file")
    for name in ("project", "doc", "report", "astrobin", "reddit"):
        sub.add_parser(name).add_argument("workspace")
    s = sub.add_parser("icons"); s.add_argument("workspace"); s.add_argument("--log", nargs="+")
    s.add_argument("--from-seq", type=int, help="ignore calls before this connector call number (an earlier attempt)")
    s.add_argument("--exclude-view", help="regex of view ids to leave out (rejected candidates, diagnostics)")
    s.add_argument("--exclude-seq", type=int, nargs="+", metavar="N", help="connector call numbers to leave out")
    s = sub.add_parser("xpsm"); s.add_argument("workspace")
    s.add_argument("--pjsr-result", help="default: agentic/work/icons-result.json, written by icons.js")
    s = sub.add_parser("names"); s.add_argument("workspace"); s.add_argument("--date", help="YYYY-MM-DD, default: from output/final or today")
    s.add_argument("--palette", help="default: report.json palette"); s.add_argument("--json", action="store_true")
    s = sub.add_parser("bundle"); s.add_argument("workspace"); s.add_argument("--date", help="YYYY-MM-DD, default: from output/final or today")
    s.add_argument("--add", nargs="+", metavar="FILE", help="more session records to put in session/")
    s.add_argument("--zip-dir", metavar="DIR", help="where the zip goes (default: output/)")
    s.add_argument("--no-zip", action="store_true", help="only rebuild output/push/")
    args = p.parse_args(argv)
    handlers = {"scan": cmd_scan, "validate": cmd_validate, "project": cmd_project, "doc": cmd_doc, "report": cmd_report,
                "astrobin": cmd_astrobin, "reddit": cmd_reddit, "icons": cmd_icons, "xpsm": cmd_xpsm,
                "names": cmd_names, "bundle": cmd_bundle, "local": cmd_local, "panels": cmd_panels,
                "inputs": cmd_inputs, "recipe": cmd_recipe, "status": cmd_status, "log": cmd_log, "prefs": cmd_prefs, "profile": cmd_profile_cli}
    return handlers[args.cmd](args)


if __name__ == "__main__":
    sys.exit(main())
