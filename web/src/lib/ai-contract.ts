/**
 * Future AI extension contract only.
 *
 * No provider is registered or invoked in this release. This module defines the
 * validation and privacy boundary a future server-side adapter must satisfy.
 * The deterministic C firmware remains the only recovery authority.
 */
import { AEGIS_FAULT_EVENT_SCHEMA, parseFaultEvents, type AegisFaultEvent } from "./telemetry";
import type { DiagnosticFinding } from "./diagnostics";

export const AEGIS_AI_CONTRACT_VERSION = "aegismem.ai-diagnostic.v1" as const;
export const AEGIS_AI_MAX_EVENTS = 64;
export const AEGIS_AI_MAX_QUESTION_CHARS = 500;

export type AegisAiConsent = {
  explicitlyGranted: true;
  providerId: string;
  scope: "fault-events-and-deterministic-findings";
  expiresAt: string;
};

export type AegisAiRequest = {
  contract: typeof AEGIS_AI_CONTRACT_VERSION;
  firmwareSchema: typeof AEGIS_FAULT_EVENT_SCHEMA;
  events: AegisFaultEvent[];
  deterministicFindings: DiagnosticFinding[];
  operatorQuestion?: string;
  consent: AegisAiConsent;
};

export type AegisAiResponse = {
  contract: typeof AEGIS_AI_CONTRACT_VERSION;
  summary: string;
  corroboratedObservations: Array<{ statement: string; evidenceSequences: number[] }>;
  hypotheses: Array<{ statement: string; confidence: "low" | "medium"; evidenceSequences: number[] }>;
  unknowns: string[];
  safeReadOnlyChecks: string[];
  blockedRecommendations: string[];
  advisoryOnly: true;
};

export type AegisAiProviderDescriptor = {
  id: string;
  version: string;
  deployment: "local" | "self-hosted" | "cloud";
  supportsNoNetwork: boolean;
  acceptsOnlySanitizedTelemetry: true;
  hasHardwareControlTools: false;
  dataRetention: "none" | "ephemeral";
  trainingUse: "never";
  dataRegion: "local" | "operator-controlled" | string;
};

export interface AegisAiProvider {
  readonly descriptor: AegisAiProviderDescriptor;
  analyse(request: AegisAiRequest, signal?: AbortSignal): Promise<AegisAiResponse>;
}

export const FUTURE_AI_GUARDRAILS = Object.freeze([
  "The deterministic C firmware is the only recovery authority.",
  "AI output is advisory and cannot be parsed into executable firmware commands.",
  "No provider receives raw memory images, credentials, secrets or unrestricted logs.",
  "Every observation and hypothesis must cite known event sequence numbers.",
  "Hypotheses are limited to low or medium confidence; the provider cannot certify a fault.",
  "The provider must have no write, erase, remap, reset, watchdog or journal-commit tools.",
  "The product must remain fully useful when every AI provider is unavailable.",
  "Provider credentials and model calls must remain server-side.",
  "Cloud use requires per-request explicit consent, a declared data region and a no-training/ephemeral-retention provider policy.",
  "Malformed, timed-out or unavailable providers must fail closed to deterministic findings."
] as const);

export function validateAiProviderDescriptor(value: AegisAiProviderDescriptor): string[] {
  const errors: string[] = [];
  if (!/^[a-z0-9][a-z0-9._-]{1,63}$/i.test(value.id)) errors.push("Provider id is invalid.");
  if (!value.version || value.version.length > 64) errors.push("Provider version is missing or too long.");
  if (!["local", "self-hosted", "cloud"].includes(value.deployment)) errors.push("Provider deployment is unsupported.");
  if (typeof value.supportsNoNetwork !== "boolean") errors.push("Provider network capability must be declared.");
  if (value.acceptsOnlySanitizedTelemetry !== true) errors.push("Provider must accept sanitized telemetry only.");
  if (value.hasHardwareControlTools !== false) errors.push("Provider must not expose hardware-control tools.");
  if (value.trainingUse !== "never") errors.push("Provider training use must be explicitly disabled.");
  if (value.dataRetention !== "none" && value.dataRetention !== "ephemeral") errors.push("Provider retention must be none or ephemeral.");
  if (!value.dataRegion || value.dataRegion.length > 80) errors.push("Provider data region must be declared.");
  if (value.deployment === "local" && !value.supportsNoNetwork) errors.push("Local providers must operate without network access.");
  return errors;
}

export function createAegisAiRequest(
  providerId: string,
  events: AegisFaultEvent[],
  deterministicFindings: DiagnosticFinding[],
  consent: AegisAiConsent | null,
  operatorQuestion?: string
): AegisAiRequest {
  if (!Array.isArray(events) || events.length === 0 || events.length > AEGIS_AI_MAX_EVENTS) throw new Error("AI request event count is outside the allowed range.");
  if (!Array.isArray(deterministicFindings)) throw new Error("Deterministic findings must be an array.");
  if (!consent || consent.explicitlyGranted !== true) throw new Error("Explicit operator consent is required.");
  if (consent.providerId !== providerId) throw new Error("Consent does not match the selected provider.");
  if (consent.scope !== "fault-events-and-deterministic-findings") throw new Error("Consent scope is invalid.");
  const expiry = Date.parse(consent.expiresAt);
  if (!Number.isFinite(expiry) || expiry <= Date.now()) throw new Error("Operator consent is expired or invalid.");
  if (typeof providerId !== "string" || providerId.trim().length === 0) throw new Error("A provider id is required.");
  if (events.length === 0 || events.length > AEGIS_AI_MAX_EVENTS) throw new Error("AI request event count is outside the allowed range.");
  const normalizedEvents = parseFaultEvents(JSON.stringify(events));
  const knownSequences = new Set(normalizedEvents.map(event => event.sequence));
  const sanitizedEvents = normalizedEvents.map(event => ({
    sequence: event.sequence,
    timestamp_ms: event.timestamp_ms,
    fault_type: event.fault_type,
    task_id: event.task_id,
    block_id: event.block_id,
    evidence: event.evidence,
    confidence: event.confidence,
    outcome: event.outcome,
    gate_evidence_mask: event.gate_evidence_mask
  }));
  const sanitizedFindings = deterministicFindings.slice(0, 128).map(finding => ({
    severity: finding.severity,
    title: finding.title.slice(0, 160),
    detail: finding.detail.slice(0, 600),
    recommendation: finding.recommendation.slice(0, 400),
    sequences: finding.sequences.filter(sequence => knownSequences.has(sequence)).slice(0, AEGIS_AI_MAX_EVENTS)
  }));
  if (operatorQuestion !== undefined && typeof operatorQuestion !== "string") throw new Error("Operator question must be text.");
  const question = operatorQuestion?.replace(/[\u0000-\u001f\u007f]/g, " ").trim().slice(0, AEGIS_AI_MAX_QUESTION_CHARS);
  return {
    contract: AEGIS_AI_CONTRACT_VERSION,
    firmwareSchema: AEGIS_FAULT_EVENT_SCHEMA,
    events: sanitizedEvents,
    deterministicFindings: sanitizedFindings,
    ...(question ? { operatorQuestion: question } : {}),
    consent: { ...consent }
  };
}

export function validateAegisAiResponse(
  value: unknown,
  request: AegisAiRequest
): string[] {
  const errors: string[] = [];
  if (!value || typeof value !== "object" || Array.isArray(value)) {
    return ["AI response must be a JSON object."];
  }
  const response = value as Record<string, unknown>;
  const knownSequences = new Set(request.events.map(event => event.sequence));
  if (response.contract !== AEGIS_AI_CONTRACT_VERSION) errors.push("AI response contract version mismatch.");
  if (response.advisoryOnly !== true) errors.push("AI response is not explicitly advisory-only.");
  if (typeof response.summary !== "string" || response.summary.length > 1200) errors.push("AI summary is missing or exceeds its limit.");

  const observations = response.corroboratedObservations;
  if (!Array.isArray(observations) || observations.length > 32) errors.push("Corroborated observations exceed the allowed shape.");
  else for (const raw of observations) {
    if (!raw || typeof raw !== "object" || Array.isArray(raw)) {
      errors.push("A corroborated observation is malformed.");
      continue;
    }
    const item = raw as Record<string, unknown>;
    const sequences = item.evidenceSequences;
    if (typeof item.statement !== "string" || item.statement.length === 0 || item.statement.length > 400 ||
        !Array.isArray(sequences) || sequences.length === 0 ||
        sequences.some(sequence => typeof sequence !== "number" || !knownSequences.has(sequence))) {
      errors.push("A corroborated observation has invalid or ungrounded evidence.");
    }
  }

  const hypotheses = response.hypotheses;
  if (!Array.isArray(hypotheses) || hypotheses.length > 32) errors.push("Hypotheses exceed the allowed shape.");
  else for (const raw of hypotheses) {
    if (!raw || typeof raw !== "object" || Array.isArray(raw)) {
      errors.push("A hypothesis is malformed.");
      continue;
    }
    const item = raw as Record<string, unknown>;
    const sequences = item.evidenceSequences;
    if (typeof item.statement !== "string" || item.statement.length === 0 || item.statement.length > 400 ||
        (item.confidence !== "low" && item.confidence !== "medium") ||
        !Array.isArray(sequences) || sequences.length === 0 ||
        sequences.some(sequence => typeof sequence !== "number" || !knownSequences.has(sequence))) {
      errors.push("A hypothesis has invalid confidence or ungrounded evidence.");
    }
  }

  for (const [label, list, limit] of [
    ["unknowns", response.unknowns, 32],
    ["safeReadOnlyChecks", response.safeReadOnlyChecks, 32],
    ["blockedRecommendations", response.blockedRecommendations, 32]
  ] as const) {
    if (!Array.isArray(list) || list.length > limit || list.some(item => typeof item !== "string" || item.length > 400)) {
      errors.push("AI " + label + " list is invalid or exceeds its limit.");
    }
  }
  return [...new Set(errors)];
}

export async function requestAegisAiAdvisory(
  provider: AegisAiProvider,
  request: AegisAiRequest,
  timeoutMs = 15_000
): Promise<AegisAiResponse> {
  if (!provider || typeof provider !== "object" || typeof provider.analyse !== "function") throw new Error("A valid provider adapter is required.");
  if (!request || typeof request !== "object" ||
      request.contract !== AEGIS_AI_CONTRACT_VERSION ||
      request.firmwareSchema !== AEGIS_FAULT_EVENT_SCHEMA) throw new Error("AI request contract/schema mismatch.");
  const descriptorErrors = validateAiProviderDescriptor(provider.descriptor);
  if (descriptorErrors.length) throw new Error(descriptorErrors.join(" "));
  if (!request.consent || request.consent.explicitlyGranted !== true ||
      request.consent.scope !== "fault-events-and-deterministic-findings") throw new Error("Explicit, correctly scoped consent is required.");
  if (request.consent.providerId !== provider.descriptor.id) throw new Error("Consent does not match the provider.");

  const safeRequest = createAegisAiRequest(
    provider.descriptor.id,
    request.events,
    request.deterministicFindings,
    request.consent,
    request.operatorQuestion
  );
  const expiry = Date.parse(safeRequest.consent.expiresAt);
  if (!Number.isFinite(expiry) || expiry <= Date.now()) throw new Error("Operator consent expired before provider invocation.");

  const boundedTimeout = Math.min(Math.max(timeoutMs, 1_000), 30_000);
  const controller = new AbortController();
  let timeoutHandle: ReturnType<typeof setTimeout> | undefined;
  try {
    const timeout = new Promise<never>((_, reject) => {
      timeoutHandle = setTimeout(() => {
        controller.abort();
        reject(new Error("AI provider timed out; deterministic diagnostics remain authoritative."));
      }, boundedTimeout);
    });
    const response = await Promise.race([provider.analyse(safeRequest, controller.signal), timeout]);
    const errors = validateAegisAiResponse(response, safeRequest);
    if (errors.length) throw new Error("AI response rejected: " + errors.join(" "));
    return response;
  } finally {
    if (timeoutHandle !== undefined) clearTimeout(timeoutHandle);
  }
}

export class AegisAiProviderRegistry {
  private readonly providers = new Map<string, AegisAiProvider>();

  register(provider: AegisAiProvider): void {
    const errors = validateAiProviderDescriptor(provider.descriptor);
    if (errors.length) throw new Error(errors.join(" "));
    if (this.providers.has(provider.descriptor.id)) throw new Error("Provider id is already registered.");
    this.providers.set(provider.descriptor.id, provider);
  }

  get(providerId: string): AegisAiProvider | undefined {
    return this.providers.get(providerId);
  }

  list(): AegisAiProviderDescriptor[] {
    return [...this.providers.values()].map(provider => ({ ...provider.descriptor }));
  }
}