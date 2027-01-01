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

The post-install script copies the browser-side OCCT STEP importer and its WebAssembly runtime into `public/vendor/occt-import-js`. The PCB explorer parses both committed Rev B2-M STEP exports—the 70 × 48 × 1.6 mm carrier and 44 × 46 × 1.6 mm three-FRAM mezzanine—in separate browser workers. Three.js applies the OCCT B-rep face-level RGB materials from the STEP data; it does not replace missing face colours with a single guessed board colour. The source STEP files remain the geometry authority.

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

The PCB explorer uses `@sunbox/occt-import-js` in a browser Web Worker to parse both committed Rev B2-M STEP models locally. KiCad STEP uses Z-up coordinates; each viewer preserves that axis convention and fits the complete component envelope in millimetres. The importer exposes B-rep face ranges and RGB values; the viewer maps every validated face range to its corresponding Three.js material group. The CAD regression test checks that the face ranges cover every triangle exactly once, that the models import, and that distinct native colours are present. J1/J2 are the carrier’s two 1×15 NUCLEO mating sockets; the NUCLEO-L432KC module itself is not part of the carrier STEP. The carrier and three-FRAM mezzanine are separate models, not an assembled-stack render. The source STEP files remain available through the CAD file list. This is a geometry viewer, not a KiCad editor or an electrical simulator.

## Simulation truth boundary

The existing C-to-WASM feasibility harness currently exposes a narrow deterministic test interface. It does **not** yet expose the complete block map, data payloads, ECC/CRC state, journal replicas or a stable event stream. Consequently, the Simulation section explores committed test campaign coverage, power-budget evidence and failure-domain dependencies; it explicitly does not claim to run a full interactive memory simulator. The next firmware-facing task is a versioned, bounds-checked C snapshot/event ABI with native/WASM parity tests.

## Quality gates

The `Web console build` GitHub Actions workflow installs dependencies and runs TypeScript, diagnostics tests, both native STEP/face-colour regression imports and the Vite production build on changes to `web/**`. It does not replace the existing embedded-system validation workflow.
