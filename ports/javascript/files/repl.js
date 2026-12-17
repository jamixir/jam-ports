// A prompt: make run SCRIPT=repl.js. Each message typed in the monitor is a line.
// The engine has its own, with qjs -i, but it waits for single keys and draws the line again after each.
import * as std from "qjs:std";

for (;;) {
  std.out.puts("> ");
  std.out.flush();
  const line = std.in.getline();
  if (line === null) break;
  try {
    const value = std.evalScript(line);
    if (value !== undefined) console.log(value);
  } catch (error) {
    console.log(String(error));
  }
}
