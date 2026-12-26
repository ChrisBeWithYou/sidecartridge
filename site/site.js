/* The page works without this file: every clip is then the browser's own audio control.
 * With it, each clip gets a play button and a position bar in the page's look, starting one
 * sound stops the others, and a chop print gets a pad for each of its regions.
 * It asks for no file but the clips. */
(function () {
  'use strict';

  var calm = window.matchMedia('(prefers-reduced-motion: reduce)');
  var sounding = []; /* every audio element the page can play */

  function clock(whole) {
    return Math.floor(whole / 60) + ':' + String(whole % 60).padStart(2, '0');
  }

  /* Start one sound and stop all the others. */
  function start(audio) {
    sounding.forEach(function (other) {
      if (other !== audio) other.pause();
    });
    var began = audio.play();
    if (began && began.catch) began.catch(function () {});
  }

  function make(tag, name) {
    var node = document.createElement(tag);
    node.className = name;
    return node;
  }

  /* A clip: a button, a position bar and the time, in place of the browser's control. */
  function player(audio) {
    var title = audio.getAttribute('data-title');
    var known = parseFloat(audio.getAttribute('data-seconds')) || 0;
    var box = make('div', 'player');
    var button = make('button', 'play');
    var seek = make('input', 'seek');
    var time = make('span', 'time');
    var frame = 0;
    var spoken = '';

    button.type = 'button';
    seek.type = 'range';
    seek.min = 0;
    seek.max = 1000;
    seek.step = 1;
    seek.value = 0;
    seek.setAttribute('aria-label', 'Position in ' + title);

    function length() {
      return isFinite(audio.duration) && audio.duration > 0 ? audio.duration : known;
    }

    function show() {
      var all = length();
      var part = all > 0 ? Math.min(1, audio.currentTime / all) : 0;
      var now = clock(Math.floor(audio.currentTime));
      var end = clock(Math.round(all));
      var text = now + ' / ' + end;
      seek.value = Math.round(part * 1000);
      seek.style.setProperty('--p', (part * 100).toFixed(2) + '%');
      if (text !== spoken) {
        spoken = text;
        time.textContent = text;
        seek.setAttribute('aria-valuetext', now + ' of ' + end);
      }
    }

    function follow() {
      show();
      frame = window.requestAnimationFrame(follow);
    }

    function state() {
      var on = !audio.paused && !audio.ended;
      button.textContent = on ? 'Pause' : 'Play';
      button.setAttribute('aria-label', (on ? 'Pause: ' : 'Play: ') + title);
      box.classList.toggle('on', on);
      window.cancelAnimationFrame(frame);
      if (on && !calm.matches) follow(); /* otherwise the bar moves with timeupdate */
      show();
    }

    button.addEventListener('click', function () {
      if (audio.paused) start(audio);
      else audio.pause();
    });
    seek.addEventListener('input', function () {
      var all = length();
      if (all > 0) audio.currentTime = seek.value / 1000 * all;
      show();
    });
    /* The arrow keys move a second, not a thousandth of the clip. */
    seek.addEventListener('keydown', function (event) {
      var jump = { ArrowLeft: -1, ArrowDown: -1, ArrowRight: 1, ArrowUp: 1,
                   PageDown: -5, PageUp: 5 }[event.key];
      if (!jump) return;
      event.preventDefault();
      audio.currentTime = Math.min(Math.max(0, audio.currentTime + jump), length());
      show();
    });
    ['play', 'playing', 'pause', 'emptied'].forEach(function (name) {
      audio.addEventListener(name, state);
    });
    ['timeupdate', 'durationchange', 'seeked'].forEach(function (name) {
      audio.addEventListener(name, show);
    });
    audio.addEventListener('ended', function () {
      audio.currentTime = 0;
      state();
    });
    audio.addEventListener('error', function () {
      box.classList.add('broken');
      button.disabled = true;
      seek.disabled = true;
      spoken = 'This clip did not load.';
      time.textContent = spoken;
    });

    box.appendChild(button);
    box.appendChild(seek);
    box.appendChild(time);
    audio.controls = false;
    audio.parentNode.insertBefore(box, audio);
    sounding.push(audio);
    state();
  }

  /* The pads of a chop print: each plays one region, from its start, as often as it is
   * pressed. The regions are fetched when the pads are first touched or reached. */
  function pads(box) {
    var buttons = Array.prototype.slice.call(box.querySelectorAll('.pad'));
    var voices = null;

    function load() {
      if (voices) return;
      voices = buttons.map(function (button) {
        var audio = new Audio();
        function off() { button.classList.remove('on'); }
        audio.preload = 'auto';
        audio.src = button.getAttribute('data-src');
        audio.addEventListener('ended', off);
        audio.addEventListener('pause', off);
        audio.addEventListener('error', off);
        sounding.push(audio);
        return audio;
      });
    }

    buttons.forEach(function (button, i) {
      button.addEventListener('click', function () {
        load();
        voices[i].currentTime = 0;
        button.classList.add('on');
        start(voices[i]);
      });
      button.addEventListener('keydown', function (event) {
        var step = { ArrowLeft: -1, ArrowRight: 1, ArrowUp: -4, ArrowDown: 4 }[event.key];
        if (!step || !buttons[i + step]) return;
        event.preventDefault();
        buttons[i + step].focus();
      });
    });
    box.addEventListener('pointerenter', load);
    box.addEventListener('focusin', load);
    box.hidden = false;
  }

  Array.prototype.forEach.call(document.querySelectorAll('.clip audio'), player);
  Array.prototype.forEach.call(document.querySelectorAll('.pads'), pads);
}());
