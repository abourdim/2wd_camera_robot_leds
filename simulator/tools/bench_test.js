// Logic check of the assembly bench: run its script with a stub DOM, then simulate a few boards.
const fs = require("fs");
const [html, json] = [process.argv[2], process.argv[3]];
let js = fs.readFileSync(html, "utf8").split("<script>")[1].split("</script>")[0];
js = js.replace("// ------------------------------------------------------------------ start",
  "globalThis.__T = { st, simulate, check, fillAll, breakSomething, get SL() { return SL; }, get D() { return D; } };\n// start");

const stub = () => new Proxy(function () {}, {
  get: (t, k) => {
    if (k === "classList") return { add() {}, remove() {}, toggle() {}, contains: () => false };
    if (k === "style") return {};
    if (k === "dataset") return {};
    if (k === Symbol.toPrimitive) return () => "";
    if (k === "querySelectorAll") return () => [];
    if (k === "getBoundingClientRect") return () => ({ left: 0, top: 0, width: 800, height: 600 });
    if (k === "closest") return () => null;
    return stub();
  },
  set: () => true,
  apply: () => stub(),
});
globalThis.document = { getElementById: () => stub(), createElementNS: () => stub(), createElement: () => stub(), addEventListener() {}, querySelectorAll: () => [], documentElement: {}, title: "" };
globalThis.location = { hash: "" }; globalThis.navigator = { language: "en" }; globalThis.window = { addEventListener() {} };

globalThis.localStorage = { getItem: () => null, setItem() {} };
globalThis.fetch = () => Promise.resolve({ json: () => Promise.resolve(JSON.parse(fs.readFileSync(json, "utf8"))) });
eval(js);

setTimeout(() => {
  const T = globalThis.__T, st = T.st;
  for (const lang of (process.argv[4] || "en").split(",")) {
  T.setLang(lang, false);
  console.log("==== " + lang);
  // every part label and tip must exist in this language
  const html = (x) => String(x);
  const missing = [];
  for (const p of T.D.parts) {
    try { const a = globalThis.__L(p); if (!a || /undefined/.test(a)) missing.push(p.key); } catch (e) { missing.push(p.key + " " + e.message); }
  }
  if (missing.length) console.log("MISSING labels/tips:", missing.join(", "));
  const run = (name, mutate) => {
    T.fillAll(); st.usb = false;
    if (mutate) mutate(st);
    const r = T.simulate();
    const bad = r.rows.filter((x) => x.lvl !== "ok").map((x) => `${x.lvl}:${x.title}`);
    for (const x of r.rows) if (/undefined|NaN|\[object/.test(x.title + x.d)) console.log("  BAD TEXT in", name, ":", x.title, x.d.slice(0, 120));
    console.log(`${name.padEnd(34)} -> ${r.worst.padEnd(5)} ${bad.join(" | ")}`);
    return r;
  };
  run("correct board");
  run("correct board + USB", (s) => (s.usb = true));
  run("D7 LED backwards", (s) => (s.placed.D7.q = 2));
  run("R6 is 10k (dim D9)", (s) => (s.placed.R6 = { part: "R10K", q: 0 }));
  run("D2 NeoPixel turned 90", (s) => (s.placed.D2.q = 1));
  run("R13 missing (I2C)", (s) => delete s.placed.R13);
  run("OLED turned around", (s) => (s.placed.BB1.q = 2));
  run("U3 turned around", (s) => (s.placed.U3.q = 2));
  run("C2 backwards", (s) => (s.placed.C2.q = 2));
  run("JP2 closed", (s) => (s.jp.JP2 = true));
  run("no power switch U6", (s) => delete s.placed.U6);
  run("TP4056 in U2", (s) => (s.placed.U2 = { part: "TP4056", q: 0 }));
  run("R10 5.1k->10k, USB", (s) => { s.placed.R10 = { part: "R10K", q: 0 }; s.usb = true; });
  run("R17 1k, USB", (s) => { s.placed.R17 = { part: "R1K", q: 0 }; s.usb = true; });
  const r = run("green LED in yellow place D5", (s) => (s.placed.D5 = { part: "LED3green", q: 0 }));
  console.log("glows:", r.fx.glow.length, "rgb:", Object.keys(r.fx.rgb).join(","), "wheels:", Object.keys(r.fx.wheels).join(","));
  }
}, 50);
