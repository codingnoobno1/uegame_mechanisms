# 02 — Real-World Road Reference Catalog (plan + first findings)

Status: **partially researched.** No surveyed measurements exist yet in the project; values below are labelled.

## 1. Sources found (2026-11-27)
| Topic | Finding | Source | Confidence |
|---|---|---|---|
| Chandigarh road hierarchy | V2 = main avenues lined with institutional/commercial buildings (Madhya, Dakshin, Jan, Himalaya, Uttar, **Purv Marg**); V3 = sector-boundary fast roads; V4 = shopping streets with shops on the south side | Development-control documents (slideshare/scribd copies) | Medium (secondary copies of official docs) |
| Madhya Marg corridor | "urban corridor (200 ft wide)" development-control stretch | same | Medium (corridor ≠ carriageway width) |
| Road status | 2017 notification: V1–V3 reclassified as major district roads; Madhya Marg remains state highway | Supreme Court order 9963/2017; Business Standard | High (legal), not geometric |
| PR-7 Airport Road (Mohali) | 200 ft ROW; 6-lane bypass segment / 8-lane extension in different reports; service roads not specified | Tribune, Construction World, Projects Today | Low–medium (conflicting, segment-specific) |
| Purv Marg Tribune→Transport Chowk | widened (2009); white line painting pending at the time | Tribune 2009 motoring column | Low (historic) |
| Roundabout kerbs | remodelled small rotaries had berms painted **yellow-black** | Tribune (rotaries report) | Low (unknown which chowks) → **do not assume black-and-white everywhere** |
| Road markings standard | IRC:35-2015 is current; 1997 values via secondary sources: lane line **100 mm**, dash **1.5 m**, gap **3.0 m** (1.5 m on curves/approaches); 2-lane centre line **150 mm** yellow broken **3.0 m / 4.5 m**; edge line continuous ~150 mm from edge | law.resource.org IRC:35-2015 (scanned PDF — no text layer, values NOT yet read), UTTIPEC/DDA slides quoting IRC:35-1997, MoRTH 2019 circular | **UNVERIFIED for 2015 edition** — needs OCR/manual read before M3.6 |

Sources: [IRC:35-2015 PDF](https://law.resource.org/pub/in/bis/irc/irc.gov.in.035.2015.pdf) · [MoRTH pavement marking guidelines 2019](https://morth.nic.in/sites/default/files/Guidelines_for_Road_Pavement_Marking_circular_dated_07.01.2019.pdf) · [DDA road marking slides](https://www.slideshare.net/slideshow/road-marking/58837114) · [Testbook IRC-35 summary](https://testbook.com/civil-engineering/types-of-road-markings-as-per-irc-35) · [Chandigarh development controls](https://www.slideshare.net/slideshow/development-control/78154393) · [SC order 2017](https://api.sci.gov.in/supremecourt/2017/9963/9963_2017_Order_11-Jul-2017.pdf) · [Business Standard inter-sector roads](https://business-standard.com/article/pti-stories/chandigarh-admn-declares-inter-sector-roads-as-major-district-117031700022_1.html) · [PR-7 widening (inkl)](https://www.inkl.com/news/greater-mohali-area-development-authority-set-to-widen-6km-stretch-of-airport-road) · [PR-7 extension (Tribune)](https://www.tribuneindia.com/news/chandigarh/from-september-take-airport-road-to-new-chandigarh-511639) · [PR-7 bypass tender](https://www.projectstoday.com/News/Zirakpur-to-see-improved-connectivity-with-PR-7-Airport-Road-tender-floated) · [Tribune motoring 2009](https://www.tribuneindia.com/2009/20090808/saturday/motoring.htm) · [Tribune new-look rotaries](https://www.tribuneindia.com/news/chandigarh/3-new-look-small-rotaries-come-up-to-ease-impact-427352)

Project-internal: `design/RoadArchitecture/02_CHANDIGARH_7V_RESEARCH.md`, `03_REGIONAL_ROAD_PROFILES.md`, `config/road_profiles_v3.json` provenance fields (GMADA PR-7, CMP2031 V3) — CLAIM, not re-verified against primary documents. User-supplied photos: `ArtProduction/EXP01_Pipeline/references/ref_01..04` (brick, shutter, market, pavers).

## 2. Catalog record schema (one per reference image)
`ref_id, road_archetype, place, lat/lon (WGS84), viewing_bearing_deg, capture_date, source_url, licence (CC-BY-SA / CC0 / own photo / NOT LICENSABLE), usable_for (study-only | texture source | publication), measured_values[] (value, method, accuracy), visual_estimates[] (value, basis), confidence (A surveyed / B measured from imagery with scale / C visual estimate)`.

## 3. Collection plan (before M3.6)
- Licensable imagery: **Mapillary (CC-BY-SA 4.0)**, Wikimedia Commons, own photographs (user). Google Street View = **study only, not licensable**, never as texture source.
- Measurement: OSM widths/lanes tags + satellite measurements (record imagery date) + user's own tape/phone measurements where possible (grade A).
- Per archetype minimum: 6 driver-eye images (both directions), 1 overhead, junction approach, kerb close-up, marking close-up, night image.

## 4. Archetypes to catalogue (each gets lanes, lane width, separation, median, kerb profile+colour, markings, lights, vegetation, footpath/cycle, bus stops, parking, signals, signs, drainage, junction geometry, setbacks, driver view)
PR-7 Airport Road · 82A / IT City connectors · Purv Marg · Madhya Marg · Dakshin Marg · generic V2 · V3 sector-dividing · V4 market street · V5/V6 internal residential · service roads · Chandigarh roundabout (chowk) · sector market entrance · Sukhna approach (Uttar Marg/Sukhna Path) · Panchkula arterial.

## Open questions / risks
- IRC:35-2015 values must be read from the scanned PDF (OCR or human) — **blocking for the marking spec**.
- Kerb colours vary (black-white vs yellow-black vs plain) and change with repainting; treat as per-segment data with capture date.
- PR-7 lane counts differ by stretch and year → per-segment attribute, not per-class constant.
