import { readFileSync } from "node:fs"; import path from "path"; import { twice } from "./lib/twice.mjs";
console.log(twice(21), path.basename("/a/b.js", ".js"), readFileSync("data.json", "utf8").trim());
await new Promise(r => setTimeout(r, 5)); console.log("waited");
