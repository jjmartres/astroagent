// astro-helpers.js: PJSR helpers for the astro-processing skill.
//
// Load with run_pjsr: include: ["<absolute path to this file>"], then call the functions in `code`.
// The code is eval-ed as a script: no top-level return; the last expression is the result.
//
// commonBorders is adapted from scanBorders in mxcoppell/pixinsight-connector-skills
// (skills/pixinsight-lrgb-linear-basic/reference/pjsr-helpers.js), MIT License, Copyright (c) 2026 Min Xie.

// Registration borders of one view: pixels to remove on each side (L, R, T, B), from bands that are
// zero (or NaN) for more than 1% of their samples or whose median drifts more than 5% from the band
// 60-100 px inside the edge. Samples the middle 60% of each edge, channel 0.
function scanBorders(id, maxDepth) {
  var w = ImageWindow.windowById(id);
  if (w.isNull) throw new Error("View not found: " + id);
  var img = w.mainView.image, W = img.width, H = img.height, res = {};
  maxDepth = maxDepth || 60;
  function band(side, d0, d1) {
    var vals = [], zero = 0, n = 0, along = (side == "L" || side == "R") ? H : W;
    var a = Math.floor(along * 0.2), b = Math.floor(along * 0.8);
    for (var d = d0; d < d1; ++d) for (var t = a; t < b; t += 7) {
      var x, y;
      if (side == "L") { x = d; y = t; } else if (side == "R") { x = W - 1 - d; y = t; }
      else if (side == "T") { x = t; y = d; } else { x = t; y = H - 1 - d; }
      var v = img.sample(x, y, 0); n++;
      if (v <= 1e-9 || v !== v) zero++; else vals.push(v);
    }
    vals.sort(function (p, q) { return p - q; });
    return { zero: zero / n, med: vals.length ? vals[vals.length >> 1] : 0 };
  }
  ["L", "R", "T", "B"].forEach(function (s) {
    var ref = band(s, 60, 100).med, cut = 0;
    for (var d = 0; d < maxDepth; d += 2) {
      var bd = band(s, d, d + 2);
      if (bd.zero > 0.01 || (bd.med > 0 && ref > 0 && Math.abs(bd.med / ref - 1) > 0.05)) cut = d + 2;
    }
    res[s] = cut;
  });
  return { id: id, width: W, height: H, borders: res };
}

// The crop that removes the registration borders of every listed view, plus a safety margin: the
// largest border per side over all views, plus `margin` px (default 10). Use the same amounts for
// crop_image on every view, so the masters keep the same geometry.
function commonBorders(ids, maxDepth, margin) {
  margin = (margin === undefined) ? 10 : margin;
  var crop = { left: 0, right: 0, top: 0, bottom: 0 }, per = [];
  ids.forEach(function (id) {
    var r = scanBorders(id, maxDepth);
    per.push(r);
    crop.left = Math.max(crop.left, r.borders.L);
    crop.right = Math.max(crop.right, r.borders.R);
    crop.top = Math.max(crop.top, r.borders.T);
    crop.bottom = Math.max(crop.bottom, r.borders.B);
  });
  for (var k in crop) crop[k] += margin;
  var sizes = per.map(function (r) { return r.width + "x" + r.height; });
  return { crop: crop, sameSize: sizes.every(function (s) { return s == sizes[0]; }), views: per };
}

// ─── Background checks (Gate G4) ─────────────────────────────────────────────
//
// `exclude` is an optional ellipse around the subject, in pixels of the view:
//   { cx, cy, a, b, angleDeg }  (a: semi-major axis, b: semi-minor axis, angle of the major axis from +x)
// Pixels inside it are left out, so the subject's own light is not read as background.
// Statistics use a low percentile (default 0.35) of each region, which keeps stars and faint
// sources out without a star mask. Results are in units of sigma = 1.4826 x MAD of the green
// channel of the whole view, so they read the same before and after a stretch.

function __excluder(exclude) {
  if (!exclude) return function () { return false; };
  var t = (exclude.angleDeg || 0) * Math.PI / 180, c = Math.cos(t), s = Math.sin(t);
  return function (x, y) {
    var dx = x - exclude.cx, dy = y - exclude.cy, u = dx * c + dy * s, v = -dx * s + dy * c;
    return (u * u) / (exclude.a * exclude.a) + (v * v) / (exclude.b * exclude.b) < 1;
  };
}

function __channels(img) {
  var W = img.width, H = img.height, n = img.numberOfChannels, out = [];
  for (var c = 0; c < n; ++c) { var a = new Float32Array(W * H); img.getSamples(a, new Rect(0, 0, W, H), c); out.push(a); }
  return out;
}

function __sigma(img) {
  img.selectedChannel = Math.min(1, img.numberOfChannels - 1);
  var s = 1.4826 * img.MAD();
  img.resetSelections();
  return s;
}

function __pct(v, p) { v.sort(function (a, b) { return a - b; }); return v.length ? v[Math.min(v.length - 1, v.length * p | 0)] : NaN; }

// Radial background profile around the image centre: one value per annulus and channel, relative to
// the outermost annulus, in %. A centre-bright or blue-edged pattern (flat or vignetting residual) shows
// here and not in a four-corner comparison. `span` is the max - min over the annuli, per channel.
function radialProfile(id, exclude, pct) {
  var w = ImageWindow.windowById(id);
  if (w.isNull) throw new Error("View not found: " + id);
  var img = w.mainView.image, W = img.width, H = img.height, cx = W / 2, cy = H / 2, A = __channels(img);
  var inSubject = __excluder(exclude), rmax = Math.sqrt(cx * cx + cy * cy), step = rmax / 7, rings = [];
  pct = pct || 0.35;
  for (var k = 0; k < 7; ++k) {
    var r0 = k * step, r1 = (k + 1) * step, v = A.map(function () { return []; });
    for (var y = 0; y < H; y += 3) for (var x = 0; x < W; x += 3) {
      var d = Math.sqrt((x - cx) * (x - cx) + (y - cy) * (y - cy));
      if (d < r0 || d >= r1 || inSubject(x, y)) continue;
      for (var c = 0; c < A.length; ++c) v[c].push(A[c][y * W + x]);
    }
    if (v[0].length > 500) rings.push({ ring: Math.round(r0) + "-" + Math.round(r1), level: v.map(function (a) { return __pct(a, pct); }) });
  }
  var ref = rings[rings.length - 1].level, span = ref.map(function () { return 0; });
  rings.forEach(function (r) {
    r.relPct = r.level.map(function (v, c) { return +(100 * (v / ref[c] - 1)).toFixed(3); });
  });
  for (var c = 0; c < ref.length; ++c) {
    var vals = rings.map(function (r) { return r.relPct[c]; });
    span[c] = +(Math.max.apply(null, vals) - Math.min.apply(null, vals)).toFixed(3);
  }
  return { id: id, rings: rings.map(function (r) { return { ring: r.ring, relPct: r.relPct }; }), spanPct: span };
}

// Background uniformity over the whole field: the spread (p95 - p5) of block levels, in sigma, for the
// luminance and for the chroma (R - G, B - G). Blocks of `block` px (default 64); compare 64 and 256 to
// tell noise (spread drops with size) from structure (spread stays).
function bgBlocks(id, block, exclude) {
  var w = ImageWindow.windowById(id);
  if (w.isNull) throw new Error("View not found: " + id);
  var img = w.mainView.image, W = img.width, H = img.height, A = __channels(img), B = block || 64;
  var inSubject = __excluder(exclude), lum = [], rg = [], bg = [], sig = __sigma(img), color = A.length >= 3;
  for (var by = 0; by + B <= H; by += B) for (var bx = 0; bx + B <= W; bx += B) {
    if (inSubject(bx + B / 2, by + B / 2)) continue;
    var q = A.map(function (a) {
      var v = []; for (var y = by; y < by + B; y += 2) for (var x = bx; x < bx + B; x += 2) v.push(a[y * W + x]);
      return __pct(v, 0.4);
    });
    lum.push(color ? 0.2126 * q[0] + 0.7152 * q[1] + 0.0722 * q[2] : q[0]);
    if (color) { rg.push(q[0] - q[1]); bg.push(q[2] - q[1]); }
  }
  function spread(a) { return a.length ? (__pct(a.slice(), 0.95) - __pct(a.slice(), 0.05)) / sig : null; }
  function r3(x) { return x === null ? null : +x.toFixed(3); }
  return { id: id, blocks: lum.length, block: B, sigma: sig, lumSpreadSigma: r3(spread(lum)),
           rgSpreadSigma: r3(spread(rg)), bgSpreadSigma: r3(spread(bg)) };
}

// Background level of vertical strips (`strip` px, default 60), relative to the median strip, in sigma.
// Bands of ±0.3 sigma or more that are already in the stacked master point at the flats (panel structure).
// Pass rows = true for horizontal strips.
function colProfile(id, strip, exclude, rows) {
  var w = ImageWindow.windowById(id);
  if (w.isNull) throw new Error("View not found: " + id);
  var img = w.mainView.image, W = img.width, H = img.height, A = __channels(img), S = strip || 60;
  var inSubject = __excluder(exclude), sig = __sigma(img), color = A.length >= 3, vals = [];
  var along = rows ? H : W, across = rows ? W : H;
  for (var s0 = 0; s0 + S <= along; s0 += S) {
    var v = [];
    for (var t = 0; t < across; t += 2) for (var u = s0; u < s0 + S; u += 2) {
      var x = rows ? t : u, y = rows ? u : t;
      if (inSubject(x, y)) continue;
      var i = y * W + x;
      v.push(color ? 0.2126 * A[0][i] + 0.7152 * A[1][i] + 0.0722 * A[2][i] : A[0][i]);
    }
    vals.push(__pct(v, 0.35));
  }
  var med = __pct(vals.slice(), 0.5);
  var rel = vals.map(function (v) { return +((v - med) / sig).toFixed(2); });
  return { id: id, strip: S, rows: !!rows, relSigma: rel,
           spanSigma: +(Math.max.apply(null, rel) - Math.min.apply(null, rel)).toFixed(2) };
}

// Remove vertical (or, with rows = true, horizontal) bands from a LINEAR starless view: per channel,
// the background level of each column (40th percentile over the rows, subject excluded), smoothed over
// ±halfWidth px (default 40), minus its median, is subtracted. Writes a new view `newId`; the source is
// not changed. Returns the largest correction per channel. Check with colProfile before and after.
function correctBands(id, newId, exclude, halfWidth, rows) {
  var src = ImageWindow.windowById(id);
  if (src.isNull) throw new Error("View not found: " + id);
  var img = src.mainView.image, W = img.width, H = img.height, n = img.numberOfChannels, hw = halfWidth || 40;
  var inSubject = __excluder(exclude), along = rows ? H : W, across = rows ? W : H, info = [];
  var out = new ImageWindow(W, H, n, 32, true, img.isColor, newId);
  out.mainView.beginProcess();
  out.mainView.image.assign(img);
  for (var c = 0; c < n; ++c) {
    var a = new Float32Array(W * H); img.getSamples(a, new Rect(0, 0, W, H), c);
    var lvl = new Float64Array(along);
    for (var k = 0; k < along; ++k) {
      var v = [];
      for (var t = 0; t < across; t += 2) { var x = rows ? t : k, y = rows ? k : t; if (!inSubject(x, y)) v.push(a[y * W + x]); }
      lvl[k] = __pct(v, 0.4);
    }
    var sm = new Float64Array(along);
    for (var k2 = 0; k2 < along; ++k2) {
      var sum = 0, cnt = 0;
      for (var j = Math.max(0, k2 - hw); j <= Math.min(along - 1, k2 + hw); ++j) { sum += lvl[j]; cnt++; }
      sm[k2] = sum / cnt;
    }
    var med = __pct(Array.prototype.slice.call(sm), 0.5), maxC = 0;
    for (var y2 = 0; y2 < H; ++y2) for (var x2 = 0; x2 < W; ++x2) {
      var d = sm[rows ? y2 : x2] - med; a[y2 * W + x2] -= d; if (Math.abs(d) > maxC) maxC = Math.abs(d);
    }
    out.mainView.image.setSamples(a, new Rect(0, 0, W, H), c);
    info.push({ channel: c, maxCorrection: maxC });
  }
  out.mainView.endProcess();
  out.keywords = src.keywords;
  return { id: newId, corrections: info };
}

// ─── Mosaics (reference/mosaic.md) ──────────────────────────────────────────
// Panels are plate-solved masters. mosaicCanvas grows a clone of one panel into a blank canvas that holds every
// panel; reproject_to_reference then puts each panel on it (zero outside its footprint); panelOverlaps,
// overlapFit and matchPanels bring the panels to one level before the join.

function __window(id) {
  var w = ImageWindow.windowById(id);
  if (w.isNull) throw new Error("no view " + id);
  return w;
}

// The celestial positions of a solved view's corners and edge midpoints.
function __footprint(id) {
  var w = __window(id);
  if (!w.hasAstrometricSolution) throw new Error(id + " has no astrometric solution: plate solve it first");
  var W = w.mainView.image.width, H = w.mainView.image.height;
  return [[0, 0], [W, 0], [0, H], [W, H], [W / 2, 0], [W / 2, H], [0, H / 2], [W, H / 2]].map(function (p) {
    return w.imageToCelestial(new Point(p[0], p[1]));
  });
}

// Grows `canvasId` (a clone of the central panel, made with clone_image) so that every view of `ids` fits on it,
// plus `margin` px, and sets it to 0. Its astrometric solution follows the crop. Returns the new size and margins.
function mosaicCanvas(canvasId, ids, margin) {
  margin = (margin === undefined) ? 16 : margin;
  var w = __window(canvasId), img = w.mainView.image;
  if (!w.hasAstrometricSolution) throw new Error(canvasId + " has no astrometric solution");
  var W = img.width, H = img.height, minX = 0, minY = 0, maxX = W, maxY = H;
  ids.forEach(function (id) {
    __footprint(id).forEach(function (c) {
      var p = w.celestialToImage(c);
      minX = Math.min(minX, p.x); minY = Math.min(minY, p.y);
      maxX = Math.max(maxX, p.x); maxY = Math.max(maxY, p.y);
    });
  });
  var m = { left: Math.ceil(-minX) + margin, top: Math.ceil(-minY) + margin,
            right: Math.ceil(maxX - W) + margin, bottom: Math.ceil(maxY - H) + margin };
  var C = new Crop;
  C.mode = 1;  // AbsolutePixels: positive margins add space
  C.leftMargin = m.left; C.topMargin = m.top; C.rightMargin = m.right; C.bottomMargin = m.bottom;
  C.executeOn(w.mainView);
  var P = new PixelMath;
  P.expression = "0"; P.useSingleExpression = true; P.createNewImage = false;
  P.executeOn(w.mainView);
  return { id: canvasId, width: w.mainView.image.width, height: w.mainView.image.height, margins: m,
           solved: w.hasAstrometricSolution };
}

// Sampled rows of a view, channel c: calls fn(y, row) every `step` rows, row being a Float32Array.
function __rows(img, c, step, fn) {
  var W = img.width, row = new Float32Array(W);
  for (var y = 0; y < img.height; y += step) {
    img.getSamples(row, new Rect(0, y, W, y + 1), c);
    fn(y, row);
  }
}

function __step(img, target) {
  return Math.max(1, Math.round(Math.sqrt(img.width * img.height / (target || 1500000))));
}

// Overlap of every pair of reprojected panels (same canvas): pixels where both are non-zero, as a fraction of
// the smaller panel's footprint. Channel 0, sampled.
function panelOverlaps(ids) {
  var imgs = ids.map(function (id) { return __window(id).mainView.image; });
  var step = __step(imgs[0]), area = ids.map(function () { return 0; }), both = {};
  var rows = imgs.map(function (im) { return new Float32Array(im.width); });
  for (var y = 0; y < imgs[0].height; y += step) {
    for (var k = 0; k < imgs.length; ++k) imgs[k].getSamples(rows[k], new Rect(0, y, imgs[k].width, y + 1), 0);
    for (var x = 0; x < imgs[0].width; x += step) {
      var on = [];
      for (var k2 = 0; k2 < imgs.length; ++k2) if (rows[k2][x] > 0) { area[k2]++; on.push(k2); }
      for (var i = 0; i < on.length; ++i)
        for (var j = i + 1; j < on.length; ++j) {
          var key = on[i] + "," + on[j];
          both[key] = (both[key] || 0) + 1;
        }
    }
  }
  var pairs = [];
  for (var key2 in both) {
    var ab = key2.split(",").map(Number);
    pairs.push({ a: ids[ab[0]], b: ids[ab[1]], fraction: both[key2] / Math.max(1, Math.min(area[ab[0]], area[ab[1]])) });
  }
  pairs.sort(function (p, q) { return q.fraction - p.fraction; });
  return { step: step, pairs: pairs, footprint: ids.map(function (id, k) { return { id: id, samples: area[k] }; }) };
}

// Fits `id` onto the panels of `refIds` where they overlap (the mean of the refs present there), per channel:
// ref ≈ slope × id + offset. Both sides are noisy, so this is a Deming regression with the ratio of their noise
// variances measured from neighbouring pixels (ordinary least squares would pull the slope towards 0). Stars are
// left out where they show in either image: a pixel more than 8 sigma above the lowest of its ±6 neighbours in
// the row (seeing differs between panels, and star pixels would bend the fit). Then two rounds of 3-sigma
// clipping, and the brightest `cut` of what is left (default 0.995) for the subject's core.
// Returns the fit and the level difference before and after it, pixel by pixel, in units of the noise around
// the fit (levelBefore: id as it is; levelAfter: id with the fit applied).
function overlapFit(refIds, id, cut) {
  cut = cut || 0.995;
  var img = __window(id).mainView.image;
  var refs = refIds.map(function (r) { return __window(r).mainView.image; });
  var step = __step(img), out = [], R = 6;
  for (var c = 0; c < img.numberOfChannels; ++c) {
    var xs = [], ys = [], dx = [], dy = [], ex = [], ey = [];
    var rrows = refs.map(function (im) { return new Float32Array(im.width); });
    var mean = new Float32Array(img.width), cnt = new Uint8Array(img.width);
    __rows(img, c, step, function (y, row) {
      for (var k = 0; k < refs.length; ++k) refs[k].getSamples(rrows[k], new Rect(0, y, refs[k].width, y + 1), Math.min(c, refs[k].numberOfChannels - 1));
      for (var x0 = 0; x0 < img.width; ++x0) {  // the refs' mean where all of them that cover x0 are present
        var s0 = 0, n0 = 0;
        for (var k0 = 0; k0 < refs.length; ++k0) if (rrows[k0][x0] > 0) { s0 += rrows[k0][x0]; n0++; }
        mean[x0] = n0 ? s0 / n0 : 0; cnt[x0] = n0;
      }
      for (var x = R; x + R < img.width; x += step) {
        if (!(row[x] > 0) || !cnt[x]) continue;
        var lx = Infinity, ly = Infinity, ok = true;
        for (var d = -R; d <= R; ++d) {
          if (!(row[x + d] > 0) || !cnt[x + d]) { ok = false; break; }
          if (row[x + d] < lx) lx = row[x + d];
          if (mean[x + d] < ly) ly = mean[x + d];
        }
        if (!ok) continue;
        xs.push(row[x]); ys.push(mean[x]); dx.push(row[x + 1] - row[x]); dy.push(mean[x + 1] - mean[x]);
        ex.push(row[x] - lx); ey.push(mean[x] - ly);
      }
    });
    if (xs.length < 1000) { out.push({ channel: c, samples: xs.length, error: "overlap too small" }); continue; }
    // noise of each side from neighbouring pixels: sigma = 1.4826 MAD(d) / sqrt(2)
    var nx = 1.4826 * __pct(dx.map(Math.abs), 0.5) / Math.SQRT2, ny = 1.4826 * __pct(dy.map(Math.abs), 0.5) / Math.SQRT2;
    var delta = nx > 0 ? (ny * ny) / (nx * nx) : 1, keep = [], stars = 0;
    for (var i = 0; i < xs.length; ++i) {
      if (ex[i] > 8 * nx || ey[i] > 8 * ny) stars++; else keep.push(i);
    }
    var cutX = __pct(keep.map(function (i1) { return xs[i1]; }), cut), cutY = __pct(keep.map(function (i1) { return ys[i1]; }), cut);
    keep = keep.filter(function (i1) { return xs[i1] <= cutX && ys[i1] <= cutY; });
    var slope = 1, offset = 0, sd = 0;
    for (var round = 0; round < 3; ++round) {
      var n2 = keep.length, mx = 0, my = 0, sxx = 0, syy = 0, sxy = 0;
      keep.forEach(function (i2) { mx += xs[i2]; my += ys[i2]; });
      mx /= n2; my /= n2;
      keep.forEach(function (i2) { var a = xs[i2] - mx, b = ys[i2] - my; sxx += a * a; syy += b * b; sxy += a * b; });
      slope = sxy !== 0 ? (syy - delta * sxx + Math.sqrt((syy - delta * sxx) * (syy - delta * sxx) + 4 * delta * sxy * sxy)) / (2 * sxy) : 1;
      offset = my - slope * mx;
      var res = keep.map(function (i3) { return ys[i3] - (slope * xs[i3] + offset); });
      sd = Math.max(1e-6, 1.4826 * __pct(res.map(Math.abs), 0.5));
      if (round < 2) keep = keep.filter(function (i4, k4) { return Math.abs(res[k4]) <= 3 * sd; });
    }
    var before = __pct(keep.map(function (i5) { return xs[i5] - ys[i5]; }), 0.5);
    var after = __pct(keep.map(function (i6) { return slope * xs[i6] + offset - ys[i6]; }), 0.5);
    out.push({ channel: c, samples: xs.length, stars: stars, used: keep.length, slope: slope, offset: offset, sigma: sd,
               noise: { id: nx, refs: ny }, levelBefore: before / sd, levelAfter: after / sd });
  }
  return { id: id, refs: refIds, step: step, channels: out };
}

// Applies a fit from overlapFit to `id`, inside its footprint only (outside stays 0, so the join still sees it).
function applyLevel(id, fit) {
  var P = new PixelMath, ex = fit.channels.map(function (f) {
    return f.error ? "$T" : "iif($T > 0, max(1e-6, " + f.slope.toFixed(8) + " * $T + (" + f.offset.toFixed(8) + ")), 0)";
  });
  P.useSingleExpression = ex.length === 1;
  P.expression = ex[0]; P.expression1 = ex[1] || ""; P.expression2 = ex[2] || "";
  P.createNewImage = false; P.truncate = true; P.truncateLower = 0; P.truncateUpper = 1;
  P.executeOn(__window(id).mainView);
  return id;
}

// Brings every panel to the level of `refId`: panels joined one after the other, the one with the largest
// overlap with those already done first, each fitted onto all of them. Returns the order, each fit and the
// check after it (overlapFit again on the levelled panel: its levelBefore is the difference left, its slope
// should be 1). gate (G11): for every panel and channel, difference left ≤ 0.5 sigma and |slope − 1| ≤ 0.02.
function matchPanels(ids, refId, dryRun) {
  var ov = panelOverlaps(ids), done = [refId], left = ids.filter(function (id) { return id !== refId; }), steps = [];
  while (left.length) {
    var best = null;
    ov.pairs.forEach(function (p) {
      var cand = done.indexOf(p.a) >= 0 && left.indexOf(p.b) >= 0 ? p.b : (done.indexOf(p.b) >= 0 && left.indexOf(p.a) >= 0 ? p.a : null);
      if (cand && (!best || p.fraction > best.fraction)) best = { id: cand, fraction: p.fraction };
    });
    if (!best) return { error: "panels with no overlap with the others: " + left.join(", "), overlaps: ov, steps: steps };
    var fit = overlapFit(done, best.id);
    if (!dryRun) applyLevel(best.id, fit);
    var check = dryRun ? null : overlapFit(done, best.id);
    var pass = !!check && check.channels.every(function (f) {
      return !f.error && Math.abs(f.levelBefore) <= 0.5 && Math.abs(f.slope - 1) <= 0.02;
    });
    steps.push({ id: best.id, overlap: best.fraction, fit: fit, check: check, pass: dryRun ? null : pass });
    done.push(best.id);
    left.splice(left.indexOf(best.id), 1);
  }
  return { reference: refId, order: done, overlaps: ov, steps: steps,
           gate: dryRun ? null : (steps.every(function (s) { return s.pass; }) ? "pass" : "fail") };
}

// ─── Gaia release, plate solve, SPFC and MGC (PixInsight 1.9.6) ─────────────
// pixinsight-connector's run_plate_solve is fixed to Gaia DR3/SP (mxcoppell/pixinsight-connector#52), and its
// run_spfc and run_mgc do not reach the narrowband modes for colour images. These helpers do.

// The Gaia releases with valid database files, best first: [{ release, catalog, spectra, files }].
// `catalog` is the ImageSolver catalogue id. Releases this PixInsight does not know are left out.
function gaiaReleases() {
  var known = [["DR4", "DataRelease_4", "GaiaDR4_XPSD"], ["DR3", "DataRelease_3", "GaiaDR3_XPSD"],
               ["EDR3", "DataRelease_E3", "GaiaEDR3_XPSD"], ["DR2", "DataRelease_2", "GaiaDR2_XPSD"],
               ["DR4/SP", "DataRelease_4_SP", "GaiaDR4SP_XPSD"], ["DR3/SP", "DataRelease_3_SP", "GaiaDR3SP_XPSD"]];
  var out = [];
  known.forEach(function (k) {
    var value = Gaia[k[1]] !== undefined ? Gaia[k[1]] : Gaia.prototype[k[1]];
    if (value === undefined) return;
    var g = new Gaia;
    g.command = "get-info"; g.dataRelease = value; g.verbosity = 0; g.generateTextOutput = false;
    try { g.executeGlobal(); } catch (e) { return; }
    if (g.isValid) out.push({ release: k[0], catalog: k[2], spectra: !!g.databaseHasMeanSpectrumData, files: g.databaseFilePaths.length });
  });
  return out;
}

// Plate solve against the best local Gaia release. o: { id, ra, dec (degrees), focal (mm), pixel (µm), starsDir
// (a scratch folder), catalog (optional, an id from gaiaReleases) }. Needs the ImageSolver pixinsight-connector
// loads in its bridge. Writes the solution to the view; returns { solved, catalog, summary }.
function solveGaia(o) {
  if (typeof ImageSolver === "undefined") throw new Error("ImageSolver is not loaded in this bridge");
  var catalog = o.catalog || (gaiaReleases()[0] || {}).catalog;
  if (!catalog) throw new Error("no Gaia database is installed: select its files in Process > Gaia > Preferences");
  var w = __window(o.id), e = new ImageSolver();
  e.initialize(w, false);
  var c = e.solverCfg, m = e.metadata, kw = w.keywords, jd = null;
  c.generateDistortModel = false; c.showStars = false; c.showStarMatches = false;
  c.showDistortion = false; c.showSimplifiedSurfaces = false; c.generateErrorImg = false;
  m.ra = o.ra; m.dec = o.dec; m.xpixsz = o.pixel;
  m.focal = o.focal; m.useFocal = true; m.resolution = m.ResolutionFromFocal(o.focal);
  for (var i = 0; i < kw.length && jd === null; i++)
    if (kw[i].name === "DATE-OBS") {
      var ms = Date.parse(String(kw[i].value).replace(/'/g, "").trim());
      if (!isNaN(ms)) jd = ms / 86400000 + 2440587.5;
    }
  m.observationTime = jd === null ? Date.now() / 86400000 + 2440587.5 : jd;
  c.catalogMode = CatalogMode.LocalXPSDServer;
  c.catalog = catalog;
  var path = ImageSolver.starsCSVFilePath, solved = false;
  if (o.starsDir) {
    if (!File.directoryExists(o.starsDir)) File.createDirectory(o.starsDir, true);
    ImageSolver.starsCSVFilePath = function (target) { return o.starsDir + (target ? "/stars-t.csv" : "/stars-r.csv"); };
  }
  try {
    var r = e.solveImage(w);
    solved = (r === true || r === undefined) && !!w.hasAstrometricSolution;
  } finally {
    ImageSolver.starsCSVFilePath = path;
  }
  var res = { solved: solved, catalog: catalog, dateFromHeader: jd !== null };
  if (solved)
    res.summary = w.astrometricSolutionSummary().split("\n").filter(function (l) {
      return /Reference catalog|Resolution|Rotation|Projection origin|Control points|Observation/.test(l);
    }).map(function (l) { return l.replace(/\s*\.{2,}\s*/, ": ").trim(); });
  return res;
}

// A curve of PixInsight's filter database (library/filters.xspd) by its exact name and channel (R, G, B, Q for a
// sensor QE): SPFC takes the data, a name alone is not looked up. Names: find_filters.
function filterCurve(name, channel) {
  var dir = typeof CoreApplication !== "undefined" ? CoreApplication.baseDirPath : getEnvironmentVariable("PXI_BASEDIR");
  var xml = File.readTextFile(dir + "/library/filters.xspd"), re = /<Filter name="([^"]+)" channel="([^"]+)"[^>]*? data="([^"]*)"/g, m;
  while ((m = re.exec(xml)) !== null)
    if (m[1].replace(/&amp;/g, "&") === name && (!channel || m[2] === channel)) return m[3];
  throw new Error("no curve named " + name + " [" + (channel || "any") + "] in PixInsight's filter database: use find_filters");
}

// SPFC in narrowband mode for a colour master shot through a dual-band Ha + OIII filter: red = Ha, green and
// blue = OIII. o: { ha: { nm, bw }, oiii: { nm, bw }, qe (a QE curve name from find_filters) }. The view must be
// linear and plate-solved. runMgc needs the flux metadata this writes.
function spfcDualNarrowband(id, o) {
  var P = new SpectrophotometricFluxCalibration;
  P.narrowbandMode = true;
  P.redFilterWavelength = o.ha.nm; P.redFilterBandwidth = o.ha.bw;
  P.greenFilterWavelength = P.blueFilterWavelength = o.oiii.nm;
  P.greenFilterBandwidth = P.blueFilterBandwidth = o.oiii.bw;
  var qe = o.qe || "Ideal QE curve";
  P.deviceQECurveName = qe; P.deviceQECurve = filterCurve(qe, "Q");
  P.generateGraphs = false; P.generateTextFiles = false; P.generateStarMaps = false;
  if (!P.executeOn(__window(id).mainView)) throw new Error("SPFC failed on " + id);
  return { qe: P.deviceQECurveName, ha: o.ha, oiii: o.oiii };
}

// What MultiscaleGradientCorrection can do here: { dualNarrowband, autoScale }.
function mgcFeatures() {
  var P = new MultiscaleGradientCorrection;
  return { dualNarrowband: P.dualNarrowbandMode !== undefined, autoScale: P.autoScaleFactors !== undefined };
}

// MultiscaleGradientCorrection with the options run_mgc does not pass. o: { dualNarrowband (a colour master with Ha
// in red and OIII in green and blue, after spfcDualNarrowband), filter (a mono view's
// MARS band, required there: L, R, G, B, Ha, OIII, SII), autoScale (default true), scale (default 1024),
// marsFiles (default: the configured ones), showModel }. Changes the view: work on a clone, then Gate G4.
// Returns the scale factor and the correlation with the reference per channel: under about 0.9, do not trust the model.
function runMgc(id, o) {
  o = o || {};
  var P = new MultiscaleGradientCorrection, has = mgcFeatures();
  if (o.dualNarrowband && !has.dualNarrowband) throw new Error("this MultiscaleGradientCorrection has no dual narrowband mode (PixInsight 1.9.6 build 1725 or later)");
  var mono = __window(id).mainView.image.numberOfChannels < 3;
  if (mono && o.dualNarrowband) throw new Error(id + " is mono: the dual narrowband mode is for a colour master");
  if (mono && !o.filter) throw new Error(id + " is mono: pass filter (L, R, G, B, Ha, OIII or SII), the MARS band to fit against");
  if (mono) P.grayMARSFilter = o.filter;
  P.useMARSDatabase = true;
  if (o.marsFiles) P.marsDatabaseFiles = o.marsFiles.map(function (f) { return [true, f]; });
  else if (P.marsDatabaseFiles.length === 0 && P.command !== undefined) {
    P.command = "set-default-database-files"; P.executeGlobal(); P.command = "";
  }
  if (P.marsDatabaseFiles.length === 0) throw new Error("no MARS database files are configured");
  if (o.dualNarrowband) {
    P.dualNarrowbandMode = true;
    P.redMARSFilter = "Ha"; P.greenMARSFilter = P.blueMARSFilter = "OIII";
  }
  if (has.autoScale) P.autoScaleFactors = o.autoScale !== false;
  P.gradientScale = o.scale || 1024;
  P.showGradientModel = !!o.showModel;
  if (!P.executeOn(__window(id).mainView)) throw new Error("MGC failed on " + id + ": see the console (no MARS data for the field or the filter?)");
  return { autoScale: has.autoScale && P.autoScaleFactors, dualNarrowband: !!o.dualNarrowband, scale: P.gradientScale,
           channels: (P.channelData || []).map(function (r) { return { filter: r[0], scaleFactor: r[5], correlation: r[6] }; }) };
}

// The look of a stretched colour view, to compare it with a reference or an intent: luminance percentiles (p5, p50,
// p95, p99) and, in three luminance bands (shadows p10-p40, mid p40-p80, lit p80-p97), the median R/G and B/G and the
// median HSV saturation; `v` holds the same percentiles of the brightest channel. Measure a starless view: stars would weigh in the lit band. A reference image (PNG, JPEG,
// TIFF) can be opened and measured the same way.
function measureLook(id) {
  var img = __window(id).mainView.image;
  if (img.numberOfChannels < 3) throw new Error(id + " is mono: the look is measured on a colour view");
  var ch = __channels(img), n = ch[0].length, step = Math.max(1, Math.floor(n / 250000)), s = [], vs = [];
  for (var i = 0; i < n; i += step) {
    var r = ch[0][i], g = ch[1][i], b = ch[2][i];
    s.push([0.2126 * r + 0.7152 * g + 0.0722 * b, r, g, b]);
    vs.push(Math.max(r, g, b));
  }
  vs.sort(function (p, q) { return p - q; });
  function qv(p) { return vs[Math.min(vs.length - 1, vs.length * p | 0)]; }
  s.sort(function (p, q) { return p[0] - q[0]; });
  function q(p) { return s[Math.min(s.length - 1, s.length * p | 0)][0]; }
  function med(a) { a.sort(function (x, y) { return x - y; }); return a.length ? a[a.length >> 1] : NaN; }
  function band(p0, p1) {
    var rg = [], bg = [], sat = [];
    for (var k = s.length * p0 | 0, e = s.length * p1 | 0; k < e; ++k) {
      var r = s[k][1], g = s[k][2], b = s[k][3], mx = Math.max(r, g, b), mn = Math.min(r, g, b);
      if (g > 1e-4) { rg.push(r / g); bg.push(b / g); }
      if (mx > 1e-4) sat.push((mx - mn) / mx);
    }
    return { lum: q((p0 + p1) / 2), rg: med(rg), bg: med(bg), sat: med(sat) };
  }
  return { p5: q(0.05), p50: q(0.5), p95: q(0.95), p99: q(0.99), v: { p5: qv(0.05), p50: qv(0.5), p95: qv(0.95), p99: qv(0.99) },
           shadows: band(0.10, 0.40), mid: band(0.40, 0.80), lit: band(0.80, 0.97) };
}

// Colour and noise of a stretched colour view (Gate G14): what made the HOO of SH2-112 (2026-12-30) "pale brown"
// and "noisy in the faint areas" for an AstroBin jury, in numbers. Bands of the luminance, as in measureLook:
// background (lowest 25 %), faint (25-60 %), mid (60-90 %), lit (90-99 %); for each the median R, G, B, the hue of
// that median, the median saturation and brightness (HSV). hues: how the coloured pixels of the subject (60-99 %,
// saturation 0.10 and more) share out among seven hues. faint_noise: in 32-pixel blocks whose level lies in the
// faint band, the noise from the differences between neighbouring pixels (luminance, and R-G, B-G for the colour),
// and the faint level over that noise (snr). flags name what the jury saw:
//   background_lifted: background brightness above 0.09 (a grey veil);
//   background_cast:   background channels more than 15 % apart (a colour cast);
//   noisy_faint:       faint snr under 18 (on SH2-112: 13 judged noisy, 21 after a second noise reduction);
// and with o.narrowband (a palette, whose colours are not the sky's):
//   brown_faint, brown_mid: that band orange (hue 10-45), saturation under 0.35 and brightness under 0.40;
//   one_hue:  one hue holds 85 % or more of the subject (no colour contrast between the lines);
//   pale:     mid-band saturation under 0.30.
var COLOUR_HUES = [["red", 345, 15], ["orange", 15, 45], ["yellow", 45, 70], ["green", 70, 160], ["cyan", 160, 200],
                   ["blue", 200, 260], ["magenta", 260, 345]];
var COLOUR_LIMITS = { background_v: 0.09, cast: 0.15, faint_snr: 18, brown_sat: 0.35, brown_v: 0.40, one_hue: 0.85, pale_sat: 0.30 };

function __hue(r, g, b) {
  var mx = Math.max(r, g, b), mn = Math.min(r, g, b), d = mx - mn;
  if (d <= 1e-9) return 0;
  var h = mx === r ? ((g - b) / d) % 6 : mx === g ? (b - r) / d + 2 : (r - g) / d + 4;
  h *= 60;
  return h < 0 ? h + 360 : h;
}

function __hueName(h) {
  for (var i = 0; i < COLOUR_HUES.length; ++i) {
    var c = COLOUR_HUES[i];
    if (c[1] > c[2] ? (h >= c[1] || h < c[2]) : (h >= c[1] && h < c[2])) return c[0];
  }
  return "red";
}

function measureColour(id, o) {
  o = o || {};
  var img = __window(id).mainView.image;
  if (img.numberOfChannels < 3) throw new Error(id + " is mono: colour is measured on a colour view");
  var W = img.width, H = img.height, ch = __channels(img), R = ch[0], G = ch[1], B = ch[2], n = W * H;
  var step = Math.max(1, Math.floor(n / 250000)), s = [];
  for (var i = 0; i < n; i += step) s.push([0.2126 * R[i] + 0.7152 * G[i] + 0.0722 * B[i], R[i], G[i], B[i]]);
  s.sort(function (p, q) { return p[0] - q[0]; });
  function med(a) { a.sort(function (x, y) { return x - y; }); return a.length ? a[a.length >> 1] : NaN; }
  function r3(x) { return Math.round(x * 1000) / 1000; }
  function band(p0, p1, shares) {
    var rr = [], gg = [], bb = [], sat = [], val = [], count = {}, coloured = 0;
    for (var k = s.length * p0 | 0, e = s.length * p1 | 0; k < e; ++k) {
      var r = s[k][1], g = s[k][2], b = s[k][3], mx = Math.max(r, g, b), mn = Math.min(r, g, b), sa = mx > 1e-4 ? (mx - mn) / mx : 0;
      rr.push(r); gg.push(g); bb.push(b); sat.push(sa); val.push(mx);
      if (shares && sa >= 0.10) { var nm = __hueName(__hue(r, g, b)); count[nm] = (count[nm] || 0) + 1; ++coloured; }
    }
    var mr = med(rr), mg = med(gg), mb = med(bb), h = __hue(mr, mg, mb);
    var out = { rgb: [r3(mr), r3(mg), r3(mb)], hue: Math.round(h), hue_name: __hueName(h), saturation: r3(med(sat)), brightness: r3(med(val)) };
    if (shares) {
      out.shares = {};
      COLOUR_HUES.forEach(function (c) { out.shares[c[0]] = r3((count[c[0]] || 0) / Math.max(1, coloured)); });
    }
    return out;
  }
  var bg = band(0, 0.25), faint = band(0.25, 0.60), mid = band(0.60, 0.90), lit = band(0.90, 0.99), subject = band(0.60, 0.99, true);
  var bm = bg.rgb, mean = (bm[0] + bm[1] + bm[2]) / 3;
  bg.cast = r3((Math.max(bm[0], bm[1], bm[2]) - Math.min(bm[0], bm[1], bm[2])) / Math.max(1e-6, mean));

  // Noise in the faint areas.
  var lo = s[s.length * 0.25 | 0][0], hi = s[s.length * 0.60 | 0][0], S = 32, lev = [], snr = [], sig = [], csig = [];
  function noise(d) { return 1.4826 * med(d) / Math.SQRT2; }
  for (var y = 0; y + S <= H; y += 2 * S)
    for (var x = 0; x + S <= W; x += 2 * S) {
      var l = [], dl = [], d1 = [], d2 = [];
      for (var yy = y; yy < y + S; ++yy)
        for (var xx = x; xx < x + S; ++xx) {
          var j = yy * W + xx, L = 0.2126 * R[j] + 0.7152 * G[j] + 0.0722 * B[j];
          l.push(L);
          if (xx > x) {
            var p = j - 1, Lp = 0.2126 * R[p] + 0.7152 * G[p] + 0.0722 * B[p];
            dl.push(Math.abs(L - Lp));
            d1.push(Math.abs((R[j] - G[j]) - (R[p] - G[p])));
            d2.push(Math.abs((B[j] - G[j]) - (B[p] - G[p])));
          }
        }
      var m = med(l);
      if (m < lo || m > hi) continue;
      var sg = noise(dl);
      lev.push(m); sig.push(sg); csig.push((noise(d1) + noise(d2)) / 2); snr.push(m / Math.max(1e-6, sg));
    }
  var fn = { level: r3(med(lev)), sigma: Math.round(med(sig) * 1e5) / 1e5, chroma_sigma: Math.round(med(csig) * 1e5) / 1e5,
             snr: Math.round(med(snr) * 10) / 10, blocks: lev.length };

  var t = COLOUR_LIMITS, flags = [];
  if (bg.brightness > t.background_v) flags.push("background_lifted");
  if (bg.cast > t.cast) flags.push("background_cast");
  if (fn.blocks && fn.snr < t.faint_snr) flags.push("noisy_faint");
  if (o.narrowband) {
    [["faint", faint], ["mid", mid]].forEach(function (b) {
      if (b[1].hue >= 10 && b[1].hue < 45 && b[1].saturation < t.brown_sat && b[1].brightness < t.brown_v) flags.push("brown_" + b[0]);
    });
    var top = 0;
    for (var k in subject.shares) top = Math.max(top, subject.shares[k]);
    if (top >= t.one_hue) flags.push("one_hue");
    if (mid.saturation < t.pale_sat) flags.push("pale");
  }
  return { background: bg, faint: faint, mid: mid, lit: lit, hues: subject.shares, faint_noise: fn, flags: flags,
           narrowband: !!o.narrowband, limits: t };
}

// Look intents: where the shadows and the lit parts of the subject go, the warmth added to R (and half of it taken
// from B) from the shadows to the lit band, and the saturation factor. "natural" keeps the SPCC colour.
var LOOK_INTENTS = {
  natural: { p5: 0.08, p95: 0.55, warmth: [0, 0, 0], saturation: 1.1 },
  warm:    { p5: 0.07, p95: 0.60, warmth: [0.12, 0.14, 0.07], saturation: 1.5 },
  vivid:   { p5: 0.06, p95: 0.64, warmth: [0.16, 0.20, 0.10], saturation: 1.8 }
};

// Gives a stretched starless colour view a look, in place: a tone curve that puts p5 and p95 where the target has
// them (p50 keeps its place between them unless the target gives one; p99 goes to about 0.9), R and B gains per luminance band that fade to
// none above luminance 0.9 (cores and highlights keep their colour), then a saturation curve with the background
// (under p10) protected. `look`: an intent name (LOOK_INTENTS), an intent object, or measureLook() of a reference
// (its tone and band ratios are then matched). o: { strength (0-1, default 1, scales every change), warmth (false:
// no warmth from an intent, for a narrowband palette whose colours are the palette's), trace (measure after each
// step) }. Clone first; Gate G13 after. Returns what it measured and applied.
function applyLook(id, look, o) {
  o = o || {};
  var k = o.strength === undefined ? 1 : Math.max(0, Math.min(1, o.strength));
  var t = typeof look === "string" ? LOOK_INTENTS[look] : look;
  if (!t) throw new Error("unknown look " + look + ": " + Object.keys(LOOK_INTENTS).join(", ") + ", or a measureLook() result");
  var v = __window(id).mainView, before = measureLook(id), ref = t.shadows !== undefined;
  function mix(a, b) { return a + (b - a) * k; }
  function clamp(x, lo, hi) { return Math.max(lo, Math.min(hi, x)); }
  // 1. Tone.
  // The curve runs on the brightest channel (HSV V), colour ratios kept: highlights roll off with no channel clipped,
  // so a blue or yellow core keeps its colour and its detail. The targets are luminance percentiles: each is moved
  // by the ratio V/luminance this image has there.
  function onV(p, lumT) { return lumT * before.v[p] / Math.max(1e-6, before[p]); }
  var c5 = before.v.p5, c50 = before.v.p50, c95 = before.v.p95, t5 = mix(c5, onV("p5", t.p5)), t95 = mix(c95, onV("p95", t.p95));
  var t50 = ref && t.p50 !== undefined ? mix(c50, onV("p50", t.p50)) : t5 + (t95 - t5) * (c50 - c5) / Math.max(1e-6, c95 - c5);
  // p99 of V at most 0.88: the cores keep their gradation.
  var c99 = before.v.p99, t99 = Math.min(0.88, ref && t.p99 !== undefined ? mix(c99, onV("p99", t.p99)) : t95 + 0.6 * (1 - t95));
  t95 = Math.min(t95, t99 - 0.05);
  var pts = [[0, 0], [c5, t5], [c50, t50], [c95, t95], [c99, t99], [1, 1]].filter(function (p, i, a) { return i == 0 || p[0] > a[i - 1][0] + 1e-4; });
  for (var i = 1; i < pts.length; ++i) pts[i][1] = Math.max(pts[i][1], pts[i - 1][1] + 1e-4);
  // Never one curve per channel: where it is steep it multiplies the gaps between R, G and B, and the colour explodes.
  var lum = "max($T[0],$T[1],$T[2])";
  function gray(newId, expr) {
    var G = new PixelMath; G.expression = expr; G.useSingleExpression = true; G.createNewImage = true; G.showNewImage = false;
    G.newImageId = newId; G.newImageColorSpace = PixelMath.Gray; G.executeOn(v); return ImageWindow.windowById(newId);
  }
  var l0 = gray(id + "_l0", lum), l1 = gray(id + "_l1", lum);
  var C = new CurvesTransformation; C.K = pts; C.Kt = CurvesTransformation.AkimaSubsplines; C.executeOn(l1.mainView);
  var T = new PixelMath; T.expression = "$T*" + id + "_l1/max(1e-6," + id + "_l0)";
  T.useSingleExpression = true;
  T.createNewImage = false; T.truncate = true; T.truncateLower = 0; T.truncateUpper = 1; T.executeOn(v);
  l0.forceClose(); l1.forceClose();
  var trace = o.trace ? { tone: measureLook(id) } : null;
  // 2. Colour per band, measured after the tone curve.
  var mid = measureLook(id), bands = ["shadows", "mid", "lit"], gR = [], gB = [], cx = [];
  bands.forEach(function (b, j) {
    var m = mid[b], r, bl;
    if (ref) { r = t[b].rg / m.rg; bl = t[b].bg / m.bg; }
    else { var wm = o.warmth === false ? 0 : t.warmth[j]; r = 1 + wm; bl = 1 - wm / 2; }
    gR.push(clamp(mix(1, r), 0.7, 1.5)); gB.push(clamp(mix(1, bl), 0.7, 1.5)); cx.push(m.lum);
  });
  function gain(g) {  // piecewise linear in luminance l: g0 up to the shadows' centre, ..., 1 from 0.9
    var c = cx.concat([Math.max(cx[2] + 0.05, 0.9)]), y = g.concat([1]), out = "1";
    for (var j = c.length - 1; j >= 1; --j)
      out = "iif(l<=" + c[j].toFixed(4) + "," + y[j - 1].toFixed(4) + "+(" + (y[j] - y[j - 1]).toFixed(5) + ")*(l-" + c[j - 1].toFixed(4) + ")/" + (c[j] - c[j - 1]).toFixed(5) + "," + out + ")";
    return "iif(l<=" + c[0].toFixed(4) + "," + y[0].toFixed(4) + "," + out + ")";
  }
  var P = new PixelMath; P.useSingleExpression = false; P.symbols = "l";
  var L = "l=0.2126*$T[0]+0.7152*$T[1]+0.0722*$T[2];";
  P.expression = L + "$T[0]*" + gain(gR); P.expression1 = "$T[1]"; P.expression2 = L + "$T[2]*" + gain(gB);
  P.truncate = true; P.truncateLower = 0; P.truncateUpper = 1; P.createNewImage = false; P.executeOn(v);
  if (trace) trace.colour = measureLook(id);
  // 3. Saturation, background protected.
  var f = ref ? clamp(t.mid.sat / Math.max(1e-3, measureLook(id).mid.sat), 0.8, 1.8) : t.saturation;
  f = mix(1, f);
  var S = new CurvesTransformation; S.S = [[0, 0], [0.4, clamp(0.4 * f, 0, 0.9)], [1, 1]];
  S.St = CurvesTransformation.AkimaSubsplines;
  var w = __window(id);
  var M = new PixelMath; M.expression = "max(0,min(1,(0.2126*$T[0]+0.7152*$T[1]+0.0722*$T[2]-" + mid.p5.toFixed(4) + ")/" + Math.max(0.02, mid.shadows.lum - mid.p5).toFixed(4) + "))";
  M.useSingleExpression = true; M.createNewImage = true; M.showNewImage = false; M.newImageId = id + "_lookmask";
  M.newImageColorSpace = PixelMath.Gray; M.executeOn(v);
  var mw = ImageWindow.windowById(id + "_lookmask");
  w.mask = mw; w.maskVisible = false; S.executeOn(v); w.removeMask(); mw.forceClose();
  return { before: before, after: measureLook(id), trace: trace, tone: pts, gainR: gR, gainB: gB, bandLum: cx, saturation: f, strength: k };
}

// Colour-preserving stretch of a linear colour view, in place: the brightest channel of each pixel (HSV V) is stretched
// as robust_median_stretch does (black point at median - bps x sigma, MTF to `target`, optional highlight knee), and
// the pixel keeps the colour ratios of its linear data where the result is bright (V above `blendFrom`, fully over
// `blendWidth`); since V is what is stretched, no channel clips;
// darker, noisier parts take a linked per-channel stretch, so the background's colour noise is not amplified.
// A per-channel stretch alone pulls bright cores toward grey (blue reflection cores, galaxy cores); this keeps them.
// o: { target (0.12), bps (2.8), knee (0.55), mh (0.8), blendFrom (0.30), blendWidth (0.25) }.
function stretchColourPreserving(id, o) {
  o = o || {};
  var v = __window(id).mainView, img = v.image;
  if (img.numberOfChannels < 3) throw new Error(id + " is mono: use robust_median_stretch");
  var target = o.target || 0.12, bps = o.bps === undefined ? 2.8 : o.bps, knee = o.knee === undefined ? 0.55 : o.knee,
      mh = o.mh || 0.8, b0 = o.blendFrom === undefined ? 0.30 : o.blendFrom, bw = o.blendWidth || 0.25;
  var M = img.median(), s = 1.4826 * img.MAD(), c0 = Math.max(0, M - bps * s), x = (M - c0) / (1 - c0);
  var m = x * (target - 1) / (2 * x * target - target - x);
  function f(u) {  // PixelMath text of the stretch of u (0-1)
    var y = "((" + m + "-1)*" + u + ")/((2*" + m + "-1)*" + u + "-" + m + ")";
    if (!knee) return y;
    var z = "((" + y + ")-" + knee + ")/(1-" + knee + ")";
    return "iif(" + y + ">" + knee + "," + knee + "+(1-" + knee + ")*(((" + mh + "-1)*" + z + ")/((2*" + mh + "-1)*" + z + "-" + mh + ")),(" + y + "))";
  }
  var P = new PixelMath; P.useSingleExpression = true; P.symbols = "r,g,b,u,lu,ls,w,c";
  P.expression =
    "r=max(0,min(1,($T[0]-" + c0 + ")/(1-" + c0 + ")));g=max(0,min(1,($T[1]-" + c0 + ")/(1-" + c0 + ")));b=max(0,min(1,($T[2]-" + c0 + ")/(1-" + c0 + ")));" +
    "u=max(0,min(1,($T-" + c0 + ")/(1-" + c0 + ")));lu=max(1e-7,max(r,g,b));ls=" + f("lu") + ";" +
    "c=u*ls/lu;w=max(0,min(1,(ls-" + b0 + ")/" + bw + "));" +
    "(1-w)*(" + f("u") + ")+w*c";
  P.createNewImage = false; P.truncate = true; P.truncateLower = 0; P.truncateUpper = 1; P.executeOn(v);
  return { median: M, blackPoint: c0, midtones: m, target: target, knee: knee };
}

// ─── Showing images in PixInsight (SKILL.md § Approval, "Show every image in PixInsight") ───────────────────
// The user looks at candidates, before/after pairs and crops in PixInsight itself, not as JPEGs.

// Display stretch of a view: identity for a stretched image; for a linear one, a linked auto-STF (median - 2.8 sigma,
// background to 0.25), or the STF of `from` so several candidates are stretched identically.
function __stf(v, mode, from) {
  var I = [[0.5, 0, 1, 0, 1], [0.5, 0, 1, 0, 1], [0.5, 0, 1, 0, 1], [0.5, 0, 1, 0, 1]];
  if (from) { v.stf = __window(from).mainView.stf; return "copied from " + from; }
  if (mode == "none") { v.stf = I; return "none"; }
  var img = v.image, n = img.numberOfChannels, med = 0, c0 = 0;
  for (var c = 0; c < Math.min(n, 3); c++) {
    img.selectedChannel = c;
    var M = img.median(), s = 1.4826 * img.MAD();
    med += M; c0 += Math.max(0, M - 2.8 * s);
  }
  img.resetSelections();
  med /= Math.min(n, 3); c0 /= Math.min(n, 3);
  var x = (med - c0) / (1 - c0), t = 0.25, m = x * (t - 1) / (2 * x * t - t - x);
  var row = [m, c0, 1, 0, 1];
  v.stf = [row, row, row, I[3]];
  return "auto m=" + m.toFixed(4) + " c0=" + c0.toFixed(5);
}

// Shows views side by side in PixInsight: each window is shown, given its display stretch, tiled in a grid over
// the workspace, zoomed to fit, and the first one is brought to the front. Use it for every set of images put
// before the user: candidates (A, B, C), a before/after pair, the final image.
// ids: view ids, in reading order (left to right, then down). o: {
//   stf: "auto" (linked auto-STF, for linear views), "none" (stretched views) or omitted: "auto" when the view's
//        median is below 0.05, "none" otherwise;
//   stfFrom: a view whose STF every view takes (linear candidates compared with one stretch);
//   crops: [{ name, rect: [x0, y0, x1, y1] }]: the same PixInsight preview (a named region, one tab per window) on
//        every view, for 1:1 detail; the user clicks its tab;
//   columns: grid columns (default: 1 for one view, 2 for two to four, 3 above);
//   area: [x, y, width, height] of the grid in workspace coordinates (default: the screen's available area);
//   hideOthers: true hides every other image window (they stay open) }.
// Returns what was shown, for the message: id, size, stf, crops, window geometry.
function showInPixInsight(ids, o) {
  o = o || {};
  if (typeof ids == "string") ids = [ids];
  var wins = ids.map(__window);
  if (o.hideOthers) ImageWindow.windows.forEach(function (w) { if (ids.indexOf(w.mainView.id) < 0 && w.visible) w.hide(); });
  var area = o.area;
  if (!area) {
    var d = new Dialog, r = d.availableScreenRect;
    area = [0, 0, Math.max(800, r.width - 120), Math.max(600, r.height - 160)];
  }
  var n = wins.length, cols = o.columns || (n == 1 ? 1 : n <= 4 ? 2 : 3), rows = Math.ceil(n / cols),
      cw = Math.floor(area[2] / cols), ch = Math.floor(area[3] / rows), out = [];
  wins.forEach(function (w, i) {
    var v = w.mainView, img = v.image;
    var mode = o.stf || (img.median() < 0.05 ? "auto" : "none");
    var stf = __stf(v, mode, o.stfFrom && o.stfFrom != v.id ? o.stfFrom : null);
    var crops = [];
    (o.crops || []).forEach(function (c) {
      var p = w.previewById(c.name);
      if (p && !p.isNull) w.deletePreview(p);
      w.createPreview(new Rect(c.rect[0], c.rect[1], c.rect[2], c.rect[3]), c.name);
      crops.push(c.name);
    });
    w.show();
    var x = area[0] + (i % cols) * cw, y = area[1] + Math.floor(i / cols) * ch;
    w.geometry = new Rect(x, y, x + cw, y + ch);
    // zoomToFit grows the window to the image: set the zoom (-k = 1:k) to the largest that fits the cell instead.
    // 30 px covers the window's frame and title bar.
    var k = Math.max(1, Math.ceil(Math.max(img.width / Math.max(1, cw - 30), img.height / Math.max(1, ch - 30))));
    w.zoomFactor = k == 1 ? 1 : -k;
    w.geometry = new Rect(x, y, x + cw, y + ch);
    var g = w.geometry;
    out.push({ id: v.id, size: [img.width, img.height], stf: stf, crops: crops, zoom: "1:" + k,
               geometry: [g.x0, g.y0, g.x1, g.y1] });
  });
  for (var i = wins.length - 1; i >= 0; i--) wins[i].bringToFront();
  return { shown: out, area: area, columns: cols };
}
