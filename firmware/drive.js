// drive.js - "🎮 Drive pad" for the ESP32-CAM plugin web page (web_server js_include)
//
// Adds a floating button. It opens a full-screen pad with the camera picture,
// a touch joystick and phone-tilt steering. Commands go to the Drive X / Drive Y
// numbers 6 times a second; let go (or close the pad) and the board stops.
//
// Tilt uses the phone's motion sensor. Browsers only allow it on HTTPS pages,
// and this page is plain HTTP, so:
//   Android Chrome: chrome://flags -> "Insecure origins treated as secure" ->
//                   add http://<board ip> -> Relaunch.
//   iPhone: not possible over HTTP; use the joystick.
(function () {
  const POST = (path) => fetch(path, { method: "POST", body: "" }).catch(() => {});
  const clamp = (v) => Math.max(-100, Math.min(100, Math.round(v / 5) * 5));

  const css = `
  #dp-btn{position:fixed;right:16px;bottom:16px;z-index:9998;padding:14px 18px;border:0;border-radius:28px;
    background:#1565c0;color:#fff;font:600 16px system-ui;box-shadow:0 4px 14px #0005;cursor:pointer}
  #dp{position:fixed;inset:0;z-index:9999;background:#111;color:#eee;display:none;flex-direction:column;
    align-items:center;gap:12px;padding:12px;font:15px system-ui;touch-action:none;user-select:none}
  #dp.on{display:flex}
  #dp-cam{width:min(96vw,480px);aspect-ratio:4/3;background:#222;border-radius:12px;object-fit:cover}
  #dp-pad{width:220px;height:220px;border-radius:50%;background:radial-gradient(#333,#1b1b1b);
    position:relative;border:2px solid #444}
  #dp-knob{width:84px;height:84px;border-radius:50%;background:#1e88e5;position:absolute;left:68px;top:68px;
    box-shadow:0 2px 10px #000a}
  #dp-row{display:flex;gap:10px;flex-wrap:wrap;justify-content:center}
  #dp-row button{padding:12px 16px;border:0;border-radius:10px;font:600 15px system-ui;background:#333;color:#eee}
  #dp-row button.act{background:#2e7d32}
  #dp-stop{background:#c62828!important}
  #dp-info{opacity:.7;font-size:13px;text-align:center;max-width:480px}`;

  function build() {
    const st = document.createElement("style");
    st.textContent = css;
    document.head.appendChild(st);

    const btn = document.createElement("button");
    btn.id = "dp-btn";
    btn.textContent = "🎮 Drive pad";
    document.body.appendChild(btn);

    const dp = document.createElement("div");
    dp.id = "dp";
    dp.innerHTML = `
      <img id="dp-cam" alt="camera">
      <div id="dp-pad"><div id="dp-knob"></div></div>
      <div id="dp-row">
        <button id="dp-tilt">📱 Tilt</button>
        <button id="dp-stop">⏹ Stop</button>
        <button id="dp-close">✕ Close</button>
      </div>
      <div id="dp-info">Drag the blue knob. X = turn, Y = forward/back. Speed slider applies.</div>`;
    document.body.appendChild(dp);

    const cam = dp.querySelector("#dp-cam");
    const pad = dp.querySelector("#dp-pad");
    const knob = dp.querySelector("#dp-knob");
    const info = dp.querySelector("#dp-info");
    const tiltBtn = dp.querySelector("#dp-tilt");

    let x = 0, y = 0, active = false, tilt = false, b0 = null, g0 = null, timer = null, sent = "";

    function showKnob() {
      knob.style.left = 68 + (x / 100) * 68 + "px";
      knob.style.top = 68 - (y / 100) * 68 + "px";
    }
    function send() {
      const key = x + "," + y;
      if (!active && key === sent) return;           // idle: nothing to refresh
      POST(`/number/Drive%20X/set?value=${x}`);
      POST(`/number/Drive%20Y/set?value=${y}`);
      sent = key;
    }
    function stop() {
      x = 0; y = 0; active = false; showKnob();
      POST("/button/Stop/press");
      sent = "0,0";
    }

    // joystick
    function fromPointer(e) {
      const r = pad.getBoundingClientRect();
      const dx = (e.clientX - r.left - r.width / 2) / (r.width / 2);
      const dy = (e.clientY - r.top - r.height / 2) / (r.height / 2);
      const len = Math.hypot(dx, dy) || 1;
      const k = len > 1 ? 1 / len : 1;
      x = clamp(dx * k * 100);
      y = clamp(-dy * k * 100);
      showKnob();
    }
    pad.addEventListener("pointerdown", (e) => { pad.setPointerCapture(e.pointerId); active = true; fromPointer(e); send(); });
    pad.addEventListener("pointermove", (e) => { if (active && !tilt) fromPointer(e); });
    pad.addEventListener("pointerup", stop);
    pad.addEventListener("pointercancel", stop);

    // tilt
    function onTilt(e) {
      if (!tilt || e.beta == null) return;
      if (b0 === null) { b0 = e.beta; g0 = e.gamma; }   // the way you hold it now = stop
      const fy = -(e.beta - b0) / 30, fx = (e.gamma - g0) / 30;
      x = clamp(fx * 100); y = clamp(fy * 100);
      if (Math.abs(x) < 10) x = 0;
      if (Math.abs(y) < 10) y = 0;
      active = x !== 0 || y !== 0;
      showKnob();
    }
    tiltBtn.addEventListener("click", async () => {
      if (tilt) { tilt = false; tiltBtn.classList.remove("act"); stop(); return; }
      if (!window.isSecureContext) {
        info.textContent = "Tilt needs a secure page. Android Chrome: chrome://flags → " +
          "'Insecure origins treated as secure' → add " + location.origin + " → Relaunch. " +
          "iPhone: use the joystick.";
        return;
      }
      try {
        if (typeof DeviceOrientationEvent !== "undefined" &&
            typeof DeviceOrientationEvent.requestPermission === "function") {
          if ((await DeviceOrientationEvent.requestPermission()) !== "granted") throw new Error("denied");
        }
      } catch (err) { info.textContent = "Motion sensor permission refused."; return; }
      tilt = true; b0 = null; tiltBtn.classList.add("act");
      info.textContent = "Tilt on: hold the phone flat-ish, tilt forward to go, sideways to turn.";
    });
    window.addEventListener("deviceorientation", onTilt);

    // open / close: the camera stream allows one viewer, so it only runs while open
    btn.addEventListener("click", () => {
      dp.classList.add("on");
      cam.src = `http://${location.hostname}:8080/?t=${Date.now()}`;
      timer = setInterval(send, 160);
    });
    dp.querySelector("#dp-close").addEventListener("click", () => {
      stop(); tilt = false; tiltBtn.classList.remove("act");
      clearInterval(timer); cam.src = ""; dp.classList.remove("on");
    });
    dp.querySelector("#dp-stop").addEventListener("click", stop);
    document.addEventListener("visibilitychange", () => { if (document.hidden) stop(); });
  }

  if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", build);
  else build();
})();
