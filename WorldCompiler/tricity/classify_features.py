"""Rule-based classification of OSM tags into Tricity feature classes."""
import re

PG_PATTERN = re.compile(r"\b(pg|p\.g\.|paying guest|hostel|dormitory|boys home|girls home)\b", re.I)

RESIDENTIAL = {"house", "residential", "apartments", "detached", "semidetached_house", "terrace",
               "bungalow", "dormitory"}
COMMERCIAL = {"commercial", "retail", "shop", "office", "supermarket", "kiosk", "hotel"}
INSTITUTIONAL = {"university", "college", "school", "hospital", "public", "government", "civic",
                 "temple", "religious", "gurudwara", "mosque", "church"}
INDUSTRIAL = {"industrial", "warehouse", "factory", "shed"}

# road class -> (default lanes both ways, default carriageway width m)
ROAD_DEFAULTS = {
    "motorway": (4, 14.0), "trunk": (4, 14.0), "primary": (4, 12.0), "secondary": (2, 9.0),
    "tertiary": (2, 7.5), "unclassified": (2, 6.0), "residential": (2, 6.0), "living_street": (1, 4.5),
    "service": (1, 4.0), "track": (1, 3.5), "construction": (2, 6.0),
    "primary_link": (1, 5.0), "secondary_link": (1, 5.0), "tertiary_link": (1, 5.0), "trunk_link": (1, 5.0),
}
FOOT = {"footway", "path", "pedestrian", "steps", "cycleway", "bridleway"}

LANDUSE_KEYS = ("landuse", "leisure", "natural", "amenity")
LANDUSE_CLASSES = {
    "park": "park", "garden": "park", "grass": "grass", "meadow": "grass", "village_green": "grass",
    "farmland": "farmland", "orchard": "farmland", "scrub": "scrub", "wood": "forest", "forest": "forest",
    "water": "water", "basin": "water", "reservoir": "water", "construction": "construction",
    "residential": "residential", "commercial": "commercial", "retail": "commercial",
    "industrial": "industrial", "pitch": "sports", "stadium": "sports", "sports_centre": "sports",
    "playground": "park", "parking": "parking", "university": "institutional", "school": "institutional",
    "college": "institutional", "cemetery": "green", "recreation_ground": "park",
}


def building_class(tags):
    blob = " ".join(str(v) for k, v in tags.items() if k in ("name", "description", "amenity", "tourism", "building"))
    if tags.get("tourism") == "hostel" or tags.get("building") == "dormitory" or PG_PATTERN.search(blob):
        return "pg"
    b = tags.get("building", "yes")
    if b in RESIDENTIAL:
        return "residential"
    if b in COMMERCIAL or "shop" in tags:
        return "commercial"
    if b in INSTITUTIONAL or tags.get("amenity") in INSTITUTIONAL:
        return "institutional"
    if b in INDUSTRIAL:
        return "industrial"
    return "unknown"


def road_kind(tags):
    hw = tags.get("highway")
    if hw is None or tags.get("area") == "yes":
        return None
    if hw in FOOT:
        return "footpath"
    if hw in ROAD_DEFAULTS:
        return "road"
    return None


def landuse_class(tags):
    for k in LANDUSE_KEYS:
        v = tags.get(k)
        if v in LANDUSE_CLASSES:
            return LANDUSE_CLASSES[v], f"{k}={v}"
    if tags.get("waterway") in ("riverbank", "dock"):
        return "water", "waterway=" + tags["waterway"]
    return None, None
