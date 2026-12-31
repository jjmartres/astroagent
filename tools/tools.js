// tools.js: the PixInsight tools of the Astroagent module, run inside PixInsight (PJSR, V8 engine).
// The module embeds this file; a tool call runs it followed by AA.call(name, args, env), and AA.list() gives
// the MCP tool list. Every tool returns { text, isError?, image? } (image: the path of a JPEG for the agent).
//
// Ported from pixinsight-connector 2.5.6 (src/tools/images.mjs, preview.mjs, tone.mjs, compare.mjs, api.mjs),
// MIT License, Copyright (c) 2026 Min Xie, portions Copyright (c) 2026 Alain Escaffre (original pixinsight-mcp,
// https://github.com/aescaffre/pixinsight-mcp). See THIRD_PARTY.md. The Node parts (files, folders) are done
// in PJSR here; the PJSR the connector generated is kept as close to the original as possible.

var AA = (function () {
  "use strict";

  var TOOLS = {};
  var ORDER = [];

  // Long tools take an async parameter: the module then runs the call as a job (job_status, cancel_job).
  var LONG = ["nebulis_analysis", "scan_local", "mosaic_panels", "reproject_to_reference", "mosaic_level", "mosaic_merge", "star_alignment", "subframe_selector", "run_bxt", "run_sxt", "run_nxt", "run_spcc", "run_spfc", "run_mgc", "run_abe", "run_gradient_correction", "run_hdrmt", "run_lhe"];
  var ASYNC_PARAM = { type: "boolean", description: "Run as a job: the call returns a job id at once; job_status (with wait_seconds) returns the result, cancel_job stops it. Use it for a large image." };

  function def(name, description, inputSchema, run) {
    if (LONG.indexOf(name) >= 0) inputSchema.properties.async = ASYNC_PARAM;
    TOOLS[name] = { description: description, inputSchema: inputSchema, run: run };
    ORDER.push(name);
  }

  // ---------------------------------------------------------------- helpers

  function viewWindow(id) {
    var w = ImageWindow.windowById(String(id));
    if (w.isNull) throw new Error("View not found: " + id);
    return w;
  }

  function num(v, fallback, label) {
    if (v === undefined || v === null) v = fallback;
    if (typeof v !== "number" || !isFinite(v)) throw new Error((label || "value") + ": expected a finite number, got " + JSON.stringify(v));
    return v;
  }

  function int(v, fallback, label) {
    v = num(v, fallback, label);
    if (Math.floor(v) !== v) throw new Error((label || "value") + ": expected an integer, got " + v);
    return v;
  }

  function given(a, k) { return a[k] !== undefined && a[k] !== null; }

  // Runs P on view v. mcpProgress (defined by the module) reports the step, keeps PixInsight responsive, and ends a
  // cancelled job here, before the next process starts.
  function run(P, v) {
    if (typeof mcpProgress === "function") mcpProgress(P.processId() + " on " + v.id);
    if (!P.executeOn(v)) throw new Error("the process did not run (see the Process Console)");
  }

  function slash(p) { return String(p).replace(/\\/g, "/"); }
  function dirOf(p) { p = slash(p); var i = p.lastIndexOf("/"); return i > 0 ? p.substring(0, i) : "/"; }
  function baseOf(p) { p = slash(p); return p.substring(p.lastIndexOf("/") + 1); }
  function extOf(p) { var b = baseOf(p), i = b.lastIndexOf("."); return i >= 0 ? b.substring(i).toLowerCase() : ""; }
  function isAbsolute(p) { p = slash(p); return p.charAt(0) === "/" || /^[A-Za-z]:\//.test(p); }

  // Lexical normalisation: resolves "." and "..", so a path cannot climb out of a folder through them.
  function normalize(p) {
    p = slash(p);
    var drive = "", m = /^([A-Za-z]:)(\/.*)$/.exec(p);
    if (m) { drive = m[1]; p = m[2]; }
    var out = [];
    p.split("/").forEach(function (s) {
      if (s === "" || s === ".") return;
      if (s === "..") out.pop(); else out.push(s);
    });
    return drive + "/" + out.join("/");
  }

  function inside(p, dir) {
    p = normalize(p); dir = normalize(dir);
    return p === dir || p.indexOf(dir + "/") === 0;
  }

  function ensureDirectory(dir) {
    if (!File.directoryExists(dir)) File.createDirectory(dir, true);
  }

  // A new window holding a copy of `srcW`'s image with its keywords, astrometric solution and properties.
  function copyWindow(srcW, id) {
    var src = srcW.mainView.image;
    var c = new ImageWindow(src.width, src.height, src.numberOfChannels, 32, true, src.isColor, id);
    c.mainView.beginProcess();
    c.mainView.image.assign(src);
    c.mainView.endProcess();
    c.keywords = srcW.keywords;
    if (srcW.hasAstrometricSolution) c.copyAstrometricSolution(srcW);
    c.mainView.stf = srcW.mainView.stf;
    var props = srcW.mainView.properties;
    for (var i = 0; i < props.length; ++i) {
      try {
        c.mainView.setPropertyValue(props[i], srcW.mainView.propertyValue(props[i]));
        c.mainView.setPropertyAttributes(props[i], srcW.mainView.propertyAttributes(props[i]));
      } catch (e) {}
    }
    return c;
  }

  function listImages() {
    return ImageWindow.windows.map(function (w) {
      var im = w.mainView.image;
      return { id: w.mainView.id, width: im.width, height: im.height, channels: im.numberOfChannels, isColor: im.isColor,
               file: w.filePath || null, modified: w.mainView.isModified };
    });
  }

  // { median, mad, min, max, perChannel? } (api.mjs stats).
  function stats(viewId) {
    var img = viewWindow(viewId).mainView.image;
    var result = {};
    if (img.isColor) {
      var meds = [], mads = [];
      for (var c = 0; c < img.numberOfChannels; c++) { img.selectedChannel = c; meds.push(img.median()); mads.push(img.MAD()); }
      img.resetSelections();
      result.median = (meds[0] + meds[1] + meds[2]) / 3;
      result.mad = (mads[0] + mads[1] + mads[2]) / 3;
      result.perChannel = { R: { median: meds[0], mad: mads[0] }, G: { median: meds[1], mad: mads[1] }, B: { median: meds[2], mad: mads[2] } };
    } else {
      result.median = img.median();
      result.mad = img.MAD();
    }
    result.min = img.minimum();
    result.max = img.maximum();
    return result;
  }

  // Per channel, the fractions of samples at exactly 0 and exactly 1 (compare.mjs clampFractionsPjsr).
  var BLOCK_ROWS = 64;
  function clampFractions(viewId) {
    var im = viewWindow(viewId).mainView.image, W = im.width, H = im.height, n = W * H, out = [];
    for (var c = 0; c < im.numberOfChannels; c++) {
      var z = 0, o = 0;
      for (var y0 = 0; y0 < H; y0 += BLOCK_ROWS) {
        var y1 = Math.min(H, y0 + BLOCK_ROWS), m = W * (y1 - y0), A = new Float32Array(m);
        im.getSamples(A, new Rect(0, y0, W, y1), c);
        for (var i = 0; i < m; i++) { if (A[i] === 0) z++; else if (A[i] === 1) o++; }
      }
      out.push({ channel: c, atZeroFraction: z / n, atOneFraction: o / n });
    }
    return out;
  }

  var IMAGE_FILE_RE = /\.(xisf|fits?|fts|tiff?|png|jpe?g)$/i;

  function imageFilesIn(dir) {
    var names = [], ff = new FileFind;
    if (ff.begin(dir + "/*")) {
      do { if (!ff.isDirectory && IMAGE_FILE_RE.test(ff.name)) names.push(ff.name); } while (ff.next());
      ff.end();
    }
    return names.sort();
  }

  function missingImageFile(file) {
    if (typeof file !== "string" || !isAbsolute(file)) return "file_path must be an absolute path: " + JSON.stringify(file);
    if (File.exists(file)) return null;
    var dir = dirOf(file);
    if (!File.directoryExists(dir)) return "File not found: " + file + " (the folder " + dir + " does not exist)";
    var names = imageFilesIn(dir);
    if (!names.length) return "File not found: " + file + " (no image files in " + dir + ")";
    var shown = names.slice(0, 40).join(", ") + (names.length > 40 ? ", and " + (names.length - 40) + " more" : "");
    return "File not found: " + file + ". Image files in " + dir + ": " + shown;
  }

  // export_image and ensure_dir write only under the output folder or the state folder (env.output, env.state).
  function resolveWritable(p, env, label) {
    var target = isAbsolute(p) ? normalize(p) : normalize(env.output + "/" + p);
    if (inside(target, env.output) || inside(target, env.state)) return target;
    throw new Error(label + " must be inside " + env.output + " or " + env.state + " (a relative path is resolved under " +
                    env.output + "); " + JSON.stringify(p) + " resolves to " + target);
  }

  // ---------------------------------------------------------------- images

  def("list_open_images",
    "List all currently open images in PixInsight with their dimensions, channel count, colour status, file and whether they have unsaved changes.",
    { type: "object", properties: {} },
    function () { return { text: JSON.stringify(listImages(), null, 2) }; });

  def("open_image",
    "Open an XISF/FITS image file in PixInsight. Returns the view ID assigned by PixInsight. Automatically closes any crop_mask windows that come with XISF files.",
    { type: "object", properties: { file_path: { type: "string", description: "Absolute path to the image file" } }, required: ["file_path"] },
    function (a) {
      var missing = missingImageFile(a.file_path);
      if (missing) return { isError: true, text: missing };
      var before = ImageWindow.windows.map(function (w) { return w.mainView.id; });
      var wins = ImageWindow.open(a.file_path);
      if (wins.length === 0) return { isError: true, text: "Failed to open image: " + a.file_path };
      wins[0].show();
      var openedId = wins[0].mainView.id;
      // Close the crop masks this file brought along, and only those.
      ImageWindow.windows.forEach(function (w) {
        var id = w.mainView.id;
        if (before.indexOf(id) < 0 && id.indexOf("crop_mask") >= 0) w.forceClose();
      });
      var summary = listImages().map(function (i) { return i.id + ": " + i.width + "x" + i.height + " color=" + i.isColor; }).join("\n");
      return { text: "Opened as view id \"" + openedId + "\".\nCurrent images:\n" + summary };
    });

  def("close_image",
    "Close an image window to free memory.",
    { type: "object", properties: { view_id: { type: "string", description: "View ID to close" } }, required: ["view_id"] },
    function (a) {
      var w = ImageWindow.windowById(String(a.view_id));
      if (!w.isNull) w.forceClose();
      return { text: "Closed " + a.view_id };
    });

  def("rename_view",
    "Rename an image view to a different view ID. Long XISF names can cause some PixInsight processes to fail.",
    { type: "object", properties: { old_id: { type: "string", description: "Current view ID" }, new_id: { type: "string", description: "New view ID (no spaces)" } },
      required: ["old_id", "new_id"] },
    function (a) {
      viewWindow(a.old_id).mainView.id = String(a.new_id);
      return { text: "Renamed " + a.old_id + " \u2192 " + a.new_id };
    });

  def("clone_image",
    "Clone an image to a backup view, which can be restored from later with restore_from_clone. The clone keeps the image's FITS keywords, astrometric solution and view properties.",
    { type: "object", properties: { source_id: { type: "string", description: "Source view ID" }, clone_id: { type: "string", description: "Name for the clone" } },
      required: ["source_id", "clone_id"] },
    function (a) {
      var srcW = viewWindow(a.source_id);
      var old = ImageWindow.windowById(String(a.clone_id));
      if (!old.isNull) old.forceClose();
      var clone = copyWindow(srcW, String(a.clone_id));
      clone.hide();
      return { text: "Cloned " + a.source_id + " \u2192 " + clone.mainView.id };
    });

  def("restore_from_clone",
    "Restore an image from a backup clone, replacing all changes since the clone was made.",
    { type: "object", properties: { target_id: { type: "string", description: "Target view ID to overwrite" }, clone_id: { type: "string", description: "Clone view ID to restore from" } },
      required: ["target_id", "clone_id"] },
    function (a) {
      var srcW = viewWindow(a.target_id), clone = viewWindow(a.clone_id);
      srcW.mainView.beginProcess();
      srcW.mainView.image.assign(clone.mainView.image);
      srcW.mainView.endProcess();
      setDisplay(srcW.mainView, displayOf(clone.mainView) || "auto");
      srcW.mainView.stf = clone.mainView.stf;
      return { text: "Restored " + a.target_id + " from " + a.clone_id };
    });

  def("crop_image",
    "Crop pixels off the edges of an image, in place. Amounts are pixels to remove from each side. All four amounts 0 (or omitted) runs nothing and leaves the image, and its astrometric solution, unchanged. Crop runs with noGUIMessages, so PixInsight writes its warnings to the Process Console instead of opening a confirmation dialog. A crop deletes the image's astrometric solution (PixInsight behaviour); the result says when one was removed.",
    { type: "object", properties: {
        view_id: { type: "string", description: "View ID to crop" },
        left: { type: "number", description: "Pixels to remove from the left edge" },
        top: { type: "number", description: "Pixels to remove from the top edge" },
        right: { type: "number", description: "Pixels to remove from the right edge" },
        bottom: { type: "number", description: "Pixels to remove from the bottom edge" } },
      required: ["view_id"] },
    function (a) {
      var m = { left: num(a.left, 0, "left"), top: num(a.top, 0, "top"), right: num(a.right, 0, "right"), bottom: num(a.bottom, 0, "bottom") };
      var w = viewWindow(a.view_id), im = w.mainView.image;
      if (m.left === 0 && m.top === 0 && m.right === 0 && m.bottom === 0)
        return { text: "Nothing cropped from " + a.view_id + ": all margins are 0, so no process ran. Size: " + im.width + "x" + im.height };
      var hadSol = w.hasAstrometricSolution;
      var P = new Crop;
      P.mode = Crop.AbsolutePixels;
      P.leftMargin = -m.left; P.topMargin = -m.top; P.rightMargin = -m.right; P.bottomMargin = -m.bottom;
      if (P.noGUIMessages !== undefined) P.noGUIMessages = true;
      run(P, w.mainView);
      var w2 = viewWindow(a.view_id), im2 = w2.mainView.image;
      var sol = hadSol && !w2.hasAstrometricSolution ? " The crop removed the astrometric solution: the image has none now." : "";
      return { text: "Cropped " + a.view_id + ". New size: " + im2.width + "x" + im2.height + "." + sol };
    });

  def("get_image_dimensions",
    "Get dimensions, channel count, and color status for one or more views. Every channel must have identical dimensions before ChannelCombination.",
    { type: "object", properties: { view_ids: { type: "array", items: { type: "string" }, description: "View IDs to check" } }, required: ["view_ids"] },
    function (a) {
      var res = (a.view_ids || []).map(function (id) {
        var w = ImageWindow.windowById(String(id));
        if (w.isNull) return { id: id, error: "not found" };
        var img = w.mainView.image;
        return { id: id, width: img.width, height: img.height, channels: img.numberOfChannels, isColor: img.isColor };
      });
      return { text: JSON.stringify(res) };
    });

  def("get_image_stats",
    "Get image statistics: median, MAD, min, max, per-channel medians, and per channel the fraction of samples at exactly 0 and at exactly 1 (clampFractions).",
    { type: "object", properties: { view_id: { type: "string", description: "PixInsight view ID" } }, required: ["view_id"] },
    function (a) {
      var s = stats(a.view_id);
      s.clampFractions = clampFractions(a.view_id);
      return { text: JSON.stringify(s, null, 2) };
    });

  def("ensure_dir",
    "Create a folder, with any missing parents, inside the output folder or the state folder of the Astroagent workspace. A relative path is resolved under the output folder; an absolute one must lie inside the output or state folder. An existing folder is left as it is. Returns the absolute path.",
    { type: "object", properties: { path: { type: "string", description: "Folder path: relative to the output folder, or absolute inside the output or state folder" } }, required: ["path"] },
    function (a, env) {
      var p = resolveWritable(String(a.path), env, "path");
      if (File.exists(p)) return { isError: true, text: p + " exists and is not a folder." };
      var existed = File.directoryExists(p);
      ensureDirectory(p);
      return { text: (existed ? "Folder exists: " : "Created: ") + p };
    });

  def("export_image",
    "Write an image to a file in the workspace's output or state folder. A relative file_path is resolved under the output folder; an absolute one must lie inside the output or state folder, and a path anywhere else is refused. Format comes from the extension: .tif/.tiff, .png, .jpg/.jpeg, .xisf, .fits. TIFF and PNG default to 16-bit, JPEG to 8-bit; use 32 for float. The file keeps the image's FITS keywords, astrometric solution and view properties (formats that cannot store them drop them). The working image is not changed. Missing parent folders are created. long_side writes a reduced copy (the web JPEG: long_side 2048); never resample with run_pjsr for an export. quality sets a JPEG's quality (the full-size JPEG for AstroBin and Reddit: 95).",
    { type: "object", properties: {
        view_id: { type: "string", description: "View ID to export" },
        file_path: { type: "string", description: "Output file path: relative to the output folder, or absolute inside the output or state folder" },
        bits: { type: "number", enum: [8, 16, 32], description: "Sample depth for tif/png/xisf/fits (default 16 for tif/png, 32 otherwise)" },
        long_side: { type: "number", description: "Reduce the written copy so its longer side is this many pixels (e.g. 2048 for the web); never enlarges" },
        quality: { type: "integer", description: "JPEG quality, 1 to 100 (default: PixInsight's JPEG setting)" } },
      required: ["view_id", "file_path"] },
    function (a, env) {
      var ext = extOf(a.file_path);
      if ([".tif", ".tiff", ".png", ".jpg", ".jpeg", ".xisf", ".fits", ".fit"].indexOf(ext) < 0) return { isError: true, text: "Unsupported extension \"" + ext + "\"." };
      var jpeg = ext === ".jpg" || ext === ".jpeg";
      var bits = given(a, "bits") ? a.bits : jpeg ? 8 : (ext === ".tif" || ext === ".tiff" || ext === ".png") ? 16 : 32;
      if ([8, 16, 32].indexOf(bits) < 0) return { isError: true, text: "bits must be 8, 16 or 32." };
      var file = resolveWritable(String(a.file_path), env, "file_path");
      var w = viewWindow(a.view_id);
      var longSide = Math.max(w.mainView.image.width, w.mainView.image.height), scale = 1;
      if (given(a, "long_side")) {
        if (!(a.long_side >= 16)) return { isError: true, text: "long_side must be at least 16 pixels." };
        scale = Math.min(1, a.long_side / longSide);
      }
      ensureDirectory(dirOf(file));
      var c = copyWindow(w, "__aa_export_tmp");
      try {
        if (scale < 1) {
          var R = new Resample;
          R.mode = Resample.RelativeDimensions;   // a factor: never centimetres or inches
          R.xSize = scale; R.ySize = scale;
          R.absoluteMode = Resample.ForceWidthAndHeight;
          R.interpolation = Resample.MitchellNetravaliFilter;
          if (R.noGUIMessages !== undefined) R.noGUIMessages = true;
          R.executeOn(c.mainView);
        }
        if (bits !== 32) {
          var S = new SampleFormatConversion;
          S.format = bits === 8 ? SampleFormatConversion.To8Bit : SampleFormatConversion.To16Bit;
          S.executeOn(c.mainView);
        }
        if (File.exists(file)) File.remove(file);
        var withQuality = false;
        if (jpeg && given(a, "quality")) {
          var q = int(a.quality, 95, "quality");
          if (q < 1 || q > 100) return { isError: true, text: "quality must be 1 to 100." };
          try {   // the JPEG format's own hint; the ICC profile goes with it
            var fi = new FileFormatInstance(new FileFormat(".jpg", false/*read*/, true/*write*/));
            if (fi.create(file, "quality " + q)) {
              try { if (c.iccProfile) fi.writeICCProfile(c.iccProfile); } catch (e) {}
              withQuality = fi.writeImage(c.mainView.image);
              fi.close();
            }
          } catch (e) { withQuality = false; }
          if (!withQuality && File.exists(file)) File.remove(file);
        }
        if (!withQuality && !c.saveAs(file, false, false, false, false)) throw new Error("PixInsight did not write " + file + " (saveAs returned false)");
      } finally {
        c.forceClose();
      }
      if (!File.exists(file)) throw new Error("File was not written");
      var size = new FileInfo(file).size;
      return { text: "Wrote " + file + " (" + (size / 1048576).toFixed(1) + " MB, " + (jpeg ? "8" : bits) + "-bit" +
                     (scale < 1 ? ", long side " + Math.round(longSide * scale) + " px" : "") +
                     (withQuality ? ", quality " + a.quality : jpeg && given(a, "quality") ? ", quality not applied: PixInsight's JPEG setting used" : "") + ")." };
    });

  // ---------------------------------------------------------------- previews

  def("save_preview",
    "Save a JPEG preview of a view and return it as an image you can look at (and its file path). Optionally a crop region, a downsample factor, and an STF (display stretch) baked into the pixels: the STF of a view (stf_from) or a linked one given as stf_m and stf_c0. Without an STF the JPEG holds the view's pixel values as they are, so a linear image looks almost black. The view itself is not changed.",
    { type: "object", properties: {
        view_id: { type: "string", description: "PixInsight view ID" },
        label: { type: "string", description: "Short label for this preview (e.g. \"after_stretch\", \"final\")" },
        stf_from: { type: "string", description: "Bake this view's STF (its display stretch) into the JPEG; the view may be view_id itself. Several previews given the same stf_from are stretched identically" },
        stf_m: { type: "number", description: "Bake a linked STF with this midtones balance (0 < m < 1) into the JPEG; needs stf_c0" },
        stf_c0: { type: "number", description: "Shadows clipping point of the linked STF given with stf_m (0 <= c0 < 1)" },
        crop: { type: "array", items: { type: "number" }, minItems: 4, maxItems: 4, description: "Region [x0, y0, x1, y1] of the view in pixels (x1, y1 exclusive); the whole view when omitted" },
        downsample: { type: "number", description: "Divide width and height by this factor (>= 1). Omitted: the preview is scaled down to at most 1600 px on its longer side" },
        raw: { type: "boolean", description: "The pixels as they are, without the view's own STF (by default a view with an STF is previewed as the user sees it)" } },
      required: ["view_id", "label"] },
    function (a, env) {
      var label = String(a.label);
      if (!label || label !== baseOf(label) || label === "." || label === ".." || label.indexOf("\\") >= 0)
        throw new Error("save_preview: \"label\" must be a plain filename with no path separators, got " + JSON.stringify(a.label));
      var stf = null;
      if (a.raw === true && (given(a, "stf_from") || given(a, "stf_m") || given(a, "stf_c0"))) throw new Error("save_preview: raw takes no STF");
      if (given(a, "stf_from") && (given(a, "stf_m") || given(a, "stf_c0"))) throw new Error("save_preview: give stf_from, or stf_m with stf_c0, not both");
      if (given(a, "stf_from")) stf = { from: String(a.stf_from) };
      else if (given(a, "stf_m") || given(a, "stf_c0")) {
        if (!(typeof a.stf_m === "number" && a.stf_m > 0 && a.stf_m < 1)) throw new Error("save_preview: stf_m must be a number in (0, 1)");
        if (!(typeof a.stf_c0 === "number" && a.stf_c0 >= 0 && a.stf_c0 < 1)) throw new Error("save_preview: stf_c0 must be a number in [0, 1)");
        stf = { m: a.stf_m, c0: a.stf_c0 };
      }
      var crop = null;
      if (given(a, "crop")) {
        var cr = a.crop;
        if (!(cr instanceof Array) || cr.length !== 4 || !cr.every(function (v) { return Math.floor(v) === v && v >= 0; }) || cr[2] <= cr[0] || cr[3] <= cr[1])
          throw new Error("save_preview: crop must be [x0, y0, x1, y1], whole pixels with x1 > x0 and y1 > y0, got " + JSON.stringify(cr));
        crop = cr;
      }
      var downsample = null;
      if (given(a, "downsample")) {
        if (!(typeof a.downsample === "number" && isFinite(a.downsample) && a.downsample >= 1)) throw new Error("save_preview: downsample must be a number >= 1");
        downsample = a.downsample;
      }

      var previewDir = env.scratch + "/previews";
      ensureDirectory(previewDir);
      var previewPath = previewDir + "/" + label + ".jpg";
      if (File.exists(previewPath)) File.remove(previewPath);

      var srcW = viewWindow(a.view_id);
      var img = srcW.mainView.image;
      if (crop && (crop[2] > img.width || crop[3] > img.height)) throw new Error("crop " + JSON.stringify(crop) + " reaches outside the " + img.width + "x" + img.height + " image");
      if (!stf && a.raw !== true && !isIdentityStf(srcW.mainView.stf)) stf = { from: String(a.view_id) };
      var stfRows = !stf ? null : stf.from ? viewWindow(stf.from).mainView.stf : [0, 1, 2].map(function () { return [stf.m, stf.c0, 1, 0, 1]; });
      var w = crop ? crop[2] - crop[0] : img.width, h = crop ? crop[3] - crop[1] : img.height;
      var scale = downsample ? 1 / downsample : Math.min(1, 1600 / Math.max(w, h));
      var tmp = new ImageWindow(img.width, img.height, img.numberOfChannels, 32, true, img.isColor, "__aa_preview_tmp");
      try {
        tmp.mainView.beginProcess();
        tmp.mainView.image.assign(img);
        tmp.mainView.endProcess();
        if (crop) {
          var C = new Crop;
          C.mode = Crop.AbsolutePixels;
          C.leftMargin = -crop[0]; C.topMargin = -crop[1]; C.rightMargin = -(img.width - crop[2]); C.bottomMargin = -(img.height - crop[3]);
          if (C.noGUIMessages !== undefined) C.noGUIMessages = true;
          C.executeOn(tmp.mainView);
        }
        if (stfRows) {
          // An STF row is [m, c0, c1, r0, r1]; a HistogramTransformation row is [c0, m, c1, r0, r1].
          var ht = function (s) { return [s[1], s[0], s[2], s[3], s[4]]; }, id = [0, 0.5, 1, 0, 1];
          var HT = new HistogramTransformation;
          HT.H = img.isColor ? [ht(stfRows[0]), ht(stfRows[1]), ht(stfRows[2]), id, id] : [id, id, id, ht(stfRows[0]), id];
          HT.executeOn(tmp.mainView);
        }
        if (scale < 1) {
          var R = new Resample;
          R.mode = Resample.RelativeDimensions;
          R.xSize = scale; R.ySize = scale;
          R.absoluteMode = Resample.ForceWidthAndHeight;
          R.interpolation = Resample.MitchellNetravaliFilter;
          if (R.noGUIMessages !== undefined) R.noGUIMessages = true;
          R.executeOn(tmp.mainView);
        }
        if (!tmp.saveAs(previewPath, false, false, false, false)) throw new Error("PixInsight did not write " + previewPath + " (saveAs returned false)");
      } finally {
        tmp.forceClose();
      }
      var s = {};
      try { s = stats(a.view_id); } catch (e) {}
      var how = [crop ? "crop " + JSON.stringify(crop) : null, downsample ? "downsample " + downsample : null,
                 stf ? (stf.from ? "STF of " + stf.from : "STF m=" + stf.m + " c0=" + stf.c0) : null].filter(function (x) { return x; });
      var text = "Preview saved: " + label + (how.length ? " (" + how.join(", ") + ")" : "") + "\nFile: " + previewPath +
                 "\nStats: median=" + (s.median !== undefined ? s.median.toFixed(6) : "?") + ", MAD=" + (s.mad !== undefined ? s.mad.toFixed(6) : "?") +
                 ", max=" + (s.max !== undefined ? s.max.toFixed(4) : "?");
      if (!File.exists(previewPath)) return { isError: true, text: text + "\n(Preview file not created)" };
      return { text: text, image: previewPath };
    });

  // ---------------------------------------------------------------- robust_median_stretch
  // Written in the connector from a clean-room specification (public MTF / MAD mathematics only).

  var K_MAD = 1.4826;
  var WORK = "__rms_work";

  function mtf(m, x) {
    if (x <= 0) return 0;
    if (x >= 1) return 1;
    return ((m - 1) * x) / ((2 * m - 1) * x - m);
  }

  function solveStretch(median, mad, blackPointSigma, targetMedian) {
    var sigma = K_MAD * mad;
    var c0 = Math.max(0, median - blackPointSigma * sigma);
    if (1 - c0 <= 0) throw new Error("no range above the black point (median=" + median + ", black point=" + c0 + ")");
    var xbar = (median - c0) / (1 - c0);
    if (xbar <= 0) throw new Error("the median sits on the black point (median=" + median + ", MAD=" + mad + ", black point=" + c0 + ")");
    if (xbar >= 1) throw new Error("the rescaled median is at or above 1 (median=" + median + ")");
    var m = mtf(targetMedian, xbar);
    if (!(isFinite(m) && m > 0 && m < 1)) throw new Error("no midtones balance in (0,1) for median=" + median + " (m=" + m + ")");
    return { median: median, mad: mad, sigma: sigma, c0: c0, xbar: xbar, m: m };
  }

  function lit(v) {
    var s = v.toPrecision(16);
    if (/e/i.test(s)) s = v.toFixed(20);
    return v < 0 ? "(" + s + ")" : s;
  }

  function mtfText(m, x) { return "((" + lit(m - 1) + "*" + x + ")/(" + lit(2 * m - 1) + "*" + x + " - " + lit(m) + "))"; }

  function stretchExpression(s, src, highlight) {
    var u = "min(max((" + src + " - " + lit(s.c0) + ")*" + lit(1 / (1 - s.c0)) + ", 0), 1)";
    var y = mtfText(s.m, u);
    if (!highlight) return y;
    var h = highlight.knee, mh = highlight.midtones;
    var t = "((" + y + " - " + lit(h) + ")*" + lit(1 / (1 - h)) + ")";
    return "iif(" + y + " <= " + lit(h) + ", " + y + ", " + lit(h) + " + " + lit(1 - h) + "*" + mtfText(mh, t) + ")";
  }

  function measureStretchStats(id) {
    var img = viewWindow(id).mainView.image;
    var rc = img.rangeClippingEnabled;
    img.rangeClippingEnabled = false;
    try {
      var n = img.numberOfNominalChannels, r = img.bounds;
      var st = function (a, b) { var M = img.median(r, a, b); return { median: M, mad: img.MAD(M, r, a, b) }; };
      var out = { channels: n, joint: st(0, n - 1), per: [] };
      if (n > 1) { for (var c = 0; c < n; c++) out.per.push(st(c, c)); } else out.per.push(out.joint);
      return out;
    } finally {
      img.rangeClippingEnabled = rc;
    }
  }

  function applyStretch(targetId, exprs, createWork, closeWork) {
    if (createWork) { var stale = ImageWindow.windowById(WORK); if (!stale.isNull) stale.forceClose(); }
    var P = new PixelMath;
    P.expression = exprs[0];
    if (exprs.length === 3) { P.expression1 = exprs[1]; P.expression2 = exprs[2]; P.useSingleExpression = false; }
    else P.useSingleExpression = true;
    P.use64BitWorkingImage = true;
    P.rescale = false;
    P.truncate = true; P.truncateLower = 0; P.truncateUpper = 1;
    if (createWork) { P.createNewImage = true; P.newImageId = WORK; } else P.createNewImage = false;
    if (!P.executeOn(viewWindow(targetId).mainView)) throw new Error("PixelMath did not run");
    if (closeWork) { var wk = ImageWindow.windowById(WORK); if (!wk.isNull) wk.forceClose(); }
  }

  function closeWork() { var wk = ImageWindow.windowById(WORK); if (!wk.isNull) wk.forceClose(); }

  def("robust_median_stretch",
    "Stretch a linear view in place so its median lands on target_median. Per pass: from the median M and the unnormalized median absolute deviation D of the image (range clipping off, alpha excluded), sigma = 1.4826·D and the black point c0 = max(0, M − black_point_sigma·sigma); samples are rescaled to u = clamp((x − c0)/(1 − c0), 0, 1), and the midtones transfer function MTF(m, u) = (m − 1)·u / ((2m − 1)·u − m) is applied with the balance m solved so that MTF(m, u(M)) = target_median exactly. linked true takes one set of statistics over all channels jointly; false takes them per channel. Each further pass repeats this on the previous output, re-measuring the statistics; passes before the last run on a scratch copy, so the view is written once and is left unmodified when any pass cannot be solved (a median on the black point, e.g. D = 0). With highlight_knee h and highlight_midtones mh, values y above h become h + (1 − h)·MTF(mh, (y − h)/(1 − h)) after the last pass. The result is JSON: per pass and per statistics group M, D, sigma, c0, the rescaled median xbar and m.",
    { type: "object", additionalProperties: false, properties: {
        view_id: { type: "string", description: "View to stretch (modified in place)" },
        target_median: { type: "number", description: "Median of the output, strictly between 0 and 1" },
        black_point_sigma: { type: "number", description: "Distance of the black point below the median, in units of 1.4826·MAD (>= 0)" },
        linked: { type: "boolean", description: "Colour images only, required for them: true = joint statistics over all channels and one transform for all; false = statistics and transform per channel. Ignored for a grayscale image." },
        passes: { type: "integer", description: "Number of times the whole procedure runs, each on the previous output (>= 1; omitted = 1)" },
        highlight_knee: { type: "number", description: "Output level above which values are compressed, strictly between 0 and 1. Given together with highlight_midtones; omitted = no highlight compression." },
        highlight_midtones: { type: "number", description: "MTF balance applied to the segment above highlight_knee, strictly between 0.5 and 1. Given together with highlight_knee." } },
      required: ["view_id", "target_median", "black_point_sigma"] },
    function (a) {
      var targetMedian = num(a.target_median, undefined, "target_median");
      if (!(targetMedian > 0 && targetMedian < 1)) throw new Error("target_median: expected a number in (0, 1), got " + targetMedian);
      var blackPointSigma = num(a.black_point_sigma, undefined, "black_point_sigma");
      if (!(blackPointSigma >= 0)) throw new Error("black_point_sigma: expected a number >= 0, got " + blackPointSigma);
      var passes = int(a.passes, 1, "passes");
      if (passes < 1) throw new Error("passes: expected an integer >= 1, got " + passes);
      var linked = given(a, "linked") ? !!a.linked : undefined;
      var hasKnee = given(a, "highlight_knee"), hasMid = given(a, "highlight_midtones"), highlight = null;
      if (hasKnee !== hasMid) throw new Error("highlight_knee and highlight_midtones: give both to compress highlights, or neither");
      if (hasKnee) {
        var knee = num(a.highlight_knee, undefined, "highlight_knee"), mid = num(a.highlight_midtones, undefined, "highlight_midtones");
        if (!(knee > 0 && knee < 1)) throw new Error("highlight_knee: expected a number in (0, 1), got " + knee);
        if (!(mid > 0.5 && mid < 1)) throw new Error("highlight_midtones: expected a number in (0.5, 1), got " + mid);
        highlight = { knee: knee, midtones: mid };
      }
      var viewId = String(a.view_id);
      viewWindow(viewId);
      var report = { view_id: viewId, channels: null, linked: null, target_median: targetMedian, black_point_sigma: blackPointSigma, passes: [], highlight: highlight };
      var src = viewId;
      for (var p = 1; p <= passes; p++) {
        var fail = function (msg) {
          if (p > 1) closeWork();
          return { isError: true, text: "robust_median_stretch: " + msg + "; the view was not modified" };
        };
        var st = measureStretchStats(src);
        var n = st.channels;
        if (n !== 1 && n !== 3) return fail(n + " nominal channels (expected 1 or 3)");
        if (n === 3 && linked === undefined) return fail("linked is required for a colour image (true: joint statistics, false: per channel)");
        report.channels = n;
        report.linked = n === 3 ? linked : null;
        var groups = n === 1 ? [{ channel: "K", stats: st.per[0] }]
          : linked ? [{ channel: "RGB", stats: st.joint }]
          : ["R", "G", "B"].map(function (ch, c) { return { channel: ch, stats: st.per[c] }; });
        var solved = [];
        for (var g = 0; g < groups.length; g++) {
          try {
            var s = solveStretch(groups[g].stats.median, groups[g].stats.mad, blackPointSigma, targetMedian);
            s.channel = groups[g].channel;
            solved.push(s);
          } catch (e) {
            return fail("pass " + p + ", " + groups[g].channel + ": " + e.message);
          }
        }
        report.passes.push({ pass: p, groups: solved });
        var last = p === passes;
        var hl = last ? highlight : null;
        var exprs;
        if (p === 1 || !last) {
          exprs = solved.length === 3 ? solved.map(function (s) { return stretchExpression(s, "$T", hl); }) : [stretchExpression(solved[0], "$T", hl)];
        } else {
          exprs = n === 1 ? [stretchExpression(solved[0], WORK, hl)]
            : [0, 1, 2].map(function (c) { return stretchExpression(solved.length === 3 ? solved[c] : solved[0], WORK + "[" + c + "]", hl); });
        }
        var target = last ? viewId : p === 1 ? viewId : WORK;
        try {
          applyStretch(target, exprs, !last && p === 1, last && p > 1);
        } catch (e) {
          if (passes > 1) closeWork();
          throw new Error("robust_median_stretch pass " + p + " failed: " + e.message);
        }
        src = WORK;
      }
      return { text: JSON.stringify(report) };
    });

  // ---------------------------------------------------------------- processes (processes.mjs)

  // A new instance of a PixInsight process, by class name; a clear error when it is not installed.
  function newProcess(name) {
    var C;
    try { C = (new Function("return " + name + ";"))(); } catch (e) { C = undefined; }
    if (typeof C !== "function") throw new Error(name + " is not installed in this PixInsight");
    return new C;
  }

  // Assigns params on P after checking that the installed process has every one of them: PJSR ignores an
  // assignment to a name the process does not have, so a renamed parameter would change nothing silently.
  function setParams(P, params) {
    var bad = [];
    for (var k in params) if (!(k in P)) bad.push(k);
    if (bad.length) throw new Error(P.processId() + " has no parameter " + bad.join(", ") + " in this PixInsight installation: assigning it would have no effect.");
    for (var k2 in params) P[k2] = params[k2];
    if (!("noGUIMessages" in params) && P.noGUIMessages !== undefined) P.noGUIMessages = true;
    return P;
  }

  function medianText(id) { try { return stats(id).median.toFixed(6); } catch (e) { return "?"; } }

  // A tool for "one process on one view" (defineProcessTool): spec.params maps input keys to
  // { pjsr, type, description, enum?, constantsFrom?, required? }.
  function processTool(name, procName, description, spec, strict) {
    var properties = { view_id: { type: "string", description: "PixInsight view identifier." } }, required = ["view_id"];
    Object.keys(spec).forEach(function (k) {
      var d = spec[k], prop = { type: d.type, description: d.description };
      if (d.enum) prop.enum = d.enum;
      if (d.default !== undefined) prop.default = d.default;
      properties[k] = prop;
      if (d.required) required.push(k);
    });
    var schema = { type: "object", properties: properties, required: required };
    if (strict) schema.additionalProperties = false;
    def(name, description, schema, function (a) {
      required.forEach(function (k) { if (!given(a, k) || a[k] === "") throw new Error(name + ": \"" + k + "\" is required"); });
      var params = {}, applied = [];
      Object.keys(spec).forEach(function (k) {
        if (a[k] === undefined) return;
        var d = spec[k], v = a[k];
        if (d.enum && d.enum.indexOf(v) < 0) throw new Error(name + ": invalid value " + JSON.stringify(v) + " for \"" + k + "\" (expected one of " + d.enum.join(", ") + ")");
        if (d.constantsFrom) v = (new Function("return " + d.constantsFrom + "." + d.enum[d.enum.indexOf(v)] + ";"))();
        else if (d.type === "number") v = num(v, undefined, k);
        else if (d.type === "boolean") v = !!v;
        else v = String(v);
        params[d.pjsr] = v;
        applied.push(k + "=" + (typeof a[k] === "string" ? a[k] : JSON.stringify(a[k])));
      });
      var w = viewWindow(a.view_id);
      run(setParams(newProcess(procName), params), w.mainView);
      return { text: procName + " ran on view \"" + a.view_id + "\" " + (applied.length ? "with " + applied.join(", ") : "with PixInsight's default parameters") + "." };
    });
  }

  processTool("run_scnr", "SCNR", "Run SCNR (Subtractive Chromatic Noise Reduction) to remove a green colour cast from a view.", {
    amount: { type: "number", pjsr: "amount", default: 0.8, description: "Green removal amount, 0 to 1." },
    protection: { type: "string", pjsr: "protectionMethod", constantsFrom: "SCNR", enum: ["AverageNeutral", "MaximumMask"], default: "AverageNeutral", description: "Protection method." } });

  processTool("run_gradient_correction", "GradientCorrection", "Run GradientCorrection on a view to remove a background gradient.", {});

  processTool("run_background_neutralization", "BackgroundNeutralization", "Run BackgroundNeutralization to equalize the background level across channels.", {});

  processTool("run_nxt", "NoiseXTerminator", "Run NoiseXTerminator to reduce noise on a view.", {
    denoise: { type: "number", pjsr: "denoise", required: true, description: "Denoise strength, 0 to 1." },
    detail: { type: "number", pjsr: "detail", default: 0.15, description: "Detail preservation, 0 to 1." },
    ml_version: { type: "number", pjsr: "ml_version", description: "Neural network model version (the process's ml_version parameter). Omitted, the process keeps its own setting." } });

  processTool("linear_fit", "LinearFit", "Run LinearFit to scale a linear image to match a reference view. The reference is not modified.", {
    reference_id: { type: "string", pjsr: "referenceViewId", required: true, description: "Reference view ID." },
    reject_low: { type: "number", pjsr: "rejectLow", default: 0, description: "Low rejection threshold." },
    reject_high: { type: "number", pjsr: "rejectHigh", default: 0.92, description: "High rejection threshold." } });

  processTool("run_lhe", "LocalHistogramEqualization", "Run LocalHistogramEqualization (contrast-limited local histogram equalization) on a view. Omitted parameters keep PixInsight's defaults.", {
    radius: { type: "number", pjsr: "radius", description: "Kernel radius in pixels." },
    slope_limit: { type: "number", pjsr: "slopeLimit", description: "Contrast slope limit." },
    amount: { type: "number", pjsr: "amount", description: "Blend of the equalized result with the original, 0 to 1." },
    circular_kernel: { type: "boolean", pjsr: "circularKernel", description: "Circular kernel (true) or square kernel (false)." },
    histogram_resolution: { type: "string", pjsr: "histogramBins", constantsFrom: "LocalHistogramEqualization", enum: ["Bit8", "Bit10", "Bit12"], description: "Histogram resolution: 8, 10 or 12 bits." } }, true);

  def("run_bxt",
    "Run BlurXTerminator on a view. correct_only applies PSF correction without sharpening; otherwise sharpen_nonstellar and sharpen_stellar (the process's sharpen_stars parameter) control sharpening strength. ml_version is the process's neural network model version; omitted, the process keeps its own setting.",
    { type: "object", properties: {
        view_id: { type: "string", description: "View ID to process" },
        correct_only: { type: "boolean", description: "Correct-only mode: PSF correction with no sharpening" },
        sharpen_nonstellar: { type: "number", description: "Non-stellar sharpening, 0 to 1 (default 0.50)" },
        sharpen_stellar: { type: "number", description: "Stellar sharpening, 0 to 1 (default 0.50)" },
        adjust_star_halos: { type: "number", description: "Star halo adjustment, -1 to 1 (default 0.0)" },
        ml_version: { type: "number", description: "Neural network model version (the process's ml_version parameter)" } },
      required: ["view_id"] },
    function (a) {
      var w = viewWindow(a.view_id);
      var params = { correct_only: !!a.correct_only, adjust_star_halos: num(a.adjust_star_halos, 0.0, "adjust_star_halos") };
      if (!a.correct_only) { params.sharpen_nonstellar = num(a.sharpen_nonstellar, 0.50, "sharpen_nonstellar"); params.sharpen_stars = num(a.sharpen_stellar, 0.50, "sharpen_stellar"); }
      if (given(a, "ml_version")) params.ml_version = num(a.ml_version, undefined, "ml_version");
      run(setParams(newProcess("BlurXTerminator"), params), w.mainView);
      return { text: "BXT complete (" + (a.correct_only ? "correct_only" : "sharpen") + "). median=" + medianText(a.view_id) };
    });

  def("run_sxt",
    "Run StarXTerminator to separate stars from a view, replacing it in place with the starless result and producing a separate stars view. is_linear selects the unscreen mode: off for linear (pre-stretch) data, on for non-linear (stretched) data.",
    { type: "object", properties: {
        view_id: { type: "string", description: "View ID to extract stars from (modified in place to become starless)" },
        is_linear: { type: "boolean", description: "Whether the image is linear (pre-stretch)" },
        overlap: { type: "number", description: "Tile overlap (default 0.5). The former default 0.10 left a faint rectangular tile grid (cells of about 470 px) in linear starless images; 0.5 did not." },
        ml_version: { type: "number", description: "Neural network model version (the process's ml_version parameter). Omitted, the process keeps its own setting." } },
      required: ["view_id", "is_linear"] },
    function (a) {
      var w = viewWindow(a.view_id);
      var before = ImageWindow.windows.map(function (x) { return x.mainView.id; });
      var params = { stars: true, unscreen: !a.is_linear, overlap: num(a.overlap, 0.5, "overlap") };
      if (given(a, "ml_version")) params.ml_version = num(a.ml_version, undefined, "ml_version");
      try {
        run(setParams(newProcess("StarXTerminator"), params), w.mainView);
      } catch (e) {
        return { isError: true, text: "SXT failed: " + (e && e.message ? e.message : e) };
      }
      var made = ImageWindow.windows.map(function (x) { return x.mainView.id; }).filter(function (id) { return before.indexOf(id) < 0; });
      var starsId = made.filter(function (id) { return id.indexOf("star") >= 0; })[0] || a.view_id + "_stars";
      return { text: "SXT complete. Starless: " + a.view_id + ", Stars: " + starsId + " (unscreen=" + !a.is_linear + ")" };
    });

  def("run_abe",
    "Run AutomaticBackgroundExtractor (ABE) on a view, replacing it in place with the corrected result.",
    { type: "object", properties: {
        view_id: { type: "string", description: "View ID to process" },
        poly_degree: { type: "integer", description: "Polynomial degree, 1 to 6 (default 4)" },
        tolerance: { type: "number", description: "Sample rejection tolerance (default 1.0)" } },
      required: ["view_id"] },
    function (a) {
      var w = viewWindow(a.view_id);
      var polyDegree = num(a.poly_degree, 4, "poly_degree"), tolerance = num(a.tolerance, 1.0, "tolerance");
      var before = ImageWindow.windows.map(function (x) { return x.mainView.id; });
      var P = newProcess("AutomaticBackgroundExtractor");
      setParams(P, {
        tolerance: tolerance, deviation: 0.8, unbalance: 1.800, minBoxFraction: 0.050, maxBackground: 1.0000, minBackground: 0.0000,
        polyDegree: polyDegree, boxSize: 5, boxSeparation: 5, modelImageSampleFormat: AutomaticBackgroundExtractor.ModelFormat_f32,
        abeDownsample: 2.00, writeSampleBoxes: false, justTrySamples: false, targetCorrection: AutomaticBackgroundExtractor.Correction_Subtract,
        normalize: true, discardModel: true, replaceTarget: true, correctedImageId: "", correctedImageSampleFormat: AutomaticBackgroundExtractor.CorrectedFormat_SameAsTarget });
      run(P, w.mainView);
      // ABE can leave a residual model window behind; close anything new.
      ImageWindow.windows.forEach(function (x) { if (before.indexOf(x.mainView.id) < 0) x.forceClose(); });
      return { text: "ABE complete (degree=" + polyDegree + "). median=" + medianText(a.view_id) };
    });

  def("run_hdrmt",
    "Run HDRMultiscaleTransform on a view. Inverted mode enhances detail; normal mode compresses dynamic range.",
    { type: "object", properties: {
        view_id: { type: "string", description: "View ID to process" },
        layers: { type: "integer", description: "Number of decomposition layers, 4 to 8 (default 6)" },
        iterations: { type: "integer", description: "Number of iterations (default 1)" },
        inverted: { type: "boolean", description: "Inverted mode (enhances detail instead of compressing)" },
        to_lightness: { type: "boolean", description: "Apply to lightness only for color images (default true)" },
        preserve_hue: { type: "boolean", description: "Preserve hue for color images (default true)" } },
      required: ["view_id", "layers"] },
    function (a) {
      var w = viewWindow(a.view_id);
      run(setParams(newProcess("HDRMultiscaleTransform"), {
        numberOfLayers: num(a.layers, undefined, "layers"), numberOfIterations: num(a.iterations, 1, "iterations"), invertedIterations: !!a.inverted,
        overdrive: 0, medianTransform: false,
        scalingFunctionData: [0.003906,0.015625,0.023438,0.015625,0.003906, 0.015625,0.0625,0.09375,0.0625,0.015625,
          0.023438,0.09375,0.140625,0.09375,0.023438, 0.015625,0.0625,0.09375,0.0625,0.015625, 0.003906,0.015625,0.023438,0.015625,0.003906],
        scalingFunctionRowFilter: [0.0625,0.25,0.375,0.25,0.0625], scalingFunctionColFilter: [0.0625,0.25,0.375,0.25,0.0625],
        scalingFunctionName: "B3 Spline (5)", deringing: true, smallScaleDeringing: 0.000, largeScaleDeringing: 0.500, outputDeringingMaps: false,
        toLightness: a.to_lightness !== false, preserveHue: a.preserve_hue !== false }), w.mainView);
      return { text: "HDRMT complete (layers=" + a.layers + ", inverted=" + !!a.inverted + "). median=" + medianText(a.view_id) };
    });

  def("run_curves",
    "Apply a CurvesTransformation to a view. Provide control points as [[x,y], ...] for the desired channel: \"RGB\" (all), \"L\" (lightness), \"S\" (saturation), \"R\", \"G\", \"B\". On a grayscale view CurvesTransformation applies only the RGB curve, so any other channel is refused there.",
    { type: "object", properties: {
        view_id: { type: "string", description: "View ID to process" },
        channel: { type: "string", enum: ["RGB", "L", "S", "R", "G", "B"], description: "Channel to apply the curve to" },
        points: { type: "array", items: { type: "array", items: { type: "number" }, minItems: 2, maxItems: 2 }, description: "Control points [[x,y], ...] from (0,0) to (1,1). Include endpoints." } },
      required: ["view_id", "channel", "points"] },
    function (a) {
      var prop = { R: "R", G: "G", B: "B", RGB: "K", L: "L", S: "S" }[a.channel] || "K";
      var w = viewWindow(a.view_id);
      if (prop !== "K" && !w.mainView.image.isColor)
        return { isError: true, text: "Curves not applied: " + a.view_id + " is a grayscale image, and CurvesTransformation applies only its RGB curve to grayscale images, so a curve on channel " + a.channel + " would leave it unchanged." };
      var pts = (a.points || []).map(function (p) { return [num(p[0], undefined, "x"), num(p[1], undefined, "y")]; });
      var params = {}; params[prop] = pts;
      run(setParams(newProcess("CurvesTransformation"), params), w.mainView);
      return { text: "Curves (" + a.channel + ") applied. median=" + medianText(a.view_id) };
    });

  // --- Filter / white-reference databases (SPFC, SPCC, MGC, find_filters); env.library is PixInsight's library folder.

  var BANDS = {
    L: { wl: 550, bw: 300, mars: "L" }, R: { wl: 640, bw: 100, mars: "R" }, G: { wl: 540, bw: 100, mars: "G" }, B: { wl: 460, bw: 100, mars: "B" },
    Ha: { wl: 656.3, bw: 7, mars: "Ha", nb: true }, OIII: { wl: 500.7, bw: 7, mars: "OIII", nb: true },
    SII: { wl: 671.6, bw: 7, mars: "Ha", nb: true } // the MARS database has no SII band; Ha is used
  };
  var bandNames = Object.keys(BANDS).join(", ");

  function xmlDecode(t) { return t.replace(/&amp;/g, "&").replace(/&quot;/g, "\"").replace(/&lt;/g, "<").replace(/&gt;/g, ">"); }

  var filterDb = null;
  function loadFilterDb(env) {
    if (filterDb) return filterDb;
    var path = env.library + "/filters.xspd";
    if (!File.exists(path)) throw new Error("PixInsight's filter database is not at " + path);
    var xml = File.readTextFile(path), re = /<Filter name="([^"]+)" channel="([^"]+)"[^>]*? data="([^"]*)"/g, m, out = [];
    while ((m = re.exec(xml)) !== null) out.push({ name: xmlDecode(m[1]), channel: m[2], data: m[3] });
    return (filterDb = out);
  }

  function findCurve(env, name, channel) {
    var all = loadFilterDb(env).filter(function (f) { return !channel || f.channel === channel; });
    var lower = String(name).toLowerCase();
    var exact = all.filter(function (f) { return f.name.toLowerCase() === lower; })[0];
    if (exact) return exact;
    var partial = all.filter(function (f) { return f.name.toLowerCase().indexOf(lower) >= 0; });
    if (partial.length === 1) return partial[0];
    var hint = partial.slice(0, 8).map(function (f) { return f.name; }).join(" | ");
    throw new Error(partial.length ? "\"" + name + "\" is ambiguous. Matches: " + hint : "No curve named \"" + name + "\" in PixInsight's filter database. Use find_filters.");
  }

  function findWhiteReference(env, name) {
    var path = env.library + "/white-references.xspd";
    if (!File.exists(path)) throw new Error("PixInsight's white reference database is not at " + path);
    var xml = File.readTextFile(path), re = /<WhiteRef name="([^"]+)"[^>]*? data="([^"]*)"/g, m, all = [];
    while ((m = re.exec(xml)) !== null) all.push({ name: m[1], data: m[2] });
    var lower = String(name).toLowerCase();
    var hit = all.filter(function (w) { return w.name.toLowerCase() === lower; })[0] || all.filter(function (w) { return w.name.toLowerCase().indexOf(lower) >= 0; })[0];
    if (!hit) throw new Error("No white reference named \"" + name + "\". Available: " + all.map(function (w) { return w.name; }).join(", "));
    return hit;
  }

  function boxCurve(center, bandwidth) {
    var lo = Math.round(center - bandwidth / 2), hi = Math.round(center + bandwidth / 2), pts = [];
    for (var wl = lo - 2; wl <= hi + 2; wl++) pts.push(wl, wl >= lo && wl <= hi ? 1 : 0);
    return pts.join(",");
  }

  // MARS database files configured in PixInsight (MultiscaleGradientCorrection preferences), read from the core settings file.
  function marsFilesFromSettings(env) {
    try {
      if (!env.settings || !File.exists(env.settings)) return [];
      var xml = File.readTextFile(env.settings), re = /<v k="MARSDatabaseFilePath\d+" t="s">([^<]+)<\/v>/g, m, out = [];
      while ((m = re.exec(xml)) !== null) if (File.exists(m[1])) out.push(m[1]);
      return out;
    } catch (e) { return []; }
  }

  function groupedNames(name) {
    var tokens = name.split(/(\s+)/), out = [];
    tokens.forEach(function (tok, i) {
      var parts = tok.split("/");
      if (parts.length < 2 || !/\d/.test(parts[0]) || !parts.slice(1).every(function (x) { return /^\d/.test(x); })) return;
      var prefix = parts[0].replace(/\d.*$/, "");
      [parts[0]].concat(parts.slice(1).map(function (x) { return prefix + x; })).forEach(function (part) {
        out.push(tokens.slice(0, i).concat([part], tokens.slice(i + 1)).join("").toLowerCase());
      });
    });
    return out;
  }

  def("find_filters",
    "Search PixInsight's built-in filter and camera QE database by name (case-insensitive substring). A grouped name also matches each name it stands for (\"Sony IMX411/455/461/533/571\" matches \"IMX533\"); results are ordered exact name, then substring, then grouped-name matches. Use it to pick exact names for run_spfc or run_spcc. Sensor QE curves have channel Q.",
    { type: "object", properties: {
        query: { type: "string", description: "e.g. \"Astronomik\", \"Ha\", \"IMX533\", \"Chroma\"" },
        channel: { type: "string", description: "Optional: R, G, B, L, PAN (multiband OSC) or Q (sensor QE)" } } },
    function (a, env) {
      var query = String(a.query || "").toLowerCase();
      var hits = loadFilterDb(env).filter(function (f) { return !a.channel || f.channel === a.channel; }).map(function (f) {
        var n = f.name.toLowerCase();
        var r = n === query ? 0 : n.indexOf(query) >= 0 ? 1 : groupedNames(f.name).some(function (g) { return g.indexOf(query) >= 0; }) ? 2 : -1;
        return [r, f];
      }).filter(function (x) { return x[0] >= 0; }).sort(function (x, y) { return x[0] - y[0]; }).map(function (x) { return x[1]; });
      var lines = hits.slice(0, 60).map(function (f) { return f.name + " [" + f.channel + "]"; });
      return { text: hits.length + " match(es)" + (hits.length > 60 ? ", showing 60" : "") + ":\n" + lines.join("\n") };
    });

  def("run_spfc",
    "Run SpectrophotometricFluxCalibration: writes the flux metadata that run_mgc requires. The image must be plate-solved and linear. Needs the camera QE curve (default \"Ideal QE curve\"; pass qe_name for the real sensor, see find_filters) and the filter curve. MONO image: pass filter (" + bandNames + ") and optionally filter_name (a measured curve from the database; otherwise a flat passband from wavelength_nm/bandwidth_nm is used). COLOR image: omit filter and pass red_filter_name, green_filter_name, blue_filter_name (otherwise flat R/G/B passbands).",
    { type: "object", properties: {
        view_id: { type: "string", description: "View ID to calibrate" },
        filter: { type: "string", description: "Mono only. One of " + bandNames },
        filter_name: { type: "string", description: "Mono: measured filter curve name from find_filters" },
        wavelength_nm: { type: "number", description: "Mono: filter center wavelength in nm, if filter_name is not given" },
        bandwidth_nm: { type: "number", description: "Mono: filter bandwidth in nm, if filter_name is not given" },
        qe_name: { type: "string", description: "Camera QE curve name (default \"Ideal QE curve\")" },
        red_filter_name: { type: "string", description: "Color: measured R filter curve name from find_filters" },
        green_filter_name: { type: "string", description: "Color: measured G filter curve name from find_filters" },
        blue_filter_name: { type: "string", description: "Color: measured B filter curve name from find_filters" } },
      required: ["view_id"] },
    function (a, env) {
      var w = viewWindow(a.view_id);
      var qe = findCurve(env, a.qe_name || "Ideal QE curve", "Q");
      var params = { catalogId: "GaiaDR3SP", deviceQECurve: qe.data, deviceQECurveName: qe.name, generateGraphs: false, generateTextFiles: false, generateStarMaps: false };
      var described;
      if (a.filter) {
        var band = BANDS[a.filter];
        if (!band) return { isError: true, text: "Unknown filter \"" + a.filter + "\". Use one of: " + bandNames + "." };
        var wl = num(a.wavelength_nm, band.wl, "wavelength_nm"), bw = num(a.bandwidth_nm, band.bw, "bandwidth_nm");
        var curve = a.filter_name ? findCurve(env, a.filter_name) : null;
        params.narrowbandMode = !!band.nb;
        params.grayFilterWavelength = wl; params.grayFilterBandwidth = bw;
        params.grayFilterTrCurve = curve ? curve.data : boxCurve(wl, bw);
        params.grayFilterName = curve ? curve.name : a.filter + " passband " + wl + "/" + bw + " nm";
        described = a.filter + ": " + (curve ? curve.name : "flat passband " + wl + " nm, " + bw + " nm wide");
      } else {
        params.narrowbandMode = false;
        described = [["red", "red_filter_name", 640], ["green", "green_filter_name", 540], ["blue", "blue_filter_name", 460]].map(function (c) {
          var curve = a[c[1]] ? findCurve(env, a[c[1]]) : null;
          params[c[0] + "FilterTrCurve"] = curve ? curve.data : boxCurve(c[2], 100);
          params[c[0] + "FilterName"] = curve ? curve.name : c[0] + " passband " + c[2] + "/100 nm";
          return c[0] + ": " + (curve ? curve.name : "flat passband");
        }).join(", ");
      }
      run(setParams(newProcess("SpectrophotometricFluxCalibration"), params), w.mainView);
      return { text: "SPFC done. " + described + "; QE: " + qe.name + "." };
    });

  def("run_spcc",
    "Run SpectrophotometricColorCalibration (SPCC). Requires the image to have an astrometric solution (run_plate_solve adds one) and to be linear (not stretched). Narrowband mode (narrowband_mode true) calibrates each channel as a narrow band: give the real filter centre and width per channel (red_/green_/blue_wavelength_nm and _bandwidth_nm; PixInsight's defaults are 656.3 / 500.7 / 500.7 nm and 3 nm for every band, wrong for a 5 nm H-alpha filter). The white reference matters for star colour: use a solar-type reference such as \"G2V Star\"; the default \"Average Spiral Galaxy\" makes a galaxy neutral and tints stars.",
    { type: "object", properties: {
        view_id: { type: "string", description: "View ID to calibrate (must be linear, must have a WCS/astrometric solution)" },
        white_reference: { type: "string", description: "White reference name from PixInsight's database, e.g. \"Average Spiral Galaxy\", \"G2V Star\"" },
        narrowband_mode: { type: "boolean", description: "Enable narrowband mode (default false)" },
        white_reference_name: { type: "string", description: "Same as white_reference" },
        red_filter_name: { type: "string", description: "Measured R filter curve name, as listed by find_filters. Set all three filters and qe_name together for a full calibration." },
        green_filter_name: { type: "string", description: "Measured G filter curve name, as listed by find_filters" },
        blue_filter_name: { type: "string", description: "Measured B filter curve name, as listed by find_filters" },
        qe_name: { type: "string", description: "Camera QE curve name (find_filters channel Q)" },
        red_wavelength_nm: { type: "number", description: "Narrowband mode: centre wavelength of the red channel's filter in nm (default 656.3)" },
        red_bandwidth_nm: { type: "number", description: "Narrowband mode: bandwidth of the red channel's filter in nm (PixInsight default 3)" },
        green_wavelength_nm: { type: "number", description: "Narrowband mode: centre wavelength of the green channel's filter in nm (default 500.7)" },
        green_bandwidth_nm: { type: "number", description: "Narrowband mode: bandwidth of the green channel's filter in nm (PixInsight default 3)" },
        blue_wavelength_nm: { type: "number", description: "Narrowband mode: centre wavelength of the blue channel's filter in nm (default 500.7)" },
        blue_bandwidth_nm: { type: "number", description: "Narrowband mode: bandwidth of the blue channel's filter in nm (PixInsight default 3)" } },
      required: ["view_id"] },
    function (a, env) {
      var w = viewWindow(a.view_id);
      var params = { applyCalibration: true, narrowbandMode: !!a.narrowband_mode, generateGraphs: false, generateStarMaps: false, generateTextFiles: false,
                     neutralizeBackground: true, psfStructureLayers: 5, psfMinSNR: 10, psfAllowClusteredSources: true, psfType: 4, psfGrowth: 1.25,
                     psfMaxStars: 4096, psfChannelSearchTolerance: 2 };
      var bandwidthGiven = false;
      try {
        ["red", "green", "blue"].forEach(function (ch) {
          [["wavelength_nm", "Wavelength"], ["bandwidth_nm", "Bandwidth"]].forEach(function (kp) {
            var v = a[ch + "_" + kp[0]];
            if (v === undefined) return;
            if (!a.narrowband_mode) throw new Error(ch + "_" + kp[0] + " applies only with narrowband_mode true");
            var n = num(v, undefined, ch + "_" + kp[0]);
            if (!(n > 0)) throw new Error(ch + "_" + kp[0] + ": expected a number above 0, got " + n);
            if (kp[0] === "bandwidth_nm") bandwidthGiven = true;
            params[ch + "Filter" + kp[1]] = n;
          });
        });
        var set = function (prop, nameProp, c) { params[prop] = c.data; params[nameProp] = c.name; };
        if (a.red_filter_name) set("redFilterTrCurve", "redFilterName", findCurve(env, a.red_filter_name));
        if (a.green_filter_name) set("greenFilterTrCurve", "greenFilterName", findCurve(env, a.green_filter_name));
        if (a.blue_filter_name) set("blueFilterTrCurve", "blueFilterName", findCurve(env, a.blue_filter_name));
        if (a.qe_name) set("deviceQECurve", "deviceQECurveName", findCurve(env, a.qe_name, "Q"));
        var wr = a.white_reference_name || a.white_reference;
        if (wr) set("whiteReferenceSpectrum", "whiteReferenceName", findWhiteReference(env, wr));
      } catch (e) {
        return { isError: true, text: "SPCC not run: " + e.message };
      }
      var P = setParams(newProcess("SpectrophotometricColorCalibration"), params);
      if (!P.executeOn(w.mainView)) return { isError: true, text: "SPCC failed (see the Process Console)." };
      var s = {};
      try { s = stats(a.view_id); } catch (e) {}
      var pc = s.perChannel || {}, f = function (c) { return pc[c] ? pc[c].median.toFixed(6) : "?"; };
      var note = a.narrowband_mode && !bandwidthGiven ? " Note: the narrowband bandwidths stayed at PixInsight's default of 3 nm per channel; pass red_bandwidth_nm, green_bandwidth_nm and blue_bandwidth_nm with the real filter widths, the calibration depends on them." : "";
      return { text: "SPCC complete. R=" + f("R") + ", G=" + f("G") + ", B=" + f("B") + note };
    });

  def("run_mgc",
    "Run MultiscaleGradientCorrection using the MARS reference database. The image must be plate-solved and linear; a mono image also needs the flux metadata run_spfc writes. For a mono image pass filter (" + bandNames + "); a mono image without filter is refused, since MGC would then fit its model against a MARS band that is not the image's. For a color image leave it out (R, G, B bands are used). MARS files default to the ones configured in PixInsight.",
    { type: "object", properties: {
        view_id: { type: "string", description: "View ID to process" },
        filter: { type: "string", description: "Mono only. One of " + bandNames },
        mars_files: { type: "array", items: { type: "string" }, description: "Absolute .xmars paths (default: from PixInsight settings)" },
        gradient_scale: { type: "number", description: "Gradient scale in pixels (default 1024)" },
        structure_separation: { type: "number", description: "Structure separation (default 3)" },
        model_smoothness: { type: "number", description: "Model smoothness (default 1)" },
        show_model: { type: "boolean", description: "Also create the gradient model window" } },
      required: ["view_id"] },
    function (a, env) {
      var w = viewWindow(a.view_id);
      var files = a.mars_files && a.mars_files.length ? a.mars_files : marsFilesFromSettings(env);
      if (!files.length) return { isError: true, text: "MGC FAILED: no MARS database files configured. Pass mars_files, or set them in PixInsight (Process > Global > MARS)." };
      var band = a.filter ? BANDS[a.filter] : null;
      if (a.filter && !band) return { isError: true, text: "Unknown filter \"" + a.filter + "\". Use one of: " + bandNames + "." };
      if (!a.filter && !w.mainView.image.isColor)
        return { isError: true, text: "MGC not run: " + a.view_id + " is a mono image and no filter was given. A mono image needs filter (" + bandNames + "): the MARS band MGC fits against." };
      var before = medianText(a.view_id);
      var params = { useMARSDatabase: true, marsDatabaseFiles: files.map(function (f) { return [true, slash(f)]; }), showGradientModel: !!a.show_model };
      if (band) params.grayMARSFilter = band.mars;
      if (given(a, "gradient_scale")) params.gradientScale = num(a.gradient_scale, undefined, "gradient_scale");
      if (given(a, "structure_separation")) params.structureSeparation = num(a.structure_separation, undefined, "structure_separation");
      if (given(a, "model_smoothness")) params.modelSmoothness = num(a.model_smoothness, undefined, "model_smoothness");
      run(setParams(newProcess("MultiscaleGradientCorrection"), params), w.mainView);
      return { text: "MGC done with " + files.length + " MARS file(s). Before: median=" + before + " After: median=" + medianText(a.view_id) };
    });

  // ---------------------------------------------------------------- measures (measure.mjs, image-metrics.mjs)
  // Each returns numbers, never a verdict; a threshold that decides what is counted is a required input.

  var LUMA = "luminance is 0.2126R + 0.7152G + 0.0722B";
  function jsonText(o) { return { text: JSON.stringify(o, null, 2) }; }

  def("measure_uniformity",
    "Measure background uniformity via 4-corner median stddev. Lower score means more uniform.",
    { type: "object", properties: { view_id: { type: "string", description: "PixInsight view ID" }, sample_size: { type: "integer", description: "Corner sample size in pixels (default 200)" } },
      required: ["view_id"] },
    function (a) {
      var img = viewWindow(a.view_id).mainView.image, sz = num(a.sample_size, 200, "sample_size");
      var corners = [[0, 0], [img.width - sz, 0], [0, img.height - sz], [img.width - sz, img.height - sz]], meds = [], perCh = [];
      try {
        for (var i = 0; i < corners.length; i++) {
          img.selectedRect = new Rect(corners[i][0], corners[i][1], corners[i][0] + sz, corners[i][1] + sz);
          if (img.isColor) {
            var chMeds = [];
            for (var c = 0; c < img.numberOfChannels; c++) { img.selectedChannel = c; chMeds.push(img.median()); }
            img.resetChannelSelection();
            perCh.push(chMeds);
            meds.push((chMeds[0] + chMeds[1] + chMeds[2]) / 3);
          } else {
            var m = img.median();
            meds.push(m); perCh.push([m]);
          }
        }
      } finally {
        img.resetSelections();
      }
      var mean = meds.reduce(function (x, y) { return x + y; }, 0) / meds.length;
      var variance = meds.reduce(function (x, y) { return x + (y - mean) * (y - mean); }, 0) / meds.length;
      return jsonText({ score: Math.sqrt(variance), corners: meds, perChannel: perCh, mean: mean });
    });

  function viewOnly(description, extra, required) {
    var props = { view_id: { type: "string", description: description } };
    for (var k in (extra || {})) props[k] = extra[k];
    return { type: "object", additionalProperties: false, properties: props, required: ["view_id"].concat(required || []) };
  }

  def("measure_stars",
    "Measure the stars of a view by pixel sampling. Candidates are local maxima of luminance found by a 16 px grid scan above median + 5 x MAD, refined within 5x5, de-duplicated within 20 px (at most 100 kept); the 30 brightest are measured. FWHM of a star = 2 x the mean radius, over the four axis directions (up to 10 px), where luminance drops below half its peak, located to a fraction of a pixel by linear interpolation between the samples either side; colour diversity of a star = max - min of its peak RGB divided by the largest channel. Returns JSON: median_fwhm_px, color_diversity (median), stars_found, stars_measured, median_peak, p25_peak, background_median, star_background_contrast (median_peak / background_median, 0 when background_median <= 0.001), and up to 10 samples of each. " + LUMA + ".",
    viewOnly("View to measure"),
    function (a) {
      var img = viewWindow(a.view_id).mainView.image, isColor = img.isColor;
      var bgMedian = img.median(), bgMAD = img.MAD(), threshold = bgMedian + 5 * bgMAD, step = 16, halfBox = 10, candidates = [];
      function getLum(x, y) { return isColor ? 0.2126 * img.sample(x, y, 0) + 0.7152 * img.sample(x, y, 1) + 0.0722 * img.sample(x, y, 2) : img.sample(x, y); }
      for (var y = halfBox + 1; y < img.height - halfBox - 1; y += step)
        for (var x = halfBox + 1; x < img.width - halfBox - 1; x += step) {
          var lum = getLum(x, y);
          if (lum <= threshold) continue;
          var bestX = x, bestY = y, bestLum = lum;
          for (var dy = -2; dy <= 2; dy++) for (var dx = -2; dx <= 2; dx++) { var l = getLum(x + dx, y + dy); if (l > bestLum) { bestLum = l; bestX = x + dx; bestY = y + dy; } }
          var isMax = true;
          for (var dy2 = -1; dy2 <= 1 && isMax; dy2++) for (var dx2 = -1; dx2 <= 1; dx2++) {
            if (dx2 === 0 && dy2 === 0) continue;
            if (getLum(bestX + dx2, bestY + dy2) > bestLum) { isMax = false; break; }
          }
          if (isMax && bestLum > threshold) candidates.push({ x: bestX, y: bestY, peak: bestLum });
        }
      candidates.sort(function (p, q) { return q.peak - p.peak; });
      var stars = [];
      for (var i = 0; i < candidates.length && stars.length < 100; i++) {
        var c = candidates[i], dupe = false;
        for (var j = 0; j < stars.length; j++) if (Math.sqrt((c.x - stars[j].x) * (c.x - stars[j].x) + (c.y - stars[j].y) * (c.y - stars[j].y)) < 20) { dupe = true; break; }
        if (!dupe) stars.push(c);
      }
      var top = stars.slice(0, 30), fwhms = [], colorDivs = [];
      top.forEach(function (s) {
        var halfMax = s.peak / 2, radii = [], dirs = [[1, 0], [0, 1], [-1, 0], [0, -1]];
        for (var d = 0; d < 4; d++) {
          var prev = s.peak;
          for (var r = 1; r <= halfBox; r++) {
            var px = s.x + dirs[d][0] * r, py = s.y + dirs[d][1] * r;
            if (px < 0 || px >= img.width || py < 0 || py >= img.height) break;
            var v = getLum(px, py);
            if (v < halfMax) { radii.push((r - 1) + (prev - halfMax) / (prev - v)); break; }
            prev = v;
          }
        }
        if (radii.length >= 2) fwhms.push(2 * radii.reduce(function (p, q) { return p + q; }, 0) / radii.length);
        if (isColor) {
          var ch = [img.sample(s.x, s.y, 0), img.sample(s.x, s.y, 1), img.sample(s.x, s.y, 2)], mx = Math.max(ch[0], ch[1], ch[2]);
          if (mx > 0.01) { var n = ch.map(function (v) { return v / mx; }); colorDivs.push(Math.max(n[0], n[1], n[2]) - Math.min(n[0], n[1], n[2])); }
        }
      });
      var asc = function (p, q) { return p - q; };
      fwhms.sort(asc); colorDivs.sort(asc);
      var peaks = top.map(function (s) { return s.peak; }).sort(asc);
      var medianPeak = peaks.length ? peaks[Math.floor(peaks.length / 2)] : 0;
      return jsonText({
        median_fwhm_px: fwhms.length ? fwhms[Math.floor(fwhms.length / 2)] : 0,
        color_diversity: colorDivs.length ? colorDivs[Math.floor(colorDivs.length / 2)] : 0,
        stars_found: stars.length, stars_measured: fwhms.length, median_peak: medianPeak,
        p25_peak: peaks.length >= 4 ? peaks[Math.floor(peaks.length * 0.25)] : medianPeak,
        background_median: bgMedian, star_background_contrast: bgMedian > 0.001 ? medianPeak / bgMedian : 0,
        samples: { fwhm: fwhms.slice(0, 10), color: colorDivs.slice(0, 10), peak: peaks.slice(0, 10) } });
    });

  def("measure_ringing",
    "Measure concentric oscillation around the brightest region. The centre is the middle of the brightest 64 px block (mean luminance); the radial luminance profile is averaged over 36 angles for radii 1..150 px (held inside the image). Along the profile, derivatives within ±0.001 carry no sign; at each sign change the summed |derivative| of the run it ends is its amplitude, and it is counted when that amplitude is above min_amplitude. Returns JSON: oscillations, max_amplitude (of the counted ones), center [x, y], profile_sample (the profile at radii 1..30). " + LUMA + ".",
    viewOnly("View to measure", { min_amplitude: { type: "number", description: "Amplitude (summed |derivative| of a run) above which a sign change is counted as an oscillation" } }, ["min_amplitude"]),
    function (a) {
      var minAmp = num(a.min_amplitude, undefined, "min_amplitude");
      var img = viewWindow(a.view_id).mainView.image, blockSize = 64, bestMean = 0, bestX = 0, bestY = 0;
      try {
        for (var by = 0; by < img.height - blockSize; by += blockSize)
          for (var bx = 0; bx < img.width - blockSize; bx += blockSize) {
            img.selectedRect = new Rect(bx, by, bx + blockSize, by + blockSize);
            var m;
            if (img.isColor) {
              var cm = [];
              for (var c = 0; c < 3; c++) { img.selectedChannel = c; cm.push(img.mean()); }
              img.resetChannelSelection();
              m = 0.2126 * cm[0] + 0.7152 * cm[1] + 0.0722 * cm[2];
            } else m = img.mean();
            if (m > bestMean) { bestMean = m; bestX = bx + blockSize / 2; bestY = by + blockSize / 2; }
          }
      } finally {
        img.resetSelections();
      }
      var maxRadius = Math.min(150, Math.min(bestX, img.width - bestX - 1), Math.min(bestY, img.height - bestY - 1)), profile = [];
      for (var ri = 1; ri <= maxRadius; ri++) {
        var sum = 0, count = 0;
        for (var ai = 0; ai < 36; ai++) {
          var angle = ai * 2 * Math.PI / 36, px = Math.round(bestX + ri * Math.cos(angle)), py = Math.round(bestY + ri * Math.sin(angle));
          if (px < 0 || px >= img.width || py < 0 || py >= img.height) continue;
          sum += img.isColor ? 0.2126 * img.sample(px, py, 0) + 0.7152 * img.sample(px, py, 1) + 0.0722 * img.sample(px, py, 2) : img.sample(px, py);
          count++;
        }
        profile.push(count ? sum / count : 0);
      }
      var der = [];
      for (var i = 1; i < profile.length; i++) der.push(profile[i] - profile[i - 1]);
      var changes = 0, maxAmp = 0, lastSign = 0, runStart = 0;
      for (var k = 0; k < der.length; k++) {
        var sign = der[k] > 0.001 ? 1 : der[k] < -0.001 ? -1 : 0;
        if (sign !== 0 && lastSign !== 0 && sign !== lastSign) {
          var amp = 0;
          for (var j = runStart; j <= k; j++) amp += Math.abs(der[j]);
          if (amp > minAmp) { changes++; if (amp > maxAmp) maxAmp = amp; }
          runStart = k;
        }
        if (sign !== 0) lastSign = sign;
      }
      return jsonText({ oscillations: changes, max_amplitude: maxAmp, center: [bestX, bestY], profile_sample: profile.slice(0, 30) });
    });

  def("measure_clipped_blocks",
    "Count image blocks with pixels above a level. Tiles the image in block_size px blocks and samples every 3rd pixel; a sample counts when its luminance or any channel is above level, and a block counts when more than block_fraction of its samples do. Returns JSON: blocks_over, total_blocks, locations (up to 10 counted blocks in descending fraction order: x, y, fraction). " + LUMA + ".",
    viewOnly("View to measure", {
      level: { type: "number", description: "Pixel level; a sample whose luminance or any channel is above it counts" },
      block_fraction: { type: "number", description: "Fraction of a block's samples (0-1) that must be above level for the block to count" },
      block_size: { type: "integer", minimum: 1, description: "Block edge in pixels (default 50)" } }, ["level", "block_fraction"]),
    function (a) {
      var level = num(a.level, undefined, "level"), frac = num(a.block_fraction, undefined, "block_fraction"), size = int(a.block_size, 50, "block_size");
      if (size < 1) throw new Error("block_size: expected a positive integer, got " + size);
      var img = viewWindow(a.view_id).mainView.image, over = [], total = 0;
      for (var by = 0; by < img.height - size; by += size)
        for (var bx = 0; bx < img.width - size; bx += size) {
          total++;
          var above = 0, n = 0;
          for (var y = by; y < by + size; y += 3)
            for (var x = bx; x < bx + size; x += 3) {
              n++;
              if (img.isColor) {
                var r = img.sample(x, y, 0), g = img.sample(x, y, 1), b = img.sample(x, y, 2);
                if (0.2126 * r + 0.7152 * g + 0.0722 * b > level || r > level || g > level || b > level) above++;
              } else if (img.sample(x, y) > level) above++;
            }
          var f = n ? above / n : 0;
          if (f > frac) over.push({ x: bx, y: by, fraction: f });
        }
      over.sort(function (p, q) { return q.fraction - p.fraction; });
      return jsonText({ blocks_over: over.length, total_blocks: total, locations: over.slice(0, 10) });
    });

  def("measure_saturation",
    "Measure HSV saturation, (max - min) / max, of subject pixels of a colour view: every 8th pixel whose luminance is above the luminance of the channel medians + 5 x (median |luminance - that| on a 32 px grid). Returns JSON: median, p90, p99, max, subject_pixel_count. A mono view is an error. " + LUMA + ".",
    viewOnly("Colour view to measure"),
    function (a) {
      var img = viewWindow(a.view_id).mainView.image;
      if (!img.isColor) return { isError: true, text: "measure_saturation: " + a.view_id + " is a mono image; this measurement needs three channels" };
      img.selectedChannel = 0; var bgR = img.median();
      img.selectedChannel = 1; var bgG = img.median();
      img.selectedChannel = 2; var bgB = img.median();
      img.resetChannelSelection();
      var bgLum = 0.2126 * bgR + 0.7152 * bgG + 0.0722 * bgB, diffs = [];
      for (var y = 0; y < img.height; y += 32)
        for (var x = 0; x < img.width; x += 32)
          diffs.push(Math.abs(0.2126 * img.sample(x, y, 0) + 0.7152 * img.sample(x, y, 1) + 0.0722 * img.sample(x, y, 2) - bgLum));
      diffs.sort(function (p, q) { return p - q; });
      var threshold = bgLum + 5 * diffs[Math.floor(diffs.length / 2)], sat = [];
      for (var y2 = 0; y2 < img.height; y2 += 8)
        for (var x2 = 0; x2 < img.width; x2 += 8) {
          var r = img.sample(x2, y2, 0), g = img.sample(x2, y2, 1), b = img.sample(x2, y2, 2);
          if (0.2126 * r + 0.7152 * g + 0.0722 * b > threshold) { var mx = Math.max(r, g, b), mn = Math.min(r, g, b); sat.push(mx > 0.001 ? (mx - mn) / mx : 0); }
        }
      sat.sort(function (p, q) { return p - q; });
      var n = sat.length;
      return jsonText({ median: n ? sat[Math.floor(n * 0.5)] : 0, p90: n ? sat[Math.floor(n * 0.9)] : 0, p99: n ? sat[Math.floor(n * 0.99)] : 0, max: n ? sat[n - 1] : 0, subject_pixel_count: n });
    });

  // ---------------------------------------------------------------- environment and data
  // These tools use the skills' PJSR libraries the module loads before this file (astro-helpers: gaiaReleases,
  // commonBorders, radialProfile, bgBlocks, colProfile, stretchColourPreserving, measureLook, applyLook; nebulis-io:
  // nebulisFeatures, nebulisError, nebulisHooks, nebulisAnalysisSummary), and the Nebulis connector's NebulisCore.js.

  function errText(e) { return String(e && e.message ? e.message : e); }
  function safeName(s) { var n = String(s || "").replace(/[^A-Za-z0-9_+.-]/g, ""); if (!n) throw new Error("object: letters, digits and _ + . - only"); return n; }
  function objectDir(env, object) { var d = env.state + "/work/" + safeName(object); ensureDirectory(d); return d; }
  function writeJSON(path, value) { ensureDirectory(dirOf(path)); File.writeTextFile(path, JSON.stringify(value, null, 1) + "\n"); return path; }
  function hasProcess(name) { try { newProcess(name); return true; } catch (e) { return false; } }

  // The Nebulis connector's script API, loaded once per call from PixInsight's scripts (its server and API key stay in
  // the connector's Settings). Throws a plain error when the connector is missing.
  function nebulis(env) {
    if (typeof NebulisAPI === "undefined") {
      var core = env.src + "/scripts/Nebulis/NebulisCore.js";
      if (!File.exists(core))
        throw new Error("the Nebulis connector is not installed in PixInsight (no " + core + "): use local folders (scan_local), or install it from the Nebulis repository in Resources > Updates");
      (0, eval)(File.readTextFile(core));
    }
    if (!(NebulisAPI.version >= 2)) throw new Error("the Nebulis connector is older than its script API version 2: update it in PixInsight");
    return NebulisAPI;
  }
  function nebulisCall(f) {
    try { return f(); }
    catch (e) { var x = nebulisError(e); return { isError: true, text: "Nebulis: " + x.code + (x.status ? " (" + x.status + ")" : "") + ": " + x.message }; }
  }
  // A result small enough for the agent; the whole of it in `file` when it is not.
  function bounded(value, file, limit) {
    var s = JSON.stringify(value, null, 1);
    if (s.length <= (limit || 14000)) return { text: s + (file ? "\n(saved to " + file + ")" : "") };
    return { text: s.substring(0, limit || 14000) + "\n... (cut; the whole result is in " + file + ")" };
  }

  def("check_environment",
    "What this PixInsight can do, in one call, without approval: its version, the processes the workflow uses (BlurXTerminator, StarXTerminator, NoiseXTerminator, SPCC, SPFC, MGC, GradientCorrection...), the local Gaia databases, MARS, ImageSolver and WBPP, and the Nebulis connector (version, features, server status and the user's role). Stage 0 starts with it.",
    { type: "object", properties: {} },
    function (a, env) {
      var out = { pixinsight: CoreApplication.versionMajor + "." + CoreApplication.versionMinor + "." + CoreApplication.versionRelease +
                  (CoreApplication.versionRevision ? "-" + CoreApplication.versionRevision : ""), processes: {}, missing: [] };
      ["BlurXTerminator", "StarXTerminator", "NoiseXTerminator", "SpectrophotometricColorCalibration", "SpectrophotometricFluxCalibration",
       "MultiscaleGradientCorrection", "GradientCorrection", "AutomaticBackgroundExtractor", "MultiscaleAdaptiveStretch",
       "GeneralizedHyperbolicStretch", "ImageAnalysis", "SubframeSelector", "StarAlignment", "LocalHistogramEqualization", "HDRMultiscaleTransform"]
        .forEach(function (n) { var ok = hasProcess(n); out.processes[n] = ok; if (!ok) out.missing.push(n); });
      try { out.gaia = gaiaReleases(); } catch (e) { out.gaia = { error: errText(e) }; }
      try {
        var M = new MultiscaleGradientCorrection;
        out.mars = { files: M.marsDatabaseFiles.length, dualNarrowband: M.dualNarrowbandMode !== undefined };
      } catch (e) { out.mars = { error: errText(e) }; }
      out.imageSolver = File.exists(env.src + "/scripts/ImageSolver/ImageSolver.js") ? "solve_image" : "missing (PixInsight 1.9.6 or later)";
      out.wbpp = File.exists(env.src + "/scripts/BatchPreprocessing/WBPP.js");
      try {
        var api = nebulis(env);
        out.nebulis = { version: api.version, features: nebulisFeatures() };
        try { var st = api.status(); out.nebulis.server = st.server ? st.server.version : null; out.nebulis.role = st.user ? st.user.role : null; out.nebulis.ok = true; }
        catch (e) { var x = nebulisError(e); out.nebulis.ok = false; out.nebulis.error = x.code + ": " + x.message; }
      } catch (e) { out.nebulis = { ok: false, error: errText(e) }; }
      return jsonText(out);
    });

  def("nebulis_object",
    "An object of the user's Nebulis library, read-only: what it is (catalog id, name, type, constellation, RA/Dec in degrees, size, aliases, primary telescope), its nights (date, filters, frames, exposure, integration, downloaded or not), the signal-to-noise and hours left per filter, the processed images and project archives already stored with it, the user's telescopes and site. The whole answer is saved to {state}/work/<OBJECT>/nebulis-object.json.",
    { type: "object", properties: {
        object: { type: "string", description: "Its id, name, catalog number, alias or nickname, in any spacing (\"NGC 6188\")." },
        dest: { type: "string", description: "The download folder, to tell which nights are already there (optional)." } },
      required: ["object"] },
    function (a, env) {
      var api = nebulis(env);
      return nebulisCall(function () {
        var r = { object: api.object(a.object) };
        var s = api.sessions(a.object, given(a, "dest") ? { dest: a.dest } : {});
        r.folder = s.folder; r.nights = s.sessions;
        try { r.snr = api.snr(a.object); } catch (e) { r.snr = nebulisError(e); }
        try { r.telescopes = api.telescopes(); } catch (e) { r.telescopes = nebulisError(e); }
        try { r.site = api.site(); } catch (e) { r.site = nebulisError(e); }
        try { r.images = api.images(a.object); } catch (e) { r.images = nebulisError(e); }
        try { r.projects = api.projects(a.object); } catch (e) { r.projects = nebulisError(e); }
        var file = writeJSON(objectDir(env, a.object) + "/nebulis-object.json", r);
        return bounded(r, file);
      });
    });

  def("nebulis_analysis",
    "Frame Analysis of an object's nights in Nebulis, read-only (it never measures): per night the frames measured, the grades, the flags, the kept count per filter, the reference frame and the frames a review should look at. The whole result goes to {state}/work/<OBJECT>/analysis.json.",
    { type: "object", properties: {
        object: { type: "string", description: "The object, as for nebulis_object." },
        dates: { type: "array", items: { type: "string" }, description: "Nights (YYYY-MM-DD) to read; default every night." },
        dest: { type: "string", description: "The download folder, to give each frame its local path (optional)." } },
      required: ["object"] },
    function (a, env) {
      var api = nebulis(env);
      return nebulisCall(function () {
        var o = {}; if (given(a, "dates")) o.dates = a.dates; if (given(a, "dest")) o.dest = a.dest;
        var file = objectDir(env, a.object) + "/analysis.json";
        var r = nebulisAnalysisSummary(a.object, o, file);
        r.nights.forEach(function (n) { if (n.bad.length > 15) { n.badShown = 15; n.badTotal = n.bad.length; n.bad = n.bad.slice(0, 15); } });
        return bounded(r, file);
      });
    });

  def("nebulis_plan",
    "The stacking plan Nebulis makes for an object, read-only: per night, filter and exposure the lights kept and the darks, flats, flat-darks and bias it matched, each group's issues (a missing dark or flat comes with the nearest set and what keeps it out), the totals and the calibration sets to fetch. The whole plan goes to {state}/work/<OBJECT>/plan.json.",
    { type: "object", properties: {
        object: { type: "string", description: "The object, as for nebulis_object." },
        dates: { type: "array", items: { type: "string" }, description: "Nights (YYYY-MM-DD); default every night." },
        filters: { type: "array", items: { type: "string" }, description: "Filters (canonical names such as Ha, or the files' names); default all." },
        include_not_kept: { type: "boolean", description: "Count the frames not kept too." },
        precalibrated: { type: "boolean", description: "Lights already calibrated (a remote telescope's): no calibration frames." } },
      required: ["object"] },
    function (a, env) {
      var api = nebulis(env);
      return nebulisCall(function () {
        var o = {};
        if (given(a, "dates")) o.dates = a.dates;
        if (given(a, "filters")) o.filters = a.filters;
        if (given(a, "include_not_kept")) o.includeNotKept = !!a.include_not_kept;
        if (given(a, "precalibrated")) o.precalibrated = !!a.precalibrated;
        var plan = api.plan(a.object, o), file = writeJSON(objectDir(env, a.object) + "/plan.json", plan);
        var groups = (plan.groups || []).map(function (g) {
          var c = {};
          for (var k in g) if (typeof g[k] !== "object" || g[k] === null || k === "issues") c[k] = g[k];
          ["dark", "flat", "flatDark", "bias"].forEach(function (t) { if (g[t]) c[t] = g[t].name || g[t].id || g[t].status || true; });
          if (g.lights && g.lights.length !== undefined) c.lights = g.lights.length;
          return c;
        });
        return bounded({ totals: plan.totals, calibration: plan.calibration, groups: groups }, file);
      });
    });

  def("nebulis_download",
    "Download an object's lights and the calibration Nebulis matched, ready for WBPP (lights/<night>/<filter>/, calibrations/<darks|flats|flat-darks|bias>/<set>/, manifest.json), always as a job: end your turn, the panel sends you the result. Files already there are skipped, cut files resume; cancel_job stops it and the same call resumes. With estimate_only, only says what it would bring and whether the disk has room (still a job, which ends in seconds: collect it with job_status).",
    { type: "object", properties: {
        object: { type: "string", description: "The object, as for nebulis_object." },
        dest: { type: "string", description: "The folder, absolute (usually <workspace>/data/<OBJECT>)." },
        dates: { type: "array", items: { type: "string" }, description: "Nights (YYYY-MM-DD); default every night." },
        filters: { type: "array", items: { type: "string" }, description: "Filters; default all." },
        kept_only: { type: "boolean", description: "Only the frames kept (default true)." },
        calibrations: { type: "boolean", description: "The matched calibration too (default true)." },
        parallel: { type: "integer", description: "Files at a time, 1 to 4." },
        precalibrated: { type: "boolean", description: "Lights already calibrated: no calibration." },
        estimate_only: { type: "boolean", description: "Only the sizes and the free space; nothing is downloaded." } },
      required: ["object", "dest"] },
    function (a, env) {
      var api = nebulis(env);
      if (!isAbsolute(a.dest)) return { isError: true, text: "dest must be an absolute folder" };
      return nebulisCall(function () {
        var o = { dest: normalize(a.dest) };
        if (given(a, "dates")) o.dates = a.dates;
        if (given(a, "filters")) o.filters = a.filters;
        if (given(a, "kept_only")) o.keptOnly = !!a.kept_only;
        if (given(a, "calibrations")) o.calibrations = !!a.calibrations;
        if (given(a, "parallel")) o.parallel = Math.max(1, Math.min(4, int(a.parallel, 2, "parallel")));
        if (given(a, "precalibrated")) o.precalibrated = !!a.precalibrated;
        if (a.estimate_only) {
          if (typeof api.estimate !== "function") return { isError: true, text: "this Nebulis connector has no estimate (feature estimate): update it, or download directly" };
          return jsonText(api.estimate(a.object, o));
        }
        var r = api.download(a.object, nebulisHooks(o));
        writeJSON(objectDir(env, a.object) + "/download.json", r);
        return jsonText(r);
      });
    });

  // FITS and XISF keywords without reading the pixels.
  function fileKeywords(path) {
    var ext = extOf(path), F = new FileFormat(ext, true/*toRead*/, false/*toWrite*/);
    if (F.isNull) return null;
    var f = new FileFormatInstance(F), kw = {};
    if (!f.open(path, "verbosity 0")) return null;
    try { (f.keywords || []).forEach(function (k) { kw[k.name.trim().toUpperCase()] = String(k.strippedValue !== undefined ? k.strippedValue : k.value).replace(/^'|'$/g, "").trim(); }); }
    finally { f.close(); }
    return kw;
  }
  function frameType(kw, path) {
    var t = (kw.IMAGETYP || kw.FRAME || kw.FRAMETYP || "").toLowerCase(), p = path.toLowerCase();
    var s = t || p;
    if (/flat.?dark|dark.?flat/.test(s)) return "flat-dark";
    if (/bias|offset|zero/.test(s)) return "bias";
    if (/dark/.test(s)) return "dark";
    if (/flat/.test(s)) return "flat";
    return t ? (/light|object|science/.test(t) ? "light" : t) : (/light/.test(p) ? "light" : "light?");
  }

  def("scan_local",
    "Inventory of local folders of lights and calibration frames, read from the FITS/XISF keywords only (no pixels): groups by frame type, filter, exposure, gain, sensor temperature, binning and night (the date of the evening), with the count, the integration, the first and last frame, the folders and a sample file. Use it for a session without Nebulis. With object, the full list goes to {state}/work/<OBJECT>/scan.json. Large folders: async.",
    { type: "object", properties: {
        folders: { type: "array", items: { type: "string" }, description: "Absolute folders, searched with their subfolders." },
        object: { type: "string", description: "The object, to save the list (optional)." } },
      required: ["folders"] },
    function (a, env) {
      var files = [], groups = {}, unread = [];
      function walk(dir, depth) {
        if (depth > 8) return;
        var ff = new FileFind, subs = [];
        if (ff.begin(dir + "/*")) {
          do {
            if (ff.name === "." || ff.name === "..") continue;
            if (ff.isDirectory) subs.push(dir + "/" + ff.name);
            else if (/\.(fits?|fts|xisf)$/i.test(ff.name)) files.push(dir + "/" + ff.name);
          } while (ff.next());
          ff.end();
        }
        subs.sort().forEach(function (s) { walk(s, depth + 1); });
      }
      (a.folders || []).forEach(function (d) {
        if (!isAbsolute(d) || !File.directoryExists(d)) throw new Error("not an absolute folder that exists: " + d);
        walk(normalize(d), 0);
      });
      var list = [];
      files.forEach(function (path, i) {
        if (i % 50 === 0 && typeof mcpProgress === "function") mcpProgress("keywords " + i + " / " + files.length);
        var kw = null;
        try { kw = fileKeywords(path); } catch (e) {}
        if (!kw) { unread.push(path); return; }
        var type = frameType(kw, path), exp = parseFloat(kw.EXPTIME || kw.EXPOSURE || "0") || 0;
        var date = kw["DATE-OBS"] || kw["DATE-LOC"] || "", night = "";
        var ms = Date.parse(date.replace(/'/g, ""));
        if (!isNaN(ms)) night = new Date(ms - 12 * 3600000).toISOString().substring(0, 10);
        var temp = kw["CCD-TEMP"] || kw["SET-TEMP"] || "", g = {
          type: type, filter: kw.FILTER || "", exposure: exp, gain: kw.GAIN || "", temp: temp === "" ? "" : Math.round(parseFloat(temp)),
          binning: kw.XBINNING || "1", night: type === "light" ? night : "" };
        var key = [g.type, g.filter, g.exposure, g.gain, g.temp, g.binning, g.night].join("|");
        var G = groups[key] || (groups[key] = { type: g.type, filter: g.filter, exposure: g.exposure, gain: g.gain, temp: g.temp, binning: g.binning,
                                                night: g.night, frames: 0, seconds: 0, first: null, last: null, folders: [], sample: path,
                                                camera: kw.INSTRUME || "", telescope: kw.TELESCOP || "", object: kw.OBJECT || "" });
        G.frames++; G.seconds += exp;
        if (date && (!G.first || date < G.first)) G.first = date;
        if (date && (!G.last || date > G.last)) G.last = date;
        var dir = dirOf(path); if (G.folders.indexOf(dir) < 0 && G.folders.length < 6) G.folders.push(dir);
        list.push({ path: path, type: type, filter: g.filter, exposure: exp, date: date, night: night });
      });
      var out = Object.keys(groups).sort().map(function (k) { var G = groups[k]; G.hours = +(G.seconds / 3600).toFixed(2); delete G.seconds; return G; });
      var res = { files: files.length, unread: unread.slice(0, 20), unreadCount: unread.length, groups: out };
      var file = given(a, "object") ? writeJSON(objectDir(env, a.object) + "/scan.json", { groups: out, files: list, unread: unread }) : null;
      return bounded(res, file || env.scratch + "/scan.json");
    });

  // ---------------------------------------------------------------- gates

  function ellipse(a) { return a.exclude && typeof a.exclude === "object" ? a.exclude : undefined; }

  def("measure_background",
    "Gate G4 in one call: the background of a view read four ways, each from a low percentile so stars and faint sources stay out, in units of the view's noise (sigma): the radial profile (centre to corners, % per channel; a vignetting or flat residual shows as a span), block spreads at 64 and 256 px (luminance and, in colour, R-G and B-G: a spread that stays at 256 is structure, one that drops is noise), and column and row profiles (bands of 0.3 sigma or more point at the flats). exclude leaves the subject out.",
    { type: "object", properties: {
        view_id: { type: "string", description: "The view (linear or stretched)." },
        exclude: { type: "object", description: "An ellipse around the subject, in pixels: { cx, cy, a, b, angleDeg }." } },
      required: ["view_id"] },
    function (a) {
      viewWindow(a.view_id);
      var ex = ellipse(a);
      return jsonText({ radial: radialProfile(a.view_id, ex), blocks64: bgBlocks(a.view_id, 64, ex), blocks256: bgBlocks(a.view_id, 256, ex),
                        columns: colProfile(a.view_id, 60, ex, false), rows: colProfile(a.view_id, 60, ex, true) });
    });

  def("common_crop",
    "The crop that removes the registration borders of every listed view (the largest border per side over all of them, plus a margin), applied to each, so the masters keep one geometry. A crop removes astrometric solutions: crop before solve_image. With apply false, only measures.",
    { type: "object", properties: {
        view_ids: { type: "array", items: { type: "string" }, description: "The masters, same size." },
        margin: { type: "integer", description: "Pixels added to each side (default 10)." },
        apply: { type: "boolean", description: "Crop them (default true)." } },
      required: ["view_ids"] },
    function (a, env) {
      var r = commonBorders(a.view_ids, 60, given(a, "margin") ? int(a.margin, 10, "margin") : 10);
      if (!r.sameSize) return { isError: true, text: "The views differ in size; register them first.\n" + JSON.stringify(r, null, 1) };
      var done = [];
      if (a.apply !== false)
        a.view_ids.forEach(function (id) { done.push(TOOLS.crop_image.run({ view_id: id, left: r.crop.left, right: r.crop.right, top: r.crop.top, bottom: r.crop.bottom }, env).text); });
      return { text: JSON.stringify({ crop: r.crop, borders: r.views.map(function (v) { return { id: v.id, borders: v.borders }; }) }, null, 1) + (done.length ? "\n" + done.join("\n") : "") };
    });

  // ---------------------------------------------------------------- combinations

  function newImageFrom(refW, id) {
    var w = ImageWindow.windowById(String(id));
    if (!w.isNull) throw new Error("a view named " + id + " exists already: pick another name, or close it first");
    return id;
  }
  function inheritSolution(fromW, id) {
    var w = ImageWindow.windowById(String(id));
    if (w.isNull || !fromW.hasAstrometricSolution || w.hasAstrometricSolution) return "";
    var a = fromW.mainView.image, b = w.mainView.image;
    if (a.width !== b.width || a.height !== b.height) return "";
    w.copyAstrometricSolution(fromW);
    return " The astrometric solution of " + fromW.mainView.id + " was copied to it.";
  }

  def("pixelmath",
    "PixelMath: one expression (all channels, or a mono result) or three (R, G, B), on a view in place, or creating a new image the size of the reference view (named new_id; colour when there are three expressions or colour is true). Views are named by their ids in the expressions ($T is the target). A new image gets the reference's astrometric solution. Results are truncated to 0-1 unless rescale is true.",
    { type: "object", properties: {
        view_id: { type: "string", description: "The target: changed in place, or the reference for a new image." },
        expression: { type: "string", description: "One expression for every channel (or a mono result)." },
        expressions: { type: "array", items: { type: "string" }, description: "Three expressions: R, G, B." },
        symbols: { type: "string", description: "Variables used in the expressions, e.g. \"k = 0.5, m\"." },
        new_id: { type: "string", description: "Create a new image with this id instead of changing view_id." },
        colour: { type: "boolean", description: "A new image in RGB even with one expression." },
        rescale: { type: "boolean", description: "Rescale the result to 0-1 instead of truncating." } },
      required: ["view_id"] },
    function (a) {
      var w = viewWindow(a.view_id), P = new PixelMath, three = given(a, "expressions");
      if (three) {
        if (a.expressions.length !== 3) throw new Error("expressions: three, R G B");
        P.useSingleExpression = false; P.expression = a.expressions[0]; P.expression1 = a.expressions[1]; P.expression2 = a.expressions[2];
      } else if (given(a, "expression")) { P.useSingleExpression = true; P.expression = a.expression; }
      else throw new Error("expression or expressions is required");
      if (given(a, "symbols")) P.symbols = String(a.symbols);
      P.rescale = !!a.rescale; P.truncate = !a.rescale; P.truncateLower = 0; P.truncateUpper = 1;
      var made = "";
      if (given(a, "new_id")) {
        P.createNewImage = true; P.showNewImage = true; P.newImageId = newImageFrom(w, a.new_id);
        P.newImageWidth = 0; P.newImageHeight = 0; P.newImageSampleFormat = PixelMath.f32;
        P.newImageColorSpace = (three || a.colour) ? PixelMath.RGB : PixelMath.Gray;
      } else P.createNewImage = false;
      run(P, w.mainView);
      var id = given(a, "new_id") ? a.new_id : a.view_id;
      if (given(a, "new_id")) made = inheritSolution(w, id);
      return { text: "PixelMath ran" + (given(a, "new_id") ? ", new image " + id : " on " + id) + ". median=" + medianText(id) + "." + made };
    });

  def("extract_channels",
    "Split a colour view into new mono views: R, G and B (mode RGB), or its CIE L* lightness (mode L). The new views keep the astrometric solution.",
    { type: "object", properties: {
        view_id: { type: "string", description: "A colour view." },
        mode: { type: "string", enum: ["RGB", "L"], description: "RGB (default) or L." },
        ids: { type: "array", items: { type: "string" }, description: "Names of the new views: three for RGB (default <view>_R, _G, _B), one for L (default <view>_L)." } },
      required: ["view_id"] },
    function (a) {
      var w = viewWindow(a.view_id);
      if (!w.mainView.image.isColor) throw new Error(a.view_id + " is mono");
      var mode = a.mode || "RGB", P = new ChannelExtraction, ids;
      if (mode === "L") {
        ids = given(a, "ids") ? a.ids : [a.view_id + "_L"];
        P.colorSpace = ChannelExtraction.CIELab; P.channels = [[true, ids[0]], [false, ""], [false, ""]];
      } else {
        ids = given(a, "ids") ? a.ids : [a.view_id + "_R", a.view_id + "_G", a.view_id + "_B"];
        if (ids.length !== 3) throw new Error("ids: three names for RGB");
        P.colorSpace = ChannelExtraction.RGB; P.channels = [[true, ids[0]], [true, ids[1]], [true, ids[2]]];
      }
      ids.forEach(function (id) { newImageFrom(w, id); });
      P.sampleFormat = ChannelExtraction.SameAsSource;
      if (P.inheritAstrometricSolution !== undefined) P.inheritAstrometricSolution = true;
      run(P, w.mainView);
      var copied = ids.map(function (id) { return inheritSolution(w, id); }).join("");
      return { text: "Extracted " + ids.join(", ") + " from " + a.view_id + "." + copied };
    });

  def("combine_channels",
    "Make a new RGB image from three mono views of one size (R, G, B), with the astrometric solution of the red one. For a palette with weights, use pixelmath with expressions instead.",
    { type: "object", properties: {
        r: { type: "string", description: "The view for red." }, g: { type: "string", description: "The view for green." },
        b: { type: "string", description: "The view for blue." }, new_id: { type: "string", description: "The new image's id." } },
      required: ["r", "g", "b", "new_id"] },
    function (a, env) {
      var wr = viewWindow(a.r), size = function (id) { var im = viewWindow(id).mainView.image; return im.width + "x" + im.height; };
      if (size(a.r) !== size(a.g) || size(a.r) !== size(a.b)) throw new Error("the three views differ in size: " + [a.r, a.g, a.b].map(size).join(", "));
      return TOOLS.pixelmath.run({ view_id: a.r, expressions: [a.r, a.g, a.b], new_id: a.new_id }, env);
    });

  def("star_recombine",
    "Put stars back on a starless view: screen (1 - (1 - starless)(1 - k stars), the usual way after a stretch) or add (starless + k stars), in place on the starless view or as a new image. Both stretched, same size.",
    { type: "object", properties: {
        starless_id: { type: "string", description: "The starless view." }, stars_id: { type: "string", description: "The stars view." },
        mode: { type: "string", enum: ["screen", "add"], description: "screen (default) or add." },
        amount: { type: "number", description: "k, the stars' weight (default 1)." },
        new_id: { type: "string", description: "A new image instead of changing the starless view." } },
      required: ["starless_id", "stars_id"] },
    function (a, env) {
      viewWindow(a.stars_id);
      var k = num(a.amount, 1, "amount"), s = a.stars_id;
      var e = (a.mode === "add") ? "$T + " + k + "*" + s : "1 - (1 - $T)*(1 - " + k + "*" + s + ")";
      var args = { view_id: a.starless_id, expression: e };
      if (given(a, "new_id")) { args.new_id = a.new_id; args.colour = viewWindow(a.starless_id).mainView.image.isColor; }
      return TOOLS.pixelmath.run(args, env);
    });

  // ---------------------------------------------------------------- stretch and look

  def("stretch",
    "Stretch a linear view in place. colour_preserving (colour views; the default colour stretch): the brightest channel is stretched to target and bright parts keep their linear colour ratios, so cores stay coloured and nothing clips; the background takes a linked stretch. mas: MultiscaleAdaptiveStretch with its own defaults, or params (its parameter names). ghs: GeneralizedHyperbolicStretch with params. For a median-targeted MTF stretch, robust_median_stretch.",
    { type: "object", properties: {
        view_id: { type: "string", description: "A linear view." },
        method: { type: "string", enum: ["colour_preserving", "mas", "ghs"], description: "The stretch." },
        target: { type: "number", description: "colour_preserving: background median after the stretch (default 0.12)." },
        black_point_sigma: { type: "number", description: "colour_preserving: black point below the median, in sigma (default 2.8)." },
        knee: { type: "number", description: "colour_preserving: highlight knee (default 0.55; 0 for none)." },
        params: { type: "object", description: "mas or ghs: the process's parameters by name." } },
      required: ["view_id", "method"] },
    function (a) {
      viewWindow(a.view_id);
      if (a.method === "colour_preserving") {
        var o = {}; if (given(a, "target")) o.target = num(a.target); if (given(a, "black_point_sigma")) o.bps = num(a.black_point_sigma);
        if (given(a, "knee")) o.knee = num(a.knee);
        return jsonText({ stretched: a.view_id, result: stretchColourPreserving(a.view_id, o), median: +medianText(a.view_id) });
      }
      var name = a.method === "mas" ? "MultiscaleAdaptiveStretch" : "GeneralizedHyperbolicStretch";
      run(setParams(newProcess(name), a.params || {}), viewWindow(a.view_id).mainView);
      return { text: name + " ran on " + a.view_id + ". median=" + medianText(a.view_id) };
    });

  def("measure_look",
    "The look of a stretched colour view (measure it starless): luminance percentiles and, in shadows, mid-tones and lit parts, the median R/G, B/G and saturation. A reference image opened in PixInsight can be measured the same way, then given to apply_look.",
    { type: "object", properties: { view_id: { type: "string", description: "A stretched colour view." } }, required: ["view_id"] },
    function (a) { viewWindow(a.view_id); return jsonText(measureLook(a.view_id)); });

  def("measure_colour",
    "Gate G14: the colour and the noise of a stretched colour view, as a jury sees them (measure the starless palette or finished image, then the final image). Per luminance band (background, faint, mid, lit): median R, G, B, its hue, saturation and brightness; how the subject's colours share out among seven hues; the noise of the faint areas (snr: faint level over noise). flags: background_lifted, background_cast, noisy_faint, and with narrowband true (a palette) brown_faint, brown_mid, one_hue, pale. An empty flags list passes.",
    { type: "object", properties: {
        view_id: { type: "string", description: "A stretched colour view." },
        narrowband: { type: "boolean", description: "true for a narrowband palette (HOO, SHO...): its colours are checked too." } },
      required: ["view_id"] },
    function (a) { viewWindow(a.view_id); return jsonText(measureColour(a.view_id, { narrowband: a.narrowband === true })); });

  def("apply_look",
    "Give a stretched starless colour view a look, in place: a tone curve, R and B gains per luminance band that leave highlights alone, then a saturation curve with the background protected. look: an intent (natural, warm, vivid) or reference_id, a view whose look is matched. Clone first; Gate G13 after.",
    { type: "object", properties: {
        view_id: { type: "string", description: "A stretched starless colour view." },
        look: { type: "string", description: "An intent: natural, warm (default) or vivid." },
        reference_id: { type: "string", description: "Instead of look: a view (a reference image) whose look is matched." },
        strength: { type: "number", description: "0 to 1, scales every change (default 1)." },
        warmth: { type: "boolean", description: "false: no warmth from the intent (narrowband palettes keep their colours; the default for a view named after a palette, such as HOO or SHO_v2)." } },
      required: ["view_id"] },
    function (a) {
      viewWindow(a.view_id);
      var look = given(a, "reference_id") ? measureLook(a.reference_id) : (a.look || "warm"), o = {};
      if (given(a, "strength")) o.strength = num(a.strength); if (a.warmth === false) o.warmth = false;
      // A narrowband palette keeps its own colours: a warm look on the HOO of SH2-112 turned it brown.
      var palette = !given(a, "warmth") && !given(a, "reference_id") && /(^|_)(SHO|HOO|HSO|HOS|OSH|OHS)(_|$)/i.test(a.view_id);
      if (palette) o.warmth = false;
      var r = applyLook(a.view_id, look, o), out = { before: r.before, after: r.after, strength: r.strength };
      if (palette) out.warmth = "none: " + a.view_id + " is a narrowband palette, whose colours stay the palette's (warmth: true to add it)";
      return jsonText(out);
    });

  // ---------------------------------------------------------------- masks

  def("luminance_mask",
    "A new mask view from a view's lightness: values under low go to 0, over high to 1, linear in between, then an optional blur (sigma in pixels). Apply it with apply_mask.",
    { type: "object", properties: {
        view_id: { type: "string", description: "The view to read." }, mask_id: { type: "string", description: "The mask's id." },
        low: { type: "number", description: "Default 0." }, high: { type: "number", description: "Default 1." },
        blur: { type: "number", description: "Gaussian blur sigma in pixels (default 0)." } },
      required: ["view_id", "mask_id"] },
    function (a, env) {
      var lo = num(a.low, 0, "low"), hi = num(a.high, 1, "high");
      if (!(hi > lo)) throw new Error("high must be above low");
      var col = viewWindow(a.view_id).mainView.image.isColor;
      var r = TOOLS.pixelmath.run({ view_id: a.view_id, expression: "max(0, min(1, (" + (col ? "CIEL($T)" : "$T") + " - " + lo + ")/" + (hi - lo) + "))", new_id: a.mask_id }, env);
      if (num(a.blur, 0, "blur") > 0) { var C = new Convolution; C.mode = Convolution.Parametric; C.sigma = a.blur; run(C, viewWindow(a.mask_id).mainView); }
      return { text: "Mask " + a.mask_id + " made from " + a.view_id + " (low " + lo + ", high " + hi + (a.blur ? ", blur " + a.blur : "") + "). " + r.text };
    });

  def("range_mask",
    "A new mask view with RangeSelection: the pixels between low and high (of the lightness for a colour view), with fuzziness and smoothness. Apply it with apply_mask.",
    { type: "object", properties: {
        view_id: { type: "string", description: "The view to read." }, mask_id: { type: "string", description: "The mask's id." },
        low: { type: "number", description: "Default 0." }, high: { type: "number", description: "Default 1." },
        fuzziness: { type: "number", description: "0 to 1 (default 0)." }, smoothness: { type: "number", description: "Blur, in pixels (default 0)." },
        screening: { type: "boolean" }, invert: { type: "boolean" } },
      required: ["view_id", "mask_id"] },
    function (a) {
      var w = viewWindow(a.view_id), id = newImageFrom(w, a.mask_id), before = ImageWindow.windows.map(function (x) { return x.mainView.id; });
      var P = setParams(new RangeSelection, { lowRange: num(a.low, 0, "low"), highRange: num(a.high, 1, "high"), fuzziness: num(a.fuzziness, 0, "fuzziness"),
                                             smoothness: num(a.smoothness, 0, "smoothness"), screening: !!a.screening, toLightness: true, invert: !!a.invert });
      run(P, w.mainView);
      var made = ImageWindow.windows.filter(function (x) { return before.indexOf(x.mainView.id) < 0; });
      if (!made.length) throw new Error("RangeSelection made no image");
      made[0].mainView.id = id;
      return { text: "Mask " + id + " made from " + a.view_id + "." };
    });

  def("apply_mask",
    "Put a mask on a view (a mask view of the same size), so the next processes act where the mask is white (black with inverted). remove_mask takes it off.",
    { type: "object", properties: { view_id: { type: "string" }, mask_id: { type: "string" }, inverted: { type: "boolean" } }, required: ["view_id", "mask_id"] },
    function (a) {
      var w = viewWindow(a.view_id), m = viewWindow(a.mask_id), x = w.mainView.image, y = m.mainView.image;
      if (x.width !== y.width || x.height !== y.height) throw new Error("the mask's size differs from the view's");
      w.mask = m; w.maskInverted = !!a.inverted; w.maskEnabled = true; w.maskVisible = false;
      return { text: "Mask " + a.mask_id + (a.inverted ? " (inverted)" : "") + " on " + a.view_id + "." };
    });

  def("remove_mask",
    "Take the mask off a view.",
    { type: "object", properties: { view_id: { type: "string" } }, required: ["view_id"] },
    function (a) { viewWindow(a.view_id).removeMask(); return { text: "Mask removed from " + a.view_id + "." }; });

  // ---------------------------------------------------------------- output geometry and colour

  def("icc_convert",
    "Convert a view to an ICC profile, in place (relative colorimetric, black point compensation): sRGB for the final JPEG and the web, before export_image.",
    { type: "object", properties: {
        view_id: { type: "string" },
        profile: { type: "string", description: "The profile's description (default \"sRGB IEC61966-2.1\")." } },
      required: ["view_id"] },
    function (a) {
      var P = setParams(new ICCProfileTransformation, { targetProfile: a.profile || "sRGB IEC61966-2.1", toDefaultProfile: false,
                                                       renderingIntent: ICCProfileTransformation.RelativeColorimetric, useBlackPointCompensation: true });
      run(P, viewWindow(a.view_id).mainView);
      return { text: a.view_id + " converted to " + (a.profile || "sRGB IEC61966-2.1") + "." };
    });

  def("resample",
    "Resize a view in place: by scale (0.5 = half), or so its long side is long_side pixels, or to width and height. For a reduced copy on disk, export_image with long_side is simpler. Resampling can drop the astrometric solution.",
    { type: "object", properties: {
        view_id: { type: "string" }, scale: { type: "number" }, long_side: { type: "integer" },
        width: { type: "integer" }, height: { type: "integer" } },
      required: ["view_id"] },
    function (a) {
      var w = viewWindow(a.view_id), im = w.mainView.image, W = im.width, H = im.height, nw, nh;
      if (given(a, "scale")) { nw = Math.round(W * num(a.scale)); nh = Math.round(H * num(a.scale)); }
      else if (given(a, "long_side")) { var k = int(a.long_side) / Math.max(W, H); nw = Math.round(W * k); nh = Math.round(H * k); }
      else if (given(a, "width") && given(a, "height")) { nw = int(a.width); nh = int(a.height); }
      else throw new Error("scale, long_side, or width and height");
      var P = new Resample;
      // The process's constants are on the constructor (Resample.AbsolutePixels), not on its prototype.
      P.mode = Resample.AbsolutePixels; P.absoluteMode = Resample.ForceWidthAndHeight;
      P.xSize = nw; P.ySize = nh;
      if (Resample.Auto !== undefined) P.interpolation = Resample.Auto;
      run(P, w.mainView);
      var w2 = viewWindow(a.view_id);
      return { text: a.view_id + " resampled from " + W + "x" + H + " to " + w2.mainView.image.width + "x" + w2.mainView.image.height + "." };
    });

  // ---------------------------------------------------------------- registration and subframes

  def("star_alignment",
    "Register views on a reference view with StarAlignment (distortion correction on), each in place: masters from different runs, or panels. Views must hold stars; the reference is not changed. Large images: async.",
    { type: "object", properties: {
        reference_id: { type: "string" },
        view_ids: { type: "array", items: { type: "string" } },
        distortion_correction: { type: "boolean", description: "Default true." } },
      required: ["reference_id", "view_ids"] },
    function (a) {
      viewWindow(a.reference_id);
      var done = [];
      a.view_ids.forEach(function (id) {
        var P = new StarAlignment;
        P.referenceImage = a.reference_id; P.referenceIsFile = false;
        P.distortionCorrection = a.distortion_correction !== false;
        P.noGUIMessages = true;
        run(P, viewWindow(id).mainView);
        done.push(id);
      });
      return { text: "Registered on " + a.reference_id + ": " + done.join(", ") + ". Astrometric solutions of the registered views are gone: solve again or copy one." };
    });

  // ---------------------------------------------------------------- mosaics
  // A mosaic's panels are found in the frame names and the OBJECT keyword (ASIAIR "<target>_<row>-<col>", NINA
  // "<target> Panel <n>"), or by clustering the pointings when the names say nothing (ported from astroagent's
  // astro_project.py panels). Each panel is stacked on its own (run_wbpp with PANEL as a grouping keyword), solved and
  // corrected, then reprojected onto one canvas, levelled on the overlaps and joined with GradientMergeMosaic.

  var PANEL_OBJECT_ASIAIR = /^(.+)_(\d{1,2})-(\d{1,2})$/, PANEL_OBJECT_NINA = /^(.+?)[\s_-]*panel[\s_-]*(\d{1,3})$/i;
  var PANEL_NAME_ASIAIR = /^Light_(.+)_(\d{1,2})-(\d{1,2})_\d+(?:\.\d+)?s_/i, PANEL_NAME_NINA = /[\s_-]panel[\s_-]*(\d{1,3})(?=[\s_.-])/i;

  // [base object, panel id] from OBJECT or the file name; the id is null when the frame is not a panel. ASIAIR panels
  // are "<row>-<col>" (the "_" before them is required, so Sh2-129 or M 2-9 stay objects), NINA panels "P<n>".
  function panelOf(obj, name) {
    var o = String(obj || "").trim(), m;
    if (o && (m = PANEL_OBJECT_ASIAIR.exec(o)) && +m[2] >= 1 && +m[3] >= 1) return [m[1].trim(), (+m[2]) + "-" + (+m[3])];
    if (o && (m = PANEL_OBJECT_NINA.exec(o))) return [m[1].trim(), "P" + (+m[2])];
    if ((m = PANEL_NAME_ASIAIR.exec(name || "")) && +m[2] >= 1 && +m[3] >= 1) return [(o || m[1]).trim(), (+m[2]) + "-" + (+m[3])];
    if ((m = PANEL_NAME_NINA.exec(name || ""))) return [o || null, "P" + (+m[1])];
    return [o || null, null];
  }
  function sexagesimal(s) {
    var t = String(s).trim(), p = t.replace(/^[+-]/, "").split(/[\s:]+/).map(parseFloat);
    if (!p.length || isNaN(p[0])) return null;
    return (t.charAt(0) === "-" ? -1 : 1) * (p[0] + (p[1] || 0) / 60 + (p[2] || 0) / 3600);
  }
  // Pointing in degrees: RA/DEC in degrees, or OBJCTRA (hours) and OBJCTDEC as "hh mm ss" / "dd mm ss".
  function headerCoord(kw, deg, sexa, hours) {
    var v = kw[deg];
    if (v !== undefined && v !== "" && !/[\s:]/.test(String(v).trim()) && isFinite(parseFloat(v))) return parseFloat(v);
    if (kw[sexa]) { var x = sexagesimal(kw[sexa]); return x === null ? null : x * (hours ? 15 : 1); }
    return null;
  }
  function angularSep(ra1, dec1, ra2, dec2) {
    var r = Math.PI / 180, c = Math.sin(dec1 * r) * Math.sin(dec2 * r) + Math.cos(dec1 * r) * Math.cos(dec2 * r) * Math.cos((ra1 - ra2) * r);
    return Math.acos(Math.max(-1, Math.min(1, c))) / r;
  }
  // [long side, short side] of the field in degrees, from FOCALLEN, XPIXSZ (binned already in ASIAIR and NINA headers)
  // and NAXIS1/2.
  function fieldDeg(kw) {
    var fl = parseFloat(kw.FOCALLEN), px = parseFloat(kw.XPIXSZ), w = parseFloat(kw.NAXIS1), h = parseFloat(kw.NAXIS2);
    if (!(fl > 0 && px > 0 && w > 0 && h > 0)) return null;
    var scale = 206.265 * px / fl / 3600;
    return [Math.max(w, h) * scale, Math.min(w, h) * scale];
  }
  // Fraction of a panel's area two panels share, from their pointings: the field's long side along RA, the camera
  // angle unknown. A first look only: the join measures it again (mosaic_level, G10).
  function overlapEstimate(a, b, field) {
    if (!field || a.ra === null || b.ra === null) return null;
    var dec = (a.dec + b.dec) / 2 * Math.PI / 180, dra = ((b.ra - a.ra + 540) % 360) - 180;
    return Math.max(0, 1 - Math.abs(dra * Math.cos(dec)) / field[0]) * Math.max(0, 1 - Math.abs(b.dec - a.dec) / field[1]);
  }
  function panelOrder(id) {
    var m = /^(\d+)-(\d+)$/.exec(id);
    return m ? (+m[1]) * 1000 + (+m[2]) : +String(id).replace(/\D/g, "") || 0;
  }
  function shellQuote(s) { return "'" + String(s).replace(/'/g, "'\\''") + "'"; }

  def("mosaic_panels",
    "Mosaic, Stage 1: finds the panels of a mosaic among local lights (a Nebulis download or the user's folders), from the OBJECT keyword and the file names (ASIAIR <target>_<row>-<col>, NINA <target> Panel <n>), else by clustering the RA/DEC pointings. Reports per panel the lights, nights, hours per filter and the pointing, the overlaps estimated from the pointings, and warnings (no or little overlap, a filter missing on a panel, integration differing more than twice). Saves panels.json. With link, also builds a WBPP input of symbolic links (macOS, Linux) where each light sits in lights/<night>/<filter>/PANEL_<id>/, so run_wbpp stacks one master per filter and panel. Reads keywords only; never changes the user's files. Large folders: async.",
    { type: "object", properties: {
        folders: { type: "array", items: { type: "string" }, description: "Absolute folders of lights, searched with their subfolders (calibration frames there are skipped)." },
        object: { type: "string", description: "The object, for {state}/work/<OBJECT>/ (default: from the panels' names)." },
        reject: { type: "array", items: { type: "string" }, description: "Lights to leave out (Stage 2 or 4b exclusions): absolute paths or file names." },
        by_pointing: { type: "boolean", description: "Group by the pointings even when the names carry panels." },
        link: { type: "boolean", description: "Build the WBPP input of links in {state}/work/<OBJECT>/wbpp_input/ (default false)." },
        replace: { type: "boolean", description: "With link: remove an earlier wbpp_input of links first." } },
      required: ["folders"] },
    function (a, env) {
      var files = [];
      function walk(dir, depth) {
        if (depth > 8) return;
        var ff = new FileFind, subs = [];
        if (ff.begin(dir + "/*")) {
          do {
            if (ff.name === "." || ff.name === "..") continue;
            if (ff.isDirectory) subs.push(dir + "/" + ff.name);
            else if (/\.(fits?|fts|xisf)$/i.test(ff.name)) files.push(dir + "/" + ff.name);
          } while (ff.next());
          ff.end();
        }
        subs.sort().forEach(function (s) { walk(s, depth + 1); });
      }
      (a.folders || []).forEach(function (d) {
        if (!isAbsolute(d) || !File.directoryExists(d)) throw new Error("not an absolute folder that exists: " + d);
        walk(normalize(d), 0);
      });
      var rejected = {};
      (a.reject || []).forEach(function (r) { rejected[isAbsolute(r) ? normalize(r) : String(r)] = true; });
      var frames = [], unread = 0, field = null;
      files.forEach(function (path, i) {
        if (rejected[path] || rejected[baseOf(path)]) return;
        if (i % 50 === 0 && typeof mcpProgress === "function") mcpProgress("keywords " + i + " / " + files.length);
        var kw = null;
        try { kw = fileKeywords(path); } catch (e) {}
        if (!kw) { unread++; return; }
        var type = frameType(kw, path);
        if (type !== "light" && type !== "light?") return;
        var po = panelOf(kw.OBJECT, baseOf(path)), date = String(kw["DATE-OBS"] || kw["DATE-LOC"] || ""), night = "";
        var ms = Date.parse(date);
        if (!isNaN(ms)) night = new Date(ms - 12 * 3600000).toISOString().substring(0, 10);
        if (!field) field = fieldDeg(kw);
        frames.push({ path: path, base: po[0], panel: po[1], filter: kw.FILTER || "none", night: night || "unknown",
                      exposure: parseFloat(kw.EXPTIME || kw.EXPOSURE || "0") || 0,
                      ra: headerCoord(kw, "RA", "OBJCTRA", true), dec: headerCoord(kw, "DEC", "OBJCTDEC", false) });
      });
      if (!frames.length) return { isError: true, text: "No light found in " + (a.folders || []).join(", ") + (unread ? " (" + unread + " files unread)" : "") + "." };
      var named = frames.some(function (f) { return f.panel; }), source = named && !a.by_pointing ? "names" : "pointing";
      if (source === "pointing") {
        var radius = field ? field[1] * 0.25 : 0.25, centres = [];
        frames.forEach(function (f) {
          f.panel = null;
          if (f.ra === null || f.dec === null) return;
          for (var k = 0; k < centres.length; ++k)
            if (angularSep(f.ra, f.dec, centres[k][0], centres[k][1]) <= radius) { f.panel = "P" + (k + 1); return; }
          centres.push([f.ra, f.dec]); f.panel = "P" + centres.length;
        });
      }
      var byId = {};
      frames.forEach(function (f) {
        var id = f.panel || "P1", p = byId[id] || (byId[id] = { id: id, lights: 0, filters: {}, nights: {}, ras: [], decs: [] });
        p.lights++;
        var fl = p.filters[f.filter] || (p.filters[f.filter] = { lights: 0, seconds: 0 });
        fl.lights++; fl.seconds += f.exposure;
        p.nights[f.night] = true;
        if (f.ra !== null && f.dec !== null) { p.ras.push(f.ra); p.decs.push(f.dec); }
      });
      function median(v) { v = v.slice().sort(function (x, y) { return x - y; }); return v.length ? v[v.length >> 1] : null; }
      var panels = Object.keys(byId).sort(function (x, y) { return panelOrder(x) - panelOrder(y); }).map(function (id) {
        var p = byId[id], m = /^(\d+)-(\d+)$/.exec(id), filters = {};
        Object.keys(p.filters).sort().forEach(function (k) { filters[k] = { lights: p.filters[k].lights, hours: +(p.filters[k].seconds / 3600).toFixed(2) }; });
        return { id: id, row: m ? +m[1] : null, col: m ? +m[2] : null, lights: p.lights, nights: Object.keys(p.nights).sort(), filters: filters,
                 ra: median(p.ras), dec: median(p.decs) };
      });
      var pairs = [], warnings = [], mosaic = panels.length > 1;
      for (var i = 0; i < panels.length; ++i)
        for (var j = i + 1; j < panels.length; ++j) {
          var ov = overlapEstimate(panels[i], panels[j], field);
          if (ov) pairs.push({ a: panels[i].id, b: panels[j].id, overlap: +ov.toFixed(3) });
        }
      var layout = null;
      if (mosaic) {
        panels.forEach(function (p) {
          var near = pairs.filter(function (x) { return x.a === p.id || x.b === p.id; }).map(function (x) { return x.overlap; });
          if (field && !near.length) warnings.push("panel " + p.id + ": no overlap with any other panel, from the pointings (it cannot be joined)");
          else if (near.length && Math.max.apply(null, near) < 0.1) warnings.push("panel " + p.id + ": about " + Math.round(100 * Math.max.apply(null, near)) + " % overlap at best, from the pointings (10 % or more joins well)");
        });
        var allFilters = {};
        panels.forEach(function (p) { Object.keys(p.filters).forEach(function (k) { allFilters[k] = true; }); });
        Object.keys(allFilters).sort().forEach(function (fl) {
          var missing = [], present = [];
          panels.forEach(function (p) { var h = p.filters[fl] ? p.filters[fl].hours : 0; if (h) present.push(h); else missing.push(p.id); });
          if (missing.length) warnings.push(fl + ": no light on panel(s) " + missing.join(", "));
          if (present.length && Math.max.apply(null, present) > 2 * Math.min.apply(null, present))
            warnings.push(fl + ": " + Math.min.apply(null, present) + " h to " + Math.max.apply(null, present) + " h per panel: the noise will step across the mosaic");
        });
        var rows = panels.map(function (p) { return p.row || 0; }), cols = panels.map(function (p) { return p.col || 0; });
        if (Math.min.apply(null, rows) > 0 && Math.min.apply(null, cols) > 0) layout = Math.max.apply(null, rows) + "x" + Math.max.apply(null, cols);
      }
      var base = null;
      frames.some(function (f) { if (f.base) { base = f.base; return true; } return false; });
      var object = given(a, "object") ? a.object : (base || "mosaic"), dir = objectDir(env, object);
      var result = { mosaic: mosaic, source: source, layout: layout, object: base, lights: frames.length, unread: unread,
                     field_deg: field ? [+field[0].toFixed(3), +field[1].toFixed(3)] : null, panels: panels, pairs: pairs, warnings: warnings };
      writeJSON(dir + "/panels.json", result);
      var text = !mosaic ? "Not a mosaic: one field (" + frames.length + " lights)." :
        "Mosaic: " + panels.length + " panels" + (layout ? ", " + layout + " grid" : "") + ", panels from the " + source + ".";
      if (mosaic && a.link) {
        if (!File.exists("/bin/ln")) return { isError: true, text: text + " Links need /bin/ln (macOS, Linux)." };
        var dest = dir + "/wbpp_input";
        if (File.directoryExists(dest) && !a.replace)
          return { isError: true, text: text + " " + dest + " exists already (an earlier WBPP input of links): pass replace true to build it again." };
        var lines = ["set -e"], taken = {}, made = {};
        if (File.directoryExists(dest) && inside(dest, env.state)) lines.push("rm -rf " + shellQuote(dest));
        frames.forEach(function (f) {
          var sub = dest + "/lights/" + f.night.replace(/[^A-Za-z0-9_+.-]/g, "_") + "/" + String(f.filter).replace(/[^A-Za-z0-9_+.-]/g, "_") + "/PANEL_" + (f.panel || "P1");
          var name = baseOf(f.path), rel = sub + "/" + name, n = 1;
          while (taken[rel]) { n++; rel = sub + "/" + name.replace(/(\.[^.]+)$/, "_" + n + "$1"); }
          taken[rel] = true;
          if (!made[sub]) { lines.push("mkdir -p " + shellQuote(sub)); made[sub] = true; }
          lines.push("ln -s " + shellQuote(f.path) + " " + shellQuote(rel));
        });
        var script = env.scratch + "/mosaic_links.sh";
        ensureDirectory(env.scratch);
        File.writeTextFile(script, lines.join("\n") + "\n");
        var code = ExternalProcess.execute("/bin/sh", [script]);
        if (code !== 0) return { isError: true, text: text + " Building the links failed (exit code " + code + "); the script is " + script + "." };
        result.wbpp_input = dest;
        writeJSON(dir + "/panels.json", result);
        text += " WBPP input of links: " + dest + ". Run run_wbpp with input_dirs [" + dest + ", <the calibration folders>], keywords [{name: \"PANEL\", mode: \"post\"}], reference \"auto_by_keyword\" and reference_keyword \"PANEL\": one master per filter and panel.";
      }
      return { text: text + "\n" + bounded(result, dir + "/panels.json", 8000).text };
    });

  var INTERPOLATIONS = ["Auto", "NearestNeighbor", "Bilinear", "BicubicSpline", "BicubicBSpline", "Lanczos3", "Lanczos4", "Lanczos5",
                        "MitchellNetravaliFilter", "CatmullRomSplineFilter", "CubicBSplineFilter"];

  // Ported from pixinsight-connector 2.5.6 (src/tools/reproject.mjs), MIT License, Copyright (c) 2026 Min Xie.
  def("reproject_to_reference",
    "Resample a plate-solved view onto the pixel grid of another plate-solved view through the two astrometric solutions (PixInsight's astrometric reprojection, one interpolation, no registration model). The result is a new 32-bit view with the reference's size and solution, zero outside the source's footprint; the source is not changed. For a mosaic: each panel onto mosaic_canvas. Also a master from another telescope or session onto a reference grid. Reports whether the result is empty (the fields do not overlap). Large images: async.",
    { type: "object", properties: {
        view_id: { type: "string", description: "The source (needs an astrometric solution: solve_image)." },
        reference_id: { type: "string", description: "The view whose size and solution the result takes (needs a solution)." },
        output_id: { type: "string", description: "The result's view id (default <view_id>_r)." },
        interpolation: { type: "string", enum: INTERPOLATIONS, description: "Default Lanczos3." },
        clamp: { type: "number", description: "Clamping threshold of the Lanczos and bicubic interpolations, 0 to 1 (default 0.3)." } },
      required: ["view_id", "reference_id"] },
    function (a) {
      var src = viewWindow(a.view_id), ref = viewWindow(a.reference_id);
      if (!src.hasAstrometricSolution) throw new Error(a.view_id + " has no astrometric solution: run solve_image on it first");
      if (!ref.hasAstrometricSolution) throw new Error(a.reference_id + " has no astrometric solution: run solve_image on it first");
      var outId = given(a, "output_id") ? String(a.output_id) : a.view_id + "_r";
      newImageFrom(null, outId);
      var interp = given(a, "interpolation") ? String(a.interpolation) : "Lanczos3", clamp = num(a.clamp, 0.3, "clamp");
      if (INTERPOLATIONS.indexOf(interp) < 0 || InterpolationAlgorithm[interp] === undefined) throw new Error("interpolation: one of " + INTERPOLATIONS.join(", "));
      if (!(clamp >= 0 && clamp <= 1)) throw new Error("clamp: from 0 to 1");
      if (typeof mcpProgress === "function") mcpProgress("reprojecting " + a.view_id + " onto " + a.reference_id);
      var t0 = Date.now(), si = src.mainView.image, ri = ref.mainView.image;
      si.interpolation = InterpolationAlgorithm[interp];
      si.interpolationClamping = clamp;
      var out = new ImageWindow(ri.width, ri.height, si.numberOfChannels, 32, true, si.isColor, outId);
      try {
        out.mainView.beginProcess(UndoFlag.NoSwapFile);
        out.keywords = src.keywords;
        out.copyAstrometricSolution(ref);
        out.regenerateAstrometricSolution();
        out.mainView.image.interpolationQuality = 1;
        out.astrometricReprojection(src);
        out.mainView.endProcess();
      } catch (e) {
        out.forceClose();
        throw e;
      }
      out.show();
      var empty = out.mainView.image.maximum() === 0;
      return { isError: empty, text: "Reprojected " + a.view_id + " onto " + a.reference_id + "'s grid as " + outId + ": " + ri.width + "x" + ri.height + ", " +
               si.numberOfChannels + " channel(s), " + interp + " (clamp " + clamp + "), " + ((Date.now() - t0) / 1000).toFixed(1) + " s. Astrometric solution: " +
               (out.hasAstrometricSolution ? "the reference's" : "MISSING") + "." + (empty ? " The result is empty: the two fields do not overlap; check the source's solution." : "") };
    });

  def("mosaic_canvas",
    "Mosaic, Stage 7b step 1: the canvas every panel is reprojected onto. Copies the central panel (with its astrometric solution) to canvas_id, grows it so that every listed panel fits plus margin pixels, and sets it to 0; its solution follows. Build it once, from the deepest filter, and use it for every filter so the joined masters share one grid. Every panel needs a solution (solve_image); the central one without a distortion model (solve_image with distortion false), since the canvas extends it.",
    { type: "object", properties: {
        central_id: { type: "string", description: "The central panel's master: the one that overlaps the most others (panels.json), or the user's choice." },
        panel_ids: { type: "array", items: { type: "string" }, description: "Every panel's master of this filter, the central one included." },
        canvas_id: { type: "string", description: "Default mosaic_canvas." },
        margin: { type: "integer", description: "Pixels added on each side (default 16)." } },
      required: ["central_id", "panel_ids"] },
    function (a) {
      var src = viewWindow(a.central_id);
      if (!src.hasAstrometricSolution) throw new Error(a.central_id + " has no astrometric solution: run solve_image on it first");
      var unsolved = (a.panel_ids || []).filter(function (id) { return !viewWindow(id).hasAstrometricSolution; });
      if (unsolved.length) throw new Error("no astrometric solution on " + unsolved.join(", ") + ": run solve_image on each panel first");
      var cid = given(a, "canvas_id") ? String(a.canvas_id) : "mosaic_canvas";
      newImageFrom(null, cid);
      var c = copyWindow(src, cid);
      c.show();
      var r = mosaicCanvas(cid, a.panel_ids, given(a, "margin") ? int(a.margin, 16, "margin") : 16);
      if (!r.solved)
        return { isError: true, text: "Canvas " + cid + " (" + r.width + "x" + r.height + ") lost its astrometric solution when it was extended: " + a.central_id +
                 "'s solution has a distortion model, which cannot reach beyond the image. Solve " + a.central_id + " again with solve_image and distortion false, then run mosaic_canvas again." };
      var big = Math.max(r.width, r.height) > 20000;
      return { text: "Canvas " + cid + ": " + r.width + "x" + r.height + " px (margins left " + r.margins.left + ", top " + r.margins.top + ", right " + r.margins.right +
               ", bottom " + r.margins.bottom + "), astrometric solution " + (r.solved ? "kept" : "LOST") + "." +
               (big ? " Above 20 000 px on a side: memory and time grow fast; ask the user before reprojecting." : "") +
               " Next: reproject_to_reference of each panel onto " + cid + "." };
    });

  function fitSummary(f) {
    if (!f) return null;
    return f.channels.map(function (c) {
      return c.error ? { channel: c.channel, error: c.error, samples: c.samples } :
        { channel: c.channel, slope: +c.slope.toFixed(4), offset: +c.offset.toFixed(6), levelBefore: +c.levelBefore.toFixed(2), levelAfter: +c.levelAfter.toFixed(2), used: c.used, stars: c.stars };
    });
  }

  def("mosaic_level",
    "Mosaic, Stage 7b step 3, gates G10 and G11: brings the reprojected panels (the _r views, all on one canvas) to the level of the reference panel. Panels are taken in the order of their overlaps; each is fitted onto those already done where they overlap (a Deming regression per channel: both sides noisy, stars and the brightest core left out), the fit is applied inside its footprint, then checked. dry_run only fits and reports: run it first, a slope outside 0.8-1.25 or a large offset means clouds or a gradient left in a panel (fix that panel, do not force the match). G10: each panel overlaps one done before by at least 10 %. G11: after levelling, the difference left is at most 0.5 noise and |slope - 1| at most 0.02. Large images: async.",
    { type: "object", properties: {
        view_ids: { type: "array", items: { type: "string" }, description: "Every reprojected panel of this filter, the reference included." },
        reference_id: { type: "string", description: "The central panel's _r view: the level the others take." },
        dry_run: { type: "boolean", description: "Fit and report without changing the views." } },
      required: ["view_ids", "reference_id"] },
    function (a, env) {
      (a.view_ids || []).forEach(viewWindow);
      if ((a.view_ids || []).indexOf(a.reference_id) < 0) throw new Error("reference_id must be one of view_ids");
      var dry = a.dry_run === true, r = matchPanels(a.view_ids, a.reference_id, dry);
      var overlaps = r.overlaps ? r.overlaps.pairs.map(function (p) { return { a: p.a, b: p.b, fraction: +p.fraction.toFixed(3) }; }) : [];
      if (r.error) return { isError: true, text: "G10 FAIL: " + r.error + "\n" + JSON.stringify({ overlaps: overlaps }, null, 1) };
      var thin = r.steps.filter(function (s) { return s.overlap < 0.1; }).map(function (s) { return s.id + " (" + Math.round(100 * s.overlap) + " %)"; });
      var steps = r.steps.map(function (s) { return { id: s.id, overlap: +s.overlap.toFixed(3), fit: fitSummary(s.fit), check: fitSummary(s.check), pass: s.pass }; });
      var res = { reference: r.reference, order: r.order, dry_run: dry, G10: thin.length ? "FAIL: " + thin.join(", ") + " under 10 %" : "PASS",
                  G11: dry ? "not measured (dry run)" : (r.gate === "pass" ? "PASS" : "FAIL"), steps: steps, overlaps: overlaps };
      var file = writeJSON(env.scratch + "/mosaic_level.json", res);
      return bounded(res, file, 9000);
    });

  def("mosaic_merge",
    "Mosaic, Stage 7b step 4: joins the levelled panels of one filter with GradientMergeMosaic. Saves each _r view to {state}/work/<OBJECT>/mosaic/, runs GradientMergeMosaic on those files (it joins in the gradient domain), brings the result back to the reference panel's level (its absolute level is arbitrary), copies the canvas's astrometric solution to it and names it output_id. Then check every seam at 1:1 (save_preview) and the astrometry (G12). Large mosaics: async.",
    { type: "object", properties: {
        view_ids: { type: "array", items: { type: "string" }, description: "The levelled _r views of this filter (mosaic_level), in the order to stack (Overlay: the last one on top)." },
        reference_id: { type: "string", description: "The reference panel's _r view (the level the result takes)." },
        output_id: { type: "string", description: "The joined view's id: the filter's name (D1, D2, RGB, Ha...), so the later stages read it as for a single field." },
        object: { type: "string", description: "The object, for the working files." },
        canvas_id: { type: "string", description: "Default mosaic_canvas." },
        type: { type: "string", enum: ["average", "overlay"], description: "Default average." },
        feather_radius: { type: "integer", description: "Feathering of the seams, 10 to 30 (default 20)." },
        shrink_count: { type: "integer", description: "Pixels taken off each panel's border (default 1)." } },
      required: ["view_ids", "reference_id", "output_id", "object"] },
    function (a, env) {
      if (!hasProcess("GradientMergeMosaic")) throw new Error("GradientMergeMosaic is not installed in this PixInsight");
      var canvas = viewWindow(given(a, "canvas_id") ? a.canvas_id : "mosaic_canvas"), outId = String(a.output_id);
      viewWindow(a.reference_id);
      if ((a.view_ids || []).length < 2) throw new Error("view_ids: two panels or more");
      newImageFrom(null, outId);
      var dir = objectDir(env, a.object) + "/mosaic";
      ensureDirectory(dir);
      var files = a.view_ids.map(function (id) {
        var w = viewWindow(id), p = dir + "/" + id + ".xisf";
        if (typeof mcpProgress === "function") mcpProgress("saving " + id);
        if (File.exists(p)) File.remove(p);
        var F = new FileFormat(".xisf", false, true), f = new FileFormatInstance(F);
        if (!f.create(p, "")) throw new Error("cannot write " + p);
        try {
          f.keywords = w.keywords;
          if (!f.writeImage(w.mainView.image)) throw new Error("cannot write " + p);
        } finally { f.close(); }
        return p;
      });
      var before = {};
      ImageWindow.windows.forEach(function (w) { before[w.mainView.id] = true; });
      var P = new GradientMergeMosaic;
      P.targetFrames = files.map(function (f) { return [true, f]; });
      P.type = a.type === "overlay" ? 0 : 1;
      P.nShrinkCount = given(a, "shrink_count") ? int(a.shrink_count, 1, "shrink_count") : 1;
      P.nFeatherRadius = given(a, "feather_radius") ? int(a.feather_radius, 20, "feather_radius") : 20;
      P.blackPoint = 0;
      P.generateMask = false;
      if (typeof mcpProgress === "function") mcpProgress("GradientMergeMosaic on " + files.length + " panels");
      if (!P.executeGlobal()) throw new Error("GradientMergeMosaic did not run (see the Process Console)");
      var made = ImageWindow.windows.filter(function (w) { return !before[w.mainView.id]; });
      if (!made.length) throw new Error("GradientMergeMosaic made no image (see the Process Console)");
      var m = made[0];
      var fit = overlapFit([a.reference_id], m.mainView.id);
      applyLevel(m.mainView.id, fit);
      var ci = canvas.mainView.image, mi = m.mainView.image, solved = false;
      if (ci.width === mi.width && ci.height === mi.height && canvas.hasAstrometricSolution) { m.copyAstrometricSolution(canvas); solved = m.hasAstrometricSolution; }
      m.mainView.id = outId;
      m.show();
      return { text: "Joined " + files.length + " panels into " + outId + " (" + mi.width + "x" + mi.height + ", GradientMergeMosaic " + (a.type === "overlay" ? "Overlay" : "Average") +
               ", feather " + P.nFeatherRadius + "), levelled on " + a.reference_id + " (" + JSON.stringify(fitSummary(fit)) + "). Astrometric solution: " +
               (solved ? "the canvas's" : "MISSING (the result's size differs from the canvas)") + ". Panel files: " + dir + ". Next: 1:1 crops of every seam with save_preview, then G12." };
    });

  def("subframe_selector",
    "Measure light frames on disk (PixInsight's ImageAnalysis, as WBPP measures them): per file FWHM (px), eccentricity, stars, noise, SNR, PSF signal weight and median, with the median and spread of each over the set, and the frames that stand out. For a session without Nebulis's Frame Analysis (stage 4b). The whole table goes to {state}/work/<OBJECT>/subframes.json with object. Many files: async.",
    { type: "object", properties: {
        files: { type: "array", items: { type: "string" }, description: "Absolute paths of calibrated or raw lights." },
        object: { type: "string", description: "The object, to save the table (optional)." } },
      required: ["files"] },
    function (a, env) {
      var missing = a.files.filter(function (f) { return !File.exists(f); });
      if (missing.length) throw new Error("not found: " + missing.slice(0, 5).join(", "));
      if (!hasProcess("ImageAnalysis")) throw new Error("ImageAnalysis is not in this PixInsight (1.9.6 or later)");
      var IA = new ImageAnalysis, C = ImageAnalysis;
      IA.task = C.Task_Measure; IA.onError = C.OnError_Continue; IA.fileCache = true; IA.extendedMeasurements = false;
      IA.frames = a.files.map(function (f) { return [true, f, "", ""]; });
      if (typeof mcpProgress === "function") mcpProgress("measuring " + a.files.length + " frames");
      if (!IA.executeGlobal()) throw new Error("ImageAnalysis did not run (see the Process Console)");
      var M = IA.measurements, rows = [];
      for (var i = 0; i < M.length; ++i) {
        var r = M[i];
        rows.push({ file: r[C.measurements_measurementPath], fwhm: r[C.measurements_measurementFWHMpx], eccentricity: r[C.measurements_measurementEccentricity],
                    stars: r[C.measurements_measurementStars], noise: r[C.measurements_measurementNoise], snr: r[C.measurements_measurementSNR],
                    psfSignalWeight: r[C.measurements_measurementPSFSignalWeight], median: r[C.measurements_measurementMedian] });
      }
      var keys = ["fwhm", "eccentricity", "stars", "noise", "snr", "psfSignalWeight", "median"], summary = {}, outliers = [];
      keys.forEach(function (k) {
        var v = rows.map(function (r) { return r[k]; }).filter(isFinite).sort(function (p, q) { return p - q; });
        if (!v.length) return;
        var med = v[v.length >> 1], mad = v.map(function (x) { return Math.abs(x - med); }).sort(function (p, q) { return p - q; })[v.length >> 1];
        summary[k] = { median: med, sigma: 1.4826 * mad, min: v[0], max: v[v.length - 1] };
      });
      rows.forEach(function (r) {
        var why = [];
        if (summary.fwhm && r.fwhm > summary.fwhm.median + 3 * summary.fwhm.sigma) why.push("FWHM");
        if (summary.eccentricity && r.eccentricity > summary.eccentricity.median + 3 * summary.eccentricity.sigma) why.push("eccentricity");
        if (summary.stars && r.stars < summary.stars.median - 3 * summary.stars.sigma) why.push("few stars");
        if (summary.median && r.median > summary.median.median + 3 * summary.median.sigma) why.push("bright background");
        if (why.length) outliers.push({ file: r.file, why: why, fwhm: r.fwhm, eccentricity: r.eccentricity, stars: r.stars });
      });
      var file = given(a, "object") ? writeJSON(objectDir(env, a.object) + "/subframes.json", rows) : writeJSON(env.scratch + "/subframes.json", rows);
      return bounded({ measured: rows.length, of: a.files.length, summary: summary, outliers: outliers }, file);
    });


  // ---------------------------------------------------------------- changes in Nebulis (each call approved by the user)

  def("nebulis_review",
    "Record keep or reject decisions on subs in the user's Nebulis library (admin key), the same decision as in the web app: [{ frame, keep: true | false | null }], frame being the library path or the localPath of a downloaded file (from nebulis_analysis), null giving the frame back to its grade. The user approves the list in the panel before it is sent; propose it first.",
    { type: "object", properties: {
        object: { type: "string", description: "The object." },
        decisions: { type: "array", items: { type: "object", properties: { frame: { type: "string" }, keep: { type: ["boolean", "null"] } }, required: ["frame", "keep"] } },
        dest: { type: "string", description: "The download folder, when frames are given by localPath." } },
      required: ["object", "decisions"] },
    function (a, env) {
      var api = nebulis(env);
      return nebulisCall(function () {
        var r = api.review(a.object, a.decisions, given(a, "dest") ? { dest: a.dest } : {});
        return jsonText(r);
      });
    });

  // The processing notes a picture carries in Nebulis: the module puts them in args.notes before the user's approval,
  // from the agent's history or built from the object's state (processing_notes).
  var OLD_CONNECTOR_NOTES = "The installed Nebulis connector cannot send processing notes, so Nebulis shows the view's own PixInsight history: update the Nebulis connector (PixInsight > Resources > Updates) for the full processing to reach Nebulis.";

  def("nebulis_publish",
    "Send a finished PixInsight view to the user's Nebulis library as a processed image of the object (admin key), always as a job. format jpeg (default) or tiff (16-bit); nights files it under them; mark_processed marks those nights processed. Check nebulis_object's images first so it is not sent twice. The picture carries its own processing notes, one step a line: built from the object's state for this view (see processing_notes) when history is not given and the object's publish_language is English; history (in the publish_language, one step a line) replaces them for this publication. title in the object's publish_language (ask the user first when it is not set and the conversation is not in English). The user approves it, notes included, in the panel; the result's history is the text sent.",
    { type: "object", properties: {
        view_id: { type: "string" }, object: { type: "string" },
        title: { type: "string" }, nights: { type: "array", items: { type: "string" }, description: "YYYY-MM-DD." },
        format: { type: "string", enum: ["jpeg", "tiff"] }, mark_processed: { type: "boolean" },
        history: { type: "string", description: "The processing notes, one step a line (\"Deconvolution: BlurXTerminator (stellar 0.5, non-stellar 0.5)\"), when processing_notes' lines need translating or completing. Never a path, a site, a coordinate or the panel's name." } },
      required: ["view_id", "object", "title"] },
    function (a, env) {
      viewWindow(a.view_id);
      var api = nebulis(env);
      return nebulisCall(function () {
        var f = nebulisFeatures(), notes = typeof a.notes === "string" ? a.notes : (typeof a.history === "string" ? a.history : "");
        var o = { title: String(a.title) };
        if (given(a, "nights")) o.nights = a.nights;
        if (given(a, "format")) o.format = a.format;
        if (given(a, "mark_processed")) o.markProcessed = !!a.mark_processed;
        if (f.publishNotes && notes) o.notes = notes;
        var r = api.publish(a.view_id, a.object, nebulisHooks(o));
        if (r && typeof r === "object") {
          if (!f.publishNotes) r.notes_not_sent = OLD_CONNECTOR_NOTES;
          else if (!notes) r.notes_not_sent = "No processing notes were sent (no state for " + a.object + "): Nebulis shows the view's own history. nebulis_set_notes can replace it.";
          else if (r.history === undefined) r.history = notes;
        }
        return jsonText(r);
      });
    });

  def("nebulis_set_notes",
    "Replace the processing notes of a picture already published in Nebulis (admin key): for a picture whose notes are empty or a short PixInsight history (they begin with \"Processed in PixInsight:\"). image_id: an id from nebulis_object's images (the picture of this processing). notes: one step a line, in the object's publish_language; without notes, the module builds them from the object's state (as processing_notes, view_id choosing the palette) when that language is English. The object's other pictures are left alone. Needs a Nebulis connector with setNotes (check_environment's nebulis.features). The user approves it in the panel.",
    { type: "object", properties: {
        object: { type: "string" }, image_id: { type: "string", description: "The picture, from nebulis_object's images." },
        notes: { type: "string", description: "The processing, one step a line (default: built from the object's state)." },
        view_id: { type: "string", description: "The view that was published, when notes are built (its palette)." } },
      required: ["object", "image_id"] },
    function (a, env) {
      var api = nebulis(env);
      if (!nebulisFeatures().setNotes)
        return { isError: true, text: "The installed Nebulis connector cannot replace a picture's notes (no NebulisAPI.setNotes): update the Nebulis connector (PixInsight > Resources > Updates)." };
      var notes = typeof a.notes === "string" ? a.notes : "";
      if (!notes) return { isError: true, text: "notes: none given and none could be built (no state for " + a.object + ", see processing_notes)." };
      return nebulisCall(function () {
        var r = api.setNotes(a.object, String(a.image_id), notes);
        return jsonText(r && typeof r === "object" ? r : { image_id: a.image_id, notes: notes, result: r });
      });
    });

  def("nebulis_upload_project",
    "Store a project archive (.zip from archive_project, .xpsm or .pxiproject) under the object's Project archives in Nebulis (admin key), always as a job; large files go in parts, a stopped upload resumes when the same call runs again. Only files under the panel's output or working folder. Check nebulis_object's projects first. title and notes in the object's publish_language. The user approves it in the panel.",
    { type: "object", properties: {
        path: { type: "string" }, object: { type: "string" }, title: { type: "string" },
        notes: { type: "string", description: "Default (English): Processed in PixInsight." } },
      required: ["path", "object", "title"] },
    function (a, env) {
      var path = resolveWritable(a.path, env, "path");
      if (!File.exists(path)) return { isError: true, text: "not found: " + path };
      var api = nebulis(env);
      return nebulisCall(function () {
        var o = { title: String(a.title), notes: a.notes || "Processed in PixInsight",
                  software: "PixInsight " + CoreApplication.versionMajor + "." + CoreApplication.versionMinor + "." + CoreApplication.versionRelease };
        return jsonText(api.uploadProject(path, a.object, nebulisHooks(o)));
      });
    });

  // ---------------------------------------------------------------- reading the panel's own files

  def("read_text",
    "Read a text file under the panel's output or working folder (a WBPP log, a JSON the tools saved, process icons): the whole file up to max_chars, its last tail lines, or only the lines that match grep (a regular expression, case ignored), with their line numbers.",
    { type: "object", properties: {
        path: { type: "string", description: "Absolute, or relative to the output folder." },
        grep: { type: "string" }, tail: { type: "integer" },
        max_chars: { type: "integer", description: "Default 20000, at most 100000." } },
      required: ["path"] },
    function (a, env) {
      var path = resolveWritable(a.path, env, "path");
      if (!File.exists(path)) return { isError: true, text: "not found: " + path };
      var text = File.readTextFile(path), max = Math.min(100000, int(a.max_chars, 20000, "max_chars"));
      if (given(a, "grep")) {
        var re = new RegExp(String(a.grep), "i"), out = [];
        text.split(/\r?\n/).forEach(function (l, i) { if (re.test(l)) out.push((i + 1) + ": " + l); });
        text = out.length ? out.join("\n") : "(no line matches)";
      } else if (given(a, "tail")) {
        var lines = text.split(/\r?\n/);
        text = lines.slice(Math.max(0, lines.length - int(a.tail, 100, "tail"))).join("\n");
      }
      return { text: text.length > max ? text.substring(0, max) + "\n... (cut at " + max + " characters)" : text };
    });
  // ---------------------------------------------------------------- self test

  def("astroagent_selftest",
    "Check the Astroagent tools in this PixInsight: makes a small synthetic image, runs the base tools on it, closes everything it made and reports each step. Changes nothing else.",
    { type: "object", properties: {} },
    function (a, env) {
      var steps = [], id = "__aa_selftest", made = [id, id + "_clone", id + "_pm", id + "_r", id + "_g", id + "_b", id + "_rgb", id + "_mask"];
      function step(name, f) {
        try { var r = f(); steps.push({ step: name, ok: !(r && r.isError), text: r && r.text ? String(r.text).substring(0, 160) : "" }); }
        catch (e) { steps.push({ step: name, ok: false, text: String(e && e.message ? e.message : e) }); }
      }
      try {
        var w = new ImageWindow(256, 192, 3, 32, true, true, id);
        var v = w.mainView;
        v.beginProcess();
        var im = v.image;
        for (var c = 0; c < 3; c++) for (var y = 0; y < 192; y++) for (var x = 0; x < 256; x++)
          im.setSample(0.01 + 0.002 * c + 0.00005 * x + ((x * 7 + y * 13 + c) % 17) * 0.0004, x, y, c);
        v.endProcess();
        step("get_image_stats", function () { return TOOLS.get_image_stats.run({ view_id: id }, env); });
        step("clone_image", function () { return TOOLS.clone_image.run({ source_id: id, clone_id: id + "_clone" }, env); });
        step("robust_median_stretch", function () { return TOOLS.robust_median_stretch.run({ view_id: id, target_median: 0.2, black_point_sigma: 2.8, linked: true }, env); });
        step("median after stretch", function () { var s = stats(id); return { isError: Math.abs(s.median - 0.2) > 0.02, text: "median " + s.median.toFixed(4) }; });
        step("restore_from_clone", function () { return TOOLS.restore_from_clone.run({ target_id: id, clone_id: id + "_clone" }, env); });
        step("auto STF (linear view)", function () {
          v.stf = identityStf();
          refreshDisplays("run_curves", { view_id: id }, openIds(), false);
          return { isError: isIdentityStf(v.stf) || displayOf(v) !== "auto", text: "m " + v.stf[0][0].toFixed(4) + ", c0 " + v.stf[0][1].toFixed(5) };
        });
        step("set_stf", function () { return TOOLS.set_stf.run({ view_id: id, linked: false }, env); });
        step("set_stf none", function () { var r = TOOLS.set_stf.run({ view_id: id, mode: "none" }, env); return { isError: r.isError || !isIdentityStf(v.stf), text: r.text }; });
        step("save_preview", function () { return TOOLS.save_preview.run({ view_id: id, label: "__aa_selftest", stf_m: 0.25, stf_c0: 0 }, env); });
        step("export_image", function () { return TOOLS.export_image.run({ view_id: id, file_path: env.scratch + "/__aa_selftest.xisf" }, env); });
        step("list_open_images", function () { return TOOLS.list_open_images.run({}, env); });
        step("measure_uniformity", function () { return TOOLS.measure_uniformity.run({ view_id: id, sample_size: 40 }, env); });
        step("measure_stars", function () { return TOOLS.measure_stars.run({ view_id: id }, env); });
        step("measure_clipped_blocks", function () { return TOOLS.measure_clipped_blocks.run({ view_id: id, level: 0.99, block_fraction: 0.5, block_size: 32 }, env); });
        step("measure_saturation", function () { return TOOLS.measure_saturation.run({ view_id: id }, env); });
        step("measure_ringing", function () { return TOOLS.measure_ringing.run({ view_id: id, min_amplitude: 0.01 }, env); });
        step("run_curves", function () { return TOOLS.run_curves.run({ view_id: id, channel: "RGB", points: [[0, 0], [0.5, 0.55], [1, 1]] }, env); });
        step("run_scnr", function () { return TOOLS.run_scnr.run({ view_id: id, amount: 0.5, protection: "AverageNeutral" }, env); });
        step("pixelmath", function () { return TOOLS.pixelmath.run({ view_id: id, expressions: ["$T[0]", "$T[1]*0.9", "$T[2]"], new_id: id + "_pm" }, env); });
        step("extract_channels", function () { return TOOLS.extract_channels.run({ view_id: id, ids: [id + "_r", id + "_g", id + "_b"] }, env); });
        step("combine_channels", function () { return TOOLS.combine_channels.run({ r: id + "_r", g: id + "_g", b: id + "_b", new_id: id + "_rgb" }, env); });
        step("star_recombine", function () { return TOOLS.star_recombine.run({ starless_id: id + "_rgb", stars_id: id + "_pm", amount: 0.5 }, env); });
        step("luminance_mask", function () { return TOOLS.luminance_mask.run({ view_id: id, mask_id: id + "_mask", low: 0.01, high: 0.05, blur: 2 }, env); });
        step("apply_mask", function () { return TOOLS.apply_mask.run({ view_id: id + "_rgb", mask_id: id + "_mask" }, env); });
        step("remove_mask", function () { return TOOLS.remove_mask.run({ view_id: id + "_rgb" }, env); });
        step("measure_background", function () { return TOOLS.measure_background.run({ view_id: id }, env); });
        step("resample", function () { return TOOLS.resample.run({ view_id: id + "_rgb", scale: 0.5 }, env); });
        step("check_environment", function () { return TOOLS.check_environment.run({}, env); });
        step("find_filters", function () { var r = TOOLS.find_filters.run({ query: "Ideal", channel: "Q" }, env); return { isError: !/^[1-9]/.test(r.text), text: r.text }; });
        // Third-party processes: whether this PixInsight has them (nothing runs).
        step("installed processes", function () {
          var names = ["BlurXTerminator", "StarXTerminator", "NoiseXTerminator", "SpectrophotometricColorCalibration", "SpectrophotometricFluxCalibration",
                       "MultiscaleGradientCorrection", "GradientCorrection", "AutomaticBackgroundExtractor", "HDRMultiscaleTransform", "LocalHistogramEqualization"];
          var missing = names.filter(function (n) { try { newProcess(n); return false; } catch (e) { return true; } });
          return { text: missing.length ? "not installed: " + missing.join(", ") : "all " + names.length + " installed" };
        });
      } finally {
        made.forEach(function (m) { var x = ImageWindow.windowById(m); if (!x.isNull) x.forceClose(); });
        [env.scratch + "/previews/__aa_selftest.jpg", env.scratch + "/__aa_selftest.xisf"].forEach(function (f) { if (File.exists(f)) File.remove(f); });
      }
      var left = made.filter(function (m) { return !ImageWindow.windowById(m).isNull; })
        .concat([env.scratch + "/previews/__aa_selftest.jpg", env.scratch + "/__aa_selftest.xisf"].filter(function (f) { return File.exists(f); }));
      steps.push({ step: "cleanup", ok: left.length === 0, text: left.length ? "still there: " + left.join(", ") : "test images closed, test files removed" });
      var bad = steps.filter(function (s) { return !s.ok; }).length;
      return { isError: bad > 0, text: (bad ? bad + " step(s) failed" : "All steps passed") + "\n" + JSON.stringify(steps, null, 1) };
    });


  // ---------------------------------------------------------------- display stretch
  // Every view a tool opens, creates or changes is shown as the user expects: a linear image with PixInsight's
  // auto-STF (shadows clipping -2.8 sigma, background 0.25, linked), a stretched image or a mask without one. The
  // pixels never change. The Display:Stretch property (Astroagent:Display before 1.0.5, read and replaced) records the state: "auto" (Astroagent's auto-STF, refreshed after each
  // tool), "manual" (set_stf with from_view_id or mode none: kept), "stretched" (a stretch tool ran, or a mask).
  // A view without the property whose STF is not the identity got it from the user or its file: it is kept.

  var IDENTITY_ROW = [0.5, 0, 1, 0, 1], AUTO_CLIP = -2.8, AUTO_TARGET = 0.25, STRETCHED_MEDIAN = 0.1;

  function isIdentityStf(stf) {
    return stf.every(function (r) { return r[0] === 0.5 && r[1] === 0 && r[2] === 1 && r[3] === 0 && r[4] === 1; });
  }
  function identityStf() { return [0, 1, 2, 3].map(function () { return IDENTITY_ROW.slice(); }); }
  function displayOf(v) {
    try { var d = v.propertyValue("Display:Stretch"); if (typeof d !== "string") d = v.propertyValue("Astroagent:Display"); return typeof d === "string" ? d : null; } catch (e) { return null; }
  }
  function setDisplay(v, d) { try { v.setPropertyValue("Display:Stretch", d); if (v.hasProperty("Astroagent:Display")) v.deleteProperty("Astroagent:Display"); } catch (e) {} }

  // Median and normalized MAD per channel (3 at most), zero samples left out: the empty borders of a reprojected
  // panel or a mosaic canvas must not pull the statistics down.
  function channelStats(img) {
    var n = Math.min(img.numberOfChannels, 3), out = [], rc = img.rangeClippingEnabled, lo = img.rangeClipLow;
    try {
      img.rangeClipLow = 1e-7;
      img.rangeClippingEnabled = true;
      for (var c = 0; c < n; ++c) {
        img.selectedChannel = c;
        out.push({ median: img.median(), madn: 1.4826 * img.MAD() });
      }
    } finally {
      img.resetSelections();
      img.rangeClippingEnabled = rc;
      img.rangeClipLow = lo;
    }
    return out;
  }
  // An STF row [m, c0, c1, r0, r1] putting the background (median) at target, or null when the statistics give none.
  function autoRow(median, c0, target) {
    c0 = Math.max(0, Math.min(1, c0));
    if (!(median > c0 && c0 < 1)) return null;
    var x = (median - c0) / (1 - c0), m = (target - 1) * x / ((2 * target - 1) * x - target);
    return m > 0 && m < 1 ? [m, c0, 1, 0, 1] : null;
  }
  // The auto-STF of an image: linked (one row for R, G and B from the mean median and mean clipping point) or per
  // channel. Returns null when no row can be computed (an empty or constant image).
  function autoStf(stats, linked, clip, target) {
    var rows;
    if (linked || stats.length === 1) {
      var med = 0, c0 = 0;
      stats.forEach(function (s) { med += s.median; c0 += s.median + clip * s.madn; });
      var r = autoRow(med / stats.length, c0 / stats.length, target);
      if (!r) return null;
      rows = [r, r.slice(), r.slice()];
    } else {
      rows = stats.map(function (s) { return autoRow(s.median, s.median + clip * s.madn, target); });
      if (rows.every(function (r) { return !r; })) return null;
      rows = rows.map(function (r) { return r || IDENTITY_ROW.slice(); });
    }
    rows.push(IDENTITY_ROW.slice());
    return rows;
  }
  function meanMedian(stats) {
    return stats.reduce(function (t, s) { return t + s.median; }, 0) / stats.length;
  }

  // Gives a view the display it should have now (see above). Returns what it did, or null when it left it.
  function autoDisplay(w) {
    var v = w.mainView;
    if (v.isNull) return null;
    var d = displayOf(v), identity = isIdentityStf(v.stf);
    if (d === "manual" || (d === null && !identity)) return null;
    if (d === "stretched") { if (!identity) v.stf = identityStf(); return null; }
    var stats = channelStats(v.image);
    if (meanMedian(stats) >= STRETCHED_MEDIAN) {
      if (d === "auto" && !identity) v.stf = identityStf();
      return null;
    }
    var rows = autoStf(stats, true, AUTO_CLIP, AUTO_TARGET);
    if (!rows) return null;
    v.stf = rows;
    setDisplay(v, "auto");
    return "auto";
  }

  // Tools that change no pixels and open no view: no display to refresh after them.
  var NO_DISPLAY = /^(list_|get_|measure_|nebulis_|check_environment$|save_preview$|export_image$|scan_local$|find_filters$|read_text$|mosaic_panels$|ensure_dir$|close_image$|set_stf$|astroagent_selftest$)/;
  // Tools whose result is no longer linear (the view they stretch) or is a mask (the view they make).
  var STRETCHES = { stretch: "view_id", robust_median_stretch: "view_id", luminance_mask: "mask_id", range_mask: "mask_id" };

  function openIds() {
    var o = {};
    ImageWindow.windows.forEach(function (w) { o[w.mainView.id] = true; });
    return o;
  }
  // After a tool: the views it opened or created, and the open views its arguments name, get their display.
  function refreshDisplays(name, args, before, failed) {
    if (NO_DISPLAY.test(name)) return;
    if (!failed && STRETCHES[name] && args[STRETCHES[name]] !== undefined) {
      var sw = ImageWindow.windowById(String(args[STRETCHES[name]]));
      if (!sw.isNull) setDisplay(sw.mainView, "stretched");
    }
    var ids = {};
    ImageWindow.windows.forEach(function (w) { if (!before[w.mainView.id]) ids[w.mainView.id] = true; });
    (function collect(x) {
      if (typeof x === "string") { if (x.length < 128) ids[x] = true; }
      else if (x instanceof Array) x.forEach(collect);
      else if (x && typeof x === "object") Object.keys(x).forEach(function (k) { collect(x[k]); });
    })(args);
    Object.keys(ids).forEach(function (id) {
      if (!/^[A-Za-z_][A-Za-z0-9_]*$/.test(id)) return;
      try {
        var w = ImageWindow.windowById(id);
        if (!w.isNull) autoDisplay(w);
      } catch (e) {}
    });
  }

  def("set_stf",
    "Set the display stretch (ScreenTransferFunction) of a view; its pixels do not change. Views are given one automatically: PixInsight's auto-STF while linear (shadows clipping -2.8 sigma, background 0.25, linked), none once stretched, refreshed after each tool. Use set_stf to show several candidates with one stretch (from_view_id), to see a colour image per channel before colour calibration (linked false), or to show the pixels as they are (mode none). from_view_id and mode none stay until the next set_stf; mode auto is refreshed after each tool like the automatic one. Returns the rows [m, c0, c1, r0, r1] for R, G, B and luminance.",
    { type: "object", properties: {
        view_id: { type: "string", description: "The view." },
        from_view_id: { type: "string", description: "Copy this view's STF (the same stretch for several views)." },
        mode: { type: "string", enum: ["auto", "none"], description: "auto (default): auto-STF from the view's statistics; none: no stretch." },
        linked: { type: "boolean", description: "auto, colour views: one stretch for R, G and B (default true) or one per channel." },
        shadows_clipping: { type: "number", description: "auto: clipping point in sigma from the median (default -2.8)." },
        target_background: { type: "number", description: "auto: background level after the stretch, 0 to 1 (default 0.25)." } },
      required: ["view_id"] },
    function (a) {
      var v = viewWindow(a.view_id).mainView, what;
      if (given(a, "from_view_id")) {
        if (given(a, "mode") || given(a, "linked") || given(a, "shadows_clipping") || given(a, "target_background"))
          throw new Error("from_view_id copies an STF: give no mode, linked, shadows_clipping or target_background with it");
        v.stf = viewWindow(a.from_view_id).mainView.stf;
        setDisplay(v, "manual");
        what = "copied from " + a.from_view_id;
      } else if (a.mode === "none") {
        v.stf = identityStf();
        setDisplay(v, "manual");
        what = "none";
      } else {
        var clip = num(a.shadows_clipping, AUTO_CLIP, "shadows_clipping"), target = num(a.target_background, AUTO_TARGET, "target_background");
        if (!(target > 0 && target < 1)) throw new Error("target_background: strictly between 0 and 1");
        var linked = a.linked !== false, rows = autoStf(channelStats(v.image), linked, clip, target);
        if (!rows) return { isError: true, text: a.view_id + ": no auto-STF (an empty or constant image); its display is unchanged" };
        v.stf = rows;
        setDisplay(v, linked && clip === AUTO_CLIP && target === AUTO_TARGET ? "auto" : "manual");
        what = "auto" + (linked ? "" : ", per channel") + " (clipping " + clip + " sigma, background " + target + ")";
      }
      var r = v.stf.map(function (row) { return row.map(function (x) { return +x.toFixed(6); }); });
      return { text: "STF of " + a.view_id + ": " + what + ". Rows [m, c0, c1, r0, r1] R, G, B, L: " + JSON.stringify(r) };
    });

  // ---------------------------------------------------------------- entry points

  function list() {
    return JSON.stringify(ORDER.map(function (n) { return { name: n, description: TOOLS[n].description, inputSchema: TOOLS[n].inputSchema }; }));
  }

  function call(name, args, env) {
    var t = TOOLS[name];
    if (!t) return JSON.stringify({ isError: true, text: "Unknown tool: " + name });
    var r, before = openIds();
    args = args || {};
    try {
      r = t.run(args, env);
    } catch (e) {
      r = { isError: true, text: name + ": " + (e && e.message ? e.message : String(e)) };
    }
    try { refreshDisplays(name, args, before, !!(r && r.isError)); } catch (e) {}
    return JSON.stringify({ text: String(r && r.text !== undefined ? r.text : ""), isError: !!(r && r.isError), image: r && r.image ? r.image : null });
  }

  return { list: list, call: call, has: function (n) { return !!TOOLS[n]; } };
})();
