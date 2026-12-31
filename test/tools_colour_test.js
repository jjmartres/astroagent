// tools_colour_test.js: measure_colour (Gate G14) of tools/tools.js on synthetic images, without PixInsight.
// Run: node test/tools_colour_test.js (make tools-test).
//
// One image is made like the HOO of SH2-112 that an AstroBin jury found "pale brown" and "noisy in the faint
// areas" (lifted background, one dull orange, noise near the faint level); another like a palette with contrast
// (a dark neutral background, red and cyan nebulosity, little noise).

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

// A deterministic Gaussian noise.
function noiseSource(seed) {
  var x = seed;
  function uniform() { x = (x * 1103515245 + 12345) % 2147483648; return (x + 1) / 2147483649; }
  return function () { return Math.sqrt(-2 * Math.log(uniform())) * Math.cos(2 * Math.PI * uniform()); };
}

// W x H, a nebula disk over three quarters of the frame. colour(x, y) gives the nebula's R, G, B for a unit
// luminance; the background is grey at bg; sigma is the luminance noise (the same on the three channels: the
// colour noise of a finished image is mostly smoothed away, its luminance noise is what stays).
function makeImage(o) {
  var W = 256, H = 256, ch = [new Float32Array(W * H), new Float32Array(W * H), new Float32Array(W * H)], g = noiseSource(o.seed || 7);
  for (var y = 0; y < H; ++y)
    for (var x = 0; x < W; ++x) {
      var r = Math.sqrt((x - 128) * (x - 128) + (y - 128) * (y - 128)), j = y * W + x, c = [o.bg, o.bg, o.bg];
      if (r < 125) {
        var level = o.bg + o.peak * (1 - r / 125), col = o.colour(x, y), lum = 0.2126 * col[0] + 0.7152 * col[1] + 0.0722 * col[2];
        c = [level * col[0] / lum, level * col[1] / lum, level * col[2] / lum];
      }
      var n = o.sigma * g();
      for (var k = 0; k < 3; ++k) ch[k][j] = Math.max(0, Math.min(1, c[k] + n));
    }
  return { width: W, height: H, numberOfChannels: 3, isColor: true,
           getSamples: function (a, rect, c) { a.set(ch[c]); } };
}

function load(images) {
  var ctx = {
    console: console, JSON: JSON, Math: Math, Float32Array: Float32Array,
    Rect: function (x0, y0, x1, y1) { this.x0 = x0; this.y0 = y0; this.x1 = x1; this.y1 = y1; },
    ImageWindow: { windows: [], windowById: function (id) {
      return images[id] ? { isNull: false, mainView: { id: id, image: images[id] } } : { isNull: true }; } },
    File: { exists: function () { return true; }, directoryExists: function () { return true; } },
    CoreApplication: { versionMajor: 1, versionMinor: 9, versionRelease: 6, versionRevision: 0 }
  };
  vm.createContext(ctx);
  vm.runInContext(source + "\n;this.AA = AA;", ctx);
  return ctx.AA;
}

function measure(AA, args) {
  var r = JSON.parse(AA.call("measure_colour", args, { state: "/tmp", src: "/tmp" }));
  if (r.isError) throw new Error(r.text);
  return JSON.parse(r.text);
}

function has(list, f) { return list.indexOf(f) >= 0; }

var AA = load({
  HOO_brown: makeImage({ bg: 0.10, peak: 0.30, sigma: 0.012, colour: function () { return [1, 0.84, 0.74]; } }),
  HOO_good: makeImage({ bg: 0.055, peak: 0.45, sigma: 0.002, seed: 11,
                        colour: function (x) { return x < 128 ? [1, 0.25, 0.30] : [0.30, 0.80, 1]; } })
});

var list = JSON.parse(AA.list()).map(function (x) { return x.name; });
check(has(list, "measure_colour"), "the tool list has measure_colour");

var b = measure(AA, { view_id: "HOO_brown", narrowband: true });
check(has(b.flags, "background_lifted"), "a background at 0.10 is lifted (" + b.background.brightness + ")");
check(!has(b.flags, "background_cast"), "a grey background has no cast (" + b.background.cast + ")");
check(has(b.flags, "brown_faint") && has(b.flags, "brown_mid"), "a dull orange palette is brown in the faint and mid bands (hue " +
  b.faint.hue + ", saturation " + b.faint.saturation + ")");
check(has(b.flags, "one_hue") && b.hues.orange >= 0.85, "one hue holds the subject (orange " + b.hues.orange + ")");
check(has(b.flags, "pale"), "mid-band saturation " + b.mid.saturation + " is pale");
check(has(b.flags, "noisy_faint") && b.faint_noise.blocks > 0, "noise near the faint level is flagged (snr " + b.faint_noise.snr + ")");

var g = measure(AA, { view_id: "HOO_good", narrowband: true });
check(g.flags.length === 0, "a dark neutral background, red and cyan nebulosity, little noise: no flag (" + g.flags.join(", ") + ")");
check(g.hues.red > 0.3 && g.hues.cyan + g.hues.blue > 0.3, "the hues share out between red and cyan");
check(g.faint_noise.snr > 18, "faint snr " + g.faint_noise.snr + " passes");

var bb = measure(AA, { view_id: "HOO_brown" });
check(!bb.narrowband && !has(bb.flags, "brown_mid") && !has(bb.flags, "one_hue") && !has(bb.flags, "pale") &&
      has(bb.flags, "noisy_faint") && has(bb.flags, "background_lifted"),
      "without narrowband (broadband, where warm dust is the sky's): only the background and the noise are judged");

var r = JSON.parse(AA.call("measure_colour", { view_id: "missing" }, { state: "/tmp", src: "/tmp" }));
check(r.isError, "an unknown view is an error");

console.log(failures ? failures + " failed" : "all passed");
process.exit(failures ? 1 : 0);
