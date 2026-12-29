/*
 * nebulis-io.js: small helpers around the Nebulis connector's script API (NebulisAPI, in NebulisCore.js),
 * for run_pjsr. Load it after NebulisCore.js:
 *
 *   run_pjsr { include: ["<PXI_SRCDIR>/scripts/Nebulis/NebulisCore.js", "<this file>"], code: "..." }
 *
 * Plain ES5, no #include or other preprocessor directive (run_pjsr evaluates included files as they are).
 * Nothing here talks to Nebulis on its own: every call goes through NebulisAPI, so the server address and the
 * API key stay in the connector's Settings.
 */

/** Writes `value` as indented JSON to `path`, creating the folder. Returns the path. */
function nebulisWriteJSON(path, value) {
   var dir = path.replace(/[\/\\][^\/\\]*$/, "");
   if (dir && dir !== path && !File.directoryExists(dir)) File.createDirectory(dir, true);
   File.writeTextFile(path, JSON.stringify(value, null, 2) + "\n");
   return path;
}

/**
 * The NebulisAPI functions that came after version 2 without a version change, present or not in the installed
 * connector: { estimate, newNights, fetchNewNights, publishObjectCheck, publishHistory, publishNotes, setNotes }
 * (publishNotes: publish takes notes, the processing one step a line; setNotes: the notes of a published picture
 * can be replaced). Check these, not
 * NebulisAPI.version, before using one.
 */
function nebulisFeatures() {
   var api = (typeof NebulisAPI !== "undefined") ? NebulisAPI : {};
   var fn = function (name) { return typeof api[name] === "function"; };
   return {
      estimate: fn("estimate"),
      newNights: fn("newNights"),
      fetchNewNights: fn("fetchNewNights"),
      publishObjectCheck: typeof publishTargetCheck === "function",
      publishHistory: typeof processHistoryText === "function",
      publishNotes: typeof publishNotesText === "function",
      setNotes: fn("setNotes")
   };
}

/** An error thrown by NebulisAPI (or anything else) as { code, status, message }. */
function nebulisError(e) {
   if (e === null || e === undefined) return { code: "UNKNOWN", status: 0, message: "unknown error" };
   return { code: e.code || "ERROR", status: e.status || 0, message: String(e.message || e) };
}

/**
 * Callbacks for NebulisAPI.download, analysis, publish and uploadProject run as an async run_pjsr job: progress
 * and log lines go to job_status through mcpProgress, cancel_job stops the call through mcpCancelRequested.
 * Outside such a job they fall back to the console. `extra` (optional) is merged into the returned options.
 */
function nebulisHooks(extra) {
   var hasProgress = typeof mcpProgress === "function";
   var hasCancel = typeof mcpCancelRequested === "function";
   var opts = {
      onProgress: function (v) {
         var text = (v && v.text) ? v.text
            : (v && v.total) ? ((v.done || 0) + " / " + v.total + (v.night ? " (" + v.night + ")" : "")) : "";
         if (!text) return;
         if (hasProgress) mcpProgress(text); else console.writeln(text);
      },
      isCancelled: function () { return hasCancel ? !!mcpCancelRequested() : false; },
      onLog: function (line) { if (!hasProgress) console.writeln(line); }
   };
   if (extra) for (var k in extra) if (Object.prototype.hasOwnProperty.call(extra, k)) opts[k] = extra[k];
   return opts;
}

/**
 * What Nebulis knows about the object, the rig and the site, saved as JSON files in `dir` for
 * astro_project.py scan and for the object research: object.json, telescopes.json, site.json, snr.json.
 * A file that cannot be read is left out and its error returned. Returns { dir, written, errors }.
 */
function nebulisSaveContext(ref, dir) {
   var parts = [
      ["object.json", function () { return NebulisAPI.object(ref); }],
      ["telescopes.json", function () { return NebulisAPI.telescopes(); }],
      ["site.json", function () { return NebulisAPI.site(); }],
      ["snr.json", function () { return NebulisAPI.snr(ref); }]
   ];
   var out = { dir: dir, written: [], errors: {} };
   for (var i = 0; i < parts.length; ++i) {
      try {
         nebulisWriteJSON(dir + "/" + parts[i][0], parts[i][1]());
         out.written.push(parts[i][0]);
      } catch (e) {
         out.errors[parts[i][0]] = nebulisError(e);
      }
   }
   return out;
}

/**
 * Frame Analysis of the object's nights, summed up per night for the decision message (Stage 2), with the full
 * result saved to `file` when given. `options` as NebulisAPI.analysis ({ dates, dest }), plus the hooks.
 * Returns { file, nights: [{ date, measured, total, kept, grades, flags, filters, reference, bad }] }, where
 * `bad` lists the frames a review should look at: graded bad, or flagged, or rejected by the user.
 */
function nebulisAnalysisSummary(ref, options, file) {
   var res = NebulisAPI.analysis(ref, nebulisHooks(options || {}));
   if (file) nebulisWriteJSON(file, res);
   var nights = [];
   for (var n = 0; n < res.nights.length; ++n) {
      var night = res.nights[n];
      var grades = {}, flags = {}, filters = {}, kept = 0, bad = [];
      for (var f = 0; f < night.frames.length; ++f) {
         var fr = night.frames[f];
         var v = fr.verdict || {};
         var g = v.grade || "unmeasured";
         grades[g] = (grades[g] || 0) + 1;
         var fl = v.flags || [];
         for (var k = 0; k < fl.length; ++k) flags[fl[k]] = (flags[fl[k]] || 0) + 1;
         var filt = fr.filter || "none";
         filters[filt] = filters[filt] || { frames: 0, kept: 0 };
         filters[filt].frames++;
         if (fr.kept) { kept++; filters[filt].kept++; }
         if (g === "bad" || fl.length > 0 || fr.review === "reject") {
            bad.push({ path: fr.path, name: fr.name, filter: fr.filter, grade: g, flags: fl, review: fr.review,
                       kept: fr.kept, fwhm: fr.metrics ? fr.metrics.fwhm : null,
                       stars: fr.metrics ? fr.metrics.starCount : null });
         }
      }
      nights.push({ date: night.date, measured: night.measured, total: night.total, kept: kept, grades: grades,
                    flags: flags, filters: filters, reference: night.reference, bad: bad });
   }
   return { file: file || null, stopped: !!res.stopped, nights: nights };
}
