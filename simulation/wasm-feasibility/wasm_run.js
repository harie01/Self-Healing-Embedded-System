// Drives the repository's real C engine through the same deterministic scenario as driver.c.
const fs = require("node:fs");
const path = require("node:path");

function wasmArgument() {
  const args = process.argv.slice(2);
  const i = args.indexOf("--wasm");
  if (i === -1) return path.join(__dirname, "build", "aegismem.wasm");
  if (!args[i + 1] || args[i + 1].startsWith("--")) {
    throw new Error("--wasm requires a file path");
  }
  return path.resolve(args[i + 1]);
}

async function main() {
  const wasmPath = wasmArgument();
  if (!fs.existsSync(wasmPath)) throw new Error("WASM file not found: " + wasmPath);
  const bytes = fs.readFileSync(wasmPath);
  const { instance } = await WebAssembly.instantiate(bytes, {});
  const e = instance.exports;
  const required = [
    "api_init", "api_tick", "api_inject_stuck", "api_sys_state",
    "api_task_mode", "api_task_active", "api_telemetry_alive"
  ];
  for (const name of required) {
    if (typeof e[name] !== "function") throw new Error("Missing WASM export: " + name);
  }

  const out = [];
  const init = e.api_init(2);
  if (init !== 0) throw new Error("Engine initialization failed: " + init);
  if (e.api_task_mode(99) !== -1) throw new Error("Out-of-range task query was not rejected");
  if (e.api_inject_stuck(16, 0, 0n, 0n) !== -1) throw new Error("Out-of-range block injection was not rejected");
  out.push("init rc=" + init);

  for (let k = 1; k <= 10; k++) {
    const blk = e.api_task_active(0);
    if (blk < 0 || blk >= 16) throw new Error("Invalid active block at fault " + k + ": " + blk);
    const inj = e.api_inject_stuck(blk, 0, 0xFFFFn, 0n);
    if (inj !== 0) throw new Error("Fault injection failed at step " + k + ": " + inj);
    const rc = e.api_tick();
    out.push(
      "fault " + String(k).padStart(2) +
      " block " + String(blk).padStart(2) +
      " inj=" + inj +
      " tick=" + rc +
      " sys=" + e.api_sys_state() +
      " task0_mode=" + e.api_task_mode(0) +
      " task0_active=" + e.api_task_active(0) +
      " alive=" + e.api_telemetry_alive()
    );
  }
  process.stdout.write(out.join("\n") + "\n");
}

main().catch((err) => {
  console.error("WASM verification failed:", err && err.stack ? err.stack : err);
  process.exitCode = 1;
});
