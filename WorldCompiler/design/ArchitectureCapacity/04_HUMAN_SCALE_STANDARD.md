# 04 · M2 Canonical Human-Scale Standard (UE5 Manny & Quinn)

**Validation Script:** `scripts/ue_phase2_audit.py` (ran read-only in a transient blank UE 5.3.2 world)  
**Machine-Readable Results:** `raw/ue_human_validation.json` + Phase 1 `human_scale_baseline.json`  
**Visualization:** [05_human_scale_manny_quinn_validation.png](file:///d:/uegame/amityhorror/WorldCompiler/design/ArchitectureCapacity/visualizations/05_human_scale_manny_quinn_validation.png)

*(Existing `BP_ThirdPersonCharacter`, `SK_Mannequin`, `SKM_Manny`, and `SKM_Quinn` assets were NOT modified.)*

---

## 1. Transition Standard: UE5 Manny & Quinn vs Legacy `SK_Mannequin`

Phase 1 revealed that `BP_ThirdPersonCharacter` currently mounts legacy UE4 `SK_Mannequin` (`182.57 cm`) at `Z = -89.0 cm` inside a `±90.0 cm` (`180.0 cm`) capsule, leaving soles floating `+0.96 cm` above the floor and the visual head protruding `+3.53 cm` above the collision capsule.

For all future Phase 3+ architecture, furniture, and an isolated UE5 test pawn (`BP_TricityHumanStandard_Manny` / `Quinn` spec — to be created only after approval), **UE5 `SKM_Manny` and `SKM_Quinn` are frozen as the canonical human-scale standard**:

| Anthropometric / Component Parameter | Legacy Active (`SK_Mannequin`) | Canonical **`SKM_Manny`** | Canonical **`SKM_Quinn`** | Design Basis / Notes |
|---|---:|---:|---:|---|
| **Standing Mesh Vertex Height** | `182.57 cm` | **`180.54 cm`** | **`180.17 cm`** | Exact GeometryScript LOD 0 vertex bounds |
| **Canonical Capsule Radius / Diameter** | `35.0` / `70.0 cm` | **`34.0` / `68.0 cm`** | **`34.0` / `68.0 cm`** | Accommodates bideltoid breadth (`54.1` / `47.3 cm`) + arm swing margin |
| **Canonical Capsule Half-Height / Full Height** | `90.0` / `180.0 cm` | **`91.0` / `182.0 cm`** | **`91.0` / `182.0 cm`** | Fully encloses visual head! |
| **Mesh Relative Z Offset** | `-89.0 cm` *(+0.96 cm float)* | **`-91.0 cm`** | **`-91.0 cm`** | **0.00 cm sole gap** (exact floor contact) |
| **Visual Head Clearance Inside Capsule Top** | `-3.53 cm` *(PROTRUDES!)* | **`+1.46 cm`** *(SAFE)* | **`+1.83 cm`** *(SAFE)* | Zero ceiling/lintel visual head clipping |
| **Pelvis / Shoulder Joint Height Above Floor** | `99.1` / `152.8 cm` | `95.6` / **`145.0 cm`** | `98.1` / **`143.8 cm`** | Exact UE5 bone positions |
| **Bideltoid Shoulder Breadth / Torso Breadth** | `55.9` / `37.8 cm` | **`54.1`** / `33.8 cm` | **`47.3`** / `27.7 cm` | Measured cross-sections |
| **Anatomical Eye Height Above Floor** | `~171 cm` (`BaseEye 154`) | **`169.04 cm`** | **`168.67 cm`** | Crown minus `11.5 cm`; set `BaseEyeHeight = +77.5 cm` (actor origin at `91 cm` → `168.5 cm` true eye height) |
| **Crouched Capsule Half-Height / Full Height** | `40.0` / `80.0 cm` | **`45.0` / `90.0 cm`** | **`45.0` / `90.0 cm`** | Eye height crouched `~78–82 cm` |
| **Upper Arm + Forearm + Hand-to-Tip** | — | `27.8 + 27.3 + 19.3 = 74.4 cm` | `27.1 + 26.1 + 18.6 = 71.9 cm` | Exact UE5 skeleton Euclidean limb lengths |
| **Shoulder-to-Grip Arm Length** | — | **`63.13 cm`** | **`61.28 cm`** | Palm grip center |
| **Comfortable Forward Reach (from chest)** | — | **`53.66 cm`** | **`52.09 cm`** | Controls counter depth (`≤ 60 cm`) & desk reach |
| **Max Forward Reach (from body center)** | — | **`84.41 cm`** | **`81.85 cm`** | Interaction trace range (`120–150 cm` gameplay ray) |
| **Comfortable Standing Vertical Reach** | — | **`88.2 – 200.6 cm`** | **`88.6 – 197.7 cm`** | Switchboards (`120 cm`), handles (`100 cm`), RO (`135–185 cm`) |
| **Max Overhead Fingertip Reach** | — | **`219.44 cm`** | **`215.59 cm`** | Must stay below ceiling fan blades (`≥ 253 cm`!) |

---

## 2. Live UE5 Physics Capsule Sweep Validation (Door Openings)

Tested live inside UE 5.3.2 (`SystemLibrary.capsule_trace_single` against real colliding wall jambs and lintels):

### Clear Door Opening Width Matrix (Canonical `r = 34 cm, H = 182 cm` vs Legacy `r = 35 cm, H = 180 cm`)

| Clear Opening Width | Center (`0 cm`) | `±2 cm` Offset | `±5 cm` Offset | `±8 cm` Offset | Verdict |
|---:|:---:|:---:|:---:|:---:|---|
| **`60–65 cm`** *(Existing `PG_001` bath `61 cm`!)* | **BLOCK** | **BLOCK** | **BLOCK** | **BLOCK** | **IMPASSABLE** — physically blocks every capsule! |
| **`70 cm`** | PASS *(r34)* / **BLOCK** *(r35)* | **BLOCK** | **BLOCK** | **BLOCK** | Unplayable (zero steering tolerance) |
| **`75–76 cm`** *(Existing `PG_001` bedroom `76 cm`)* | PASS | PASS | **BLOCK** | **BLOCK** | Marginal — snags on casual third-person steering |
| **`80 cm`** | **PASS** | **PASS** | **PASS** *(r34)* | BLOCK | **Canonical Minimum for Bathrooms** (`0.90 m` rough w/ `50 mm` frame) |
| **`85 cm`** | **PASS** | **PASS** | **PASS** | **PASS** *(r34)* | **Canonical Standard for Bedrooms / Interior Doors** (`0.95 m` rough w/ `50 mm` or `1.00 m` w/ `70 mm` chaukhat) |
| **`90–100 cm`** | **PASS** | **PASS** | **PASS** | **PASS** | **Canonical Main Entrance & Accessible Doors** (`1.10 m` rough → `0.96 m` clear) |

### Clear Door Opening Height Matrix
- `175–180 cm`: **BLOCK** (all capsules).
- `182 cm`: Legacy `180 cm` passes; Canonical `182 cm` **BLOCKS** (zero vertical tolerance).
- `≥ 185 cm`: **PASS** (all capsules).
- **Canonical Door Clear Height Standard:** **`2.02–2.10 m`** (`2.10 m` structural opening with `70 mm` head frame → `2.03 m` clear, giving `+21 cm` clearance above the `182 cm` capsule and clean third-person framing).

---

## 3. Live UE5 Third-Person Camera Clearance & Movement Standard

Tested live via `SystemLibrary.sphere_trace_single` (`probe_radius = 12 cm`, `FOV = 90°`) with player centered in rooms of depth `150–500 cm`:

| Room Depth / Width | Current Boom (`208.1 cm`) | Proposed Indoor Boom (`160 cm`) | Proposed Outdoor Boom (`240 cm`) | Architectural Impact |
|---:|---:|---:|---:|---|
| `150 cm` *(narrow bath/corridor)* | `63.0 cm` (`30%`) | `63.0 cm` (`39%`) | `63.0 cm` (`26%`) | Severe compression; indoor boom prevents sudden snap-back |
| `250 cm` | `113.0 cm` (`54%`) | `113.0 cm` (`71%`) | `113.0 cm` (`47%`) | Acceptable in bathrooms/kitchens |
| **`290 cm`** *(`PG_001` room width)* | `133.0 cm` (`64%`) | **`133.0 cm` (`83%`)** | `133.0 cm` (`55%`) | Smooth framing with `160 cm` indoor boom + shoulder pivot (`Z = 145 cm`) |
| `360 cm` | `168.0 cm` (`81%`) | **`160.0 cm` (`100%` clear!)** | `168.0 cm` (`70%`) | Zero wall collision with `160 cm` indoor boom |
| `450–500 cm` | `208.1 cm` (`100%`) | `160.0 cm` (`100%`) | `213–238 cm` | Full exterior / hall visibility |

### Canonical Architectural Clearance Standards Derived from M2 (Frozen for M3–M6 & Phase 3)
- **Indoor Walk Speed Recommendation (for isolated test pawn):** `220–260 cm/s` (`2.2–2.6 m/s` realistic brisk walk; jog `450–500 cm/s`), cutting stopping distance inside tight rooms from `62.5 cm` down to `12–17 cm`.
- **Camera Boom Recommendation:** Raise pivot from legacy `98.5 cm` (navel) to **`145 cm`** (shoulder/eye framing), target arm **`160 cm` indoor / `240 cm` outdoor**, `probe = 12 cm`, `FOV = 85°–90°`.
- **Minimum Clear Walkable Aisle Between Furniture:** **`76 cm`** comfortable (`r = 38 cm`), hard physics floor **`68 cm`** (`r = 34 cm`).
- **Minimum Corridors:** **`1.25 m`** single-loaded (1 person + door clear); **`1.45–1.50 m`** double-loaded (2 Manny/Quinn capsules passing = `1.36 m` + `9–14 cm` margin); **`1.80 m`** public/commercial.
- **Minimum Clear Ceiling Height:** **`2.85–2.95 m`** residential (`3.10 m` FTF with `0.15 m` slab) so `1200 mm` ceiling fans (`0.38–0.42 m` drop) sit at **`2.53–2.57 m`** — **`+34–38 cm` safely above Manny's `2.19 m` maximum overhead fingertip reach!**
- **Stair Geometry:** Riser `≤ 17.5 cm` (well below `45 cm` `MaxStepHeight`), tread `≥ 28.0 cm` (`pitch ≈ 31.6° < 44.77°` `WalkableFloorAngle`), clear flight width `≥ 1.15–1.20 m`, headroom `≥ 2.20 m`.
