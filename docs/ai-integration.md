# AEGISMEM intelligence architecture

## Current release: deterministic intelligence is built in; AI providers are disabled

AEGISMEM remains useful without network access, API credentials, a model runtime or a cloud account. The current web console performs deterministic, local analysis of the firmware fault ledger. It does not call an AI model, upload telemetry or expose a remote diagnosis endpoint.

### Built-in engineering features

- Version-aligned decoding of the nine defined firmware event codes, evidence byte and ten ECRG predicate bits.
- Event-ledger consistency checks for duplicate sequences, missing sequence intervals, uint32 wrap, unknown event/confidence/outcome codes and unexpected gate masks.
- TRC interpretation that treats unstable reads as a reason to defer destructive recovery, not proof of permanent media damage.
- ECRG consistency checks against the actual C gate preconditions for deferred, rejected, relocation-authorized and backup-repair-authorized events.
- Explicit separation between authorization and a completed recovery outcome.
- Sequence-ordered fault/recovery timeline, per-event inspector, capture statistics and deterministic findings.
- Local Markdown report, versioned JSON and CSV export.
- JSON/JSONL file import and optional interactive Web Serial capture.

All analysis runs in the browser. No diagnostic feature writes to FRAM or NOR, issues a firmware recovery command, commits a journal, remaps a block, erases storage, resets the MCU or services the watchdog.

## Firmware diagnostics boundary

The UART command path is split into two compile-time layers:

- **AEGIS_ENABLE_UART_DIAGNOSTICS** defaults ON and exposes only HELP, STATUS and EVENTS JSON.
- **AEGIS_ENABLE_UART_FAULT_INJECTION** defaults OFF and is a separate lab-only option. It is required for APP READ, APP FILL, FAULT FLIP, FAULT BUS, FAULT TIMEOUT and FAULT CLEAR.

The browser uses only EVENTS JSON. The production read-only profile cannot write application records or arm fault injection. The lab profile must be deliberately enabled at build time and must not be used as a production image.

The UART stream is JSON Lines with a version header, aegismem-fault-events-v1. Browser capture is bounded to 30 seconds, 64 events, 256 KB and 2 KB per line. The firmware fault ledger itself is currently eight entries, volatile and not a persistent audit log. The browser does not deduplicate records, because duplicate sequence detection is part of the analysis.

## Architecture layers

1. **Firmware evidence source** - bounded event ledger emitted by the C recovery engine. The ledger is volatile and is not a persistent audit log.
2. **Versioned telemetry schema** - UART JSONL begins with the aegismem-fault-events-v1 header, followed by normalized numeric records. Unknown declared schema versions are rejected; legacy unversioned arrays remain supported.
3. **Deterministic diagnostic engine** - local decoding, ECRG consistency checks, sequence analysis and recurrence indicators. This is the baseline capability and remains available offline.
4. **Evidence exports** - Markdown report, versioned JSON and CSV generated locally from the selected capture.
5. **Future AI contract** - provider-neutral interfaces, privacy rules, consent validation, response validation and bounded invocation. No provider is currently registered or invoked.

## Future AI provider architecture

The TypeScript contract is in web/src/lib/ai-contract.ts. It defines aegismem.ai-diagnostic.v1 and the following future components:

- **Provider descriptor and registry:** identifies local, self-hosted or cloud deployment. Unsafe descriptors are rejected; duplicate provider IDs are rejected.
- **Request builder:** requires explicit, provider-specific operator consent with a scope and expiry. It sends only normalized numeric fault events and bounded deterministic findings. Unrecognized event fields are stripped. The optional operator question is sanitized and limited to 500 characters.
- **Provider adapter:** must run server-side. Browser code must never receive provider credentials. Local inference should be preferred where practical.
- **Response validator:** accepts only the matching contract version, requires advisoryOnly: true, limits response size, permits only low/medium-confidence hypotheses and requires every observation/hypothesis to cite event sequence numbers present in the request.
- **Bounded invocation:** applies a timeout and abort signal. A malformed, ungrounded or late response is rejected; deterministic findings remain available.

A provider descriptor must declare:
- No hardware-control tools.
- Sanitized telemetry only.
- No model-training use of submitted data.
- No retention or ephemeral-only retention.
- A declared data region.
- Network independence when deployment is local.

Cloud use additionally requires explicit per-request operator consent, authentication, rate limiting, budget controls and provider data-handling review. The current release has no active AI endpoint, provider SDK, API key requirement or inference call.

## Non-negotiable safety boundary

- The deterministic C firmware remains the only authority for TRC, ECRG, journal quorum, quarantine, relocation, backup repair and watchdog behaviour.
- AI providers receive no hardware-control tools or write-capable credentials.
- No AI response can authorize or trigger NOR/FRAM writes, erase, remap, journal commit, reset or watchdog service.
- No raw memory image, credential, secret or unrestricted log is sent to a provider.
- A missing model, failed network, malformed response or provider outage must not reduce core storage integrity or recovery capability.
- AI output is advisory, evidence-linked and explicitly uncertain. It is not a safety certification or diagnosis guarantee.
- AI output is never parsed as a command, firmware configuration or state-machine input.

## Validation and limitations

- Firmware event formatting and read-only/lab UART profiles are covered by separate host tests.
- Browser telemetry parsing validates schema, event count and numeric ranges before analysis.
- Deterministic diagnostic rules and the future AI contract have local automated tests included in the web build.
- Web Serial requires a supported Chromium browser over HTTPS and an interactive operator session.
- The firmware event ledger is bounded and volatile; events can be overwritten or lost on reset.
- The timeline orders uint32 event sequences across wrap. A sequence gap is only a capture-consistency indicator, not proof of a lost fault.
- No physical UART capture, assembled-board bring-up or live AI inference is claimed.