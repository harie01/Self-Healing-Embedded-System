export const AEGIS_FAULT_EVENT_SCHEMA = "aegismem-fault-events-v1" as const;

export type AegisFaultEvent = {
  sequence: number;
  timestamp_ms: number;
  fault_type: number;
  task_id: number;
  block_id: number;
  evidence: number;
  confidence: number;
  outcome: number;
  gate_evidence_mask: number;
};

const integer = (value: unknown, min: number, max: number): number => {
  if (typeof value !== "number" || !Number.isSafeInteger(value) || value < min || value > max) {
    throw new Error("Telemetry contains an invalid numeric field.");
  }
  return value;
};

function normalizeEvent(value: unknown): AegisFaultEvent {
  if (!value || typeof value !== "object" || Array.isArray(value)) {
    throw new Error("Each telemetry event must be a JSON object.");
  }
  const row = value as Record<string, unknown>;
  return {
    sequence: integer(row.sequence, 0, 0xffffffff),
    timestamp_ms: integer(row.timestamp_ms, 0, 0xffffffff),
    fault_type: integer(row.fault_type, 0, 255),
    task_id: integer(row.task_id, 0, 255),
    block_id: integer(row.block_id, 0, 255),
    evidence: integer(row.evidence, 0, 255),
    confidence: integer(row.confidence, 0, 255),
    outcome: integer(row.outcome, 0, 255),
    gate_evidence_mask: integer(row.gate_evidence_mask ?? 0, 0, 0xffff),
  };
}

function checkSchema(row: Record<string, unknown>) {
  if (row.schema !== undefined && row.schema !== AEGIS_FAULT_EVENT_SCHEMA) {
    throw new Error("Unsupported telemetry schema: " + String(row.schema) + ".");
  }
}

/** Parses one UART JSONL line. Non-event diagnostic/banner lines return null. */
export function parseFaultEventLine(line: string): AegisFaultEvent | null {
  let parsed: unknown;
  try { parsed = JSON.parse(line.trim()); }
  catch {
    const candidate = line.trimStart();
    if (candidate.startsWith("{")) {
      throw new Error("Malformed JSON UART record.");
    }
    return null;
  }
  if (!parsed || typeof parsed !== "object" || Array.isArray(parsed)) return null;
  const row = parsed as Record<string, unknown>;
  if (row.schema !== undefined) {
    checkSchema(row);
    if (row.format !== "jsonl") throw new Error("Unsupported telemetry stream format.");
    return null;
  }
  if (row.sequence === undefined) return null;
  return normalizeEvent(parsed);
}

/** Accepts versioned envelopes, legacy arrays, one event, or JSON Lines with an optional schema header. */
export function parseFaultEvents(source: string): AegisFaultEvent[] {
  if (source.length > 256_000) throw new Error("Telemetry file exceeds the 256 KB limit.");
  let values: unknown;
  try {
    const parsed: unknown = JSON.parse(source);
    if (Array.isArray(parsed)) values = parsed;
    else if (parsed && typeof parsed === "object" && !Array.isArray(parsed)) {
      const row = parsed as Record<string, unknown>;
      checkSchema(row);
      if (row.format !== undefined && row.format !== "json" && row.format !== "jsonl") throw new Error("Unsupported telemetry stream format.");
      if (Array.isArray(row.events)) values = row.events;
      else if (typeof row.sequence === "number") values = [parsed];
      else if (row.schema === AEGIS_FAULT_EVENT_SCHEMA && row.format === "jsonl") values = [];
      else throw new Error("JSON must be an event, an array, or a versioned object containing an events array.");
    } else {
      throw new Error("JSON must be an event, an array, or a versioned object containing an events array.");
    }
  } catch (error) {
    if (error instanceof Error &&
      (error.message.startsWith("JSON must") ||
       error.message.startsWith("Unsupported telemetry schema") ||
       error.message.startsWith("Unsupported telemetry stream format"))) throw error;
    const rows = source.split(/\r?\n/).map(line => line.trim()).filter(Boolean);
    if (rows.length === 0) throw new Error("The file contains no telemetry records.");
    const records: unknown[] = [];
    for (let index = 0; index < rows.length; index++) {
      let value: unknown;
      try { value = JSON.parse(rows[index]) as unknown; }
      catch { throw new Error("Invalid JSON on line " + (index + 1) + "."); }
      if (value && typeof value === "object" && !Array.isArray(value)) {
        const row = value as Record<string, unknown>;
        if (row.schema !== undefined) {
          checkSchema(row);
          if (row.format !== "jsonl") throw new Error("Unsupported telemetry stream format.");
          continue;
        }
        if (Array.isArray(row.events)) {
          records.push(...row.events);
          continue;
        }
      }
      records.push(value);
    }
    values = records;
  }
  if (!Array.isArray(values) || values.length === 0) throw new Error("No telemetry events were found.");
  if (values.length > 64) throw new Error("A maximum of 64 events can be analysed per request.");
  return values.map(normalizeEvent);
}