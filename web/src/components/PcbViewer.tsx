import { useEffect, useRef, useState } from "react";
import * as THREE from "three";
import { OrbitControls } from "three/examples/jsm/controls/OrbitControls.js";

type MeshPayload = { name?: string; color?: number[]; attributes: { position: { array: number[] }; normal?: { array: number[] } }; index?: { array: number[] } };
type ImportPayload = { success: boolean; meshes?: MeshPayload[]; error?: { message?: string } };

export default function PcbViewer({ stepUrl }: { stepUrl: string }) {
  const host = useRef<HTMLDivElement>(null);
  const [status, setStatus] = useState("Loading native STEP assembly…");
  const [meshCount, setMeshCount] = useState(0);
  const [selectedPart, setSelectedPart] = useState("Select a component in the model");

  useEffect(() => {
    const node = host.current;
    if (!node) return;
    let disposed = false;
    let fitDistance = 130;
    let selectedMesh: THREE.Mesh | null = null;
    let hoveredMesh: THREE.Mesh | null = null;
    const scene = new THREE.Scene();
    scene.background = new THREE.Color("#171a1d");
    const camera = new THREE.PerspectiveCamera(42, node.clientWidth / Math.max(1, node.clientHeight), 0.1, 100000);
    camera.position.set(95, 80, 110);
    const renderer = new THREE.WebGLRenderer({ antialias: true, alpha: false });
    renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2));
    renderer.setSize(node.clientWidth, node.clientHeight);
    renderer.outputColorSpace = THREE.SRGBColorSpace;
    node.appendChild(renderer.domElement);
    renderer.domElement.style.cursor = "grab";
    scene.add(new THREE.HemisphereLight(0xe4e8ed, 0x333941, 2.1));
    const key = new THREE.DirectionalLight(0xffffff, 2.3); key.position.set(90, 130, 100); scene.add(key);
    const fill = new THREE.DirectionalLight(0x8da7c5, 1.1); fill.position.set(-100, 30, -80); scene.add(fill);
    const controls = new OrbitControls(camera, renderer.domElement);
    controls.enableDamping = true; controls.dampingFactor = 0.07;
    controls.minDistance = 10; controls.maxDistance = 900;
    const group = new THREE.Group(); scene.add(group);
    const grid = new THREE.GridHelper(150, 30, 0x394149, 0x252c32); grid.position.y = -1; scene.add(grid);
    const raycaster = new THREE.Raycaster();
    const pointer = new THREE.Vector2();
    const home = new THREE.Vector3();
    let raf = 0;
    const updateHighlight = () => {
      group.traverse(object => {
        if (!(object instanceof THREE.Mesh) || !(object.material instanceof THREE.MeshStandardMaterial)) return;
        if (object === selectedMesh) {
          object.material.emissive.set("#b58c48"); object.material.emissiveIntensity = 0.5;
        } else if (object === hoveredMesh) {
          object.material.emissive.set("#587d91"); object.material.emissiveIntensity = 0.34;
        } else {
          object.material.emissive.set("#000000"); object.material.emissiveIntensity = 0;
        }
      });
    };
    const fitHome = () => { camera.position.copy(home); controls.target.set(0, 0, 0); controls.update(); };
    const changeView = (event: Event) => {
      const view = (event as CustomEvent<string>).detail;
      if (view === "top") camera.position.set(0, fitDistance * 1.8, 0.001);
      else if (view === "front") camera.position.set(0, fitDistance * 0.55, fitDistance * 1.65);
      else if (view === "side") camera.position.set(fitDistance * 1.65, fitDistance * 0.55, 0);
      else { fitHome(); return; }
      controls.target.set(0, 0, 0); controls.update();
    };
    const onPointerMove = (event: PointerEvent) => {
      const rect = renderer.domElement.getBoundingClientRect();
      pointer.x = ((event.clientX - rect.left) / rect.width) * 2 - 1;
      pointer.y = -((event.clientY - rect.top) / rect.height) * 2 + 1;
      raycaster.setFromCamera(pointer, camera);
      const hit = raycaster.intersectObjects(group.children, true).find(item => item.object instanceof THREE.Mesh);
      const next = hit?.object instanceof THREE.Mesh ? hit.object : null;
      if (next !== hoveredMesh) {
        hoveredMesh = next; updateHighlight();
        setSelectedPart(selectedMesh ? `Selected: ${selectedMesh.name}` : hoveredMesh ? `Hover: ${hoveredMesh.name}` : "Select a component in the model");
      }
      renderer.domElement.style.cursor = hoveredMesh ? "pointer" : "grab";
    };
    const onPointerDown = () => {
      if (!hoveredMesh) return;
      selectedMesh = hoveredMesh;
      updateHighlight();
      setSelectedPart(`Selected: ${selectedMesh.name}`);
    };
    window.addEventListener("aegis-cad-home", fitHome);
    window.addEventListener("aegis-cad-view", changeView);
    renderer.domElement.addEventListener("pointermove", onPointerMove);
    renderer.domElement.addEventListener("pointerdown", onPointerDown);
    const animate = () => { raf = requestAnimationFrame(animate); controls.update(); renderer.render(scene, camera); };
    animate();

    const worker = new Worker("/vendor/occt-import-js/occt-import-js-worker.js");
    worker.onmessage = (event: MessageEvent<ImportPayload>) => {
      if (disposed) return;
      const payload = event.data;
      if (!payload.success || !payload.meshes?.length) {
        setStatus(payload.error?.message || "STEP import failed. The source file remains available to download.");
        return;
      }
      for (const item of payload.meshes) {
        const geometry = new THREE.BufferGeometry();
        geometry.setAttribute("position", new THREE.Float32BufferAttribute(item.attributes.position.array, 3));
        if (item.attributes.normal?.array) geometry.setAttribute("normal", new THREE.Float32BufferAttribute(item.attributes.normal.array, 3));
        if (item.index?.array) geometry.setIndex(item.index.array);
        else geometry.computeVertexNormals();
        const rgb = item.color && item.color.length >= 3 ? item.color : [0.68, 0.72, 0.77];
        const material = new THREE.MeshStandardMaterial({ color: new THREE.Color(rgb[0], rgb[1], rgb[2]), metalness: 0.28, roughness: 0.52, side: THREE.DoubleSide });
        const mesh = new THREE.Mesh(geometry, material);
        mesh.name = item.name || `CAD part ${group.children.length + 1}`;
        group.add(mesh);
      }
      const bounds = new THREE.Box3().setFromObject(group);
      const center = bounds.getCenter(new THREE.Vector3());
      group.position.sub(center);
      const size = bounds.getSize(new THREE.Vector3());
      const maxDim = Math.max(size.x, size.y, size.z);
      fitDistance = maxDim;
      camera.position.set(maxDim * 1.15, maxDim * 0.9, maxDim * 1.35);
      camera.near = Math.max(0.1, maxDim / 1000); camera.far = maxDim * 30; camera.updateProjectionMatrix();
      controls.target.set(0, 0, 0); controls.update(); home.copy(camera.position);
      setMeshCount(payload.meshes.length);
      setStatus(`Loaded source STEP assembly · ${payload.meshes.length} tessellated parts`);
    };
    worker.onerror = () => setStatus("CAD worker failed to initialize. Use the source STEP download link.");
    fetch(stepUrl).then(async response => {
      if (!response.ok) throw new Error(`STEP request failed: HTTP ${response.status}`);
      const buffer = await response.arrayBuffer();
      if (disposed) return;
      const bytes = new Uint8Array(buffer);
      worker.postMessage({ format: "step", buffer: bytes, params: { linearUnit: "millimeter", linearDeflectionType: "absolute_value", linearDeflection: 0.12, angularDeflection: 0.45 } }, [bytes.buffer]);
      setStatus("Parsing the committed Rev B2-J STEP file locally in your browser…");
    }).catch(error => setStatus(error instanceof Error ? error.message : String(error)));

    const resize = () => {
      camera.aspect = node.clientWidth / Math.max(1, node.clientHeight);
      camera.updateProjectionMatrix(); renderer.setSize(node.clientWidth, node.clientHeight);
    };
    const observer = new ResizeObserver(resize); observer.observe(node);
    return () => {
      disposed = true; cancelAnimationFrame(raf); observer.disconnect(); worker.terminate(); controls.dispose();
      window.removeEventListener("aegis-cad-home", fitHome);
      window.removeEventListener("aegis-cad-view", changeView);
      renderer.domElement.removeEventListener("pointermove", onPointerMove);
      renderer.domElement.removeEventListener("pointerdown", onPointerDown);
      group.traverse(object => { if (object instanceof THREE.Mesh) { object.geometry.dispose(); const mats = Array.isArray(object.material) ? object.material : [object.material]; mats.forEach(mat => mat.dispose()); } });
      renderer.dispose(); renderer.domElement.remove();
    };
  }, [stepUrl]);

  const view = (name: string) => window.dispatchEvent(new CustomEvent("aegis-cad-view", { detail: name }));
  return <div className="cad-shell">
    <div className="cad-canvas" ref={host} />
    <div className="cad-overlay"><span className="live-dot" /> {status}</div>
    <div className="cad-tools"><button onClick={() => view("top")}>Top</button><button onClick={() => view("front")}>Front</button><button onClick={() => view("side")}>Side</button><button onClick={() => view("home")}>Fit</button><span>{meshCount ? `${meshCount} parts` : "STEP / OCCT"}</span></div>
    <div className="cad-caption">{selectedPart} · hover to highlight · click to select · drag to orbit · scroll to zoom</div>
  </div>;
}
