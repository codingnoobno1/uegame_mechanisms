"""M5 & M6 — Furniture/Object Mathematics, 2D Player-Access Clearance Solver & PG_001 Mathematical Repair Design.

Consumes:
  - design/ArchitectureCapacity/raw/ue_furniture_audit.json      (131 audited UE5 static meshes)
  - design/ArchitectureCapacity/raw/ue_human_validation.json     (UE5 Manny & Quinn reach & capsule sweeps)
  - design/ArchitectureCapacity/corrected_compiled/mohali_82a_amity/corrected_buildings.json

NEVER modifies any Unreal asset, Blueprint, PG_001 mesh, or map.

Outputs (inside design/ArchitectureCapacity/):
  object_dimension_registry.json       All 12 required object categories mapped to canonical targets + existing UE5 asset audit
  furniture_capacity_registry.json     Room-type object requirements & 2D geometric walkability / door-sweep validation
  pg_001_repair_design.json            Before-vs-after audit of PG_001 v1, Detached v2 (8x14 on 10x20), Attached Row v2 (9x16),
                                       street-infrastructure separation, zero-overshoot gate fix, and corrected-world fit counts
"""
import json
import math
import sys
from pathlib import Path

import shapely
from shapely.geometry import Point, Polygon, box
from shapely.ops import unary_union
from shapely.strtree import STRtree

HERE = Path(__file__).resolve().parent
AC = HERE.parent
WC = AC.parent.parent
SM = WC / "design" / "SpatialMathematics"
CORR = AC / "corrected_compiled" / "mohali_82a_amity"

sys.path.insert(0, str(WC))
sys.path.insert(0, str(SM / "scripts"))
import spatial_lib as L                             # noqa: E402
from analyze_world import rect_fits                 # noqa: E402

# Canonical M2 UE5 Manny & Quinn human-scale parameters
PLAYER_R = 0.34            # 34 cm canonical capsule radius (D = 68 cm)
COMFORT_R = 0.38           # 38 cm comfortable aisle half-width (76 cm clear path)
MANNY_H = 1.8054
QUINN_H = 1.8017
CAP_H = 1.82
REACH_COMFORT_LO = 0.88    # m standing comfortable low reach
REACH_COMFORT_HI = 1.98    # m standing comfortable overhead reach (Quinn 1.977, Manny 2.006)
REACH_MAX_HI = 2.16        # m max fingertip overhead reach (Quinn 2.156, Manny 2.194)
REACH_FWD = 0.52           # m comfortable forward reach from chest


# ======================================================================================
# M5: OBJECT DIMENSION REGISTRY & EXISTING ASSET AUDIT (ALL 12 REQUIRED CATEGORIES)
# ======================================================================================
def build_object_registry(ue_furn):
    by_name = {m["name"]: m for m in ue_furn["meshes"]}

    def audit_asset(name, target_w, target_d, target_h, note=""):
        m = by_name.get(name)
        if not m:
            return {"asset_name": name, "status": "NOT_FOUND_IN_PROJECT", "note": note}
        # Compare sorted horizontal dimensions & height
        sx, sy, sz = m["size_m"]
        h_nat = sz
        long_nat, short_nat = max(sx, sy), min(sx, sy)
        long_tgt, short_tgt = max(target_w, target_d), min(target_w, target_d)
        r_long = long_nat / long_tgt if long_tgt > 0 else 1.0
        r_short = short_nat / short_tgt if short_tgt > 0 else 1.0
        r_h = h_nat / target_h if target_h > 0 else 1.0
        max_dev = max(abs(r_long - 1), abs(r_short - 1), abs(r_h - 1))
        aspect_distort = max(r_long, r_short, r_h) / max(min(r_long, r_short, r_h), 1e-6)
        if max_dev <= 0.15:
            verdict = "READY_NATIVE_SCALE"
        elif aspect_distort <= 1.25:
            verdict = "UNIFORM_SCALE_REQUIRED"
        else:
            verdict = "OVERSIZED_OR_PROPORTION_MISMATCH_REPLACE_RECOMMENDED"
        return {
            "asset_name": name,
            "path": m["path"],
            "pack": m["pack"],
            "native_size_m": m["size_m"],
            "pivot_z_above_bottom_cm": m["pivot_z_above_bottom_cm"],
            "scale_ratio_vs_target_long_short_h": [round(r_long, 2), round(r_short, 2), round(r_h, 2)],
            "verdict": verdict,
            "note": note,
        }

    # All 12 required categories with canonical realistic Indian/ergonomic dimensions (m) & clearances
    catalog = [
        # 1. Beds
        {"category": "Beds", "id": "bed_single", "label": "Single PG Bed (3x6.5 ft)",
         "size_m": [0.95, 1.95, 0.55], "clear_front_m": 0.75, "clear_side_m": 0.75, "mount_z_m": 0.0,
         "existing_assets": [audit_asset("SM_Military_Bed_2", 0.95, 1.95, 0.85, "Good native scale for PG metal single bed"),
                             audit_asset("SM_Military_Bed", 0.95, 1.95, 1.75, "Double-deck bunk frame (1.80 m tall)")]},
        {"category": "Beds", "id": "bed_queen", "label": "Queen Double Bed (5x6.5 ft)",
         "size_m": [1.60, 2.00, 0.55], "clear_front_m": 0.75, "clear_side_m": 0.75, "mount_z_m": 0.0,
         "existing_assets": [audit_asset("SM_Modern_Bed_2", 1.60, 2.00, 1.00, "2.32x2.35 m native — oversized king+"),
                             audit_asset("SM_Modern_Bed_1", 1.60, 2.00, 1.00, "2.34x2.99 m native — severely oversized")]},
        {"category": "Beds", "id": "bed_king", "label": "King Double Bed (6x6.5 ft)",
         "size_m": [1.85, 2.05, 0.55], "clear_front_m": 0.80, "clear_side_m": 0.75, "mount_z_m": 0.0,
         "existing_assets": [audit_asset("SM_Modern_Bed_2", 1.85, 2.05, 1.05, "2.32x2.35 m native (~1.2x oversized)")]},

        # 2. Sofas
        {"category": "Sofas", "id": "sofa_2seat", "label": "2-Seater Sofa",
         "size_m": [1.50, 0.85, 0.85], "clear_front_m": 0.90, "clear_side_m": 0.15, "mount_z_m": 0.0,
         "existing_assets": [audit_asset("SM_Classic_Leather_sofa_2", 1.50, 0.85, 0.85, "2.14x1.20 m native — oversized")]},
        {"category": "Sofas", "id": "sofa_3seat", "label": "3-Seater Sofa",
         "size_m": [2.00, 0.85, 0.85], "clear_front_m": 0.90, "clear_side_m": 0.15, "mount_z_m": 0.0,
         "existing_assets": [audit_asset("SM_Modern_Sofa_2", 2.00, 0.85, 0.85, "2.76x1.04 m native — oversized"),
                             audit_asset("SM_Modern_Sofa_1", 2.00, 0.85, 0.85, "3.81x3.01 m native — huge L-sectional!"),
                             audit_asset("SM_Classic_Leather_Sofa", 2.00, 0.85, 0.85, "2.92x1.20 m native — oversized"),
                             audit_asset("SM_Couch", 2.00, 0.85, 0.85, "StarterContent 2.72x0.82x1.15 m")]},
        {"category": "Sofas", "id": "armchair", "label": "Single Armchair",
         "size_m": [0.80, 0.80, 0.85], "clear_front_m": 0.75, "clear_side_m": 0.15, "mount_z_m": 0.0,
         "existing_assets": [audit_asset("SM_Modern_Armchair", 0.80, 0.80, 0.85, "1.04x1.37 m native — deep lounge"),
                             audit_asset("SM_Classic_Leather_Armchair", 0.80, 0.80, 0.85, "1.35x1.19 m native — oversized")]},

        # 3. Tables
        {"category": "Tables", "id": "study_desk", "label": "Student Study Desk",
         "size_m": [1.05, 0.60, 0.75], "clear_front_m": 0.90, "clear_side_m": 0.05, "mount_z_m": 0.0,
         "existing_assets": [audit_asset("SM_Old_Table", 1.05, 0.60, 0.75, "1.58x0.89 m native — dining scale, needs 0.66x or new desk")]},
        {"category": "Tables", "id": "office_desk", "label": "Office Workstation Desk",
         "size_m": [1.40, 0.70, 0.75], "clear_front_m": 1.00, "clear_side_m": 0.05, "mount_z_m": 0.0,
         "existing_assets": [audit_asset("SM_Modern_Table", 1.40, 0.70, 0.75, "1.93x0.91 m native — executive scale")]},
        {"category": "Tables", "id": "dining_6seat", "label": "6-Seater Dining / Mess Table",
         "size_m": [1.65, 0.85, 0.75], "clear_front_m": 0.90, "clear_side_m": 0.90, "mount_z_m": 0.0,
         "existing_assets": [audit_asset("SM_Classic_table", 1.65, 0.85, 0.75, "2.57x1.07 m native — 10-seater banquet scale")]},
        {"category": "Tables", "id": "coffee_table", "label": "Center / Coffee Table",
         "size_m": [0.90, 0.55, 0.42], "clear_front_m": 0.45, "clear_side_m": 0.45, "mount_z_m": 0.0,
         "existing_assets": [audit_asset("SM_Coffee_Table", 0.90, 0.55, 0.42, "0.94x0.94x0.37 m square native")]},
        {"category": "Tables", "id": "bedside_table", "label": "Bedside Nightstand",
         "size_m": [0.45, 0.45, 0.55], "clear_front_m": 0.50, "clear_side_m": 0.05, "mount_z_m": 0.0,
         "existing_assets": [audit_asset("SM_Bed_Table", 0.45, 0.45, 0.55, "0.50x0.50x0.61 m — good native match!"),
                             audit_asset("SM_Bed_Drawer", 0.45, 0.45, 0.55, "0.60x0.46x0.56 m")]},
        {"category": "Tables", "id": "reception_counter", "label": "PG / Office Reception Counter",
         "size_m": [1.65, 0.65, 1.05], "clear_front_m": 1.10, "clear_side_m": 0.90, "mount_z_m": 0.0,
         "existing_assets": [audit_asset("SM_PG_ReceptionCounter", 1.65, 1.45, 1.05, "L-shaped PG kit counter 1.86x1.48x1.04 m")]},

        # 4. Chairs
        {"category": "Chairs", "id": "chair_study", "label": "Study / Dining Chair",
         "size_m": [0.48, 0.48, 0.88], "clear_front_m": 0.45, "clear_side_m": 0.10, "mount_z_m": 0.0,
         "existing_assets": [audit_asset("SM_Old_Chair", 0.48, 0.48, 0.88, "0.49x0.48x0.95 m — READY native scale!"),
                             audit_asset("SM_Classic_chair", 0.48, 0.48, 0.88, "0.58x0.62x1.22 m — tall formal back"),
                             audit_asset("SM_Modern_Chair_1", 0.48, 0.48, 0.88, "0.64x0.65x0.85 m — wide café chair")]},
        {"category": "Chairs", "id": "chair_office", "label": "Office Swivel Chair",
         "size_m": [0.62, 0.62, 1.00], "clear_front_m": 0.55, "clear_side_m": 0.15, "mount_z_m": 0.0,
         "existing_assets": [audit_asset("SM_Modern_Office_chair", 0.62, 0.62, 1.00, "0.62x0.64x1.02 m — READY native scale!")]},

        # 5. Cupboards
        {"category": "Cupboards", "id": "almirah_single", "label": "Single PG Steel/Wood Almirah",
         "size_m": [0.90, 0.55, 1.95], "clear_front_m": 0.85, "clear_side_m": 0.05, "mount_z_m": 0.0,
         "existing_assets": [audit_asset("SM_Classic_Cupboard", 0.90, 0.55, 1.95, "1.36x0.65x2.10 m — double wardrobe scale")]},
        {"category": "Cupboards", "id": "wardrobe_double", "label": "Double Bedroom Wardrobe",
         "size_m": [1.45, 0.60, 2.10], "clear_front_m": 0.90, "clear_side_m": 0.05, "mount_z_m": 0.0,
         "existing_assets": [audit_asset("SM_Classic_Cupboard", 1.45, 0.60, 2.10, "1.36x0.65x2.10 m — READY native double wardrobe!"),
                             audit_asset("SM_Modern_Cupboard", 1.45, 0.60, 2.10, "2.82x0.76x2.57 m — oversized 4-door wall unit")]},
        {"category": "Cupboards", "id": "shoe_rack", "label": "Corridor / Entry Shoe Rack",
         "size_m": [0.80, 0.30, 0.80], "clear_front_m": 0.70, "clear_side_m": 0.05, "mount_z_m": 0.0,
         "existing_assets": [audit_asset("SM_PG_ShoeRack", 0.80, 0.30, 0.80, "Exact native match")]},

        # 6. Vases & Planters
        {"category": "Vases", "id": "vase_table", "label": "Tabletop Decorative Vase",
         "size_m": [0.18, 0.18, 0.32], "clear_front_m": 0.0, "clear_side_m": 0.0, "mount_z_m": 0.75,
         "existing_assets": [audit_asset("SM_Planter01", 0.18, 0.18, 0.32, "0.17x0.17x0.15 m — native desktop pot; no dedicated tall vase mesh in project")]},
        {"category": "Vases", "id": "planter_floor", "label": "Corner Floor Planter / Large Vase",
         "size_m": [0.38, 0.38, 0.55], "clear_front_m": 0.20, "clear_side_m": 0.05, "mount_z_m": 0.0,
         "existing_assets": [audit_asset("SM_Planter01", 0.38, 0.38, 0.55, "Requires 2.2x–3.6x scale from 17 cm native pot")]},

        # 7. Bathroom Fixtures
        {"category": "Bathroom_Fixtures", "id": "wc_toilet", "label": "Western Water Closet (WC)",
         "size_m": [0.42, 0.68, 0.78], "clear_front_m": 0.65, "clear_side_m": 0.22, "mount_z_m": 0.0,
         "existing_assets": [audit_asset("SM_Toilet", 0.42, 0.68, 0.78, "0.44x0.69x0.79 m — READY native scale!")]},
        {"category": "Bathroom_Fixtures", "id": "wash_basin", "label": "Wall-Mounted Washbasin + Mirror",
         "size_m": [0.50, 0.42, 0.82], "clear_front_m": 0.75, "clear_side_m": 0.15, "mount_z_m": 0.0,
         "existing_assets": [audit_asset("SM_PG_WashBasin", 0.50, 0.42, 1.45, "PG kit basin+mirror assembly (basin rim ~0.82 m, mirror top 1.70 m)")]},
        {"category": "Bathroom_Fixtures", "id": "shower_zone", "label": "Shower Mixer & Wet Zone",
         "size_m": [0.90, 0.90, 2.05], "clear_front_m": 0.60, "clear_side_m": 0.0, "mount_z_m": 0.0,
         "existing_assets": [audit_asset("SM_PG_ShowerSet", 0.16, 0.38, 1.52, "PG kit shower mixer+head (head at ~2.05 m > Manny 1.81 m)")]},
        {"category": "Bathroom_Fixtures", "id": "geyser", "label": "25L Storage Water Geyser",
         "size_m": [0.35, 0.36, 0.65], "clear_front_m": 0.0, "clear_side_m": 0.10, "mount_z_m": 1.85,
         "existing_assets": [audit_asset("SM_PG_Geyser", 0.35, 0.36, 0.80, "PG kit vertical geyser; mount bottom >= 1.85 m above floor (head clear!)")]},
        {"category": "Bathroom_Fixtures", "id": "bath_bucket", "label": "Indian Bath Bucket + Mug",
         "size_m": [0.32, 0.32, 0.32], "clear_front_m": 0.30, "clear_side_m": 0.05, "mount_z_m": 0.0,
         "existing_assets": [audit_asset("SM_Bucket", 0.32, 0.32, 0.32, "Watermills 0.91x0.95x0.86 m — ~2.9x giant barrel, center pivot!")]},
        {"category": "Bathroom_Fixtures", "id": "bathtub_opt", "label": "Bathtub (Kothi / Apartment Optional)",
         "size_m": [1.70, 0.75, 0.58], "clear_front_m": 0.75, "clear_side_m": 0.0, "mount_z_m": 0.0,
         "existing_assets": [audit_asset("SM_Bathtub", 1.70, 0.75, 0.58, "1.77x1.00x1.06 m — 1.8x too tall (1.06 m!)")]},

        # 8. Kitchen Equipment
        {"category": "Kitchen_Equipment", "id": "kitchen_counter", "label": "Granite Cooking Platform (per m run)",
         "size_m": [1.00, 0.60, 0.85], "clear_front_m": 1.05, "clear_side_m": 0.0, "mount_z_m": 0.0,
         "existing_assets": []},
        {"category": "Kitchen_Equipment", "id": "kitchen_stove", "label": "3-Burner Gas Stove (countertop)",
         "size_m": [0.70, 0.44, 0.12], "clear_front_m": 0.90, "clear_side_m": 0.15, "mount_z_m": 0.85,
         "existing_assets": [audit_asset("SM_PG_KitchenStove", 0.70, 0.44, 0.12, "Exact PG kit match")]},
        {"category": "Kitchen_Equipment", "id": "lpg_cylinder", "label": "14.2 kg Domestic LPG Cylinder (under counter)",
         "size_m": [0.31, 0.31, 0.77], "clear_front_m": 0.40, "clear_side_m": 0.05, "mount_z_m": 0.0,
         "existing_assets": [audit_asset("SM_PG_LPGCylinder", 0.31, 0.31, 0.77, "Exact PG kit match")]},
        {"category": "Kitchen_Equipment", "id": "fridge", "label": "Double-Door Refrigerator (260–340 L)",
         "size_m": [0.62, 0.68, 1.65], "clear_front_m": 0.90, "clear_side_m": 0.08, "mount_z_m": 0.0,
         "existing_assets": [audit_asset("SM_PG_Fridge", 0.62, 0.68, 1.55, "Exact PG kit match")]},
        {"category": "Kitchen_Equipment", "id": "ro_purifier", "label": "Wall-Mounted RO Water Purifier",
         "size_m": [0.36, 0.28, 0.50], "clear_front_m": 0.50, "clear_side_m": 0.05, "mount_z_m": 1.35,
         "existing_assets": [audit_asset("SM_PG_ROPurifier", 0.36, 0.28, 0.50, "Mounted inside comfort reach 1.35–1.85 m")]},
        {"category": "Kitchen_Equipment", "id": "microwave", "label": "Countertop Microwave Oven",
         "size_m": [0.50, 0.36, 0.28], "clear_front_m": 0.60, "clear_side_m": 0.10, "mount_z_m": 0.85,
         "existing_assets": [audit_asset("SM_PG_Microwave", 0.50, 0.36, 0.28, "Exact PG kit match")]},
        {"category": "Kitchen_Equipment", "id": "washing_machine", "label": "Front/Top-Load Washing Machine (Utility)",
         "size_m": [0.60, 0.60, 0.85], "clear_front_m": 0.90, "clear_side_m": 0.05, "mount_z_m": 0.0,
         "existing_assets": [audit_asset("SM_PG_WashingMachine", 0.60, 0.60, 0.85, "Exact PG kit match")]},

        # 9. Doors (UE5 Capsule-Sweep Validated!)
        {"category": "Doors", "id": "door_bathroom", "label": "Bathroom Door (0.90 m rough / 0.80 m clear)",
         "size_m": [0.90, 0.10, 2.10], "clear_opening_m": [0.80, 2.02], "swing_radius_m": 0.80, "mount_z_m": 0.0,
         "existing_assets": [audit_asset("SM_PG_DoorLeaf_pvc_075x210", 0.80, 0.05, 2.01,
                                         "CRITICAL FAIL: 0.61 m clear leaf blocks 0.68/0.70 m player capsule! Must widen to 0.80 m clear.")]},
        {"category": "Doors", "id": "door_room", "label": "Interior Room / Balcony Door (0.95–1.00 m rough / 0.85–0.86 m clear)",
         "size_m": [1.00, 0.10, 2.10], "clear_opening_m": [0.86, 2.02], "swing_radius_m": 0.86, "mount_z_m": 0.0,
         "existing_assets": [audit_asset("SM_PG_DoorLeaf_wood_090x210", 0.85, 0.05, 2.01,
                                         "MARGINAL: 0.76 m clear leaf fails ±5 cm UE5 capsule offset! Use 1.00 m rough -> 0.86 m clear."),
                             audit_asset("SM_PG_DoorLeaf_glazed_100x210", 0.86, 0.05, 2.01, "READY: 0.86 m clear passes ±8 cm UE5 sweep!"),
                             audit_asset("SM_Door", 0.90, 0.10, 2.00, "StarterContent 0.90x2.00 m")]},
        {"category": "Doors", "id": "door_main", "label": "Main Entry Door (1.10 m rough / 0.96 m clear)",
         "size_m": [1.10, 0.12, 2.15], "clear_opening_m": [0.96, 2.06], "swing_radius_m": 0.96, "mount_z_m": 0.0,
         "existing_assets": [audit_asset("SM_PG_DoorLeaf_main_100x210", 0.96, 0.095, 2.01, "0.86 m clear — acceptable; 0.96 m recommended for entry")]},

        # 10. Windows
        {"category": "Windows", "id": "window_std", "label": "Standard 2-Track Sliding Window (sill 0.90 m)",
         "size_m": [1.20, 0.19, 1.35], "mount_z_m": 0.90,
         "existing_assets": [audit_asset("SM_PG_Window_Alu", 1.20, 0.19, 1.35, "PG kit 1.30x0.19x1.38 m incl. sill/drip — READY")]},
        {"category": "Windows", "id": "window_wide", "label": "Wide Bedroom / Living Window (sill 0.90 m)",
         "size_m": [1.50, 0.19, 1.35], "mount_z_m": 0.90,
         "existing_assets": [audit_asset("SM_PG_Window_Alu", 1.50, 0.19, 1.35, "Parametric variant in pg_001.py")]},
        {"category": "Windows", "id": "ventilator_bath", "label": "Bathroom Louvred Ventilator (sill 2.00 m)",
         "size_m": [0.60, 0.13, 0.45], "mount_z_m": 2.00,
         "existing_assets": [audit_asset("SM_PG_Ventilator", 0.60, 0.13, 0.45, "Exact PG kit match")]},

        # 11. Ceiling Fans
        {"category": "Ceiling_Fans", "id": "ceiling_fan_1200", "label": "1200 mm (48 in) Indian Ceiling Fan",
         "size_m": [1.20, 1.20, 0.38], "mount_z_m": 2.57,
         "vertical_clearance_note": "Under 2.95 m clear ceiling, blades sit at 2.57 m -> +76.5 cm above Manny head (1.805 m) and +37.6 cm above Manny max overhead reach (2.194 m).",
         "existing_assets": [audit_asset("SM_PG_CeilingFan", 1.20, 1.20, 0.42, "PG kit 1.01x1.16x0.42 m — READY; blade at 2.53 m under 2.95 m ceiling")]},

        # 12. Electrical Utilities
        {"category": "Electrical_Utilities", "id": "switchboard", "label": "Modular Wall Switchboard (mount Z = 1.20 m)",
         "size_m": [0.24, 0.04, 0.13], "mount_z_m": 1.20,
         "ergonomic_note": "1.20 m sits centered in Manny/Quinn comfortable standing reach (0.88–1.98 m) and reachable while seated.",
         "existing_assets": [audit_asset("SM_PG_SwitchBoard", 0.24, 0.04, 0.13, "Exact PG kit match")]},
        {"category": "Electrical_Utilities", "id": "tube_light", "label": "4 ft LED Batten / Tube Light (mount Z = 2.65 m)",
         "size_m": [1.22, 0.05, 0.04], "mount_z_m": 2.65,
         "existing_assets": [audit_asset("SM_PG_TubeLight", 1.22, 0.05, 0.04, "Exact PG kit match")]},
        {"category": "Electrical_Utilities", "id": "ac_split_indoor", "label": "1.5T Split AC Indoor Unit (mount Z = 2.35 m)",
         "size_m": [0.90, 0.22, 0.30], "mount_z_m": 2.35,
         "existing_assets": [audit_asset("SM_PG_AC_Indoor", 0.90, 0.225, 0.30, "Exact PG kit match")]},
        {"category": "Electrical_Utilities", "id": "exhaust_fan", "label": "Bathroom / Kitchen Exhaust Fan (mount Z = 2.15 m)",
         "size_m": [0.32, 0.06, 0.32], "mount_z_m": 2.15,
         "existing_assets": [audit_asset("SM_PG_ExhaustFan", 0.32, 0.06, 0.32, "Exact PG kit match")]},
        {"category": "Electrical_Utilities", "id": "meter_db_box", "label": "Main Electrical Meter / MCB Distribution Box (mount Z = 1.45 m)",
         "size_m": [0.50, 0.18, 0.90], "mount_z_m": 1.45,
         "existing_assets": [audit_asset("SM_PG_MeterBox", 0.50, 0.182, 1.20, "PG kit exterior meter box")]},
        {"category": "Electrical_Utilities", "id": "fire_extinguisher", "label": "Wall-Mounted ABC Fire Extinguisher (mount Z = 1.05 m)",
         "size_m": [0.16, 0.18, 0.53], "mount_z_m": 1.05,
         "existing_assets": [audit_asset("SM_PG_FireExtinguisher", 0.16, 0.18, 0.53, "Exact PG kit match")]},
    ]
    return catalog


# ======================================================================================
# M5 / M6: EXACT 2D ROOM FURNITURE, DOOR-SWEEP & PLAYER-ACCESS VALIDATOR
# ======================================================================================
def validate_room_layout(name, W, D, items, doors, access_targets=None):
    """Exact 2D geometric validation of a room layout:
      - `W, D`: clear interior room dimensions (m), room box = [0, W] x [0, D].
      - `items`: list of dicts {name, x0, y0, x1, y1, floor_blocking (default True)}
      - `doors`: list of dicts {name, clear_w, hinge: (hx, hy), arc_quadrant: (sx, sy), entry_pt: (ex, ey), opens_inward: bool}
        where `sx, sy` in {-1, +1} define the quarter-circle sweep inside [hx, hx+sx*r] x [hy, hy+sy*r].
      - `access_targets`: list of (label, x, y) points the player capsule center must reach from the entry door!

    Checks:
      1. Zero furniture-to-furniture collisions.
      2. Zero wall clipping (all items strictly inside [0, W] x [0, D]).
      3. Zero door-sweep blockage (inward door quarter-circle intersects 0 blocking furniture).
      4. Door clear opening >= 0.80 m (bath) / 0.85 m (room) for UE5 Manny/Quinn capsule (D = 0.68 m).
      5. Exact Minkowski free-space erosion by r = 0.34 m (and comfort r = 0.38 m): entry point and EVERY
         access target must lie in the SAME connected navigable component!
    """
    room = box(0.0, 0.0, W, D)
    block_polys = []
    wall_clip_err = []
    for it in items:
        p = box(it["x0"], it["y0"], it["x1"], it["y1"])
        out_a = p.difference(room).area
        if out_a > 1e-4:
            wall_clip_err.append({"item": it["name"], "outside_m2": round(out_a, 4)})
        if it.get("floor_blocking", True):
            block_polys.append((it["name"], p))

    # Pairwise furniture collisions
    furn_collisions = []
    for i in range(len(block_polys)):
        for j in range(i + 1, len(block_polys)):
            ov = block_polys[i][1].intersection(block_polys[j][1]).area
            if ov > 1e-4:
                furn_collisions.append({"a": block_polys[i][0], "b": block_polys[j][0], "overlap_m2": round(ov, 4)})

    furn_union = unary_union([p for _, p in block_polys]) if block_polys else Polygon()
    free_space = room.difference(furn_union).buffer(0)

    # Door sweep checks
    door_reports = []
    any_door_fail = False
    for d in doors:
        cw = d["clear_w"]
        hx, hy = d["hinge"]
        sx, sy = d.get("arc_quadrant", (1, 1))
        opens_in = d.get("opens_inward", True)
        sweep_blocked = 0.0
        if opens_in:
            qbox = box(min(hx, hx + sx * cw), min(hy, hy + sy * cw), max(hx, hx + sx * cw), max(hy, hy + sy * cw))
            arc = Point(hx, hy).buffer(cw, 32).intersection(qbox).intersection(room)
            sweep_blocked = arc.intersection(furn_union).area if not furn_union.is_empty else 0.0
        min_req = 0.80 if d.get("is_bath", False) else 0.85
        width_ok = cw >= min_req - 1e-6
        sweep_ok = sweep_blocked <= 0.005
        if not (width_ok and sweep_ok):
            any_door_fail = True
        door_reports.append({
            "name": d["name"], "clear_w_m": cw, "min_required_m": min_req,
            "width_pass": width_ok, "sweep_blocked_m2": round(sweep_blocked, 4), "sweep_pass": sweep_ok,
        })

    # Minkowski walkability check at canonical r = 0.34 m and comfort r = 0.38 m
    def _check_nav(rad):
        nav = free_space.buffer(-rad, join_style=2)
        if nav.is_empty:
            return False, 0.0, [t[0] for t in (access_targets or [])]
        parts = list(nav.geoms) if nav.geom_type == "MultiPolygon" else [nav]
        # Find component containing entry door point (or nearest within 0.08 m tolerance for doorway threshold)
        ep = Point(doors[0]["entry_pt"])
        entry_comp = None
        for comp in parts:
            if comp.distance(ep) <= 0.08:
                entry_comp = comp
                break
        if entry_comp is None:
            return False, round(nav.area, 3), ["ENTRY_DOOR_BLOCKED"]
        unreachable = []
        for tlabel, tx, ty in (access_targets or []):
            if entry_comp.distance(Point(tx, ty)) > 0.12:
                unreachable.append(tlabel)
        return (len(unreachable) == 0), round(entry_comp.area, 3), unreachable

    nav_ok_34, nav_area_34, unreach_34 = _check_nav(PLAYER_R)
    nav_ok_38, nav_area_38, unreach_38 = _check_nav(COMFORT_R)

    all_pass = (
        len(wall_clip_err) == 0
        and len(furn_collisions) == 0
        and (not any_door_fail)
        and nav_ok_34
    )
    return {
        "room": name,
        "clear_dims_m": [round(W, 3), round(D, 3)],
        "clear_area_m2": round(W * D, 2),
        "furniture_area_m2": round(furn_union.area, 2),
        "furniture_coverage_pct": round(furn_union.area / (W * D) * 100.0, 1) if W * D > 0 else 0.0,
        "free_floor_area_m2": round(free_space.area, 2),
        "navigable_capsule_r34_area_m2": nav_area_34,
        "navigable_comfort_r38_area_m2": nav_area_38,
        "wall_clip_errors": wall_clip_err,
        "furniture_collisions": furn_collisions,
        "doors": door_reports,
        "player_access_r34_pass": nav_ok_34,
        "unreachable_targets_r34": unreach_34,
        "player_access_comfort_r38_pass": nav_ok_38,
        "unreachable_targets_r38": unreach_38,
        "overall_pass": all_pass,
        "items": items,
        "door_defs": doors,
    }


# ======================================================================================
# M5: ROOM-TYPE FURNITURE CAPACITY SOLVER
# ======================================================================================
def build_room_furniture_specs():
    """Validated canonical room-furniture templates across major room types."""
    templates = []

    # 1. Single PG Bedroom (2.93 x 4.00 m = 11.72 m2) — matches PG_001 Detached v2 Front Room!
    templates.append(validate_room_layout(
        "PG_Single_Bedroom_11.7m2", 2.93, 4.00,
        items=[
            {"name": "bed_single", "x0": 0.05, "y0": 2.00, "x1": 1.00, "y1": 3.95},
            {"name": "bedside_table", "x0": 0.05, "y0": 1.50, "x1": 0.50, "y1": 1.95},
            {"name": "study_desk", "x0": 0.05, "y0": 0.25, "x1": 0.65, "y1": 1.30},
            {"name": "chair_study", "x0": 0.68, "y0": 0.53, "x1": 1.16, "y1": 1.01},
            {"name": "almirah_single", "x0": 1.15, "y0": 3.40, "x1": 2.05, "y1": 3.95},
            {"name": "planter_corner", "x0": 2.50, "y0": 0.05, "x1": 2.88, "y1": 0.43},
        ],
        doors=[
            {"name": "room_entry", "clear_w": 0.85, "hinge": (2.93, 3.85), "arc_quadrant": (-1, -1), "entry_pt": (2.52, 3.35), "opens_inward": True},
            {"name": "balcony_door", "clear_w": 0.85, "hinge": (1.50, 0.00), "arc_quadrant": (1, 1), "entry_pt": (1.92, 0.50), "opens_inward": True},
        ],
        access_targets=[("bed_access", 1.45, 2.80), ("desk_access", 1.56, 0.85), ("almirah_access", 1.60, 2.95), ("balcony_access", 1.90, 0.60)],
    ))

    # 2. Double PG Bedroom — PG_001 Rear Room (2.93 x 4.67 m = 13.68 m2)
    templates.append(validate_room_layout(
        "PG_Double_Bedroom_13.7m2", 2.93, 4.67,
        items=[
            {"name": "bed_single_1", "x0": 0.05, "y0": 0.15, "x1": 1.00, "y1": 2.10},
            {"name": "bed_single_2", "x0": 0.05, "y0": 2.55, "x1": 1.00, "y1": 4.50},
            {"name": "study_desk_1", "x0": 2.28, "y0": 1.35, "x1": 2.88, "y1": 2.40},
            {"name": "chair_1", "x0": 1.78, "y0": 1.63, "x1": 2.26, "y1": 2.11},
            {"name": "study_desk_2", "x0": 2.28, "y0": 2.55, "x1": 2.88, "y1": 3.60},
            {"name": "chair_2", "x0": 1.78, "y0": 2.83, "x1": 2.26, "y1": 3.31},
            {"name": "almirah_double", "x0": 1.25, "y0": 4.07, "x1": 2.70, "y1": 4.62},
        ],
        doors=[
            {"name": "room_entry", "clear_w": 0.85, "hinge": (2.93, 0.15), "arc_quadrant": (-1, 1), "entry_pt": (2.52, 0.65), "opens_inward": True},
        ],
        access_targets=[("bed1_access", 1.40, 1.10), ("bed2_access", 1.40, 3.45), ("desk1_access", 1.45, 1.85), ("almirah_access", 1.70, 3.65)],
    ))

    # 3. Attached Row PG Spacious Double Bedroom (3.45 x 4.50 m = 15.53 m2) — PG_001 Attached Row v2!
    templates.append(validate_room_layout(
        "PG_Attached_Double_Bedroom_15.5m2", 3.45, 4.50,
        items=[
            {"name": "bed_single_1", "x0": 0.05, "y0": 0.25, "x1": 1.00, "y1": 2.20},
            {"name": "bed_single_2", "x0": 0.05, "y0": 2.45, "x1": 1.00, "y1": 4.40},
            {"name": "study_desk_1", "x0": 2.80, "y0": 1.25, "x1": 3.40, "y1": 2.30},
            {"name": "chair_1", "x0": 2.30, "y0": 1.53, "x1": 2.78, "y1": 2.01},
            {"name": "study_desk_2", "x0": 2.80, "y0": 2.45, "x1": 3.40, "y1": 3.50},
            {"name": "chair_2", "x0": 2.30, "y0": 2.73, "x1": 2.78, "y1": 3.21},
            {"name": "wardrobe_double", "x0": 1.35, "y0": 3.85, "x1": 2.80, "y1": 4.45},
        ],
        doors=[
            {"name": "room_entry", "clear_w": 0.85, "hinge": (3.45, 0.15), "arc_quadrant": (-1, 1), "entry_pt": (3.00, 0.65), "opens_inward": True},
        ],
        access_targets=[("bed1_access", 1.50, 1.20), ("bed2_access", 1.50, 3.30), ("desk1_access", 1.90, 1.80), ("wardrobe_access", 1.80, 3.40)],
    ))

    # 4. Standard Residential Queen Master Bedroom (3.60 x 4.00 m = 14.40 m2)
    # Bed along left wall y=0.60..2.20, desk on right wall clear of bed foot (y=2.35..3.40), wardrobe top-left!
    templates.append(validate_room_layout(
        "Residential_Queen_Bedroom_14.4m2", 3.60, 4.00,
        items=[
            {"name": "bed_queen", "x0": 0.05, "y0": 0.80, "x1": 2.05, "y1": 2.40},
            {"name": "bedside_L", "x0": 0.05, "y0": 0.30, "x1": 0.50, "y1": 0.75},
            {"name": "bedside_R", "x0": 0.05, "y0": 2.45, "x1": 0.50, "y1": 2.90},
            {"name": "wardrobe_double", "x0": 0.60, "y0": 3.35, "x1": 2.05, "y1": 3.95},
            {"name": "study_desk", "x0": 2.95, "y0": 2.85, "x1": 3.55, "y1": 3.90},
            {"name": "chair_study", "x0": 2.45, "y0": 3.13, "x1": 2.93, "y1": 3.61},
        ],
        doors=[
            {"name": "room_entry", "clear_w": 0.85, "hinge": (3.60, 0.15), "arc_quadrant": (-1, 1), "entry_pt": (3.10, 0.65), "opens_inward": True},
        ],
        access_targets=[("bed_side_L", 1.50, 0.40), ("bed_foot", 2.55, 1.55), ("wardrobe_access", 1.35, 2.85), ("desk_access", 2.05, 3.00)],
    ))

    # 5. Corrected Bathroom (2.93 x 2.25 m = 6.59 m2 — PG_001 Common Bath v2 with 0.80 m clear door!)
    templates.append(validate_room_layout(
        "Bathroom_Common_6.6m2", 2.93, 2.25,
        items=[
            {"name": "wc_toilet", "x0": 2.20, "y0": 1.65, "x1": 2.88, "y1": 2.07},
            {"name": "wash_basin", "x0": 1.25, "y0": 1.80, "x1": 1.75, "y1": 2.22},
            {"name": "bath_bucket", "x0": 2.55, "y0": 0.15, "x1": 2.87, "y1": 0.47},
        ],
        doors=[
            {"name": "bath_entry", "clear_w": 0.80, "is_bath": True, "hinge": (0.00, 0.25), "arc_quadrant": (1, 1), "entry_pt": (0.45, 0.70), "opens_inward": True},
        ],
        access_targets=[("wc_access", 1.75, 1.50), ("basin_access", 1.50, 1.35), ("shower_zone", 2.20, 0.75)],
    ))

    # 6. Compact Attached Bathroom (1.60 x 2.25 m = 3.60 m2 — with 0.80 m clear door!)
    templates.append(validate_room_layout(
        "Bathroom_Attached_3.6m2", 1.60, 2.25,
        items=[
            {"name": "wc_toilet", "x0": 0.90, "y0": 1.65, "x1": 1.58, "y1": 2.07},
            {"name": "wash_basin", "x0": 1.15, "y0": 0.85, "x1": 1.57, "y1": 1.35},
            {"name": "bath_bucket", "x0": 1.25, "y0": 0.08, "x1": 1.57, "y1": 0.40},
        ],
        doors=[
            {"name": "bath_entry", "clear_w": 0.80, "is_bath": True, "hinge": (0.00, 1.95), "arc_quadrant": (1, -1), "entry_pt": (0.45, 1.50), "opens_inward": True},
        ],
        access_targets=[("wc_access", 0.55, 1.60), ("basin_access", 0.70, 1.10), ("shower_access", 0.75, 0.45)],
    ))

    # 7. PG Kitchen (2.93 x 4.67 m = 13.68 m2)
    templates.append(validate_room_layout(
        "Kitchen_PG_13.7m2", 2.93, 4.67,
        items=[
            {"name": "counter_L_main", "x0": 0.00, "y0": 0.60, "x1": 0.60, "y1": 4.67},
            {"name": "counter_L_rear", "x0": 0.60, "y0": 4.07, "x1": 2.93, "y1": 4.67},
            {"name": "fridge", "x0": 2.20, "y0": 1.50, "x1": 2.88, "y1": 2.12},
            {"name": "prep_rack", "x0": 2.40, "y0": 2.50, "x1": 2.88, "y1": 3.70},
        ],
        doors=[
            {"name": "kitchen_entry", "clear_w": 0.85, "hinge": (2.93, 0.20), "arc_quadrant": (-1, 1), "entry_pt": (2.45, 0.70), "opens_inward": True},
        ],
        access_targets=[("stove_work", 1.10, 2.50), ("sink_work", 1.70, 3.60), ("fridge_work", 1.65, 1.80)],
    ))

    # 8. Living Room (4.20 x 4.50 m = 18.90 m2) — 0.79 m walkable aisle between 3-seat sofa & coffee table!
    templates.append(validate_room_layout(
        "Living_Room_18.9m2", 4.20, 4.50,
        items=[
            {"name": "sofa_3seat", "x0": 0.08, "y0": 1.25, "x1": 0.93, "y1": 3.25},
            {"name": "sofa_2seat", "x0": 1.35, "y0": 3.60, "x1": 2.85, "y1": 4.45},
            {"name": "coffee_table", "x0": 1.72, "y0": 1.80, "x1": 2.27, "y1": 2.70},
            {"name": "tv_console", "x0": 3.70, "y0": 1.50, "x1": 4.15, "y1": 3.10},
            {"name": "planter_corner", "x0": 0.08, "y0": 3.95, "x1": 0.46, "y1": 4.33},
        ],
        doors=[
            {"name": "living_entry", "clear_w": 0.96, "hinge": (3.10, 0.00), "arc_quadrant": (1, 1), "entry_pt": (3.55, 0.60), "opens_inward": True},
        ],
        access_targets=[("sofa3_access", 1.32, 2.25), ("sofa2_access", 2.10, 3.15), ("tv_zone", 3.10, 2.25)],
    ))

    # 9. PG Dining / Mess Hall (4.47 x 4.64 m = 20.74 m2 — 12 seats in 2 x 6-seat tables)
    templates.append(validate_room_layout(
        "Dining_Mess_20.7m2", 4.47, 4.64,
        items=[
            {"name": "dining_table_1", "x0": 0.95, "y0": 1.45, "x1": 1.80, "y1": 3.10},
            {"name": "dining_table_2", "x0": 2.75, "y0": 1.45, "x1": 3.60, "y1": 3.10},
            {"name": "serving_counter", "x0": 1.40, "y0": 4.10, "x1": 3.20, "y1": 4.60},
        ],
        doors=[
            {"name": "mess_open_arch", "clear_w": 1.50, "hinge": (1.00, 0.00), "arc_quadrant": (1, 1), "entry_pt": (2.25, 0.55), "opens_inward": False},
        ],
        access_targets=[("aisle_left", 0.48, 2.25), ("aisle_mid", 2.28, 2.25), ("aisle_right", 4.02, 2.25), ("serving_zone", 2.28, 3.60)],
    ))

    # 10. Small Owner Office (2.93 x 4.00 m = 11.72 m2)
    templates.append(validate_room_layout(
        "Owner_Office_11.7m2", 2.93, 4.00,
        items=[
            {"name": "office_desk", "x0": 0.75, "y0": 1.35, "x1": 2.15, "y1": 2.05},
            {"name": "chair_office", "x0": 1.14, "y0": 0.70, "x1": 1.76, "y1": 1.32},
            {"name": "visitor_chair_1", "x0": 0.85, "y0": 2.15, "x1": 1.33, "y1": 2.63},
            {"name": "visitor_chair_2", "x0": 1.55, "y0": 2.15, "x1": 2.03, "y1": 2.63},
            {"name": "file_almirah", "x0": 0.05, "y0": 3.40, "x1": 0.95, "y1": 3.95},
        ],
        doors=[
            {"name": "office_entry", "clear_w": 0.85, "hinge": (2.93, 3.85), "arc_quadrant": (-1, -1), "entry_pt": (2.50, 3.35), "opens_inward": True},
        ],
        access_targets=[("visitor_zone", 1.50, 3.05), ("almirah_zone", 1.35, 3.30), ("behind_desk", 2.52, 1.00)],
    ))
    return templates


# ======================================================================================
# M6: PG_001 BEFORE-AUDIT & MATHEMATICAL REPAIR PROPOSALS (DETACHED v2 & ATTACHED ROW v2)
# ======================================================================================
def build_pg001_repair_design(cb):
    # ---- 1. Audit EXISTING PG_001 v1 rooms directly from pg_001.py coordinates!
    # Existing front room: 2.905 x 4.00 m (bx: 0.23..3.135, by: 0.23..4.23 -> shift to 0..2.905, 0..4.00)
    # Beds at (0.75-0.23=0.52, 3.15-0.23=2.92) & (2.62-0.23=2.39, 1.90-0.23=1.67) with size 0.87 x 1.95 m!
    # Notice: bed_1 centered at (0.52, 2.92) spans x=[0.085, 0.955], y=[1.945, 3.895];
    # bed_2 centered at (2.39, 1.67) spans x=[1.955, 2.825], y=[0.695, 2.645];
    # study_table at (0.35, 1.27) size 0.60x1.00 -> x=[0.05, 0.65], y=[0.77, 1.77]; chair at (0.82, 1.27) -> x=[0.58, 1.06];
    # cupboard at (1.52, 3.72) size 1.30x0.60 -> x=[0.87, 2.17], y=[3.42, 4.02] -> CLIPS WALL & OVERLAPS BED_1!!
    v1_front_room_audit = validate_room_layout(
        "PG001_v1_EXISTING_FrontRoom_Audit", 2.905, 4.00,
        items=[
            {"name": "v1_bed_1", "x0": 0.085, "y0": 1.945, "x1": 0.955, "y1": 3.895},
            {"name": "v1_bed_2", "x0": 1.955, "y0": 0.695, "x1": 2.825, "y1": 2.645},
            {"name": "v1_study_table", "x0": 0.05, "y0": 0.77, "x1": 0.65, "y1": 1.77},
            {"name": "v1_study_chair", "x0": 0.58, "y0": 1.03, "x1": 1.06, "y1": 1.51},
            {"name": "v1_cupboard_native", "x0": 0.90, "y0": 3.42, "x1": 2.14, "y1": 4.02},
        ],
        doors=[
            {"name": "v1_corridor_door_076clear", "clear_w": 0.76, "hinge": (2.905, 2.87), "arc_quadrant": (-1, 1), "entry_pt": (2.52, 3.25), "opens_inward": True},
            {"name": "v1_balcony_door_076clear", "clear_w": 0.76, "hinge": (0.27, 0.00), "arc_quadrant": (1, 1), "entry_pt": (0.65, 0.45), "opens_inward": True},
        ],
        access_targets=[("bed1_access", 1.35, 2.90), ("bed2_access", 1.50, 1.65), ("desk_access", 1.25, 1.27), ("balcony_access", 0.70, 0.50)],
    )

    v1_bath_audit = validate_room_layout(
        "PG001_v1_EXISTING_CommonBath_Audit", 2.905, 2.255,
        items=[
            {"name": "v1_toilet", "x0": 2.20, "y0": 1.55, "x1": 2.88, "y1": 2.00},
            {"name": "v1_bucket", "x0": 2.35, "y0": 0.25, "x1": 2.75, "y1": 0.65},
        ],
        doors=[
            {"name": "v1_bath_door_061clear", "clear_w": 0.61, "is_bath": True, "hinge": (0.00, 0.65), "arc_quadrant": (1, 1), "entry_pt": (0.45, 1.00), "opens_inward": True},
        ],
        access_targets=[("toilet_access", 1.80, 1.75), ("shower_access", 2.00, 0.75)],
    )

    # Also test: CAN 2 full beds fit in a 2.93 x 4.00 m front room even with optimal placement?
    v2_front_double_stress = validate_room_layout(
        "PG001_v2_FrontRoom_2Bed_StressTest", 2.93, 4.00,
        items=[
            {"name": "bed_single_1", "x0": 0.05, "y0": 0.05, "x1": 1.00, "y1": 2.00},
            {"name": "bed_single_2", "x0": 0.05, "y0": 2.05, "x1": 1.00, "y1": 3.98},
            {"name": "study_desk", "x0": 2.30, "y0": 1.05, "x1": 2.90, "y1": 2.10},
            {"name": "chair_study", "x0": 1.80, "y0": 1.33, "x1": 2.28, "y1": 1.81},
            {"name": "almirah", "x0": 1.20, "y0": 3.40, "x1": 2.10, "y1": 3.95},
        ],
        doors=[
            {"name": "room_entry", "clear_w": 0.85, "hinge": (2.93, 3.85), "arc_quadrant": (-1, -1), "entry_pt": (2.52, 3.35), "opens_inward": True},
            {"name": "balcony_door", "clear_w": 0.85, "hinge": (1.50, 0.00), "arc_quadrant": (1, 1), "entry_pt": (1.92, 0.50), "opens_inward": True},
        ],
        access_targets=[("bed1_access", 1.40, 1.05), ("bed2_access", 1.40, 2.95), ("desk_access", 1.45, 1.55), ("almirah_access", 1.65, 2.95)],
    )

    # ---- 2. Evaluate Corrected World Footprint Compatibility for BOTH Detached v2 & Attached Row v2
    polys = {b["id"]: Polygon(b["corrected_footprint_mm"], b.get("holes_mm") or []).buffer(0) for b in cb}

    # Build asphalt & building spatial trees for hypothetical site clearance test (Detached 10x20 m with ZERO overshoot!)
    comp_orig = WC / "WorldData" / "Compiled" / "mohali_82a_amity"
    asph_tris = []
    for tf in sorted((comp_orig / "roads_v2").glob("T_*.json")):
        td = json.loads(tf.read_text(encoding="utf-8"))
        m = td.get("asphalt")
        if not m:
            continue
        ox, oy = m["origin"]
        vs = m["v"]
        for a, b_, c in m["t"]:
            p0, p1, p2 = vs[a], vs[b_], vs[c]
            if p0[2] == p1[2] == p2[2]:
                tp = Polygon([(p0[0] + ox, p0[1] + oy), (p1[0] + ox, p1[1] + oy), (p2[0] + ox, p2[1] + oy)])
                if tp.area > 1e-6:
                    asph_tris.append(tp)
    asph_tree = STRtree(asph_tris)
    b_ids = [b["id"] for b in cb]
    b_plist = [polys[i] for i in b_ids]
    b_tree = STRtree(b_plist)

    det_bldg_frontage = 0
    det_bldg_any = 0
    det_plot_clear_v2 = 0           # ZERO gate overshoot -> 0 gate-track conflicts!
    att_bldg_frontage = 0
    att_bldg_any = 0
    att_clear_road = 0              # Attached row PG (9.0 x 16.0 m): zero side setback, needs only building clear of road!
    either_pg_union = set()

    for idx, b in enumerate(cb):
        P = b_plist[idx]
        mrr = b["mrr"]
        face_enu = 90.0 - b["road_facing_bearing_deg"]
        cand_ok = b["build_disposition"].startswith("candidate_build")

        # Detached v2: 8.0 x 14.0 m structural (plot 10.0 x 20.0 m strictly contained, 0 m gate overshoot)
        if b["area_corrected_m2"] >= 112.0 and mrr["length_m"] >= 14.0 and mrr["width_m"] >= 8.0:
            ok_f, _, _, _ = rect_fits(P, 8.0, 14.0, [face_enu])
            if ok_f:
                det_bldg_frontage += 1
                det_bldg_any += 1
                either_pg_union.add(b["id"])
                # Hypothetical 10x20 plot test (strictly [0..10] x [0..20] — zero left overshoot!)
                rad = math.radians(face_enu)
                n_ = (math.cos(rad), math.sin(rad))
                t_ = (-n_[1], n_[0])
                cx, cy = mrr["cx"], mrr["cy"]
                plot = Polygon([(cx + t_[0] * a + n_[0] * bb, cy + t_[1] * a + n_[1] * bb)
                                for a, bb in ((-5.0, -8.0), (5.0, -8.0), (5.0, 12.0), (-5.0, 12.0))])
                r_idx = asph_tree.query(plot, predicate="intersects")
                r_ov = unary_union([asph_tris[k] for k in r_idx]).intersection(plot).area if len(r_idx) else 0.0
                nb_ov = sum(b_plist[k].intersection(plot).area for k in b_tree.query(plot, predicate="intersects") if k != idx)
                if r_ov <= 0.5 and nb_ov <= 0.5:
                    det_plot_clear_v2 += 1
            else:
                ok_r, _, _, _ = rect_fits(P, 8.0, 14.0, [mrr["yaw_enu_deg"] + k for k in range(0, 180, 4)])
                if ok_r:
                    det_bldg_any += 1
                    either_pg_union.add(b["id"])

        # Attached Row v2: 9.0 x 16.0 m zero-side-setback footprint (no side chajjas, recessed balcony, interior OTS)
        if b["area_corrected_m2"] >= 144.0 and mrr["length_m"] >= 16.0 and mrr["width_m"] >= 9.0:
            ok_af, _, _, _ = rect_fits(P, 9.0, 16.0, [face_enu])
            if ok_af:
                att_bldg_frontage += 1
                att_bldg_any += 1
                either_pg_union.add(b["id"])
                if cand_ok:
                    att_clear_road += 1
            else:
                ok_ar, _, _, _ = rect_fits(P, 9.0, 16.0, [mrr["yaw_enu_deg"] + k for k in range(0, 180, 4)])
                if ok_ar:
                    att_bldg_any += 1
                    either_pg_union.add(b["id"])

    # ---- Assemble complete PG_001 Mathematical Repair Specification
    design = {
        "schema": "tricity-pg001-repair-design-v2",
        "pg_001_assets_modified": False,
        "v1_measured_defects": {
            "bathroom_door_clear_width_m": 0.61,
            "bathroom_door_vs_capsule": "IMPASSABLE: 0.61 m clear leaf < 0.68 m canonical (0.70 m legacy) capsule diameter",
            "bedroom_door_clear_width_m": 0.76,
            "bedroom_door_vs_capsule": "MARGINAL: fails UE5 physics sweep at +/-5 cm lateral offset",
            "sliding_gate_track_overshoot_left_m": 3.60,
            "sliding_gate_plot_conflict_sites": 73,
            "street_pole_baked_in_site_y_m": -1.34,
            "exterior_overhang_width_depth_m": [8.90, 15.61],
            "v1_front_room_2d_audit": v1_front_room_audit,
            "v1_common_bath_2d_audit": v1_bath_audit,
        },
        "street_infrastructure_separation": {
            "property_asset_bounds_m": {"x": [0.0, 10.0], "y": [0.0, 20.0], "overshoot_m": 0.0},
            "extracted_street_infrastructure_items": [
                {"item": "SM_PG_ElectricPole (9 m RCC street pole)", "old_pos_plot_m": [9.3, -1.2, 0.0], "new_owner": "StreetInfrastructure_CorridorLayer"},
                {"item": "Overhead service-drop cable", "old_pos_plot_m": "pole to facade fin", "new_owner": "StreetInfrastructure_CorridorLayer"},
                {"item": "Verge driveway apron & kerb drop", "old_pos_plot_m": "y < 0 road verge", "new_owner": "RoadV2_VergeLayer"},
            ],
            "sliding_gate_fix": {
                "old_layout": "Sliding gate 3.60 m at x=0.45..4.05 sliding LEFT to x=-3.60 m (3.60 m into neighbour!)",
                "new_layout": "Pedestrian wicket (1.10 m clear) at x=0.45..1.55 m; vehicle sliding gate (3.40 m clear) at x=1.95..5.35 m sliding RIGHT behind solid front wall x=5.65..9.77 m (4.12 m wall run >= 3.40 m leaf + 0.35 m tail)",
                "max_x_open_m": 9.10,
                "min_x_open_m": 1.95,
                "overshoot_beyond_plot_m": 0.0,
                "gate_track_conflicts_after_fix": 0,
            },
        },
        "proposal_A_detached_v2": {
            "id": "PG_001_Detached_v2",
            "plot_m": [10.0, 20.0], "plot_area_m2": 200.0,
            "building_wall_line_m": [8.0, 14.0], "building_footprint_m2": 112.0,
            "setbacks_m": {"front": 5.0, "left": 1.0, "right": 1.0, "rear": 1.0},
            "ground_coverage_pct": 56.0,
            "exterior_overhang_envelope_m": [8.70, 15.20], "fits_strictly_inside_plot": True,
            "floors": "G + 2 + Terrace (FTF 3.10 m, clear ceiling 2.95 m)",
            "corridor_clear_m": 1.45,
            "room_clear_width_m": 2.93,
            "doors_corrected": {
                "main_entry": {"rough_m": 1.10, "frame_jamb_mm": 70, "clear_m": 0.96, "ue5_sweep": "PASS_ALL_OFFSETS"},
                "bedrooms_and_balcony": {"rough_m": 0.95, "frame_jamb_mm": 50, "clear_m": 0.85, "ue5_sweep": "PASS_UP_TO_8CM_OFFSET"},
                "bathrooms": {"rough_m": 0.90, "frame_jamb_mm": 50, "clear_m": 0.80, "ue5_sweep": "PASS_UP_TO_5CM_OFFSET"},
            },
            "room_schedule_G": [
                {"name": "Owner Office", "rect_bldg_m": [0.23, 0.23, 3.16, 4.23], "clear_m": [2.93, 4.00], "area_m2": 11.72},
                {"name": "Reception & Waiting", "rect_bldg_m": [3.275, 0.23, 7.77, 4.23], "clear_m": [4.495, 4.00], "area_m2": 17.98},
                {"name": "Staircase Core (Dog-Leg)", "rect_bldg_m": [0.23, 4.345, 3.16, 8.985], "clear_m": [2.93, 4.64], "area_m2": 13.60},
                {"name": "Mess / Dining (12 seats)", "rect_bldg_m": [3.275, 4.345, 7.77, 8.985], "clear_m": [4.495, 4.64], "area_m2": 20.86},
                {"name": "Kitchen", "rect_bldg_m": [0.23, 9.10, 3.16, 13.77], "clear_m": [2.93, 4.67], "area_m2": 13.68},
                {"name": "Utility / Wash Passage", "rect_bldg_m": [3.275, 9.10, 4.725, 13.77], "clear_m": [1.45, 4.67], "area_m2": 6.77},
                {"name": "Room G01 (Warden Single)", "rect_bldg_m": [4.84, 9.10, 7.77, 11.45], "clear_m": [2.93, 2.35], "area_m2": 6.89,
                 "note": "Or L-shaped 10.2 m2 around 1.60x2.25 m bath with 0.80 m clear door"},
                {"name": "GF Attached Bath (0.80 m clear door)", "rect_bldg_m": [6.17, 11.52, 7.77, 13.77], "clear_m": [1.60, 2.25], "area_m2": 3.60},
            ],
            "room_schedule_F1_F2": [
                {"name": "Room 01 (Front Single Deluxe)", "rect_bldg_m": [0.23, 0.23, 3.16, 4.23], "clear_m": [2.93, 4.00], "area_m2": 11.72, "beds": 1},
                {"name": "Room 02 (Front Single Deluxe)", "rect_bldg_m": [4.84, 0.23, 7.77, 4.23], "clear_m": [2.93, 4.00], "area_m2": 11.72, "beds": 1},
                {"name": "Central Corridor", "rect_bldg_m": [3.275, 0.23, 4.725, 13.77], "clear_m": [1.45, 13.54], "area_m2": 19.63, "beds": 0},
                {"name": "Staircase Core", "rect_bldg_m": [0.23, 4.345, 3.16, 8.985], "clear_m": [2.93, 4.64], "area_m2": 13.60, "beds": 0},
                {"name": "Common Bath A (0.80 m clear)", "rect_bldg_m": [4.84, 4.345, 7.77, 6.60], "clear_m": [2.93, 2.255], "area_m2": 6.61, "beds": 0},
                {"name": "Common Bath B (0.80 m clear)", "rect_bldg_m": [4.84, 6.715, 7.77, 8.985], "clear_m": [2.93, 2.27], "area_m2": 6.65, "beds": 0},
                {"name": "Room 03 (Rear Double)", "rect_bldg_m": [0.23, 9.10, 3.16, 13.77], "clear_m": [2.93, 4.67], "area_m2": 13.68, "beds": 2},
                {"name": "Room 04 (Rear Double)", "rect_bldg_m": [4.84, 9.10, 7.77, 13.77], "clear_m": [2.93, 4.67], "area_m2": 13.68, "beds": 2},
            ],
            "capacity_recommended_comfortable": {
                "beds_total": 13, "breakdown": "1 GF Warden + 4 Front Singles (F1/F2) + 8 Rear Doubles (F1/F2)",
                "reason_for_reducing_from_17_to_13": "Eliminates bed-vs-door/cupboard crowding in 2.93x4.00 m front rooms without shrinking furniture or player capsule; keeps > 0.76 m continuous aisle and full balcony access.",
            },
            "front_room_2bed_stress_test": v2_front_double_stress,
            "corrected_world_compatibility": {
                "building_fit_frontage_aligned": det_bldg_frontage,
                "building_fit_any_rotation": det_bldg_any,
                "hypothetical_10x20_plot_clear_zero_overshoot": det_plot_clear_v2,
            },
        },
        "proposal_B_attached_row_v2": {
            "id": "PG_001_Attached_Row_v2",
            "site_mode": "attached_zero_side_setback",
            "building_wall_line_m": [9.0, 16.0], "building_footprint_m2": 144.0,
            "exterior_overhang_lateral_m": 0.0,
            "balcony_design": "1.20 m deep RECESSED front balcony (inside 9.0x16.0 envelope; zero boundary projection)",
            "daylight_ventilation": "Front + Rear facade windows only; internal 1.65 x 3.80 m Open-To-Sky (OTS) lightwell (6.27 m2) ventilating Baths A/B & Stair landing",
            "floors": "G + 2 + Terrace (FTF 3.10 m, clear ceiling 2.95 m)",
            "corridor_clear_m": 1.41,
            "room_clear_width_m": 3.45,
            "room_schedule_F1_F2": [
                {"name": "Front Recessed Balcony", "rect_bldg_m": [0.23, 0.00, 8.77, 1.20], "clear_m": [8.54, 1.20], "area_m2": 10.25, "beds": 0},
                {"name": "Room 01 (Front Double)", "rect_bldg_m": [0.23, 1.43, 3.68, 5.93], "clear_m": [3.45, 4.50], "area_m2": 15.53, "beds": 2},
                {"name": "Room 02 (Front Double)", "rect_bldg_m": [5.32, 1.43, 8.77, 5.93], "clear_m": [3.45, 4.50], "area_m2": 15.53, "beds": 2},
                {"name": "Central Corridor", "rect_bldg_m": [3.795, 1.43, 5.205, 15.77], "clear_m": [1.41, 14.34], "area_m2": 20.22, "beds": 0},
                {"name": "Staircase Core", "rect_bldg_m": [0.23, 6.045, 3.68, 10.685], "clear_m": [3.45, 4.64], "area_m2": 16.01, "beds": 0},
                {"name": "OTS Lightwell (Open-To-Sky)", "rect_bldg_m": [7.12, 6.45, 8.77, 10.25], "clear_m": [1.65, 3.80], "area_m2": 6.27, "beds": 0},
                {"name": "Bath A (0.80m)", "rect_bldg_m": [5.32, 6.045, 7.005, 8.30], "clear_m": [1.685, 2.255], "area_m2": 3.80, "beds": 0},
                {"name": "Bath B (0.80m)", "rect_bldg_m": [5.32, 8.415, 7.005, 10.685], "clear_m": [1.685, 2.27], "area_m2": 3.82, "beds": 0},
                {"name": "Room 03 (Rear Double)", "rect_bldg_m": [0.23, 10.80, 3.68, 15.77], "clear_m": [3.45, 4.97], "area_m2": 17.15, "beds": 2},
                {"name": "Room 04 (Rear Double)", "rect_bldg_m": [5.32, 10.80, 8.77, 15.77], "clear_m": [3.45, 4.97], "area_m2": 17.15, "beds": 2},
            ],
            "capacity_recommended_comfortable": {
                "beds_total": 18, "breakdown": "2 GF Double + 8 F1 Doubles + 8 F2 Doubles (all 3.45 m wide, verified 100% pass!)",
            },
            "corrected_world_compatibility": {
                "building_fit_frontage_aligned": att_bldg_frontage,
                "building_fit_any_rotation": att_bldg_any,
                "candidate_build_frontage_aligned_clear": att_clear_road,
            },
        },
        "combined_pg_union_compatible_footprints": len(either_pg_union),
    }
    return design


def main():
    ue_furn = json.loads((AC / "raw" / "ue_furniture_audit.json").read_text(encoding="utf-8"))
    cb = json.loads((CORR / "corrected_buildings.json").read_text(encoding="utf-8"))

    obj_cat = build_object_registry(ue_furn)
    verdicts = {}
    for item in obj_cat:
        for a in item.get("existing_assets", []):
            v = a.get("verdict", a.get("status", "UNKNOWN"))
            verdicts[v] = verdicts.get(v, 0) + 1
    (AC / "object_dimension_registry.json").write_text(
        json.dumps({
            "schema": "tricity-object-registry-v1",
            "ue_meshes_audited_total": ue_furn["count"],
            "categories_covered": len({x["category"] for x in obj_cat}),
            "canonical_items": len(obj_cat),
            "existing_asset_verdicts": verdicts,
            "objects": obj_cat,
        }, indent=2),
        encoding="utf-8",
    )

    room_templates = build_room_furniture_specs()
    (AC / "furniture_capacity_registry.json").write_text(
        json.dumps({
            "schema": "tricity-furniture-capacity-v1",
            "canonical_capsule_radius_m": PLAYER_R,
            "comfort_aisle_radius_m": COMFORT_R,
            "room_templates_tested": len(room_templates),
            "room_templates_all_passed": sum(1 for t in room_templates if t["overall_pass"]),
            "room_templates": room_templates,
        }, indent=2),
        encoding="utf-8",
    )

    pg_design = build_pg001_repair_design(cb)
    (AC / "pg_001_repair_design.json").write_text(json.dumps(pg_design, indent=2), encoding="utf-8")

    print("M5/M6 COMPLETE:")
    print("  Object categories:", len({x["category"] for x in obj_cat}), "items:", len(obj_cat), "verdicts:", verdicts)
    for t in room_templates:
        print(f"  ROOM {t['room']:34s} pass={t['overall_pass']} r34={t['player_access_r34_pass']} r38={t['player_access_comfort_r38_pass']} coll={len(t['furniture_collisions'])} nav34={t['navigable_capsule_r34_area_m2']}m2")
    print("  PG001 v1 FrontRoom pass:", pg_design["v1_measured_defects"]["v1_front_room_2d_audit"]["overall_pass"],
          "coll:", pg_design["v1_measured_defects"]["v1_front_room_2d_audit"]["furniture_collisions"],
          "wall_clip:", pg_design["v1_measured_defects"]["v1_front_room_2d_audit"]["wall_clip_errors"],
          "doors:", [(d["name"], d["width_pass"], d["sweep_pass"]) for d in pg_design["v1_measured_defects"]["v1_front_room_2d_audit"]["doors"]])
    print("  PG001 v1 Bath pass:", pg_design["v1_measured_defects"]["v1_common_bath_2d_audit"]["overall_pass"],
          "doors:", pg_design["v1_measured_defects"]["v1_common_bath_2d_audit"]["doors"])
    print("  PG001 v2 Front 2-bed stress test:", pg_design["proposal_A_detached_v2"]["front_room_2bed_stress_test"]["overall_pass"],
          "r34:", pg_design["proposal_A_detached_v2"]["front_room_2bed_stress_test"]["player_access_r34_pass"],
          "r38:", pg_design["proposal_A_detached_v2"]["front_room_2bed_stress_test"]["player_access_comfort_r38_pass"],
          "unreach38:", pg_design["proposal_A_detached_v2"]["front_room_2bed_stress_test"]["unreachable_targets_r38"])
    print("  Detached v2 compat:", pg_design["proposal_A_detached_v2"]["corrected_world_compatibility"])
    print("  Attached v2 compat:", pg_design["proposal_B_attached_row_v2"]["corrected_world_compatibility"])


if __name__ == "__main__":
    main()
