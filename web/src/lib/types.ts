export type ProjectManifest = {
  schema_version: string;
  project: { name: string; full_name: string; designation: string; repository: string; branch: string; raw_base: string; description: string; status: string; physical_validation: string; claims_policy: string };
  hardware: {
    revision: string; board: string; dimensions_mm: { width: number; height: number }; copper_layers: number; footprint_count: number;
    cad: Record<string, string>;
    verification: { erc_errors: number; erc_warnings: number; drc_violations: number; unconnected_pads: number; footprint_errors: number; nucleo_connector_assignments_passed: number; nucleo_connector_assignments_total: number; note: string };
    physical_status: string;
  };
  firmware: { mcu: string; board_profile: string; uart: { peripheral: string; tx: string; rx: string; purpose: string }; pins: Record<string, string>; build_workflow: string };
  storage: Record<string, string>;
  evidence: { fault_campaign: { path: string; description: string }; experiments_summary: string; experiment_json: string; plots: string[]; power_budget: { path: string; status: string; pass_claim_permitted: boolean }; failure_domains: string; audit: string };
  simulation: { current_browser_wasm_status: string; wasm_source: string; current_api: string; browser_demo: string; limitations: string };
  links: Record<string, string>;
};
export type EvidenceManifest = {
  schema_version: string;
  evidence_classification: Record<string, string>;
  latest_fault_campaign: { total_cases: number; categories: { name: string; cases: number }[]; execution: string; physical_hardware: boolean; interpretation: string };
  power_budget: { status: string; known_load_peak_subtotal_current_mA: number; known_load_peak_subtotal_power_W: number; complete_node_compliance: string; physical_measurements: string; pass_claim_permitted: boolean };
  hardware_release: { revision: string; erc: { errors: number; warnings: number }; drc: { violations: number; unconnected_pads: number; footprint_errors: number }; nucleo_pin_map: { passed: number; total: number }; fabrication_signoff: string; assembly: string; electrical_bringup: string };
  known_failure_domains: { domain: string; capabilities_lost: number; total_capabilities: number }[];
  common_mode_risks: string[];
  source_files: Record<string, string>;
};
