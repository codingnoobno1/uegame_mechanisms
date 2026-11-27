# 12 · PG architectural profiles (after the premium reference is approved — not built before the gate)

Profiles are data (`profiles/PGxx.json`) consumed by the factories; each building picks a profile + deterministic seed.
| Profile | Exterior | Façade palette | Finishing | Ceiling | Floor | Furniture | Lighting | Kitchen/Bath | Weathering |
|---|---|---|---|---|---|---|---|---|---|
| PG01 premium modern | deep projections, stone + laminate panels, glass balustrades, external stair optional | white + dark stone + wood | feature panels, skirting | layered + LED cove | large glossy vitrified | modern bed, full wardrobe, desk | full room rigs | modular gloss kitchen, full-height tiles | none |
| PG02 standard modern | chajjas, MS rails | cream/white + accent band | paint + skirting | flat + 1 cove room | vitrified | bed + wardrobe | downlights | basic modular, half-height tiles | light |
| PG03 budget student | plain, window grills | single plaster | paint | flat | ceramic | single beds ×2, steel almirah | tube lights | shared kitchen, basic bath | medium |
| PG04 older residential | grills, shutters | faded plaster | distemper | flat with fan | mosaic/terrazzo | old furniture (FFP classic set) | tube lights | old kitchen platform | heavy |
| PG05 commercial hostel | signage, many windows | institutional | paint | grid ceiling | vitrified | bunk/single beds, lockers | tube/panel lights | common kitchen, row baths | medium |
| PG06 developing | exposed brick, rebar, formwork (construction stages exist) | brick/plaster patches | unfinished | slab | screed | none/partial | bulbs | none | dusty |
Deterministic variation inside a profile: palette variant, panel placement, ceiling pattern per room, furniture variant — seeded by ID.
