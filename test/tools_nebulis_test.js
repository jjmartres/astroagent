// tools_nebulis_test.js: nebulis_publish and nebulis_set_notes of tools/tools.js against a fake Nebulis connector,
// without PixInsight. Run: node test/tools_nebulis_test.js (make tools-test).
//
// The module puts the processing notes in args.notes before the user's approval (src/ProjectDoc.cpp,
// PrepareNebulisNotes); here the tools get them as they would, and the fake NebulisAPI records what it was sent.

"use strict";
var fs = require("fs");
var path = require("path");
var vm = require("vm");

var root = path.join(__dirname, "..");
var source = ["lib/astro-helpers.js", "lib/nebulis-io.js", "tools/tools.js"]
  .map(function (f) { return fs.readFileSync(path.join(root, f), "utf8"); }).join("\n;\n");

var failures = 0;
function check(ok, what) {
  console.log((ok ? "ok   " : "FAIL ") + what);
  if (!ok) ++failures;
}

// A context with what the tools touch: one image window, the connector (with or without its later functions).
function load(features) {
  var sent = { publish: [], setNotes: [] };
  var ctx = {
    console: console, JSON: JSON, Math: Math,
    ImageWindow: { windows: [], windowById: function (id) { return { isNull: false, mainView: { id: id } }; } },
    File: { exists: function () { return true; }, directoryExists: function () { return true; } },
    CoreApplication: { versionMajor: 1, versionMinor: 9, versionRelease: 6, versionRevision: 0 },
    NebulisAPI: {
      version: 2,
      publish: function (viewId, ref, opts) {
        var o = {};
        Object.keys(opts).forEach(function (k) { if (typeof opts[k] !== "function") o[k] = opts[k]; });
        sent.publish.push({ viewId: viewId, ref: ref, opts: o });
        var r = { image: { id: "proc_1" } };
        if (features.publishNotes && typeof o.notes === "string") r.history = o.notes.replace(/\u00D7/g, "x");
        return r;
      }
    }
  };
  if (features.publishNotes) ctx.publishNotesText = function (t) { return t; };
  if (features.setNotes)
    ctx.NebulisAPI.setNotes = function (ref, imageId, notes) {
      sent.setNotes.push({ ref: ref, imageId: imageId, notes: notes });
      return { id: imageId, notes: notes };
    };
  vm.createContext(ctx);
  vm.runInContext(source + "\n;this.AA = AA;", ctx);
  return { AA: ctx.AA, sent: sent };
}

function call(t, name, args) { return JSON.parse(t.AA.call(name, args, { state: "/tmp", src: "/tmp" })); }

var NOTES = "Stacking: WBPP (lights precalibrated by Telescope.live; ESD rejection)\nDeconvolution: BlurXTerminator (stellar 0.5, non-stellar 0.5)";

// A connector with notes: the notes the module prepared are sent, and come back as history.
(function () {
  var t = load({ publishNotes: true, setNotes: true });
  var list = JSON.parse(t.AA.list()).map(function (x) { return x.name; });
  check(list.indexOf("nebulis_publish") >= 0 && list.indexOf("nebulis_set_notes") >= 0, "the tool list has nebulis_publish and nebulis_set_notes");
  var r = call(t, "nebulis_publish", { view_id: "IC4605_final", object: "IC4605", title: "IC 4605", notes: NOTES });
  var o = t.sent.publish[0].opts;
  check(!r.isError && o.notes === NOTES && o.history === undefined && o.title === "IC 4605", "with publishNotes: the notes are sent as notes, no history");
  check(JSON.parse(r.text).history === NOTES && r.text.indexOf("notes_not_sent") < 0, "the result's history is the text sent");
  r = call(t, "nebulis_publish", { view_id: "V", object: "IC4605", title: "T", history: "Stretch: GHS" });
  check(t.sent.publish[1].opts.notes === "Stretch: GHS", "a history given as text goes as the notes");
  r = call(t, "nebulis_publish", { view_id: "V", object: "NONE", title: "T" });
  check(t.sent.publish[2].opts.notes === undefined && t.sent.publish[2].opts.history === undefined && /No processing notes were sent/.test(r.text),
    "no notes built (no state): nothing extra sent, and the result says so");
  r = call(t, "nebulis_set_notes", { object: "IC4605", image_id: "proc_1", notes: NOTES });
  check(!r.isError && t.sent.setNotes.length === 1 && t.sent.setNotes[0].ref === "IC4605" && t.sent.setNotes[0].imageId === "proc_1" &&
    t.sent.setNotes[0].notes === NOTES, "nebulis_set_notes replaces the picture's notes through NebulisAPI.setNotes");
  r = call(t, "nebulis_set_notes", { object: "IC4605", image_id: "proc_1" });
  check(r.isError && t.sent.setNotes.length === 1, "nebulis_set_notes without notes sends nothing");
})();

// An older connector: nothing extra goes (no notes, no history string read as true), the result says to update it.
(function () {
  var t = load({ publishNotes: false, setNotes: false });
  var r = call(t, "nebulis_publish", { view_id: "V", object: "IC4605", title: "T", notes: NOTES, history: "Stretch: GHS" });
  var o = t.sent.publish[0].opts;
  check(!r.isError && o.notes === undefined && o.history === undefined && Object.keys(o).filter(function (k) { return k !== "title"; }).length === 0,
    "without publishNotes: only the title goes");
  check(/update the Nebulis connector/.test(r.text) && /notes_not_sent/.test(r.text), "the result says the connector should be updated");
  r = call(t, "nebulis_set_notes", { object: "IC4605", image_id: "proc_1", notes: NOTES });
  check(r.isError && /update the Nebulis connector/.test(r.text), "nebulis_set_notes needs a connector with setNotes");
})();

console.log(failures ? "\n" + failures + " FAILED" : "\nall passed");
process.exit(failures ? 1 : 0);
