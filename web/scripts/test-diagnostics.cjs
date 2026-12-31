const assert = require("node:assert/strict");
const fs = require("node:fs");
const os = require("node:os");
const path = require("node:path");
const { execFileSync } = require("node:child_process");

async function main() {
  const root = path.resolve(__dirname, "..");
  const temp = fs.mkdtempSync(path.join(os.tmpdir(), "aegismem-diag-"));
  try {
    execFileSync(process.execPath, [
      path.join(root, "node_modules/typescript/bin/tsc"),
      path.join(root, "src/lib/telemetry.ts"),
      path.join(root, "src/lib/diagnostics.ts"),
      path.join(root, "src/lib/ai-contract.ts"),
      "--target", "ES2022",
      "--module", "commonjs",
      "--moduleResolution", "node",
      "--strict",
      "--skipLibCheck",
      "--outDir", temp
    ], { cwd: root, stdio: "inherit" });
    fs.writeFileSync(path.join(temp, "package.json"), JSON.stringify({ type: "commonjs" }));
    const { analyseEvents, buildDiagnosticReport, orderEventsBySequence } = require(path.join(temp, "diagnostics.js"));
    const { parseFaultEventLine, parseFaultEvents } = require(path.join(temp, "telemetry.js"));
    const {
      AEGIS_AI_CONTRACT_VERSION, AegisAiProviderRegistry, createAegisAiRequest,
      requestAegisAiAdvisory, validateAiProviderDescriptor, validateAegisAiResponse
    } = require(path.join(temp, "ai-contract.js"));
    const event = (overrides = {}) => ({
      sequence: 1, timestamp_ms: 100, fault_type: 1, task_id: 0, block_id: 3,
      evidence: 1, confidence: 1, outcome: 0, gate_evidence_mask: 0, ...overrides
    });

    const unstable = analyseEvents([event({ fault_type: 5, evidence: 0x40 })]);
    assert(unstable.some(item => item.title === "Unstable read observation"), "TRC instability must produce a non-destructive warning");

    const correctable = analyseEvents([event({ fault_type: 1, evidence: 0x01 })]);
    assert(correctable.some(item => item.title === "Correctable ECC event"), "correctable ECC event must be explained");
    const storageIntegrity = analyseEvents([event({ fault_type: 2 })]);
    assert(storageIntegrity.some(item => item.title === "Storage integrity event"), "storage integrity event must be explained without guessing cause");
    const suspectResumed = analyseEvents([event({ fault_type: 3 })]);
    assert(suspectResumed.some(item => item.title === "Suspect-state recovery resumed"), "suspect-state continuation must be distinguished from a new fault");
    const backupInvalid = analyseEvents([event({ fault_type: 4, outcome: 2 })]);
    assert(backupInvalid.some(item => item.severity === "critical" && item.title === "Backup integrity fault"), "failed backup integrity must be elevated");
    const deferredMissingEvidence = analyseEvents([event({ fault_type: 6, evidence: 0x80, gate_evidence_mask: 0x100 | 0x200 })]);
    assert(deferredMissingEvidence.some(item => item.title === "Recovery was deferred"), "deferred decision with missing stable evidence must remain a warning");
    const deferredContradiction = analyseEvents([event({ fault_type: 6, evidence: 0x80, gate_evidence_mask: 0x001 | 0x100 | 0x200 })]);
    assert(deferredContradiction.some(item => item.severity === "critical" && item.title === "Deferred decision conflicts with gate evidence"), "deferred decision with all mandatory preconditions must be flagged");
    const invalidRejected = analyseEvents([event({ fault_type: 7, evidence: 0x80, gate_evidence_mask: 0x001 })]);
    assert(invalidRejected.some(item => item.title === "Rejected decision conflicts with gate preconditions"), "reject without base preconditions must be flagged because firmware should defer");

    const missingEccMarker = analyseEvents([event({ fault_type: 1, evidence: 0 })]);
    assert(missingEccMarker.some(item => item.title === "Correctable-bit event lacks ECC evidence"), "correctable event must carry ECC corrected evidence");
    const missingTrcMarker = analyseEvents([event({ fault_type: 5, evidence: 0 })]);
    assert(missingTrcMarker.some(item => item.title === "Read-instability event lacks TRC evidence"), "read-instability event must carry the TRC evidence marker");
    const missingEcrgMarker = analyseEvents([event({ fault_type: 8, evidence: 1, gate_evidence_mask: 0x001 | 0x002 | 0x020 | 0x100 | 0x200 })]);
    assert(missingEcrgMarker.some(item => item.title === "ECRG event lacks gate evidence marker"), "ECRG decision must carry the ECRG evidence marker");
    const validRelocationMask = 0x001 | 0x002 | 0x020 | 0x100 | 0x200;
    const validRelocation = analyseEvents([event({ fault_type: 8, evidence: 0x80, gate_evidence_mask: validRelocationMask })]);
    assert(validRelocation.some(item => item.title === "Relocation gate predicates present"), "valid relocation predicates must be recognized");
    assert(!validRelocation.some(item => item.title === "Relocation authorization evidence is inconsistent"), "valid relocation must not be flagged");
    const invalidRelocation = analyseEvents([event({ fault_type: 8, evidence: 0x80, gate_evidence_mask: 0x001 })]);
    assert(invalidRelocation.some(item => item.severity === "critical" && item.title === "Relocation authorization evidence is inconsistent"), "missing relocation predicates must be flagged");

    const validRepairMask = 0x001 | 0x040 | 0x080 | 0x100 | 0x200;
    const validRepair = analyseEvents([event({ fault_type: 9, evidence: 0x80, gate_evidence_mask: validRepairMask })]);
    assert(validRepair.some(item => item.title === "Backup repair gate predicates present"), "valid backup repair predicates must be recognized");
    const failedOutcome = analyseEvents([event({ fault_type: 8, evidence: 0x80, gate_evidence_mask: validRelocationMask, outcome: 2 })]);
    assert(failedOutcome.some(item => item.title === "Authorized operation ended in failure"), "authorized operation failure must be elevated");

    const unknownEnums = analyseEvents([event({ confidence: 9, outcome: 9 })]);
    assert(unknownEnums.some(item => item.title === "Unknown confidence code"), "unknown confidence values must not be guessed");
    assert(unknownEnums.some(item => item.title === "Unknown outcome code"), "unknown outcome values must not be guessed");

    const duplicateAndGap = analyseEvents([event({ sequence: 1 }), event({ sequence: 1, timestamp_ms: 200 }), event({ sequence: 4 })]);
    assert(duplicateAndGap.some(item => item.title === "Duplicate event sequence numbers"), "duplicate sequences must be detected");
    assert(duplicateAndGap.some(item => item.title === "Event sequence gaps"), "sequence gaps must be detected");
    const repeatedBlock = analyseEvents([event({ sequence: 1, block_id: 3 }), event({ sequence: 2, block_id: 3 }), event({ sequence: 3, block_id: 3 })]);
    assert(repeatedBlock.some(item => item.title === "Repeated fault activity on block 3"), "repeated block activity must be identified");

    const wrappedEvents = [event({ sequence: 0 }), event({ sequence: 0xffffffff }), event({ sequence: 1 })];
    const wrappedOrder = orderEventsBySequence(wrappedEvents);
    assert.deepEqual(wrappedOrder.map(item => item.sequence), [0xffffffff, 0, 1], "uint32 sequence ordering must cross wrap correctly");
    assert(!analyseEvents(wrappedEvents).some(item => item.title === "Event sequence gaps"), "natural sequence wrap must not be reported as a gap");

    const parsed = parseFaultEvents(JSON.stringify([event()]));
    assert.equal(parsed.length, 1, "normalized event array must parse");
    assert.equal(parseFaultEvents(JSON.stringify(event())).length, 1, "single-record JSON must parse");
    assert.equal(parseFaultEvents([JSON.stringify(event()), JSON.stringify(event({ sequence: 2 }))].join("\n")).length, 2, "multi-record JSONL must parse");
    assert.throws(() => parseFaultEventLine("{"), /Malformed JSON UART record/i, "malformed JSON-looking UART records must not be silently ignored");
    assert.equal(parseFaultEventLine("STATUS"), null, "UART status/banner lines must be ignored by the event parser");
    assert.equal(parseFaultEventLine(JSON.stringify(event()))?.sequence, 1, "single UART JSON event line must decode");

    const schemaHeader = JSON.stringify({ schema: "aegismem-fault-events-v1", format: "jsonl" });
    assert.equal(parseFaultEventLine(schemaHeader), null, "versioned UART stream header must be recognized as metadata");
    assert.equal(parseFaultEvents([schemaHeader, JSON.stringify(event())].join("\n")).length, 1, "versioned JSONL header must be accepted");
    assert.throws(() => parseFaultEvents(JSON.stringify({ schema: "aegismem-fault-events-v2", events: [event()] })), /Unsupported telemetry schema/i, "unknown schema versions must be rejected");
    assert.throws(() => parseFaultEvents(JSON.stringify([{ sequence: -1 }])), /invalid numeric field/i, "invalid telemetry must be rejected");
    assert.throws(() => parseFaultEvents("x".repeat(256_001)), /256 KB limit/i, "oversized telemetry must be rejected");

    const report = buildDiagnosticReport([event({ sequence: 2 }), event({ sequence: 1 })], unstable);
    assert(report.includes("AEGISMEM Offline Diagnostic Report"), "report must be exportable");
    assert(report.includes("no network or AI provider"), "report must state its offline boundary");
    assert(report.indexOf("| 1 |") < report.indexOf("| 2 |"), "report ledger must use wrap-aware sequence ordering");

    const descriptor = {
      id: "local-test", version: "1.0", deployment: "local", supportsNoNetwork: true,
      acceptsOnlySanitizedTelemetry: true, hasHardwareControlTools: false,
      dataRetention: "none", trainingUse: "never", dataRegion: "local"
    };
    assert.equal(validateAiProviderDescriptor(descriptor).length, 0, "safe local provider descriptor must validate");
    assert(validateAiProviderDescriptor({ ...descriptor, hasHardwareControlTools: true }).length > 0, "provider with hardware-control tools must be rejected");

    const consent = {
      explicitlyGranted: true, providerId: "local-test",
      scope: "fault-events-and-deterministic-findings",
      expiresAt: new Date(Date.now() + 60_000).toISOString()
    };
    const request = createAegisAiRequest(
      "local-test",
      [Object.assign(event(), { privateField: "must-not-leave-device" })],
      unstable,
      consent,
      "  inspect this\u0000 capture  "
    );
    assert.equal(request.contract, AEGIS_AI_CONTRACT_VERSION, "AI request contract must be versioned");
    assert.equal(Object.hasOwn(request.events[0], "privateField"), false, "AI request must strip unrecognized event fields");
    assert.equal(request.operatorQuestion, "inspect this  capture", "operator question must be sanitized");
    assert.throws(() => createAegisAiRequest("local-test", [event()], unstable, null), /Explicit operator consent/i, "AI request must require explicit consent");

    const response = {
      contract: AEGIS_AI_CONTRACT_VERSION,
      summary: "The supplied record shows a transient read-instability event.",
      corroboratedObservations: [{ statement: "Firmware recorded read instability.", evidenceSequences: [1] }],
      hypotheses: [{ statement: "A transient transport disturbance may have contributed.", confidence: "low", evidenceSequences: [1] }],
      unknowns: ["Physical media condition is not established."],
      safeReadOnlyChecks: ["Capture a fresh event ledger."],
      blockedRecommendations: [],
      advisoryOnly: true
    };
    assert.equal(validateAegisAiResponse(response, request).length, 0, "evidence-grounded advisory response must validate");
    assert(validateAegisAiResponse({ ...response, hypotheses: [{ ...response.hypotheses[0], confidence: "high", evidenceSequences: [999] }] }, request).length > 0, "ungrounded high-confidence hypotheses must be rejected");
    assert(validateAegisAiResponse(null, request).length > 0, "malformed provider response must be rejected");

    const registry = new AegisAiProviderRegistry();
    const provider = { descriptor, analyse: async () => response };
    registry.register(provider);
    assert.equal(registry.get("local-test"), provider, "provider registry must resolve registered adapters");
    assert.equal(registry.list().length, 1, "provider registry must expose only registered safe adapters");
    assert.throws(() => registry.register(provider), /already registered/i, "duplicate provider registration must be rejected");
    const advisory = await requestAegisAiAdvisory(provider, request);
    assert.equal(advisory.advisoryOnly, true, "provider invocation must return only validated advisory output");
    const slowProvider = {
      descriptor,
      analyse: async (_request, signal) => new Promise((resolve, reject) => {
        signal.addEventListener("abort", () => reject(new Error("aborted")), { once: true });
      })
    };
    await assert.rejects(requestAegisAiAdvisory(slowProvider, request, 1000), /timed out/i, "future provider calls must fail closed at the timeout");

    console.log("Diagnostics and AI-contract tests: 51 assertions passed.");
  } finally {
    fs.rmSync(temp, { recursive: true, force: true });
  }
}

main().catch(error => {
  console.error(error);
  process.exitCode = 1;
});