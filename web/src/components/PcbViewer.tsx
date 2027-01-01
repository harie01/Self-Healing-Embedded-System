import { useEffect, useRef, useState } from "react";
import * as THREE from "three";
import { OrbitControls } from "three/examples/jsm/controls/OrbitControls.js";

type MeshPayload = {
  name?: string;
  color?: number[];
  brep_faces?: { first: number; last: number; color?: number[] | null }[];
  attributes: { position: { array: number[] }; normal?: { array: number[] } };
  index?: { array: number[] };
};
type ImportPayload = { success: boolean; meshes?: MeshPayload[]; error?: { message?: string } };

const CAD_HOME_DIRECTION = new THREE.Vector3(1.4, -1.5, 1.55).normalize();

export default function PcbViewer({ stepUrl, boardLabel, boardDimensions, boardThickness, assemblyNote }: { stepUrl: string; boardLabel: string; boardDimensions: string; boardThickness: string; assemblyNote: string }) {
  const host = useRef<HTMLDivElement>(null);
  const [status, setStatus] = useState("Preparing CAD viewer…");
  const [meshCount, setMeshCount] = useState(0);
  const [selectedPart, setSelectedPart] = useState("Hover over a component to inspect it");

  useEffect(() => {
    const node = host.current;
    if (!node) return;
    let disposed = false;
    let raf = 0;
    let selectedMesh: THREE.Mesh | null = null;
    let hoveredMesh: THREE.Mesh | null = null;
    let modelCenter = new THREE.Vector3();
    let modelSize = new THREE.Vector3(100, 5, 75);
    let modelRadius = 65;
    let boardBottomZ = -0.2;
    let homePosition = new THREE.Vector3();
    let homeTarget = new THREE.Vector3();
    const homeUp = new THREE.Vector3(0, 0, 1);
    const originalMaterials = new Map<THREE.Mesh, THREE.MeshStandardMaterial[]>();

    const scene = new THREE.Scene();
    scene.background = new THREE.Color("#171b1e");
    const camera = new THREE.PerspectiveCamera(34, Math.max(1, node.clientWidth) / Math.max(1, node.clientHeight), 0.1, 10000);
    // KiCad STEP is Z-up. Keep its native coordinate system instead of treating Y as vertical.
    camera.up.set(0, 0, 1);
    camera.position.set(145, -112, 166);

    const renderer = new THREE.WebGLRenderer({ antialias: true, alpha: false, powerPreference: "high-performance" });
    renderer.setPixelRatio(Math.min(window.devicePixelRatio || 1, 2));
    renderer.setSize(node.clientWidth, node.clientHeight);
    renderer.outputColorSpace = THREE.SRGBColorSpace;
    // Preserve the STEP RGB values; strong filmic tone mapping visibly shifts PCB and component colours.
    renderer.toneMapping = THREE.NoToneMapping;
    renderer.toneMappingExposure = 1;
    renderer.shadowMap.enabled = true;
    renderer.shadowMap.type = THREE.PCFSoftShadowMap;
    renderer.setClearColor("#171b1e", 1);
    node.appendChild(renderer.domElement);
    renderer.domElement.style.display = "block";
    renderer.domElement.style.width = "100%";
    renderer.domElement.style.height = "100%";
    renderer.domElement.style.cursor = "grab";

    scene.add(new THREE.HemisphereLight(0xeaf1f5, 0x34413d, 1.15));
    const key = new THREE.DirectionalLight(0xfff4df, 1.7);
    key.position.set(100, -130, 180);
    key.castShadow = true;
    key.shadow.mapSize.set(2048, 2048);
    key.shadow.camera.left = -180; key.shadow.camera.right = 180;
    key.shadow.camera.top = 180; key.shadow.camera.bottom = -180;
    key.shadow.bias = -0.00018;
    key.shadow.normalBias = 0.025;
    scene.add(key);
    const fill = new THREE.DirectionalLight(0xd7e5f2, 0.7);
    fill.position.set(-130, 75, 115);
    scene.add(fill);
    const rim = new THREE.DirectionalLight(0xffffff, 0.35);
    rim.position.set(20, 150, 125);
    scene.add(rim);

    const controls = new OrbitControls(camera, renderer.domElement);
    controls.enableDamping = true;
    controls.dampingFactor = 0.065;
    controls.rotateSpeed = 0.72;
    controls.zoomSpeed = 0.85;
    controls.panSpeed = 0.8;
    controls.screenSpacePanning = true;
    controls.minDistance = 8;
    controls.maxDistance = 1800;

    const model = new THREE.Group();
    model.name = "AegisMem " + boardLabel;
    scene.add(model);

    const ground = new THREE.Mesh(
      new THREE.PlaneGeometry(2000, 2000),
      new THREE.ShadowMaterial({ color: 0x080b0d, opacity: 0.28 })
    );
    // STEP board lies in XY with +Z as its top face.
    ground.position.z = -1;
    ground.receiveShadow = true;
    scene.add(ground);

    const grid = new THREE.GridHelper(600, 60, 0x344047, 0x252d32);
    const gridMaterials = Array.isArray(grid.material) ? grid.material : [grid.material];
    gridMaterials.forEach(material => {
      if (material instanceof THREE.Material) {
        material.transparent = true;
        material.opacity = 0.24;
      }
    });
    grid.rotation.x = Math.PI / 2;
    grid.position.z = -0.98;
    scene.add(grid);

    const raycaster = new THREE.Raycaster();
    const pointer = new THREE.Vector2();

    const applyHighlight = () => {
      model.traverse(object => {
        if (!(object instanceof THREE.Mesh)) return;
        const materials = originalMaterials.get(object);
        if (!materials) return;
        const highlight = object === selectedMesh ? "#a77d38" : object === hoveredMesh ? "#557f91" : "#000000";
        const intensity = object === selectedMesh ? 0.28 : object === hoveredMesh ? 0.2 : 0;
        materials.forEach(material => {
          material.emissive.set(highlight);
          material.emissiveIntensity = intensity;
        });
      });
    };

    const frameModel = (direction = CAD_HOME_DIRECTION, up = new THREE.Vector3(0, 0, 1)) => {
      const distance = modelRadius / Math.tan(THREE.MathUtils.degToRad(camera.fov * 0.5)) * 1.5;
      camera.up.copy(up);
      camera.position.copy(modelCenter).addScaledVector(direction.clone().normalize(), distance);
      camera.near = Math.max(0.05, modelRadius / 1200);
      camera.far = Math.max(5000, distance * 12);
      camera.updateProjectionMatrix();
      controls.target.copy(modelCenter);
      controls.minDistance = Math.max(4, modelRadius * 0.18);
      controls.maxDistance = Math.max(600, modelRadius * 12);
      controls.update();
    };

    const home = () => {
      camera.up.copy(homeUp);
      camera.position.copy(homePosition);
      controls.target.copy(homeTarget);
      controls.update();
    };
    const changeView = (event: Event) => {
      const view = (event as CustomEvent<string>).detail;
      if (view === "top") frameModel(new THREE.Vector3(0, 0, 1), new THREE.Vector3(0, 1, 0));
      else if (view === "front") frameModel(new THREE.Vector3(0, -1, 0.32));
      else if (view === "side") frameModel(new THREE.Vector3(1, 0, 0.32));
      else home();
    };

    const onPointerMove = (event: PointerEvent) => {
      const rect = renderer.domElement.getBoundingClientRect();
      pointer.set(((event.clientX - rect.left) / rect.width) * 2 - 1, -((event.clientY - rect.top) / rect.height) * 2 + 1);
      raycaster.setFromCamera(pointer, camera);
      const hit = raycaster.intersectObjects(model.children, true).find(item => item.object instanceof THREE.Mesh);
      const next = hit?.object instanceof THREE.Mesh ? hit.object : null;
      if (next !== hoveredMesh) {
        hoveredMesh = next;
        applyHighlight();
        setSelectedPart(selectedMesh ? `Selected: ${selectedMesh.name}` : hoveredMesh ? `Hover: ${hoveredMesh.name}` : "Hover over a component to inspect it");
      }
      renderer.domElement.style.cursor = hoveredMesh ? "pointer" : "grab";
    };
    const onPointerDown = () => {
      if (!hoveredMesh) return;
      selectedMesh = hoveredMesh;
      applyHighlight();
      setSelectedPart(`Selected: ${selectedMesh.name}`);
    };
    const onPointerLeave = () => {
      hoveredMesh = null;
      applyHighlight();
      renderer.domElement.style.cursor = "grab";
      if (!selectedMesh) setSelectedPart("Hover over a component to inspect it");
    };

    window.addEventListener("aegis-cad-home", home);
    window.addEventListener("aegis-cad-view", changeView);
    renderer.domElement.addEventListener("pointermove", onPointerMove);
    renderer.domElement.addEventListener("pointerdown", onPointerDown);
    renderer.domElement.addEventListener("pointerleave", onPointerLeave);

    const animate = () => {
      raf = requestAnimationFrame(animate);
      controls.update();
      renderer.render(scene, camera);
    };
    animate();

    // The packaged OCCT worker is a classic worker that uses dynamic import() internally.
    const worker = new Worker(new URL("/vendor/occt-import-js/occt-import-js-worker.js", window.location.href));
    worker.onmessage = (event: MessageEvent<ImportPayload>) => {
      if (disposed) return;
      const payload = event.data;
      if (!payload.success || !payload.meshes?.length) {
        setStatus(payload.error?.message || "STEP import failed. The committed CAD source remains available.");
        return;
      }

      for (const item of payload.meshes) {
        const geometry = new THREE.BufferGeometry();
        geometry.setAttribute("position", new THREE.Float32BufferAttribute(item.attributes.position.array, 3));
        if (item.attributes.normal?.array?.length) {
          geometry.setAttribute("normal", new THREE.Float32BufferAttribute(item.attributes.normal.array, 3));
        } else {
          geometry.computeVertexNormals();
        }
        if (item.index?.array?.length) geometry.setIndex(item.index.array);
        geometry.computeBoundingSphere();

        const fallbackRgb = item.color && item.color.length >= 3 ? item.color : [0.68, 0.72, 0.77];
        const materialByColor = new Map<string, number>();
        const materials: THREE.MeshStandardMaterial[] = [];
        const materialIndexFor = (rgb?: number[] | null) => {
          const source = rgb && rgb.length >= 3 ? rgb : fallbackRgb;
          const clamped = source.slice(0, 3).map(value => THREE.MathUtils.clamp(value, 0, 1));
          const key = clamped.map(value => value.toFixed(6)).join(",");
          const existing = materialByColor.get(key);
          if (existing !== undefined) return existing;
          const color = new THREE.Color().setRGB(clamped[0], clamped[1], clamped[2], THREE.SRGBColorSpace);
          const index = materials.length;
          materials.push(new THREE.MeshStandardMaterial({ color, metalness: 0.04, roughness: 0.72, side: THREE.DoubleSide }));
          materialByColor.set(key, index);
          return index;
        };
        const faces = item.brep_faces ?? [];
        const indexCount = geometry.index?.count ?? geometry.getAttribute("position").count;
        let faceGroupsValid = faces.length > 0;
        let previousTriangle = -1;
        for (const face of faces) {
          if (!Number.isInteger(face.first) || !Number.isInteger(face.last) || face.first < 0 || face.last < face.first || face.last * 3 + 2 >= indexCount || face.first <= previousTriangle) { faceGroupsValid = false; break; }
          previousTriangle = face.last;
        }
        if (faceGroupsValid) {
          for (const face of faces) geometry.addGroup(face.first * 3, (face.last - face.first + 1) * 3, materialIndexFor(face.color));
        } else {
          geometry.clearGroups();
          materialIndexFor(fallbackRgb);
        }
        geometry.computeBoundingSphere();
        const mesh = new THREE.Mesh(geometry, materials.length === 1 ? materials[0] : materials);
        mesh.name = item.name?.trim() || `CAD part ${model.children.length + 1}`;
        mesh.castShadow = true;
        mesh.receiveShadow = true;
        mesh.frustumCulled = true;
        originalMaterials.set(mesh, materials);
        model.add(mesh);
      }

      const bounds = new THREE.Box3().setFromObject(model);
      bounds.getCenter(modelCenter);
      bounds.getSize(modelSize);
      // KiCad STEP board bottom is at source Z=0; connector tails extend below it.
      // Use the PCB underside as the shadow datum, not the lowest pin tip.
      boardBottomZ = -modelCenter.z - 0.18;
      const maxDimension = Math.max(modelSize.x, modelSize.y, modelSize.z);
      modelRadius = Math.max(1, bounds.getBoundingSphere(new THREE.Sphere()).radius);
      model.position.sub(modelCenter);
      modelCenter.set(0, 0, 0);

      ground.position.z = boardBottomZ;
      grid.position.z = boardBottomZ - 0.02;
      const groundScale = Math.max(500, maxDimension * 8);
      ground.scale.set(groundScale / 2000, 1, groundScale / 2000);
      grid.scale.setScalar(Math.max(1, maxDimension / 150));

      frameModel();
      homePosition.copy(camera.position);
      homeTarget.copy(controls.target);
      homeUp.copy(camera.up);
      setMeshCount(payload.meshes.length);
      const colouredFaces = payload.meshes.reduce((count, item) => count + (item.brep_faces?.filter(face => face.color && face.color.length >= 3).length ?? 0), 0);
      setStatus("Loaded " + boardLabel + " STEP · " + payload.meshes.length + " CAD bodies · " + colouredFaces.toLocaleString() + " native-colour faces · mm");
    };

    worker.onerror = event => setStatus("CAD worker failed: " + (event.message || "module or WASM runtime could not load") + ". Check the deployed /vendor/occt-import-js assets.");
    worker.onmessageerror = () => setStatus("CAD worker returned an unreadable message. Reload the viewer and retry.");
    fetch(stepUrl)
      .then(async response => {
        if (!response.ok) throw new Error(`STEP request failed: HTTP ${response.status}`);
        const buffer = await response.arrayBuffer();
        if (disposed) return;
        const bytes = new Uint8Array(buffer);
        worker.postMessage({
          format: "step",
          buffer: bytes,
          params: { linearUnit: "millimeter", linearDeflectionType: "absolute_value", linearDeflection: 0.08, angularDeflection: 0.3 }
        }, [bytes.buffer]);
        setStatus("Parsing the committed Rev B2-M " + boardLabel + " STEP locally…");
      })
      .catch(error => setStatus(error instanceof Error ? error.message : String(error)));

    const resize = () => {
      const width = Math.max(1, node.clientWidth);
      const height = Math.max(1, node.clientHeight);
      camera.aspect = width / height;
      camera.updateProjectionMatrix();
      renderer.setSize(width, height);
    };
    const observer = new ResizeObserver(resize);
    observer.observe(node);

    return () => {
      disposed = true;
      cancelAnimationFrame(raf);
      observer.disconnect();
      worker.terminate();
      controls.dispose();
      window.removeEventListener("aegis-cad-home", home);
      window.removeEventListener("aegis-cad-view", changeView);
      renderer.domElement.removeEventListener("pointermove", onPointerMove);
      renderer.domElement.removeEventListener("pointerdown", onPointerDown);
      renderer.domElement.removeEventListener("pointerleave", onPointerLeave);
      model.traverse(object => {
        if (object instanceof THREE.Mesh) {
          object.geometry.dispose();
          const materials = Array.isArray(object.material) ? object.material : [object.material];
          materials.forEach(material => material.dispose());
        }
      });
      ground.geometry.dispose();
      (ground.material as THREE.Material).dispose();
      grid.geometry.dispose();
      gridMaterials.forEach(material => material.dispose());
      renderer.dispose();
      renderer.domElement.remove();
    };
  }, [stepUrl, boardLabel]);

  const view = (name: string) => window.dispatchEvent(new CustomEvent("aegis-cad-view", { detail: name }));
  return <div className="cad-shell">
    <div className="cad-canvas" ref={host} />
    <div className="cad-overlay"><span className="live-dot" /> {status}</div>
    <div className="cad-tools">
      <button onClick={() => view("top")}>Top</button>
      <button onClick={() => view("front")}>Front</button>
      <button onClick={() => view("side")}>Side</button>
      <button onClick={() => view("home")}>Fit</button>
      <span>{meshCount ? `${meshCount} CAD bodies` : "STEP / OCCT"}</span>
    </div>
    <div className="cad-caption">{selectedPart} · {boardLabel} · PCB outline {boardDimensions} × {boardThickness} · {assemblyNote} · hover to highlight · click to select · drag to orbit · scroll to zoom</div>
  </div>;
}
