import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import occtImportJs from "@sunbox/occt-import-js";

const webDir = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..");
const repoDir = path.resolve(webDir, "..");
const wasmPath = path.join(webDir, "node_modules", "@sunbox", "occt-import-js", "dist", "occt-import-js.wasm");
const occt = await occtImportJs({ wasmBinary: fs.readFileSync(wasmPath) });

const boards = [
  {
    label: "Carrier PCB (Rev B2-M)",
    file: "hardware/kicad/aegismem-nucleo-carrier-rev-b2m/release/aegismem-nucleo-carrier-rev-b2m.step",
    width: 70,
    height: 48
  },
  {
    label: "3-FRAM Mezzanine (Rev B2-M)",
    file: "hardware/kicad/aegismem-b2m-redundancy-mezzanine/release/aegismem-b2m-redundancy-mezzanine.step",
    width: 44,
    height: 46
  }
];

for (const board of boards) {
  const bytes = fs.readFileSync(path.join(repoDir, board.file));
  assert.ok(bytes.byteLength > 1_000_000, board.label + ": STEP asset is unexpectedly small");

  const result = occt.ReadStepFile(new Uint8Array(bytes), {
    linearUnit: "millimeter",
    linearDeflectionType: "absolute_value",
    linearDeflection: 0.08,
    angularDeflection: 0.3
  });
  assert.equal(result.success, true, board.label + ": OCCT STEP import failed");
  assert.ok(result.meshes?.length, board.label + ": STEP contains no CAD meshes");

  const bounds = { min: [Infinity, Infinity, Infinity], max: [-Infinity, -Infinity, -Infinity] };
  let totalFaces = 0;
  let colouredFaces = 0;
  const colourSet = new Set();

  for (const mesh of result.meshes) {
    const positions = mesh.attributes.position.array;
    for (let i = 0; i < positions.length; i += 3) {
      for (let axis = 0; axis < 3; axis++) {
        bounds.min[axis] = Math.min(bounds.min[axis], positions[i + axis]);
        bounds.max[axis] = Math.max(bounds.max[axis], positions[i + axis]);
      }
    }

    const triangleCount = (mesh.index?.array.length ?? positions.length) / 3;
    assert.ok(Number.isInteger(triangleCount), board.label + ": malformed triangle buffer");
    const faces = mesh.brep_faces ?? [];
    assert.ok(faces.length, board.label + ": mesh has no B-rep face map");

    let nextTriangle = 0;
    for (const face of faces) {
      assert.equal(face.first, nextTriangle, board.label + ": face ranges contain a gap or overlap");
      assert.ok(Number.isInteger(face.last) && face.last >= face.first && face.last < triangleCount,
        board.label + ": face range is outside its mesh index buffer");
      nextTriangle = face.last + 1;
      totalFaces++;
      if (face.color && face.color.length >= 3) {
        colouredFaces++;
        colourSet.add(face.color.slice(0, 3).map(value => value.toFixed(4)).join(","));
      }
    }
    assert.equal(nextTriangle, triangleCount, board.label + ": face ranges do not cover every triangle");
  }

  const size = bounds.max.map((value, axis) => value - bounds.min[axis]);
  assert.ok(Math.abs(size[0] - board.width) < 0.05, board.label + ": X envelope mismatch");
  assert.ok(size[1] >= board.height - 0.05 && size[1] <= board.height + 2, board.label + ": Y envelope mismatch");
  assert.ok(colourSet.size >= 5, board.label + ": insufficient distinct native STEP colours");
  assert.ok(colouredFaces / totalFaces >= 0.9, board.label + ": too few faces carry native STEP colours");

  console.log("PASS " + board.label + ": " + bytes.byteLength.toLocaleString() + " bytes, " +
    result.meshes.length + " meshes, " + totalFaces.toLocaleString() + " faces, " +
    colouredFaces.toLocaleString() + " coloured faces, " + colourSet.size + " RGB materials.");
}

console.log("Both Rev B2-M STEP models import with complete, non-overlapping face-range coverage.");
