"""Milestone 6 — Configurable AI Image & Texture Prompt Factory.

Generates reproducible, schema-complete prompt specifications for:
  - Type A: Visual Concept References (12 Tricity geographical environments — direction only!)
  - Type B: Priority Batch 1 Seamless PBR Base-Color Sources (20 high-value Indian materials)
  - Type C: Architectural & Signage Texture Sheets (fictional Mohali/Chandigarh shopfronts & civic props,
            strictly isolated from Claude's 1024x1024 OWS_FacadeAtlas.png!)

Outputs:
  - WorldCompiler/AssetPipeline/Prompts/image_generation_queue.json
  - WorldCompiler/design/TricityPhase3B/image_generation_queue.json
"""
import json
from datetime import datetime, timezone
from pathlib import Path

PROJECT_DIR = Path(r"D:\uegame\amityhorror")
WC_DIR = PROJECT_DIR / "WorldCompiler"
AP_DIR = WC_DIR / "AssetPipeline"
P3B_DIR = WC_DIR / "design" / "TricityPhase3B"

SEAMLESS_RULES = (
    "Flat orthographic top-down surface capture, evenly diffused overcast lighting, "
    "zero perspective distortion, zero directional shadows, zero baked sunlight gradients, "
    "zero specular highlights, zero text/watermarks/borders/objects, seamlessly tileable on all four edges."
)

CONCEPT_SPECS = [
    ("concept_01_mohali_82a_street",    "Mohali Sector 82A", "Realistic daytime street view of Mohali Sector 82A Punjab residential lane, modern cream and grey Indian kothi houses with iron gates, parked hatchbacks, overhead utility poles, dusty road verges, clear North Indian sky, photorealistic architectural photography"),
    ("concept_02_student_pg",           "Mohali Sector 82A", "Realistic exterior of a 3-storey student PG accommodation building in Mohali Punjab near Amity University, beige and cream cement plaster, metal balcony railings, rooftop black water tanks, air conditioner outdoor units, parked scooters outside, natural daylight"),
    ("concept_03_kirana_kiosk",         "Mohali Sector 82A", "Realistic Indian neighborhood grocery kirana store and roadside tea kiosk in Mohali Punjab, partially open blue corrugated metal rolling shutter, colorful shop signage, concrete steps, warm daylight street photography"),
    ("concept_04_developing_colony",    "Mohali Sector 82A", "Developing residential sector in Mohali Punjab, mix of completed modern stucco houses, vacant dusty grassy plots with brick boundary walls, wide newly paved residential roads, clear afternoon light"),
    ("concept_05_rcc_construction",     "Mohali Sector 82A", "Partially constructed 3-storey Indian RCC concrete frame residential building in Mohali Punjab, exposed red clay brick infill walls, protruding steel rebar on roof slab, bamboo scaffolding, sand and gravel pile on dusty plot"),
    ("concept_06_chandigarh_boulevard", "Chandigarh",        "Iconic Chandigarh tree-lined V2 arterial boulevard like Sarovar Path or Madhya Marg, twin carriageways separated by lush flowering median hedge, alternating black-and-white painted kerbs, tall twin-arm Y-shaped streetlights, dense overarching broadleaf avenues"),
    ("concept_07_sukhna_promenade",     "Sukhna Lake",       "Golden hour sunset along Chandigarh Sukhna Lake concrete promenade, raised rounded river-cobble stone seating lip, emerald terraced grass bund sloping into calm golden reflective lake water, lakeside palms and dense green trees on left"),
    ("concept_08_sukhna_entrance_plaza","Sukhna Lake",       "Chandigarh Sukhna Lake Main Entrance Plaza, large brushed concrete grid slabs with recessed river-pebble joints, circular river-cobble stone tree planters with shade trees, modern dark metal directory monolith, towering heritage tree, calm lake and Shivalik hills in distance"),
    ("concept_09_lakeside_greenery",    "Sukhna Lake",       "Lush maintained lakeside gardens along Sukhna Lake Chandigarh, manicured emerald lawn, flowering bougainvillea shrubs, mature peepal and banyan shade trees, walking paths overlooking calm water"),
    ("concept_10_shivalik_forest",      "Sukhna / Shivalik", "Natural Shivalik foothill forest bordering Sukhna Wildlife Sanctuary near Chandigarh, dense dry deciduous trees and subtropical pines, leaf-strewn forest floor, gentle low foothills under misty morning sky"),
    ("concept_11_indian_parking",       "Chandigarh / Mohali","Organized Indian visitor surface parking area near Sukhna Lake Chandigarh, weathered dark grey asphalt with painted white stall lines, concrete wheel-stop kerbs, bordering neem trees and brick Chandigarh Lake Club building"),
    ("concept_12_sco_industrial",       "Mohali / Chandigarh","Developing commercial SCO showroom block and light industrial frontage along Airport Road Mohali, exposed Chandigarh brick and grey concrete louvers, wide interlocking-paver forecourt, clear daytime lighting"),
]

# Milestone 17 Priority Batch 1 — 20 Missing / High-Value Indian PBR Material Families
# Tuple: (mat_id, category, region, phys_m, res, weathering, pbr_profile, prompt_body)
BATCH1_20_SEAMLESS = [
    (
        "ext_plaster_cream", "5.4_Plaster_Exteriors", "Mohali Sector 82A", 2.0, 2048, "light",
        {"dielectric": True, "rough_range": [0.76, 0.90], "metallic": 0.0, "normal_strength": 1.1, "albedo_weight": 0.35},
        "Slightly weathered warm cream exterior cement plaster commonly seen on modern residential kothis and PGs in Mohali Punjab India. Subtle fine sand-plaster grain, restrained warm ivory-cream tonal variation, faint realistic rain-dust patina, no cracks dominating."
    ),
    (
        "ext_plaster_white_painted", "5.4_Plaster_Exteriors", "Mohali / Chandigarh", 2.0, 2048, "light",
        {"dielectric": True, "rough_range": [0.72, 0.88], "metallic": 0.0, "normal_strength": 0.9, "albedo_weight": 0.30},
        "Clean matte off-white exterior acrylic painted cement plaster typical of modern Chandigarh and Mohali buildings. Fine roller-painted stucco micro-texture, subtle warm dust accumulation, flat uniform illumination."
    ),
    (
        "ext_plaster_weathered_beige", "5.4_Plaster_Exteriors", "Mohali Sector 82A", 2.0, 2048, "moderate_monsoon",
        {"dielectric": True, "rough_range": [0.80, 0.94], "metallic": 0.0, "normal_strength": 1.4, "albedo_weight": 0.45},
        "Weathered warm beige exterior Indian cement plaster with subtle North Indian monsoon damp patina, fine hairline stucco grain, slight earthy dust discoloration, authentic realistic aging without large holes."
    ),
    (
        "brick_punjabi_red", "5.5_Brick_Construction", "Mohali / Chandigarh", 2.0, 2048, "moderate",
        {"dielectric": True, "rough_range": [0.78, 0.93], "metallic": 0.0, "normal_strength": 2.4, "albedo_weight": 0.55},
        "Exposed Indian red clay brickwork typical of Chandigarh modernist facades and unfinished residential construction in Punjab. Authentic standard running-bond brick proportions (~225x75mm), natural terracotta orange-red kiln variation, recessed light grey cement mortar joints, subtle construction dust."
    ),
    (
        "brick_rcc_raw_concrete", "5.5_Brick_Construction", "Mohali / Chandigarh", 2.5, 2048, "moderate",
        {"dielectric": True, "rough_range": [0.74, 0.90], "metallic": 0.0, "normal_strength": 1.7, "albedo_weight": 0.40},
        "Raw poured Indian RCC architectural concrete surface with subtle shuttering formwork seams, fine aggregate pitting, air-bubble pinholes, cool medium grey tone typical of Chandigarh concrete columns and slabs."
    ),
    (
        "road_asphalt_weathered_grey", "5.1_Roads", "Chandigarh / Mohali", 3.0, 2048, "moderate",
        {"dielectric": True, "rough_range": [0.68, 0.86], "metallic": 0.0, "normal_strength": 1.8, "albedo_weight": 0.45},
        "Weathered urban grey-charcoal Indian arterial asphalt road surface suitable for Chandigarh and Mohali avenues. Fine crushed stone aggregate, subtle worn tyre-track sheen variation, realistic medium-dark grey tone, no road markings or painted lines."
    ),
    (
        "road_asphalt_patched_urban", "5.1_Roads", "Mohali Sector 82A", 3.0, 2048, "heavy",
        {"dielectric": True, "rough_range": [0.70, 0.90], "metallic": 0.0, "normal_strength": 2.1, "albedo_weight": 0.50},
        "Patched Indian urban asphalt road typical of developing Mohali residential streets. Medium-grey weathered tarmac with subtle darker bitumen repair patches, fine hairline cracks, light alluvial dust settled into aggregate pores, no markings."
    ),
    (
        "pave_concrete_slabs", "5.2_Pavements_Stone", "Chandigarh / Sukhna", 2.5, 2048, "light",
        {"dielectric": True, "rough_range": [0.72, 0.88], "metallic": 0.0, "normal_strength": 1.8, "albedo_weight": 0.45},
        "Chandigarh public walkway brushed grey-beige concrete pavement slabs arranged in an orthogonal grid with recessed narrow expansion joints and subtle fine gravel texture, clean civic appearance."
    ),
    (
        "pave_kerb_chandigarh_bw", "5.2_Pavements_Stone", "Chandigarh / Mohali", 2.0, 2048, "light",
        {"dielectric": True, "rough_range": [0.74, 0.90], "metallic": 0.0, "normal_strength": 1.2, "albedo_weight": 0.08, "ignore_albedo_paint": True},
        "Chandigarh municipal concrete road kerbstone painted in crisp alternating vertical matte black and matte white rectangular stripes (~50cm each), slightly weathered road dust along bottom edge, rough cast-concrete micro-texture underneath the paint."
    ),
    (
        "pave_sukhna_cobblestone", "5.2_Pavements_Stone", "Sukhna Lake", 2.0, 2048, "moderate",
        {"dielectric": True, "rough_range": [0.66, 0.86], "metallic": 0.0, "normal_strength": 2.8, "albedo_weight": 0.55},
        "Irregular smooth rounded natural river cobblestones embedded tightly in weathered grey-tan cement mortar, inspired by Chandigarh Sukhna Lake promenade seating bund. Realistic river-pebble shapes in subtle warm grey, buff, taupe and slate stone tones."
    ),
    (
        "terr_green_lawn", "5.3_Natural_Terrain", "Chandigarh / Sukhna", 3.0, 2048, "maintained",
        {"dielectric": True, "rough_range": [0.78, 0.94], "metallic": 0.0, "normal_strength": 1.5, "albedo_weight": 0.40},
        "Maintained dense vibrant emerald green Indian park lawn grass inspired by Chandigarh gardens and Sukhna Lake bund. Fine short grass blades with tiny natural organic patches of darker soil and subtle chlorophyll variation."
    ),
    (
        "terr_dry_punjabi_grass", "5.3_Natural_Terrain", "Mohali Sector 82A", 3.0, 2048, "dry_summer",
        {"dielectric": True, "rough_range": [0.84, 0.96], "metallic": 0.0, "normal_strength": 1.6, "albedo_weight": 0.45},
        "Patchy dry yellow-olive Punjabi summer grass mixed with pale dusty compacted alluvial soil typical of vacant plots and roadside verges in Mohali Sector 82A. Natural sparse grass tufts, dry stalks, fine sand-silt earth."
    ),
    (
        "terr_shivalik_forest_floor", "5.3_Natural_Terrain", "Sukhna / Shivalik", 2.5, 2048, "natural",
        {"dielectric": True, "rough_range": [0.82, 0.96], "metallic": 0.0, "normal_strength": 2.0, "albedo_weight": 0.50},
        "Natural Shivalik foothill forest floor near Chandigarh Sukhna Wildlife Sanctuary. Scattered dry fallen deciduous leaves, fine pine needles, tiny twigs, dark brown humus earth, small pebbles and sparse forest moss."
    ),
    (
        "terr_construction_dirt", "5.3_Natural_Terrain", "Mohali Sector 82A", 3.0, 2048, "disturbed",
        {"dielectric": True, "rough_range": [0.85, 0.97], "metallic": 0.0, "normal_strength": 2.2, "albedo_weight": 0.50},
        "Disturbed Indian construction-site earth and compacted dusty soil typical of Mohali building plots. Dry ochre-tan alluvial dirt mixed with coarse gravel, small crushed brick fragments, cement dust, and subtle compacted tire grit."
    ),
    (
        "mat_metal_painted_gate", "5.6_Wood_Metals", "Mohali Sector 82A", 1.5, 1024, "light",
        {"dielectric": False, "rough_range": [0.36, 0.58], "metallic": 0.72, "normal_strength": 1.3, "albedo_weight": 0.25},
        "Painted dark charcoal-grey powder-coated Indian residential iron gate metal surface with subtle hammered metallic paint texture, faint brush weld marks, minor realistic dust and edge wear."
    ),
    (
        "mat_metal_corrugated_shutter", "5.6_Wood_Metals", "Mohali Sector 82A", 2.0, 1024, "moderate",
        {"dielectric": False, "rough_range": [0.38, 0.64], "metallic": 0.78, "normal_strength": 2.4, "albedo_weight": 0.50},
        "Horizontal interlocking galvanized corrugated metal Indian shop rolling shutter slats painted faded slate-blue-grey. Crisp evenly spaced horizontal rib slats, subtle chipped paint scratches, mild dust patina."
    ),
    (
        "veg_tree_bark_indian", "5.10_Vegetation", "Chandigarh / Sukhna", 1.5, 2048, "mature",
        {"dielectric": True, "rough_range": [0.80, 0.95], "metallic": 0.0, "normal_strength": 2.6, "albedo_weight": 0.55},
        "Mature deeply fissured grey-brown hardwood tree bark typical of Indian neem, peepal and sheesham boulevard trees in Chandigarh. Vertical rough bark ridges, natural warm grey and umber variation, faint pale lichen flecks."
    ),
    (
        "veg_organic_hedge_foliage", "5.10_Vegetation", "Chandigarh", 1.0, 1024, "lush",
        {"dielectric": True, "rough_range": [0.58, 0.78], "metallic": 0.0, "normal_strength": 1.9, "albedo_weight": 0.45},
        "Dense lush ornamental Chandigarh boulevard median hedge foliage, tightly packed glossy dark green and bronze-tipped shrub leaves with small scattered coral-red hibiscus and bougainvillea blossoms."
    ),
    (
        "roof_waterproofed_concrete", "5.7_Roofs_Rooftop", "Mohali / Chandigarh", 3.0, 2048, "moderate",
        {"dielectric": True, "rough_range": [0.76, 0.92], "metallic": 0.0, "normal_strength": 1.5, "albedo_weight": 0.40},
        "Waterproofed flat Indian residential terrace roof surface in pale weathered grey-offwhite cementitious cool-roof coating with subtle rainwater dust pools, hairline shrinkage crazing, and granular screed finish."
    ),
    (
        "water_lake_ripple_normal", "5.8_Water_Shoreline", "Sukhna Lake", 3.0, 1024, "gentle_breeze",
        {"dielectric": True, "rough_range": [0.04, 0.12], "metallic": 0.0, "normal_strength": 1.6, "albedo_weight": 0.85, "is_water_height": True},
        "Seamless grayscale heightfield pattern of gentle calm wind-driven inland lake water ripples suitable for deriving a tileable water normal map. Smooth organic intersecting capillary wave crests and troughs in soft mid-grey values, zero foam, zero borders."
    ),
]

TYPEC_SHEETS = [
    (
        "sheet_01_mohali_shopfronts_signage", "5.9_Shopfronts_Signage", "Mohali Sector 82A", 4.0, 2048, "moderate",
        "Orthographic flat 2D game texture atlas sheet divided into a clean 2x3 grid of fictional modern Indian neighborhood shopfront signboards and shutters for Mohali Punjab: (1) green grocery mart board, (2) blue student PG accommodation board, (3) warm orange Punjabi cafe & snacks board, (4) clean white-and-green pharmacy chemist board, (5) commercial office fascia, (6) weathered shop rolling shutter panel. Flat front-facing orthographic panels, clean crisp graphic design, zero perspective."
    ),
    (
        "sheet_02_indian_arch_elements", "5.6_Wood_Metals", "Mohali Sector 82A", 4.0, 2048, "light",
        "Orthographic flat 2D game texture sheet arranged in a neat 2x2 grid of Indian residential architectural elements: (1) modern teak wood residential entrance door with stainless handle, (2) Indian sliding glass window with white iron security grill, (3) black powder-coated steel balcony railing pattern, (4) weathered grey electrical meter box and conduit plate. Strictly orthographic front view, even lighting, zero perspective."
    ),
]


def build_queue():
    t_utc = datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    items = []

    # Type A — Visual Concepts (generate 4 representative hero concepts in P1 + queue all 12)
    hero_concepts = {
        "concept_01_mohali_82a_street",
        "concept_05_rcc_construction",
        "concept_06_chandigarh_boulevard",
        "concept_07_sukhna_promenade",
    }
    for idx, (cid, reg, desc) in enumerate(CONCEPT_SPECS):
        items.append({
            "material_id": cid,
            "output_type": "TypeA_Concept",
            "category": "VisualConceptReference",
            "surface_description": desc,
            "intended_physical_size_m": None,
            "target_resolution": "1024x1024",
            "seamless_required": False,
            "lighting_restrictions": "Natural realistic Chandigarh/Mohali daylight or golden hour; visual direction ONLY (not geographical ground truth).",
            "required_maps": ["ConceptRGB"],
            "regional_appearance": reg,
            "weathering_level": "natural_reference",
            "reference_source": "Original AI concept synthesis",
            "seed": 3800 + idx,
            "output_filename": f"SourceImages/concepts/{cid}.png",
            "priority_batch1": cid in hero_concepts,
            "prompt": desc + ". Photorealistic architectural and environmental concept art, natural colors, no watermarks, no text overlays.",
        })

    # Type B — Priority Batch 1 Seamless PBR Textures (ALL 20!)
    for idx, (mid, cat, reg, phys_m, res, wlvl, prof, desc) in enumerate(BATCH1_20_SEAMLESS):
        req_maps = ["BaseColor_sRGB", "Normal_DX", "ORM_Linear", "Roughness_Linear", "AO_Linear", "Height_Linear"]
        if mid == "water_lake_ripple_normal":
            req_maps = ["Normal_DX", "Height_Linear"]
        elif mid == "veg_organic_hedge_foliage":
            req_maps.append("OpacityMask")
        full_prompt = (
            f"Generate an original seamless square PBR base-colour texture: {desc} "
            f"Represents a physical surface approximately {phys_m:g} metres wide. {SEAMLESS_RULES}"
        )
        items.append({
            "material_id": mid,
            "output_type": "TypeB_SeamlessPBR",
            "category": cat,
            "surface_description": desc,
            "intended_physical_size_m": phys_m,
            "target_resolution": f"{res}x{res}",
            "seamless_required": True,
            "lighting_restrictions": SEAMLESS_RULES,
            "required_maps": req_maps,
            "regional_appearance": reg,
            "weathering_level": wlvl,
            "reference_source": "Original AI seamless base-color + physically derived PBR channels (DERIVED_ESTIMATED)",
            "seed": 4100 + idx,
            "output_filename": f"SourceImages/pbr_batch1/{mid}_base.png",
            "priority_batch1": True,
            "pbr_profile": prof,
            "prompt": full_prompt,
        })

    # Type C — Architectural & Signage Texture Sheets
    for idx, (sid, cat, reg, phys_m, res, wlvl, desc) in enumerate(TYPEC_SHEETS):
        items.append({
            "material_id": sid,
            "output_type": "TypeC_Sheet",
            "category": cat,
            "surface_description": desc,
            "intended_physical_size_m": phys_m,
            "target_resolution": f"{res}x{res}",
            "seamless_required": False,
            "lighting_restrictions": "Flat orthographic 2D sheet, even diffuse lighting, zero perspective; NEVER overwrites Claude's 1024x1024 OWS_FacadeAtlas.png.",
            "required_maps": ["BaseColor_sRGB", "Normal_DX", "ORM_Linear"],
            "regional_appearance": reg,
            "weathering_level": wlvl,
            "reference_source": "Original AI sheet + verified vector typography overlay (fictional Indian brands)",
            "seed": 4300 + idx,
            "output_filename": f"SourceImages/sheets/{sid}.png",
            "priority_batch1": True,
            "pbr_profile": {"dielectric": True, "rough_range": [0.45, 0.80], "metallic": 0.15, "normal_strength": 1.2, "albedo_weight": 0.25},
            "prompt": desc,
        })

    queue_doc = {
        "schema": "tricity-image-generation-queue-v1",
        "generated_utc": t_utc,
        "counts": {
            "total": len(items),
            "type_a_concepts": sum(1 for x in items if x["output_type"] == "TypeA_Concept"),
            "type_b_seamless_pbr": sum(1 for x in items if x["output_type"] == "TypeB_SeamlessPBR"),
            "type_c_sheets": sum(1 for x in items if x["output_type"] == "TypeC_Sheet"),
            "priority_batch1_total": sum(1 for x in items if x["priority_batch1"]),
        },
        "items": items,
    }

    raw = (json.dumps(queue_doc, indent=2, ensure_ascii=False) + "\n").encode("utf-8")
    for p in (AP_DIR / "Prompts" / "image_generation_queue.json", P3B_DIR / "image_generation_queue.json"):
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(raw)
    print(f"Wrote image_generation_queue.json -> {queue_doc['counts']}")


if __name__ == "__main__":
    build_queue()
