import * as std from "qjs:std";
import * as os from "qjs:os";

// Classes, closures, destructuring, template strings
class Planet {
  #mass;
  constructor(name, mass) { this.name = name; this.#mass = mass; }
  get earths() { return this.#mass / 5.972e24; }
}
const planets = [["Mars", 6.417e23], ["Earth", 5.972e24], ["Jupiter", 1.898e27]].map(([n, m]) => new Planet(n, m));
for (const { name, earths } of planets) console.log(`${name.padEnd(8)} ${earths.toFixed(3)} Earths`);

// Big numbers: 2 to the power of 256, the size of a hash
console.log("2^256 =", 2n ** 256n);

// Generators, regular expressions, JSON, Map
function* primes() { for (let n = 2; ; n++) if (!/^(11+)\1+$/.test("1".repeat(n))) yield n; }
console.log("primes:", primes().take(10).toArray().join(" "));
const words = "the quick brown fox jumps over the lazy dog the end".split(" ");
console.log(JSON.stringify(Object.fromEntries(Map.groupBy(words, w => w.length).entries().map(([k, v]) => [k, v.length]))));

// Files: they live in the program's memory
const file = std.open("note.txt", "w");
file.puts("written by JavaScript, inside the PVM");
file.close();
console.log(std.loadFile("note.txt"));

// Exceptions, promises and timers
try { null.x; } catch (error) { console.log("caught:", error.message); }
const sleep = ms => new Promise(done => os.setTimeout(done, ms));
const start = Date.now();
await Promise.all([300, 100, 200].map(async ms => { await sleep(ms); console.log(`waited ${ms} ms`); }));
console.log("all done, in", Date.now() - start >= 300 ? "time" : "no time");
