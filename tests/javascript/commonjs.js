#!/usr/bin/env node
const fs = require("fs"), path = require("node:path"), { add } = require("./lib/add"), data = require("./data.json");
console.log("args", process.argv.slice(2), add(2, 3), data, path.join("a", "..", "b/c.txt"), path.extname("x.tar.gz"));
console.log({ a: 1, b: [1, 2, { c: { d: { e: 1 } } }], s: "it's", f() {}, n: null, m: new Map([["k", 1]]), set: new Set([1]), d: new Date(0), big: 10n });
console.log("%s is %d, %j", "x", 42, { y: 1 }, "rest", new Uint8Array(3), [undefined, -0], class A {}, Object.create(null));
fs.mkdirSync("out/deep", { recursive: true }); fs.writeFileSync("out/deep/t.txt", "hello"); fs.appendFileSync("out/deep/t.txt", " there");
console.log(fs.readFileSync("out/deep/t.txt", "utf8"), fs.readdirSync("out"), fs.existsSync("nope"), fs.statSync("out").isDirectory());
try { fs.readFileSync("nope"); } catch (e) { console.log(e.code, e.message); }
let n = 0; const t = setInterval(() => { console.log("tick", ++n); if (n === 3) clearInterval(t); }, 10);
setTimeout((a, b) => console.log("later", a, b), 100, 1, 2); setImmediate(() => console.log("immediate")); process.nextTick(() => console.log("tick first"));
console.error("to the errors"); console.log(require("pkg")); process.stdout.write("no newline\n");
console.log(require.main === module ? "main" : "not main");
