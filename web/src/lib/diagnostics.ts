import type { AegisFaultEvent } from "./telemetry";

export type DiagnosticSeverity = "info" | "warning" | "critical";
export type DiagnosticFinding = {
  severity: DiagnosticSeverity;
  title: string;
  detail: string;
  recommendation: string;
  sequences: number[];
};

export const EVENT_DEFINITIONS: Record<number, { name: string; meaning: string; severity: DiagnosticSeverity }> = {
  1: { name: "Correctable single-bit event", meaning: "ECC corrected a single-bit error. This is an observation, not proof of permanent media failure.", severity: "info" },
  2: { name: "Storage integrity fault", meaning: "A storage integrity classifier reported a fault. Correlate with TRC stability and the recovery gate before drawing conclusions.", severity: "warning" },
  3: { name: "Suspect recovery resumed", meaning: "A previously persisted suspect condition entered a resumed recovery path.", severity: "warning" },
  4: { name: "Backup integrity fault", meaning: "The backup copy failed an integrity check. The active copy must be independently verified before backup repair.", severity: "warning" },
  5: { name: "Read instability", meaning: "Repeated raw samples did not establish a stable failure. This must defer destructive recovery.", severity: "warning" },
  6: { name: "ECRG deferred", meaning: "The Evidence-Convergent Recovery Gate deferred action because evidence or infrastructure health was incomplete.", severity: "warning" },
  7: { name: "ECRG rejected", meaning: "The recovery gate rejected the proposed action because its evidence requirements were not met.", severity: "critical" },
  8: { name: "Relocation authorized", meaning: "The deterministic gate authorized relocation based on stable fault evidence, a healthy transport and journal quorum, and a verified recovery source. This does not mean relocation completed.", severity: "warning" },
  9: { name: "Backup repair authorized", meaning: "The deterministic gate authorized backup refresh from independently verified active data. This does not mean the write completed.", severity: "warning" }
};

export const EVIDENCE_FLAGS = [
  [0x01, "ECC corrected"],
  [0x02, "Block CRC match"],
  [0x04, "Task CRC match"],
  [0x08, "Backup verified"],
  [0x10, "Replacement readback"],
  [0x20, "Persisted suspect"],
  [0x40, "Read instability"],
  [0x80, "ECRG gate"]
] as const;

export const ECRG_FLAGS = [
  [0x001, "Stable fault"],
  [0x002, "SECDED uncorrectable"],
  [0x004, "Task CRC mismatch"],
  [0x008, "Persistent suspect"],
  [0x010, "Persisted quarantine"],
  [0x020, "Backup verified"],
  [0x040, "Active payload verified"],
  [0x080, "Backup integrity fault"],
  [0x100, "Transport healthy"],
  [0x200, "Journal quorum"]
] as const;

export function decodeFlags(mask: number, flags: ReadonlyArray<readonly [number, string]>) {
  return flags.filter(([bit]) => (mask & bit) !== 0).map(([, label]) => label);
}

/** Orders a bounded uint32 sequence window across wrap without treating wrap as data loss. */
export function orderEventsBySequence(events: AegisFaultEvent[]): AegisFaultEvent[] {
  if (events.length < 2) return [...events];
  const sequences = [...new Set(events.map(event => event.sequence))].sort((a, b) => a - b);
  const modulus = 0x1_0000_0000;
  let largestGap = -1;
  let gapIndex = sequences.length - 1;
  for (let i = 0; i < sequences.length; i++) {
    const next = sequences[(i + 1) % sequences.length];
    const delta = (next - sequences[i] + modulus) % modulus;
    if (delta > largestGap) {
      largestGap = delta;
      gapIndex = i;
    }
  }
  const start = (gapIndex + 1) % sequences.length;
  const rank = new Map<number, number>();
  for (let i = 0; i < sequences.length; i++) {
    rank.set(sequences[(start + i) % sequences.length], i);
  }
  return [...events].sort((a, b) => (rank.get(a.sequence) ?? 0) - (rank.get(b.sequence) ?? 0));
}

export function analyseEvents(events: AegisFaultEvent[]): DiagnosticFinding[] {
  const findings: DiagnosticFinding[] = [];


  for (const event of events) {
    const definition = EVENT_DEFINITIONS[event.fault_type];
    if (!definition) {
      findings.push({ severity: "warning", title: "Unknown event code " + event.fault_type, detail: "This console version has no authoritative mapping for this event code. Its meaning is intentionally not guessed.", recommendation: "Update the console schema and event-code mapping from the matching firmware revision.", sequences: [event.sequence] });
    }
    if (event.confidence !== 1 && event.confidence !== 2) {
      findings.push({ severity: "warning", title: "Unknown confidence code", detail: "Event " + event.sequence + " contains confidence value " + event.confidence + ", which is not defined by this firmware schema.", recommendation: "Preserve the raw value and update the event decoder against the matching firmware header.", sequences: [event.sequence] });
    }
    if (event.outcome !== 0 && event.outcome !== 1 && event.outcome !== 2) {
      findings.push({ severity: "warning", title: "Unknown outcome code", detail: "Event " + event.sequence + " contains outcome value " + event.outcome + ", which is not defined by this firmware schema.", recommendation: "Do not infer success or failure from an unknown outcome code; verify the firmware schema revision.", sequences: [event.sequence] });
    }
    if (event.fault_type === 1) {
      findings.push({ severity: "info", title: "Correctable ECC event", detail: "The firmware recorded a correctable single-bit observation. A corrected event is not, by itself, proof of permanent media failure or a wear-life estimate.", recommendation: "Track recurrence by block and correlate with later integrity checks; preserve the raw evidence byte.", sequences: [event.sequence] });
    }
    if (event.fault_type === 2) {
      findings.push({ severity: "warning", title: "Storage integrity event", detail: "The firmware recorded a storage/task integrity fault. This event code does not identify the physical cause on its own.", recommendation: "Correlate with transport health, backup verification, journal quorum and subsequent recovery outcomes before assigning a root cause.", sequences: [event.sequence] });
    }
    if (event.fault_type === 3) {
      findings.push({ severity: "info", title: "Suspect-state recovery resumed", detail: "The firmware observed a task whose active block was already marked suspect and resumed the recovery path. This is state continuity evidence, not necessarily a new independent media failure.", recommendation: "Inspect the prior ledger window and persisted block map; avoid counting this as a new physical fault without corroborating evidence.", sequences: [event.sequence] });
    }
    if (event.fault_type === 4) {
      findings.push({ severity: event.outcome === 2 ? "critical" : "warning", title: "Backup integrity fault", detail: "The backup copy failed its integrity check. The event does not establish that the active copy is a verified recovery source.", recommendation: "Never repair a backup from itself. Require an independently verified active payload, healthy transport and journal quorum before backup repair.", sequences: [event.sequence] });
    }    if (event.fault_type === 1 && (event.evidence & 0x01) === 0) {
      findings.push({ severity: "critical", title: "Correctable-bit event lacks ECC evidence", detail: "The event code reports a correctable single-bit event, but the firmware evidence byte does not set ECC_CORRECTED.", recommendation: "Treat this as an event serialization or firmware-schema mismatch. Verify the raw record before using it as a reliability observation.", sequences: [event.sequence] });
    }
    if (event.fault_type === 5) {
      if ((event.evidence & 0x40) === 0) {
        findings.push({ severity: "critical", title: "Read-instability event lacks TRC evidence", detail: "The event code reports read instability, but the firmware evidence byte does not set READ_INSTABILITY.", recommendation: "Treat this as an event serialization or firmware-schema mismatch and verify the raw record.", sequences: [event.sequence] });
      }
      findings.push({ severity: "warning", title: "Unstable read observation", detail: "TRC did not establish an identical stable failure sample. A transient read-path anomaly must not be treated as confirmed media damage.", recommendation: "Repeat read-only sampling and inspect transport health. Do not quarantine, remap or consume a spare based on this event alone.", sequences: [event.sequence] });
    }
    if (event.fault_type >= 6 && event.fault_type <= 9 && (event.evidence & 0x80) === 0) {
      findings.push({ severity: "critical", title: "ECRG event lacks gate evidence marker", detail: "The event code is an ECRG decision, but the firmware evidence byte does not set ECRG_GATE.", recommendation: "Preserve the raw event and verify the firmware/console schema pairing before trusting the decision trace.", sequences: [event.sequence] });
    }
    if (event.fault_type === 6) {
      const m = event.gate_evidence_mask;
      const missing = [];
      if (!(m & 0x001)) missing.push("stable fault confirmation");
      if (!(m & 0x100)) missing.push("healthy transport");
      if (!(m & 0x200)) missing.push("2-of-3 journal quorum");
      if (missing.length === 0) {
        findings.push({ severity: "critical", title: "Deferred decision conflicts with gate evidence", detail: "The current C gate returns DEFER only when stable-fault, transport-health or journal-quorum preconditions are missing. The exported mask shows all three as present.", recommendation: "Treat this as a firmware/telemetry consistency fault. Preserve the raw capture and verify the exact firmware build and event serialization.", sequences: [event.sequence] });
      } else {
        findings.push({ severity: "warning", title: "Recovery was deferred", detail: "Recorded gate evidence does not include: " + missing.join(", ") + ".", recommendation: "Keep recovery non-destructive. Restore healthy transport/quorum and obtain stable fault corroboration before retrying.", sequences: [event.sequence] });
      }
    }
    if (event.fault_type === 7) {
      const m = event.gate_evidence_mask;
      const missing = [];
      if (!(m & 0x001)) missing.push("stable fault confirmation");
      if (!(m & 0x100)) missing.push("healthy transport");
      if (!(m & 0x200)) missing.push("2-of-3 journal quorum");
      findings.push({ severity: "critical", title: missing.length ? "Rejected decision conflicts with gate preconditions" : "Recovery action rejected", detail: missing.length ? "The C gate returns DEFER before REJECT when these preconditions are absent: " + missing.join(", ") + "." : "The base stable-fault, transport and journal-quorum preconditions are present, but the requested action did not satisfy its action-specific classifier/source requirements.", recommendation: "Preserve the current media state. Review the raw gate evidence and retry only through the deterministic firmware state machine after correcting the evidence.", sequences: [event.sequence] });
    }
    if (event.fault_type === 8) {
      const m = event.gate_evidence_mask;
      const stable = (m & 0x001) !== 0;
      const infra = (m & 0x100) !== 0 && (m & 0x200) !== 0;
      const classifier = (m & (0x002 | 0x004 | 0x008 | 0x010)) !== 0 || ((m & 0x0c0) === 0x0c0);
      const source = (m & (0x020 | 0x040)) !== 0;
      if (!stable || !infra || !classifier || !source) {
        findings.push({ severity: "critical", title: "Relocation authorization evidence is inconsistent", detail: "The event code says relocation was authorized, but the supplied ECRG mask does not satisfy the gate predicates encoded by this firmware version.", recommendation: "Treat this record as a telemetry/schema integrity issue. Do not infer that firmware actually authorized a destructive action; verify the raw event and firmware revision.", sequences: [event.sequence] });
      } else {
        findings.push({ severity: "info", title: "Relocation gate predicates present", detail: "The event contains stable fault evidence, healthy transport, journal quorum and a verified recovery-source predicate. Authorization is not completion.", recommendation: "Check the subsequent outcome event and replacement readback evidence to determine whether relocation actually completed.", sequences: [event.sequence] });
      }
    }
    if (event.fault_type === 9) {
      const m = event.gate_evidence_mask;
      const valid = (m & 0x001) && (m & 0x080) && (m & 0x040) && (m & 0x100) && (m & 0x200);
      findings.push({ severity: valid ? "info" : "critical", title: valid ? "Backup repair gate predicates present" : "Backup repair authorization evidence is inconsistent", detail: valid ? "Stable evidence, a backup integrity fault, independently verified active payload, healthy transport and journal quorum are all recorded. Authorization is not proof of a completed write." : "The recorded mask is missing one or more required predicates for backup repair in this firmware version.", recommendation: "Verify the later write/readback result. Never use the damaged backup as the source for its own repair.", sequences: [event.sequence] });
    }
  }

  const blockCounts = new Map<number, number>();
  const taskCounts = new Map<number, number>();
  for (const event of events) {
    blockCounts.set(event.block_id, (blockCounts.get(event.block_id) || 0) + 1);
    taskCounts.set(event.task_id, (taskCounts.get(event.task_id) || 0) + 1);
    if ((event.fault_type < 6 || event.fault_type > 9) && event.gate_evidence_mask !== 0) {
      findings.push({ severity: "warning", title: "Unexpected ECRG trace on non-gate event", detail: `Event ${event.sequence} is not an ECRG event code but carries a non-zero gate mask.`, recommendation: "Check telemetry schema alignment and firmware/console revision pairing.", sequences: [event.sequence] });
    }
    if ((event.gate_evidence_mask & ~0x3ff) !== 0) {
      findings.push({ severity: "warning", title: "Unknown ECRG mask bits", detail: `Event ${event.sequence} contains ECRG bits not defined by this schema version.`, recommendation: "Do not infer semantics for unknown bits. Update the console against the matching firmware header.", sequences: [event.sequence] });
    }
    if (event.fault_type === 8 || event.fault_type === 9) {
      if (event.outcome === 0) findings.push({ severity: "warning", title: "Gate authorization has no recorded completion outcome", detail: `Event ${event.sequence} records authorization, while its outcome remains pending. Authorization alone is not proof of a completed recovery operation.`, recommendation: "Inspect the next ledger snapshot and replacement/repair readback evidence. Do not assume that data was relocated or repaired.", sequences: [event.sequence] });
      if (event.outcome === 2) findings.push({ severity: "critical", title: "Authorized operation ended in failure", detail: `Event ${event.sequence} records an authorized gate decision but a failed outcome.`, recommendation: "Preserve the fault ledger and persistent state. Inspect the exact failing storage operation and quorum state; do not bypass the gate.", sequences: [event.sequence] });
    } else if (event.outcome === 2) {
      findings.push({ severity: "critical", title: "Firmware event ended in failure", detail: `Event ${event.sequence} has a failed outcome.`, recommendation: "Correlate this event with the system state, storage transport diagnostics and the subsequent journal generation.", sequences: [event.sequence] });
    }
  }
  for (const [block, count] of blockCounts) if (count >= 3) {
    findings.push({ severity: "warning", title: `Repeated fault activity on block ${block}`, detail: `The capture contains ${count} events associated with the same block. This is a recurrence indicator, not a wear-life estimate.`, recommendation: "Review the ordered event sequence and confirm whether the block was quarantined or remained active. Avoid inferring physical wear without measured data.", sequences: events.filter(event => event.block_id === block).map(event => event.sequence) });
  }
  for (const [task, count] of taskCounts) if (count >= 4) {
    findings.push({ severity: "info", title: `Repeated diagnostic activity for task ${task}`, detail: `The capture contains ${count} events associated with the same task.`, recommendation: "Inspect whether repeated events are a single recovery episode, a recurring workload issue or duplicate capture records.", sequences: events.filter(event => event.task_id === task).map(event => event.sequence) });
  }

  const ordered = orderEventsBySequence(events);
  const seen = new Set<number>();
  const duplicates = ordered.filter(event => seen.has(event.sequence) || !seen.add(event.sequence));
  if (duplicates.length) findings.push({ severity: "warning", title: "Duplicate event sequence numbers", detail: "Found " + duplicates.length + " repeated sequence record(s). The ledger may have wrapped, records may have been merged, or the capture may contain duplicates.", recommendation: "Retain the original capture and compare sequence, timestamp and block/task identifiers before treating records as independent observations.", sequences: duplicates.map(event => event.sequence) });

  const uniqueSequences = [...new Set(ordered.map(event => event.sequence))];
  let gaps = 0;
  for (let i = 1; i < uniqueSequences.length; i++) {
    const delta = (uniqueSequences[i] - uniqueSequences[i - 1] + 0x1_0000_0000) % 0x1_0000_0000;
    if (delta > 1) gaps++;
  }
  if (gaps) findings.push({ severity: "info", title: "Event sequence gaps", detail: "Detected " + gaps + " missing interval(s) inside the observed uint32 sequence window. Natural sequence wrap is handled and is not counted as data loss.", recommendation: "Capture the event ledger promptly after a fault. The bounded volatile ledger can overwrite older events; missing records do not prove that no intermediate transition occurred.", sequences: [] });

  if (events.length && events.every(event => event.gate_evidence_mask === 0)) {
    findings.push({ severity: "info", title: "No ECRG trace records in this capture", detail: "The capture contains no populated ECRG predicate masks. This can be normal for non-gate events or an older/partial capture.", recommendation: "Use EVENTS JSON after the relevant recovery cycle and confirm that the firmware exports gate events for the scenario being investigated.", sequences: [] });
  }
  if (!findings.length) findings.push({ severity: "info", title: "No deterministic rule violations detected", detail: "The supplied events passed the local consistency checks. This is not proof that the hardware is healthy or that no unrecorded fault occurred.", recommendation: "Correlate this capture with firmware build identity, physical measurements and the validation record.", sequences: [] });
  return findings;
}

export function buildDiagnosticReport(events: AegisFaultEvent[], findings: DiagnosticFinding[]) {
  const lines = [
    "# AEGISMEM Offline Diagnostic Report",
    "",
    `- Generated: ${new Date().toISOString()}`,
    "- Analysis mode: deterministic, local, no network or AI provider",
    "- Firmware remains the sole authority for recovery and persistent-storage actions",
    `- Events analysed: ${events.length}`,
    "",
    "## Event summary",
    ...Object.entries(events.reduce<Record<string, number>>((acc, event) => { acc[String(event.fault_type)] = (acc[String(event.fault_type)] || 0) + 1; return acc; }, {})).map(([code, count]) => `- ${EVENT_DEFINITIONS[Number(code)]?.name || `Unknown code ${code}`}: ${count}`),
    "",
    "## Deterministic findings",
    ...findings.flatMap((finding, index) => [`### ${index + 1}. [${finding.severity.toUpperCase()}] ${finding.title}`, finding.detail, `Recommended check: ${finding.recommendation}`, finding.sequences.length ? `Sequences: ${finding.sequences.join(", ")}` : "Sequences: not event-specific", ""]),
    "## Event ledger",
    "| Sequence | Time (ms) | Event | Task | Block | Evidence | Confidence | Outcome | ECRG mask |",
    "|---:|---:|---|---:|---:|---:|---:|---:|---:|",
    ...orderEventsBySequence(events).map(event => `| ${event.sequence} | ${event.timestamp_ms} | ${EVENT_DEFINITIONS[event.fault_type]?.name || `Unknown ${event.fault_type}`} | ${event.task_id} | ${event.block_id} | 0x${event.evidence.toString(16).padStart(2, "0")} | ${event.confidence} | ${["Pending", "Recovered", "Failed"][event.outcome] || `Unknown ${event.outcome}`} | 0x${event.gate_evidence_mask.toString(16).padStart(3, "0")} |`),
    "",
    "## Limitations",
    "- The firmware fault ledger is bounded and volatile; this report only describes the supplied capture.",
    "- Local rule checks are not a physical diagnosis, safety certification, FIT/FMEDA analysis or proof of successful recovery.",
    "- Event meanings are tied to the firmware event schema; unknown codes are not guessed.",
    "- No network request, external model, storage write or recovery command was performed."
  ];
  return lines.join("\n");
}
