// Runs a script that was written for Node.js or for this engine: qjs --std _jam.js SCRIPT [ARGS...]
// It adds the part of Node.js that small programs use, over the engine's own modules std and os.
// There is no network, no other process, and files live in the program's memory.

const HIDDEN = ".commonjs/";
function quote(text) {
  const mark = !text.includes("'") ? "'" : !text.includes('"') ? '"' : "`";
  return mark + text.replace(/\\/g, "\\\\").replaceAll(mark, `\\${mark}`).replace(/\n/g, "\\n") + mark;
}
// Without the calls of this file, which are always the last
const trace = error => `${error.name}: ${error.message}\n${(error.stack ?? "").replaceAll(HIDDEN, "").replace(/( +at \w+ \(native\)\n)? +at [^\n]*_jam\.js:[^]*$/, "")}`.trimEnd();

// Text for a value, close to what Node.js prints
function inspect(value, depth = 0, above = []) {
  if (typeof value === "string") return quote(value);
  if (typeof value === "bigint") return `${value}n`;
  if (typeof value === "function") return `[${/^class\b/.test(value) ? "class" : "Function:"} ${value.name || "(anonymous)"}]`;
  if (Object.is(value, -0)) return "-0";
  if (typeof value !== "object" || value === null) return String(value);
  if (above.includes(value)) return "[Circular]";
  if (value instanceof Error) return trace(value);
  if (value instanceof RegExp) return String(value);
  if (value instanceof Date) return isNaN(value) ? "Invalid Date" : value.toISOString();
  if (value instanceof Promise) return "Promise {}";
  const kind = value.constructor?.name ?? "[Object: null prototype]";
  const list = Array.isArray(value) || ArrayBuffer.isView(value) && !(value instanceof DataView);
  if (depth > 2) return list ? "[Array]" : `[${kind}]`;
  const show = inner => inspect(inner, depth + 1, [...above, value]);
  const key = name => typeof name === "symbol" ? `[${String(name)}]` : /^[\w$]+$/.test(name) ? name : quote(name);
  let parts, label = kind === "Object" || kind === "Array" ? "" : `${kind} `;
  if (list) {
    parts = Array.from({ length: Math.min(value.length, 100) }, (_, i) => show(value[i]));
    if (value.length > 100) parts.push(`... ${value.length - 100} more items`);
    if (label) label = `${kind}(${value.length}) `;
  } else if (value instanceof Map) {
    label = `Map(${value.size}) `;
    parts = [...value].map(([k, v]) => `${show(k)} => ${show(v)}`);
  } else if (value instanceof Set) {
    label = `Set(${value.size}) `;
    parts = [...value].map(show);
  } else {
    parts = Reflect.ownKeys(value).filter(name => Object.getOwnPropertyDescriptor(value, name).enumerable)
      .map(name => `${key(name)}: ${Object.getOwnPropertyDescriptor(value, name).get ? "[Getter]" : show(value[name])}`);
  }
  const [open, close] = list ? "[]" : "{}";
  if (!parts.length) return `${label}${open}${close}`;
  const line = parts.join(", ");
  if (line.length + 2 * depth <= 72 && !line.includes("\n")) return `${label}${open} ${line} ${close}`;
  const indent = "  ".repeat(depth);
  return `${label}${open}\n${parts.map(part => `${indent}  ${part}`).join(",\n")}\n${indent}${close}`;
}

function format(...values) {
  let text = "";
  if (typeof values[0] === "string") {
    text = values.shift().replace(/%[sdifjoO%]/g, code => {
      if (code === "%%") return values.length ? "%" : code;
      if (!values.length) return code;
      const value = values.shift();
      if (code === "%s") return typeof value === "string" ? value : inspect(value);
      if (code === "%d") return String(Number(value));
      if (code === "%i") return String(parseInt(value));
      if (code === "%f") return String(parseFloat(value));
      return code === "%j" ? JSON.stringify(value) : inspect(value);
    });
    if (values.length) text += " ";
  }
  return text + values.map(value => typeof value === "string" ? value : inspect(value)).join(" ");
}

const printer = file => (...values) => { file.puts(format(...values) + "\n"); file.flush(); };
const writer = file => ({ write(text) { file.puts(String(text)); file.flush(); return true; } });
console.log = console.info = console.debug = printer(std.out);
console.error = console.warn = console.trace = printer(std.err);

globalThis.setTimeout = (run, ms = 0, ...args) => os.setTimeout(() => run(...args), ms);
globalThis.clearTimeout = timer => { if (timer != null) (timer.stop ?? (() => os.clearTimeout(timer)))(); };
globalThis.clearInterval = globalThis.clearImmediate = globalThis.clearTimeout;
globalThis.setImmediate = (run, ...args) => setTimeout(run, 0, ...args);
globalThis.setInterval = (run, ms = 0, ...args) => {
  let next;
  const again = () => { next = os.setTimeout(() => { again(); run(...args); }, ms); };
  again();
  return { stop: () => os.clearTimeout(next) };
};
globalThis.global = globalThis;

const script = scriptArgs[1];
globalThis.scriptArgs = scriptArgs.slice(1);
const process = globalThis.process = {
  argv: ["qjs", `/${script}`, ...scriptArgs.slice(1)],
  env: std.getenviron(),
  platform: "jam",
  versions: { quickjs: navigator.userAgent.split("/")[1] },
  stdout: writer(std.out),
  stderr: writer(std.err),
  exitCode: 0,
  cwd: () => os.getcwd()[0],
  exit: (code = process.exitCode) => std.exit(code),
  nextTick: (run, ...args) => queueMicrotask(() => run(...args)),
  uptime: () => performance.now() / 1000,
  hrtime: Object.assign(() => { const ns = os.now() * 1000; return [Math.floor(ns / 1e9), ns % 1e9]; }, { bigint: () => BigInt(os.now()) * 1000n }),
  on() { return process; },
};

const path = {
  sep: "/",
  normalize(name) {
    const parts = [];
    for (const part of name.split("/")) {
      if (part === ".." && parts.length && parts.at(-1) !== "..") parts.pop();
      else if (part && part !== "." && !(part === ".." && name.startsWith("/"))) parts.push(part);
    }
    return (name.startsWith("/") ? "/" : "") + parts.join("/") || ".";
  },
  join: (...parts) => path.normalize(parts.filter(Boolean).join("/")),
  resolve: (...parts) => path.normalize(parts.reduce((all, part) => part.startsWith("/") ? part : `${all}/${part}`, process.cwd())),
  isAbsolute: name => name.startsWith("/"),
  dirname: name => name.replace(/\/*[^/]*\/*$/, "") || (name.startsWith("/") ? "/" : "."),
  basename: (name, end = "") => { const base = name.replace(/\/+$/, "").split("/").pop(); return end && base !== end && base.endsWith(end) ? base.slice(0, -end.length) : base; },
  extname: name => /[^/](\.[^./]*)$/.exec(name)?.[1] ?? "",
};

function failure(number, call, name) {
  const code = { [std.Error.ENOENT]: "ENOENT", [std.Error.EEXIST]: "EEXIST", [std.Error.EACCES]: "EACCES" }[number] ?? `E${number}`;
  return Object.assign(new Error(`${code}: ${std.strerror(number)}, ${call} '${name}'`), { code, path: name });
}
const check = (number, call, name) => { if (number) throw failure(Math.abs(number), call, name); };
const stat = (name, call = "stat") => { const [found, error] = os.stat(name); check(error, call, name); return found; };
const is = (found, type) => (found.mode & os.S_IFMT) === type;
function put(name, data, mode) {
  const error = {}, file = std.open(name, mode, error);
  if (!file) throw failure(error.errno, "open", name);
  if (typeof data === "string") file.puts(data);
  else file.write(data.buffer, data.byteOffset, data.byteLength);
  file.close();
}
const fs = {
  existsSync: name => os.stat(name)[1] === 0,
  readFileSync(name, options) {
    const text = typeof options === "string" ? options : options?.encoding;
    stat(name, "open");
    const data = std.loadFile(name, { binary: !text });
    if (data === null) throw failure(std.Error.EACCES, "open", name);
    return data;
  },
  writeFileSync: (name, data) => put(name, data, "w"),
  appendFileSync: (name, data) => put(name, data, "a"),
  readdirSync(name) { const [names, error] = os.readdir(name); check(error, "scandir", name); return names.filter(n => n !== "." && n !== "..").sort(); },
  mkdirSync(name, options) {
    if (!options?.recursive) return check(os.mkdir(name), "mkdir", name);
    path.resolve(name).split("/").reduce((above, part) => { const all = `${above}/${part}`; if (!fs.existsSync(all)) check(os.mkdir(all), "mkdir", all); return all; });
  },
  unlinkSync: name => check(os.remove(name), "unlink", name),
  renameSync: (from, to) => check(os.rename(from, to), "rename", from),
  statSync(name) { const found = stat(name); return { size: found.size, mtimeMs: found.mtime, isFile: () => is(found, os.S_IFREG), isDirectory: () => is(found, os.S_IFDIR) }; },
};
const modules = { fs, path, process, util: { inspect, format } };

// CommonJS: the source goes in a function, in a file with the same name, so errors say the right line
const loaded = {};
const isFile = name => { const [found, error] = os.stat(name); return !error && is(found, os.S_IFREG); };
function find(base) {
  let main;
  if (isFile(`${base}/package.json`)) main = JSON.parse(std.loadFile(`${base}/package.json`)).main;
  const names = [base, `${base}.js`, `${base}.cjs`, `${base}.json`];
  if (main) names.push(path.join(base, main), `${path.join(base, main)}.js`, path.join(base, main, "index.js"));
  return [...names, `${base}/index.js`].find(isFile);
}
function requireFrom(directory) {
  return function require(name) {
    const builtin = name.replace(/^node:/, "");
    if (Object.hasOwn(modules, builtin)) return modules[builtin];
    let file;
    if (/^(\.|\/)/.test(name)) file = find(path.resolve(directory, name));
    else for (let above = directory; !file; above = path.dirname(above)) {
      file = find(path.join(above, "node_modules", name));
      if (above === "/") break;
    }
    if (!file) throw Object.assign(new Error(`Cannot find module '${name}' from ${directory}`), { code: "MODULE_NOT_FOUND" });
    return load(file);
  };
}
function compile(file) {
  const copy = `/${HIDDEN}${file.slice(1)}`;
  fs.mkdirSync(path.dirname(copy), { recursive: true });
  const source = std.loadFile(file).replace(/^#!/, "//");
  put(copy, `globalThis.__commonjs = function (exports, require, module, __filename, __dirname) { ${source}\n};`, "w");
  try {
    std.loadScript(copy);
    return globalThis.__commonjs;
  } finally {
    delete globalThis.__commonjs;
    os.remove(copy);
  }
}
function load(file, run) {
  if (loaded[file]) return loaded[file].exports;
  const module = loaded[file] = { exports: {}, id: file, filename: file };
  if (file.endsWith(".json")) return module.exports = JSON.parse(std.loadFile(file));
  main ??= module;
  const directory = path.dirname(file), require = requireFrom(directory);
  require.main = main;
  (run ?? compile(file)).call(module.exports, module.exports, require, module, file, directory);
  return module.exports;
}

function fail(error) {
  std.err.puts(`Uncaught ${error instanceof Error ? trace(error) : inspect(error)}\n`);
  std.exit(1);
}

let main;
const file = path.resolve(script);
try {
  stat(file);
  // As Node.js does: what is not valid in a function is a module
  let run;
  if (!file.endsWith(".mjs")) {
    try { run = compile(file); } catch (error) { if (!(error instanceof SyntaxError)) throw error; }
  }
  if (run) load(file, run);
  else {
    // The engine looks for import "fs" in a file with that name
    globalThis.require = requireFrom(path.dirname(file));
    for (const [name, module] of Object.entries(modules)) {
      const source = `const m = require("${name}"); export default m; export const { ${Object.keys(module)} } = m;`;
      for (const alias of [name, `node:${name}`]) if (!fs.existsSync(alias)) put(alias, source, "w");
    }
    import(file).catch(fail);
  }
} catch (error) {
  fail(error);
}
