import { useEffect, useMemo, useRef, useState } from "react";
import { Activity, Download, FileUp, PlugZap, ShieldCheck, Square } from "lucide-react";
import { analyseEvents, buildDiagnosticReport, decodeFlags, ECRG_FLAGS, EVENT_DEFINITIONS, EVIDENCE_FLAGS, orderEventsBySequence } from "../lib/diagnostics";
import { parseFaultEventLine, parseFaultEvents, type AegisFaultEvent } from "../lib/telemetry";

type WebSerialPort = {
  open(options: { baudRate: number }): Promise<void>;
  close(): Promise<void>;
  readable: ReadableStream<Uint8Array> | null;
  writable: WritableStream<Uint8Array> | null;
};
type WebSerialNavigator = Navigator & { serial?: { requestPort(): Promise<WebSerialPort> } };

export default function Diagnostics() {
  const [events, setEvents] = useState<AegisFaultEvent[]>([]);
  const [fileName, setFileName] = useState("");
  const [error, setError] = useState("");
  const [serialActive, setSerialActive] = useState(false);
  const [selectedSequence, setSelectedSequence] = useState<number | null>(null);
  const serialStopRef = useRef(false);
  const serialReaderRef = useRef<ReadableStreamDefaultReader<Uint8Array> | null>(null);
  const serialPortRef = useRef<WebSerialPort | null>(null);

  const findings = useMemo(() => analyseEvents(events), [events]);
  const orderedEvents = useMemo(() => orderEventsBySequence(events), [events]);
  const selected = events.find(event => event.sequence === selectedSequence) || events[events.length - 1] || null;
  const summary = useMemo(() => ({
    eventTypes: new Set(events.map(event => event.fault_type)).size,
    tasks: new Set(events.map(event => event.task_id)).size,
    failed: events.filter(event => event.outcome === 2).length,
    recovered: events.filter(event => event.outcome === 1).length
  }), [events]);

  useEffect(() => () => {
    serialStopRef.current = true;
    void serialReaderRef.current?.cancel();
    void serialPortRef.current?.close();
  }, []);

  async function loadFile(file?: File) {
    if (!file) return;
    setError("");
    if (file.size > 256_000) {
      setEvents([]);
      setFileName("");
      setError("Telemetry file exceeds the 256 KB limit.");
      return;
    }
    try {
      const parsed = parseFaultEvents(await file.text());
      setEvents(parsed);
      setFileName(file.name);
      setSelectedSequence(parsed[parsed.length - 1].sequence);
    } catch (reason) {
      setEvents([]);
      setFileName("");
      setError(reason instanceof Error ? reason.message : "Could not parse telemetry.");
    }
  }

  async function connectUart() {
    const serial = (navigator as WebSerialNavigator).serial;
    if (!serial) {
      setError("Web Serial is unavailable. Use Chrome or Edge over HTTPS, or upload a JSONL capture.");
      return;
    }
    setError("");
    setEvents([]);
    setFileName("Live UART capture (115200 baud)");
    serialStopRef.current = false;
    let port: WebSerialPort | null = null;
    let reader: ReadableStreamDefaultReader<Uint8Array> | null = null;
    let receivedBytes = 0;
    let receivedEvents = 0;
    let timedOut = false;
    let captureLimitReached = false;
    let timeoutHandle: number | undefined;
    try {
      port = await serial.requestPort();
      await port.open({ baudRate: 115200 });
      serialPortRef.current = port;
      if (!port.writable || !port.readable) throw new Error("The selected serial port has no readable/writable stream.");
      const writer = port.writable.getWriter();
      try { await writer.write(new TextEncoder().encode("EVENTS JSON\r\n")); }
      finally { writer.releaseLock(); }
      reader = port.readable.getReader();
      serialReaderRef.current = reader;
      setSerialActive(true);
      const decoder = new TextDecoder();
      let buffer = "";
      const acceptLine = (rawLine: string) => {
        const line = rawLine.trim();
        if (!line) return;
        if (line.length > 2048) throw new Error("UART record exceeded the 2 KB line limit.");
        const event = parseFaultEventLine(line);
        if (!event) return;
        receivedEvents += 1;
        setEvents(previous => [...previous, event].slice(-64));
        setSelectedSequence(event.sequence);
        if (receivedEvents >= 64) {
          captureLimitReached = true;
          serialStopRef.current = true;
        }
      };
      timeoutHandle = window.setTimeout(() => {
        timedOut = true;
        serialStopRef.current = true;
        void reader?.cancel();
      }, 30_000);
      while (!serialStopRef.current) {
        const result = await reader.read();
        if (result.done) break;
        receivedBytes += result.value.byteLength;
        if (receivedBytes > 256_000) {
          captureLimitReached = true;
          serialStopRef.current = true;
          break;
        }
        buffer += decoder.decode(result.value, { stream: true });
        let newline = buffer.indexOf("\n");
        while (newline >= 0) {
          acceptLine(buffer.slice(0, newline));
          buffer = buffer.slice(newline + 1);
          if (serialStopRef.current) break;
          newline = buffer.indexOf("\n");
        }
        if (buffer.length > 2048) throw new Error("UART stream contained an overlong or unterminated record.");
      }
      buffer += decoder.decode();
      if (buffer.trim() && !captureLimitReached) acceptLine(buffer);
      if (timedOut) setError("UART capture stopped at the 30-second safety limit.");
      else if (captureLimitReached && receivedBytes > 256_000) setError("UART capture stopped at the 256 KB safety limit.");
      else if (captureLimitReached) setError("UART capture reached the 64-event limit.");
      else if (receivedEvents === 0) setError("No JSON fault events were received. Check the firmware read-only diagnostics profile and retry.");
    } catch (reason) {
      setError(reason instanceof Error ? reason.message : "Could not connect to the NUCLEO UART.");
    } finally {
      if (timeoutHandle !== undefined) window.clearTimeout(timeoutHandle);
      setSerialActive(false);
      if (reader) {
        try { await reader.cancel(); } catch { /* stream may already be closed */ }
        try { reader.releaseLock(); } catch { /* lock may already be released */ }
      }
      if (port) { try { await port.close(); } catch { /* port may already be closed */ } }
      serialReaderRef.current = null;
      serialPortRef.current = null;
    }
  }

  async function stopUart() {
    serialStopRef.current = true;
    try { await serialReaderRef.current?.cancel(); } catch { /* connection may already be closed */ }
  }

  function downloadText(filename: string, content: string, type: string) {
    const url = URL.createObjectURL(new Blob([content], { type }));
    const anchor = document.createElement("a");
    anchor.href = url;
    anchor.download = filename;
    anchor.click();
    window.setTimeout(() => URL.revokeObjectURL(url), 1000);
  }

  function exportReport() {
    if (!events.length) return;
    downloadText("aegismem-offline-diagnostic-report.md", buildDiagnosticReport(events, findings), "text/markdown;charset=utf-8");
  }

  function exportJson() {
    if (!events.length) return;
    const payload = { schema: "aegismem-fault-events-v1", events: orderedEvents };
    downloadText("aegismem-fault-events-v1.json", JSON.stringify(payload, null, 2), "application/json;charset=utf-8");
  }

  function exportCsv() {
    if (!events.length) return;
    const rows = [
      ["sequence", "timestamp_ms", "fault_type", "event_name", "task_id", "block_id", "evidence", "confidence", "outcome", "gate_evidence_mask"],
      ...orderedEvents.map(event => [
        event.sequence,
        event.timestamp_ms,
        event.fault_type,
        EVENT_DEFINITIONS[event.fault_type]?.name || "Unknown event " + event.fault_type,
        event.task_id,
        event.block_id,
        "0x" + event.evidence.toString(16).padStart(2, "0"),
        event.confidence,
        event.outcome,
        "0x" + event.gate_evidence_mask.toString(16).padStart(3, "0")
      ])
    ];
    const csv = rows.map(row => row.map(value => '"' + String(value).replace(/"/g, '""') + '"').join(",")).join("\r\n");
    downloadText("aegismem-fault-events.csv", csv, "text/csv;charset=utf-8");
  }

  return <>
    <div className="page-intro">
      <div className="eyebrow">06 / BUILT-IN DIAGNOSTICS</div>
      <h1>Evidence first. No cloud required.</h1>
      <p>Decode the firmware fault ledger locally, inspect TRC and ECRG evidence, detect capture inconsistencies and export an engineering report. This diagnostic console runs locally in the browser; it does not send telemetry to an AI provider or issue storage commands.</p>
    </div>
    <div className="ai-grid">
      <section className="ai-panel">
        <div className="ai-panel-heading"><div className="card-icon"><Activity size={19}/></div><div><h2>Load fault telemetry</h2><p>Read-only UART export at 115200 baud. Versioned JSON/JSONL or legacy JSON array. Capture is capped at 30 seconds, 64 events and 256 KB.</p></div></div>
        <div className="ai-actions">
          <button className="primary-btn" disabled={serialActive} onClick={() => void connectUart()}><PlugZap size={16}/> Connect & export UART</button>
          {serialActive && <button className="secondary-btn" onClick={() => void stopUart()}><Square size={14}/> Stop capture</button>}
          <button className="secondary-btn" disabled={!events.length} onClick={exportReport}><Download size={15}/> Report</button>
          <button className="secondary-btn" disabled={!events.length} onClick={exportJson}>JSON</button>
          <button className="secondary-btn" disabled={!events.length} onClick={exportCsv}>CSV</button>
        </div>
        <label className="ai-upload"><input type="file" accept=".json,.jsonl,application/json" disabled={serialActive} onChange={event => void loadFile(event.target.files?.[0])}/><FileUp size={18}/><span>{fileName || "Choose a telemetry file"}</span></label>
        {events.length > 0 && <div className="ai-stats">
          <div><strong>{events.length}</strong><span>events captured</span></div>
          <div><strong>{summary.eventTypes}</strong><span>event types</span></div>
          <div><strong>{summary.recovered}</strong><span>recovered outcomes</span></div>
          <div><strong>{summary.failed}</strong><span>failed outcomes</span></div>
        </div>}
        {error && <p className="ai-error">{error}</p>}
        <p className="ai-footnote">All parsing and rule checks execute locally. UART capture is interactive and the firmware ledger is volatile and bounded; export the report if you need to retain the result.</p>
      </section>
      <section className="ai-panel ai-boundary">
        <div className="ai-panel-heading"><div className="card-icon"><ShieldCheck size={19}/></div><div><h2>Safety and trust boundary</h2><p>Deterministic analysis · no write path</p></div></div>
        <ul>
          <li>Event names and evidence bits are decoded from the checked-in firmware schema.</li>
          <li>TRC instability is treated as a reason to defer—not as proof of permanent media failure.</li>
          <li>ECRG authorization is checked against its required evidence predicates.</li>
          <li>Authorization and completed recovery are reported as different states.</li>
          <li>No NOR/FRAM write, erase, remap, journal commit, reset or watchdog action is exposed.</li>
        </ul>
        <p className="ai-footnote">This is an engineering aid, not a safety certification or physical hardware diagnosis. Always correlate with the exact firmware build and measured hardware behaviour.</p>
      </section>
    </div>
    {events.length > 0 && <>
      <div className="section-heading"><div><div className="eyebrow">DETERMINISTIC RULE ENGINE</div><h2>Diagnostic findings</h2><p>{findings.length} finding(s) generated from the supplied event ledger.</p></div></div>
      <div className="validation-grid">
        {findings.map((finding, index) => <div className="validation-card" key={index}>
          <div><span>{finding.title}</span><small>{finding.severity.toUpperCase()}</small></div>
          <p>{finding.detail}</p>
          <p><b>Recommended check:</b> {finding.recommendation}</p>
          {finding.sequences.length > 0 && <small>Event sequence(s): {finding.sequences.join(", ")}</small>}
        </div>)}
      </div>
      <div className="section-heading"><div><div className="eyebrow">SEQUENCE-ORDERED TRACE</div><h2>Fault and recovery timeline</h2><p>Ordered across the uint32 sequence wrap; select a record to inspect its evidence.</p></div></div>
      <div className="event-timeline">
        {orderedEvents.map((event, index) => <button className={selected?.sequence === event.sequence ? "event-timeline-item selected" : "event-timeline-item"} key={event.sequence + ":" + event.timestamp_ms + ":" + index} onClick={() => setSelectedSequence(event.sequence)}>
          <span className="event-timeline-sequence">#{event.sequence}</span>
          <span className="event-timeline-copy"><strong>{EVENT_DEFINITIONS[event.fault_type]?.name || "Unknown event " + event.fault_type}</strong><small>Task {event.task_id} / Block {event.block_id} / {event.timestamp_ms} ms</small></span>
          <span className={"event-timeline-outcome " + (event.outcome === 2 ? "failed" : event.outcome === 1 ? "recovered" : "pending")}>{["Pending", "Recovered", "Failed"][event.outcome] || "Unknown"}</span>
        </button>)}
      </div>      <div className="section-heading"><div><div className="eyebrow">RAW EVENT LEDGER</div><h2>Inspect individual records</h2><p>Select an event to decode its evidence flags and ECRG trace.</p></div></div>
      <div className="ai-panel">
        <div style={{overflowX:"auto"}}>
          <table className="data-table"><thead><tr><th>Sequence</th><th>Event</th><th>Task</th><th>Block</th><th>Confidence</th><th>Outcome</th></tr></thead>
            <tbody>{orderedEvents.map((event, index) => <tr key={`${event.sequence}:${event.timestamp_ms}:${index}`} onClick={() => setSelectedSequence(event.sequence)} style={{cursor:"pointer",background:selected?.sequence===event.sequence?"var(--panel2)":undefined}}>
              <td>{event.sequence}</td><td>{EVENT_DEFINITIONS[event.fault_type]?.name || `Unknown event ${event.fault_type}`}</td><td>{event.task_id}</td><td>{event.block_id}</td><td>{event.confidence===2?"Corroborated":event.confidence===1?"Observed":`Unknown (${event.confidence})`}</td><td>{["Pending","Recovered","Failed"][event.outcome] || `Unknown (${event.outcome})`}</td>
            </tr>)}</tbody>
          </table>
        </div>
        {selected && <div className="detail-panel" style={{marginTop:18}}>
          <div className="eyebrow">EVENT #{selected.sequence} · {EVENT_DEFINITIONS[selected.fault_type]?.name || "Unknown event code"}</div>
          <p>{EVENT_DEFINITIONS[selected.fault_type]?.meaning || "No meaning is assigned to this event code in the current schema."}</p>
          <div className="data-pairs"><span>Timestamp</span><b>{selected.timestamp_ms} ms</b><span>Evidence byte</span><b>0x{selected.evidence.toString(16).padStart(2,"0")}</b><span>ECRG trace mask</span><b>0x{selected.gate_evidence_mask.toString(16).padStart(3,"0")}</b></div>
          <h3>Evidence flags</h3><p>{decodeFlags(selected.evidence,EVIDENCE_FLAGS).join(" · ") || "No evidence flags set."}</p>
          <h3>ECRG predicates</h3><p>{decodeFlags(selected.gate_evidence_mask,ECRG_FLAGS).join(" · ") || "No ECRG predicates recorded."}</p>
        </div>}
      </div>
    </>}
    <div className="notice" style={{marginTop:20}}><b>Future AI extension: architecture reserved, provider disabled</b><span>A versioned provider contract is defined for future local, self-hosted or cloud inference. No model is installed or called today. Any future provider must consume sanitized telemetry and deterministic findings, return evidence-linked hypotheses, and remain unable to control firmware or persistent storage.</span></div>
  </>;
}
