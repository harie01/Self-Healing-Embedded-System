import { copyFile, mkdir } from "node:fs/promises";
import { dirname, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const root = resolve(dirname(fileURLToPath(import.meta.url)), "..");
const source = resolve(root, "node_modules/@sunbox/occt-import-js/dist");
const target = resolve(root, "public/vendor/occt-import-js");
await mkdir(target, { recursive: true });

for (const file of ["occt-import-js.js", "occt-import-js.wasm", "occt-import-js-worker.js"]) {
  await copyFile(resolve(source, file), resolve(target, file));
}
console.log("Copied browser-local OCCT STEP importer assets.");
