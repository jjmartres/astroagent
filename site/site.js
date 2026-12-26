(function () {
  var root = document.documentElement;
  var btn = document.querySelector('.theme');
  if (btn) btn.addEventListener('click', function () {
    var next = root.dataset.theme === 'light' ? 'dark' : 'light';
    root.dataset.theme = next;
    try { localStorage.setItem('aa-theme', next); } catch (e) {}
  });
  document.querySelectorAll('.copy').forEach(function (b) {
    var label = b.textContent;
    b.addEventListener('click', function () {
      var text = b.parentNode.querySelector('code').textContent;
      var done = function () { b.textContent = b.dataset.copied; setTimeout(function () { b.textContent = label; }, 1500); };
      if (navigator.clipboard) navigator.clipboard.writeText(text).then(done, function () {});
    });
  });
})();

/* hero: replay the example session in the panel like a screen recording; the workspace follows it */
(function () {
  var pi = document.querySelector('.pi');
  if (!pi || !window.requestAnimationFrame) return;
  if (window.matchMedia && window.matchMedia('(prefers-reduced-motion: reduce)').matches) return;
  var panel = pi.querySelector('.pi-panel'), log = panel.querySelector('.log');
  var status = panel.querySelector('.status'), stxt = status.querySelector('.txt');
  var ta = panel.querySelector('.ta'), typed = panel.querySelector('.typed');
  var bar = panel.querySelector('.jobbar'), btxt = bar.querySelector('.txt');
  var wins = Array.prototype.slice.call(pi.querySelectorAll('.pi-win'));
  var replay = pi.querySelector('.pi-replay'), skip = pi.querySelector('.pi-skip');
  var nodes = Array.prototype.slice.call(log.children);
  var run = 0, z = 1, clock = null;
  pi.classList.add('js');

  function wait(ms, id) { return new Promise(function (ok, no) { setTimeout(function () { id === run ? ok() : no(); }, ms); }); }
  function scroll() { log.scrollTop = log.scrollHeight; }
  function add(n) { log.appendChild(n); scroll(); return n; }
  function setStatus(text, busy) {
    stxt.textContent = text; status.classList.toggle('busy', !!busy); panel.classList.toggle('busy', !!busy);
  }
  function job(label) {
    var t0 = Date.now();
    bar.classList.add('on'); btxt.textContent = label + ' · 0 s';
    clearInterval(clock);
    clock = setInterval(function () { btxt.textContent = label + ' · ' + Math.floor((Date.now() - t0) / 1000) + ' s'; }, 500);
  }
  function jobEnd() { clearInterval(clock); bar.classList.remove('on'); }
  function group(name, on) {
    wins.forEach(function (w) {
      if (w.dataset.group !== name) return;
      if (on) { w.style.zIndex = ++z; w.classList.add('on'); } else w.classList.remove('on');
    });
  }
  function workspace(n) {
    if (n.dataset.hide) group(n.dataset.hide, false);
    group(n.dataset.show, true);
  }
  function reset() {
    log.innerHTML = ''; typed.textContent = ''; ta.classList.remove('typing'); jobEnd(); setStatus('Claude · ready', false);
    wins.forEach(function (w) { w.classList.remove('on'); w.style.zIndex = ''; }); z = 1;
  }
  function stream(el, text, step, ms, id) {
    var parts = text.split(/(\s+)/), i = 0;
    el.textContent = '';
    return new Promise(function (ok, no) {
      (function tick() {
        if (id !== run) return no();
        el.textContent += parts.slice(i, i + step).join(''); i += step; scroll();
        if (i < parts.length) setTimeout(tick, ms); else ok();
      })();
    });
  }
  function typeIn(text, id) {
    typed.textContent = ''; ta.classList.add('typing');
    return new Promise(function (ok, no) {
      var i = 0;
      (function tick() {
        if (id !== run) return no();
        typed.textContent = text.slice(0, ++i);
        if (i < text.length) setTimeout(tick, 18 + Math.random() * 40); else ok();
      })();
    });
  }

  async function play() {
    var id = ++run;
    replay.hidden = true; skip.hidden = false;
    reset();
    try {
      await wait(500, id);
      for (var i = 0; i < nodes.length; i++) {
        var n = nodes[i].cloneNode(true), c = n.className;
        if (c === 'msg user') {
          await typeIn(n.textContent, id); await wait(450, id);
          typed.textContent = ''; ta.classList.remove('typing'); add(n); await wait(250, id);
        } else if (c === 'msg user ans') {
          await wait(300, id); add(n); await wait(300, id);
        } else if (c === 'think') {
          setStatus('Claude · thinking', true); status.title = n.dataset.text; await wait(2000, id);
        } else if (c === 'tool') {
          setStatus('Claude · working', true); await wait(450, id);
          var det = n.querySelector('.tdet'), st = n.querySelector('.st'), final = st.textContent;
          det.style.display = 'none'; st.textContent = '· in progress'; add(n);
          await wait(800, id);
          st.textContent = final; det.style.display = ''; scroll();
          var jobLabel = /job \d started/.test(det.textContent) ? n.querySelector('.lbl').firstChild.textContent : '';
          await wait(350, id);
          if (jobLabel && nodes[i + 1] && nodes[i + 1].className === 'note job') {
            var jn = nodes[++i].cloneNode(true);
            job(jn.dataset.bar); setStatus('Claude · waiting for the job', true); await wait(2200, id);
            jobEnd(); add(jn); await wait(400, id);
          }
        } else if (c === 'ws') {
          workspace(n); await wait(700, id);
        } else if (c === 'msg agent') {
          setStatus('Claude · writing', true);
          var p = n.querySelector('p'), tx = p.textContent;
          add(n); await stream(p, tx, 2, 35, id); setStatus('Claude · ready', false); await wait(700, id);
        } else if (c.indexOf('perm') === 0) {
          setStatus('Claude · waiting for you', false);
          await wait(300, id); add(n); await wait(1900, id);
        } else if (c === 'note sep') {
          await wait(400, id); add(n); await wait(1200, id);
        } else { add(n); await wait(300, id); }
      }
    } catch (e) { return; }
    setStatus('Claude · ready', false); replay.hidden = false; skip.hidden = true;
  }
  function showAll() {
    run++; reset();
    nodes.forEach(function (n) {
      log.appendChild(n.cloneNode(true));
      if (n.className === 'ws') workspace(n);
    });
    scroll(); replay.hidden = false; skip.hidden = true;
  }
  replay.addEventListener('click', play);
  skip.addEventListener('click', showAll);
  showAll();
  if ('IntersectionObserver' in window) {
    var io = new IntersectionObserver(function (es) {
      if (es[0].isIntersecting) { io.disconnect(); play(); }
    }, { threshold: 0.35 });
    io.observe(pi);
  } else play();
})();
