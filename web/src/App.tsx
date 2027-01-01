import { lazy, Suspense, useEffect, useMemo, useState, type ReactNode } from "react";
import { Activity, ArrowDownRight, ArrowUpRight, BookOpen, Check, ChevronRight, CircuitBoard, Copy, Cpu, ExternalLink, FileCode2, FlaskConical, Github, Layers3, Menu, Moon, Share2, Sun, X } from "lucide-react";
const PcbViewer = lazy(() => import("./components/PcbViewer"));
import type { EvidenceManifest, ProjectManifest } from "./lib/types";
import Diagnostics from "./components/Diagnostics";

const RAW = "https://raw.githubusercontent.com/harie01/Self-Healing-Embedded-System/challenge/";
const API = "https://api.github.com/repos/harie01/Self-Healing-Embedded-System";
type Tab = "overview" | "hardware" | "simulation" | "evidence" | "diagnostics" | "source";

export default function App() {
  const [tab, setTab] = useState<Tab>("overview");
  const [theme, setTheme] = useState<"dark" | "light">(() => localStorage.getItem("aegismem-theme") === "light" ? "light" : "dark");
  const [manifest, setManifest] = useState<ProjectManifest | null>(null);
  const [evidence, setEvidence] = useState<EvidenceManifest | null>(null);
  const [branchSha, setBranchSha] = useState("Checking branch…");
  const [error, setError] = useState("");
  const [copied, setCopied] = useState(false);
  const [mobileOpen, setMobileOpen] = useState(false);

  useEffect(() => {
    document.documentElement.dataset.theme = theme;
    localStorage.setItem("aegismem-theme", theme);
  }, [theme]);

  useEffect(() => {
    let active = true;
    Promise.all([
      fetch("/data/project.json").then(r => { if (!r.ok) throw new Error("Project manifest unavailable"); return r.json() as Promise<ProjectManifest>; }),
      fetch("/data/evidence.json").then(r => { if (!r.ok) throw new Error("Evidence manifest unavailable"); return r.json() as Promise<EvidenceManifest>; }),
      fetch(`${API}/branches/challenge`).then(r => r.ok ? r.json() : null).catch(() => null)
    ]).then(([p, e, b]) => {
      if (!active) return;
      setManifest(p); setEvidence(e); setBranchSha(b?.commit?.sha || "Live branch status unavailable");
    }).catch(err => { if (active) setError(err instanceof Error ? err.message : String(err)); });
    return () => { active = false; };
  }, []);

  const raw = manifest?.project.raw_base || RAW;
  const rawBase = raw.endsWith("/") ? raw.slice(0, -1) : raw;
  const stepUrl = useMemo(() => manifest ? rawBase + "/" + manifest.hardware.cad.step : rawBase + "/hardware/kicad/aegismem-nucleo-carrier-rev-b2m/release/aegismem-nucleo-carrier-rev-b2m.step", [manifest, rawBase]);
  const navigate = (next: Tab) => { setTab(next); setMobileOpen(false); history.pushState({ tab: next }, "", next === "overview" ? "/" : `/#${next}`); };
  useEffect(() => {
    const pop = () => { const rawKey = location.hash.replace("#", ""); const key = (rawKey === "insight" ? "diagnostics" : rawKey) as Tab; setTab(["overview","hardware","simulation","evidence","diagnostics","source"].includes(key) ? key : "overview"); };
    window.addEventListener("popstate", pop); window.addEventListener("hashchange", pop); pop();
    return () => { window.removeEventListener("popstate", pop); window.removeEventListener("hashchange", pop); };
  }, []);
  const copyLink = async () => {
    try { await navigator.clipboard.writeText(window.location.href); setCopied(true); setTimeout(() => setCopied(false), 1600); }
    catch { setError("Clipboard access was blocked by the browser."); }
  };
  const share = async () => {
    if (navigator.share) await navigator.share({ title: "AegisMem", url: window.location.href });
    else await copyLink();
  };
  const open = (path: string) => {
    const encoded = path.split("/").map(encodeURIComponent).join("/");
    const url = path.endsWith("/")
      ? `https://github.com/harie01/Self-Healing-Embedded-System/tree/challenge/${encoded}`
      : `https://github.com/harie01/Self-Healing-Embedded-System/blob/challenge/${encoded}`;
    window.open(url, "_blank", "noopener,noreferrer");
  };

  if (!manifest || !evidence) return <div className="loading-screen"><div className="brand-mark">A</div><p>{error || "Loading verified project manifest…"}</p></div>;

  const nav: { id: Tab; label: string; icon: typeof Activity }[] = [
    { id: "overview", label: "Overview", icon: Activity },
    { id: "hardware", label: "PCB explorer", icon: CircuitBoard },
    { id: "simulation", label: "Simulation", icon: FlaskConical },
    { id: "evidence", label: "Validation", icon: Layers3 },
    { id: "diagnostics", label: "Diagnostics", icon: Activity },
    { id: "source", label: "Source & docs", icon: FileCode2 }
  ];

  return <div className="app-shell">
    <aside className={mobileOpen ? "sidebar open" : "sidebar"}>
      <div className="brand"><div className="brand-mark">A</div><div><strong>AEGISMEM</strong></div><button className="mobile-close icon-btn" onClick={() => setMobileOpen(false)} aria-label="Close navigation"><X size={17}/></button></div>
      <div className="workspace-label">PROJECT WORKSPACE</div>
      <nav>{nav.map(item => <button key={item.id} className={tab === item.id ? "nav-item active" : "nav-item"} onClick={() => navigate(item.id)}><item.icon size={17}/><span>{item.label}</span>{tab === item.id && <ChevronRight size={14}/>}</button>)}</nav>
      <div className="sidebar-bottom"><div className="repo-card"><span className="live-dot"/><div><b>challenge</b><small>Git branch · {branchSha.slice(0, 8)}</small></div></div><a href={manifest.project.repository} target="_blank" rel="noreferrer"><Github size={16}/> GitHub repository <ExternalLink size={12}/></a></div>
    </aside>
    {mobileOpen && <button className="scrim" onClick={() => setMobileOpen(false)} aria-label="Close navigation"/>}
    <main className="main">
      <header className="topbar"><div className="topbar-left"><button className="icon-btn menu-btn" onClick={() => setMobileOpen(true)} aria-label="Open navigation"><Menu size={18}/></button><span>PROJECTS</span><ChevronRight size={13}/><b>AEGISMEM</b><span className="branch-pill">CHALLENGE</span></div><div className="topbar-actions"><button className="icon-btn" onClick={() => setTheme(theme === "dark" ? "light" : "dark")} aria-label="Toggle theme">{theme === "dark" ? <Sun size={17}/> : <Moon size={17}/>}</button><button className="icon-btn" onClick={copyLink} aria-label="Copy page link">{copied ? <Check size={17}/> : <Copy size={17}/>}</button><button className="share-btn" onClick={share}><Share2 size={15}/> Share</button></div></header>
      <div className="page">
        {tab === "overview" && <Overview manifest={manifest} evidence={evidence} navigate={navigate} />}
        {tab === "hardware" && <Hardware manifest={manifest} stepUrl={stepUrl} open={open}/>}
        {tab === "simulation" && <Simulation evidence={evidence} manifest={manifest} open={open}/>}
        {tab === "evidence" && <Validation evidence={evidence} manifest={manifest} open={open}/>}
        {tab === "diagnostics" && <Diagnostics />}
        {tab === "source" && <Source manifest={manifest} open={open}/>}
        <footer className="footer"><span>AEGISMEM · ENGINEERING PROTOTYPE</span><span>Data from <a href={manifest.project.repository} target="_blank" rel="noreferrer">challenge branch</a></span></footer>
      </div>
    </main>
  </div>;
}

function Eyebrow({ children }: { children: ReactNode }) { return <div className="eyebrow">{children}</div>; }
function Overview({ manifest, evidence, navigate }: { manifest: ProjectManifest; evidence: EvidenceManifest; navigate: (tab: Tab) => void }) {
  return <><div className="hero-grid"><div className="hero-copy"><Eyebrow>EMBEDDED MEMORY INTEGRITY · EC-02</Eyebrow><h1>Know when memory<br/><em>can no longer be trusted.</em></h1><p>AegisMem detects persistent-memory faults, validates recovery sources, quarantines unreliable blocks and relocates recoverable data through a bounded C99 recovery engine.</p><div className="hero-actions"><button className="primary-btn" onClick={() => navigate("hardware")}>Explore the hardware <ArrowUpRight size={16}/></button><button className="secondary-btn" onClick={() => navigate("simulation")}>View simulation evidence <ArrowDownRight size={16}/></button></div><div className="prototype-note"><span className="status-dot amber"/> Engineering prototype · physical board validation pending</div></div><div className="hero-board"><img src={`${manifest.project.raw_base}/docs/figures/aegismem-architecture.svg`} alt="AegisMem architecture diagram"/><div className="hero-board-label"><span>REVISION</span><b>{manifest.hardware.revision}</b></div></div></div>
    <div className="metric-grid"><Metric value={String(evidence.latest_fault_campaign.total_cases.toLocaleString("en-IN"))} label="C-engine fault test cases" detail="Host FFI campaign"/><Metric value={`${manifest.hardware.verification.drc_violations}`} label="Reported DRC violations" detail="Rev B2-M CAD check"/><Metric value={`${manifest.hardware.verification.nucleo_connector_assignments_passed}/${manifest.hardware.verification.nucleo_connector_assignments_total}`} label="NUCLEO pin assignments" detail="Connector-map validation"/><Metric value={manifest.hardware.dimensions_mm.width + " × " + manifest.hardware.dimensions_mm.height + " mm"} label="Carrier PCB dimensions" detail={`${manifest.hardware.copper_layers}-layer · ${manifest.hardware.footprint_count} footprints`}/></div>
    <div className="section-heading"><div><Eyebrow>01 / SYSTEM MODEL</Eyebrow><h2>Recovery is a transaction.</h2><p>Every state transition must preserve a verifiable recovery path—or fail closed.</p></div><button className="text-link" onClick={() => navigate("source")}>Read architecture <ChevronRight size={15}/></button></div>
    <div className="process-grid">{[["01","DETECT","Read active data and validate SECDED ECC plus CRC32C."],["02","VERIFY","Validate the recovery source before trusting it."],["03","QUARANTINE","Persist fault state and exclude unreliable blocks."],["04","RELOCATE","Verify spare storage before committing the new map."]].map(([n,t,d])=><div className="process-card" key={n}><span>{n}</span><h3>{t}</h3><p>{d}</p></div>)}</div>
    <div className="split-cards"><div className="info-card"><div className="card-icon"><Cpu size={19}/></div><h3>Portable firmware core</h3><p>C99 recovery engine with a dedicated STM32L432KC target profile and external NOR / FRAM storage.</p><button onClick={() => navigate("source")}>Inspect firmware <ChevronRight size={14}/></button></div><div className="info-card"><div className="card-icon"><CircuitBoard size={19}/></div><h3>Real carrier design</h3><p>KiCad Rev B2-M carrier and three-device mezzanine sources with committed STEP assemblies are the geometry source—not an illustrative render.</p><button onClick={() => navigate("hardware")}>Open PCB explorer <ChevronRight size={14}/></button></div><div className="info-card"><div className="card-icon"><FlaskConical size={19}/></div><h3>Evidence-led validation</h3><p>Host campaigns, virtual SPI models, target builds and CAD checks are classified separately.</p><button onClick={() => navigate("evidence")}>Review evidence <ChevronRight size={14}/></button></div></div>
    <div className="notice"><b>Evidence boundary</b><span>Software campaigns and CAD checks do not prove physical board behaviour. Fabrication sign-off, assembly, electrical bring-up and complete-node power measurement remain outstanding.</span></div>
  </>;
}
function Metric({ value, label, detail }: { value: string; label: string; detail: string }) { return <div className="metric"><strong>{value}</strong><span>{label}</span><small>{detail}</small></div>; }

function Hardware({ manifest, stepUrl, open }: { manifest: ProjectManifest; stepUrl: string; open: (p: string) => void }) {
  const cad = manifest.hardware.cad;
  const mezzanineStepUrl = manifest.project.raw_base + "/" + cad.mezzanine_step;
  return <><div className="page-intro"><Eyebrow>02 / HARDWARE</Eyebrow><h1>PCB explorer</h1><p>Both committed Rev B2-M boards are rendered from their native KiCad STEP exports. The browser viewer preserves STEP face-level material colours, board orientation and millimetre geometry. The carrier and three-FRAM mezzanine are separate PCBs and are shown independently; no assembled stack or NUCLEO module is implied.</p></div><div className="cad-viewer-grid"><Suspense fallback={<div className="viewer-loading">Loading carrier CAD viewer…</div>}><PcbViewer stepUrl={stepUrl} boardLabel="Carrier PCB (Rev B2-M)" boardDimensions="70 × 48 mm" boardThickness="1.6 mm" assemblyNote="Carrier components included; NUCLEO module is not included"/></Suspense><Suspense fallback={<div className="viewer-loading">Loading three-FRAM mezzanine CAD viewer…</div>}><PcbViewer stepUrl={mezzanineStepUrl} boardLabel="3-FRAM Mezzanine (Rev B2-M)" boardDimensions="44 × 46 mm" boardThickness="1.6 mm" assemblyNote="Mezzanine components included"/></Suspense></div><div className="hardware-specs"><Metric value={manifest.hardware.revision} label="Board revision" detail={manifest.hardware.board}/><Metric value={`${manifest.hardware.dimensions_mm.width} × ${manifest.hardware.dimensions_mm.height} mm`} label="Board outline" detail={`${manifest.hardware.copper_layers} copper layers`}/><Metric value={String(manifest.hardware.footprint_count)} label="Carrier footprints" detail="KiCad board source"/><Metric value="3 FRAM dies" label="Journal devices" detail="SPI3 · SPI1 · I²C1"/><Metric value={`${manifest.hardware.verification.erc_errors} / ${manifest.hardware.verification.drc_violations}`} label="ERC errors / DRC violations" detail="Reported release checks"/></div><div className="section-heading"><div><Eyebrow>DESIGN FILES</Eyebrow><h2>Source CAD and release package</h2></div></div><div className="file-grid">{[["KiCad PCB",cad.pcb],["Schematic",cad.schematic],["KiCad project",cad.project],["STEP assembly",cad.step],["Front copper SVG",cad.board_front_copper_svg],["Back copper SVG",cad.board_back_copper_svg],["Front silkscreen SVG",cad.board_front_silkscreen_svg],["Schematic PDF",cad.schematic_pdf],["Bill of materials",cad.bom],["Release manifest",cad.release_manifest],["Mezzanine PCB",cad.mezzanine_pcb],["Mezzanine STEP",cad.mezzanine_step],["Mezzanine front copper SVG",cad.mezzanine_front_copper_svg],["Mezzanine BOM",cad.mezzanine_bom],["Mezzanine release manifest",cad.mezzanine_release_manifest]].map(([name,path])=><button className="file-row" key={name} onClick={() => open(path)}><FileCode2 size={17}/><span>{name}<small>{path.split("/").pop()}</small></span><ExternalLink size={14}/></button>)}</div><div className="notice warning"><b>Fabrication hold</b><span>The release manifest explicitly requires independent manufacturing review and sign-off. CAD DRC/ERC results do not establish physical fit, electrical performance or assembly quality.</span></div></>;
}

function Simulation({ evidence, manifest, open }: { evidence: EvidenceManifest; manifest: ProjectManifest; open: (p: string) => void }) {
  const [selected, setSelected] = useState(0);
  const [mode, setMode] = useState<"fault" | "power" | "failure">("fault");
  const campaign = evidence.latest_fault_campaign;
  return <><div className="page-intro"><Eyebrow>03 / SIMULATION & EXPERIMENTS</Eyebrow><h1>Inspect the evidence.</h1><p>Explore retained test campaigns and the current browser-WASM boundary. Recorded test results are not presented as a live hardware simulator.</p></div><div className="segmented">{[["fault","Fault campaign"],["power","Power budget"],["failure","Failure domains"]].map(([id,label])=><button key={id} className={mode===id?"selected":""} onClick={() => setMode(id as typeof mode)}>{label}</button>)}</div>{mode==="fault"&&<><div className="campaign-head"><div><span className="eyebrow">SYSTEMATIC C-ENGINE CAMPAIGN</span><strong>{campaign.total_cases.toLocaleString("en-IN")}</strong><small>test cases across fault classes</small></div><div className="evidence-chip">HOST FFI · NOT PHYSICAL HIL</div></div><div className="campaign-list">{campaign.categories.map((item,index)=><button className={selected===index?"campaign-row selected":"campaign-row"} key={item.name} onClick={() => setSelected(index)}><span className="campaign-index">0{index+1}</span><span>{item.name}</span><b>{item.cases.toLocaleString("en-IN")}</b></button>)}</div><div className="detail-panel"><span className="eyebrow">SELECTED COVERAGE</span><h3>{campaign.categories[selected].name}</h3><strong>{campaign.categories[selected].cases.toLocaleString("en-IN")} cases</strong><p>{campaign.execution}. This count describes exercised test inputs, not a field reliability percentage or physical fault-injection result.</p><button className="text-link" onClick={() => open(evidence.source_files.fault_campaign)}>Open source and campaign record <ExternalLink size={14}/></button></div></>}{mode==="power"&&<div className="detail-panel"><span className="eyebrow">EVIDENCE-GATED POWER MODEL</span><h3>Complete-node compliance is not established.</h3><strong>{evidence.power_budget.known_load_peak_subtotal_power_W.toFixed(6)} W</strong><p>Historical Rev B2-J baseline known-load subtotal. It is not a B2-M complete-node measurement or a compliance pass.</p><div className="data-pairs"><span>Peak subtotal current</span><b>{evidence.power_budget.known_load_peak_subtotal_current_mA.toFixed(6)} mA</b><span>Physical measurements</span><b>{evidence.power_budget.physical_measurements}</b><span>Pass claim permitted</span><b>No</b></div><button className="text-link" onClick={() => open(manifest.evidence.power_budget.path)}>Inspect power budget manifest <ExternalLink size={14}/></button></div>}{mode==="failure"&&<div className="detail-panel"><span className="eyebrow">DEPENDENCY / COMMON-CAUSE ANALYSIS</span><h3>Shared infrastructure remains a key risk.</h3><p>This is a dependency count model, not a FIT rate, FMEDA or probability-of-failure calculation.</p>{evidence.known_failure_domains.map(row=><div className="bar-row" key={row.domain}><span>{row.domain}</span><div className="bar-track"><i style={{width:`${row.capabilities_lost/row.total_capabilities*100}%`}}/></div><b>{row.capabilities_lost}/{row.total_capabilities}</b></div>)}<div className="risk-list">{evidence.common_mode_risks.map(r=><p key={r}>— {r}</p>)}</div></div>}<div className="notice"><b>Browser simulation status</b><span>{manifest.simulation.current_api}. The existing WASM harness only exposes a narrow deterministic smoke-test interface; a complete interactive simulator requires a versioned C snapshot/event ABI before the UI can truthfully expose memory maps, ECC, journal replicas and recovery transitions.</span></div><button className="secondary-btn" onClick={() => open(manifest.simulation.wasm_source)}>Inspect current WASM feasibility source <ExternalLink size={14}/></button></>;
}

function Validation({ evidence, manifest, open }: { evidence: EvidenceManifest; manifest: ProjectManifest; open: (p: string) => void }) {
  const h = evidence.hardware_release;
  return <><div className="page-intro"><Eyebrow>04 / VALIDATION</Eyebrow><h1>Evidence, with boundaries.</h1><p>Each result is tied to the method that produced it. No simulation, cross-build or CAD result is promoted to physical qualification.</p></div><div className="validation-grid"><ValidationCard title="Host C-engine campaign" value={evidence.latest_fault_campaign.total_cases.toLocaleString("en-IN")} status="Executed" detail="Compiled C engine through host FFI. Software test evidence."/><ValidationCard title="KiCad ERC" value={`${h.erc.errors} errors · ${h.erc.warnings} warnings`} status="CAD checked" detail="Electrical rules check; does not prove electrical operation."/><ValidationCard title="KiCad DRC" value={`${h.drc.violations} violations`} status="CAD checked" detail={`${h.drc.unconnected_pads} unconnected pads · ${h.drc.footprint_errors} footprint errors`}/><ValidationCard title="NUCLEO connector map" value={`${h.nucleo_pin_map.passed}/${h.nucleo_pin_map.total}`} status="Script checked" detail="Pin assignment mapping against the referenced NUCLEO connector definition."/><ValidationCard title="Fabrication" value="Pending" status="Not signed off" detail="Independent manufacturer and engineering review required."/><ValidationCard title="Physical bring-up" value="Not tested" status="Outstanding" detail="No assembled board, electrical bring-up or measured current." /></div><div className="section-heading"><div><Eyebrow>OPEN ENGINEERING RECORDS</Eyebrow><h2>Reports and raw outputs</h2></div></div><div className="file-grid">{[["Latest readiness audit",manifest.evidence.audit],["Experiment summary",manifest.evidence.experiments_summary],["Machine-readable experiment results",manifest.evidence.experiment_json],["Power budget manifest",manifest.evidence.power_budget.path],["Release CAD manifest",manifest.hardware.cad.release_manifest],["Failure-domain model",manifest.evidence.failure_domains]].map(([name,path])=><button className="file-row" key={name} onClick={() => open(path)}><BookOpen size={17}/><span>{name}<small>{path}</small></span><ExternalLink size={14}/></button>)}</div></>;
}
function ValidationCard({title,value,status,detail}:{title:string;value:string;status:string;detail:string}) { return <div className="validation-card"><div><span>{title}</span><small>{status}</small></div><strong>{value}</strong><p>{detail}</p></div>; }

function Source({ manifest, open }: { manifest: ProjectManifest; open: (p: string) => void }) {
  const sections = [
    ["C99 recovery engine","c_core/"],["STM32L432KC firmware","firmware/"],["KiCad Rev B2-M carrier",manifest.hardware.cad.pcb],["Architecture documentation","docs/architecture.md"],["Engineering methodology","docs/engineering-methodology.md"],["Audit and readiness reports","docs/audit/"],["Fault campaign tooling","tools/engineering/run_fault_campaign.py"],["Experiment runner","experiments/run_experiments.py"],["WASM feasibility harness",manifest.simulation.wasm_source],["CI validation workflow",".github/workflows/challenge-model.yml"]
  ];
  return <><div className="page-intro"><Eyebrow>05 / SOURCE & DOCUMENTATION</Eyebrow><h1>Trace every claim to its source.</h1><p>All project source and evidence are maintained on the challenge branch. The web console reads the checked-in manifest and committed release artifacts.</p></div><div className="repo-summary"><Github size={23}/><div><b>harie01 / Self-Healing-Embedded-System</b><small>Branch: challenge · branch head: {manifest.project.branch}</small></div><a href={manifest.project.repository} target="_blank" rel="noreferrer">Open repository <ExternalLink size={13}/></a></div><div className="file-grid">{sections.map(([name,path])=><button className="file-row" key={name} onClick={() => open(path)}><FileCode2 size={17}/><span>{name}<small>{path}</small></span><ExternalLink size={14}/></button>)}</div><div className="notice"><b>Reproducibility rule</b><span>Use the branch SHA and workflow run associated with each result. Do not combine historical plots, current source and unrelated campaign outputs as if they were generated together.</span></div></>;
}
