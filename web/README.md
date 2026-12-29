# AegisMem

A React + TypeScript + Vite application intended for a Vercel project whose **Root Directory is `web`**. It is deliberately separate from the embedded firmware build and does not alter the existing C/STM32 toolchain.

## Local development

Requires Node.js 20.19+ or 22.12+.

```bash
npm install
npm run dev
npm run build
npm run preview
```

The post-install script copies the browser-side OCCT STEP importer and its WebAssembly runtime into `public/vendor/occt-import-js`. The PCB viewer parses the committed AegisMem carrier `assembly.step` in a browser worker and renders the actual CAD bodies with Three.js. B2-J remains revision metadata, not part of the product name. The STEP file is not converted to a screenshot or replaced with a mock model.

## Vercel configuration

- Framework preset: Vite
- Root Directory: `web`
- Install Command: `npm install`
- Build Command: `npm run build`
- Output Directory: `dist`
- Node.js: 22.x
- No database, secrets, server-side GitHub token or paid API is required for the public read-only project console.

Connect the GitHub repository and set the Vercel project's production branch to `challenge`. Preview deployments can be used for other branches. The app fetches its committed JSON manifests from this directory and reads the current challenge branch SHA from the public GitHub API. GitHub API rate limits can affect the SHA badge, but not the checked-in project data.

## Repository data contract

- `public/data/project.json`: versioned source-of-truth index for hardware, firmware, pin mapping, STEP/CAD artifacts, evidence links and current simulator capability.
- `public/data/evidence.json`: evidence classes, campaign counts, CAD checks, power-budget limitations and common-mode dependency counts.
- All artifact paths are relative to the challenge branch raw-content root.
- The app must display the source branch and preserve the distinction between software tests, virtual SPI device models, ARM cross-builds, CAD checks and physical tests.

## Browser STEP viewer

The viewer uses `@sunbox/occt-import-js` in a Web Worker to parse the committed STEP assembly locally. KiCad STEP uses Z-up coordinates; the viewer preserves that axis convention and places its ground plane against the board underside. J1/J2 are the two 1×15 NUCLEO mating sockets. The NUCLEO-L432KC module itself is not part of this carrier-only STEP assembly, so the empty sockets are intentional—not missing or floating board components. OCCT tessellates the source CAD geometry; Three.js handles camera orbit, pan, zoom and rendering. The source STEP remains available through the CAD file list. This is a geometry viewer, not a KiCad editor or an electrical simulator.

## Simulation truth boundary

The existing C-to-WASM feasibility harness currently exposes a narrow deterministic test interface. It does **not** yet expose the complete block map, data payloads, ECC/CRC state, journal replicas or a stable event stream. Consequently, the Simulation section explores committed test campaign coverage, power-budget evidence and failure-domain dependencies; it explicitly does not claim to run a full interactive memory simulator. The next firmware-facing task is a versioned, bounds-checked C snapshot/event ABI with native/WASM parity tests.

## Quality gates

The `Web console build` GitHub Actions workflow installs dependencies and runs TypeScript plus Vite production builds on changes to `web/**`. It does not replace the existing embedded-system validation workflow.
