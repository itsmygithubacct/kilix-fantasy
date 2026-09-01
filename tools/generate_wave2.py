#!/usr/bin/env python3
"""Author every remaining wave-2 generation brief (FF_AUTHENTIC_PRESENTATION.md).

Emits layout guides + briefs under build/artgen/wave2/ and a runner list.
Priority order: major zones w0, spine/lumen variants, all remaining
variants, interiors, NPC single-pose rows, hero extras, battle rows.
"""

import json
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
W = ROOT / "build/artgen/wave2"
CAMPAIGN = json.loads((ROOT / "content/campaign.json").read_text())
ZONES = CAMPAIGN["zones"]

MAJOR_SCENES = {
    "bracken-ferry": "Bracken Ferry and the Reedmaze: tea-brown channel water braided between reed islands, plank ferries and rope-pull docks on the walkable banks, tall whispering reeds and mud-root hummocks on blocked tiles, lock gates of grey timber, dragonfly light over the water.",
    "drowned-registry": "The Drowned Registry: a sunken hall of records, knee-deep still black water on liquid tiles, walkable raised stone walkways slick with algae, blocked tiles of collapsed shelving and waterlogged ledger stacks, pale drowned light from above, ghost-grey paper drifting on the surface.",
    "blackwake-lighthouse": "Sable Quay and Blackwake: a storm-dark harbor, deep slate water, walkable tarred quay planks and stone piers, blocked tiles of stacked cargo, mooring posts and the lighthouse's basalt footing, gale-bent lantern light, spray in the air.",
    "meridian-commons": "Meridian Commons, the capital: broad pale flagstone civic plazas, walkable avenues with inlaid brass route-lines, blocked tiles of monumental colonnades, civic halls and clipped hedge courts, banner poles with teal standards, fountains catching noon light.",
    "mosswake-burrows": "Mosswake Burrows: a soft green warren village, walkable mossy turf paths between round burrow doors set into blocked grassy mounds, woven-stick fences, hanging gourd lanterns, shallow clearwater runnels, drifting dandelion seed.",
    "parliament-root": "Parliament Root: a cathedral of living root, walkable smooth heartwood floors, blocked tiles of massive braided root columns and bark walls threaded with faint green sap-light, hanging moss curtains, deep amber gloom between the columns.",
    "orrery-reach": "Orrery Reach: a sky terrace among clouds, walkable pale skystone platforms with brass orbit-rails inlaid, blocked tiles of great armillary rings, counterweight pillars and cloud-breached railings, deep blue sky and drifting cloud below the edges.",
    "pale-orchard": "The Pale Orchard: a hushed sanctuary of white-barked trees with pale silver-green leaves on blocked tiles, walkable soft grass strewn with white petals, low stone offering tables, shafts of gentle light, quiet mist between the trunks.",
    "last-atlas": "The Sealed Last Atlas: a vast machined vault, walkable black polished floor etched with faint silver map-lines, blocked tiles of towering brass-and-obsidian archive mechanisms, sealed lens doors, cold white shafts of light, absolute stillness.",
    "bellweather": "Bellweather: a hill town of bell towers, walkable cobbled lanes, blocked tiles of stone houses with copper-green bell gables, rope-lines of small bells crossing overhead between roofs, warm hearth light in windows, wind-combed grass.",
    "emberstep": "Emberstep: a kiln town built on warm ash terraces, walkable brick paths dusted with fine ash, blocked tiles of beehive kilns glowing at their mouths, stacked pottery, ember light under an evening sky, sparks drifting.",
}
VARIANT_MOOD = {
    1: "This is the OVERPRINT revision of the scene: cooler overcast light, unnaturally straightened and regularized edges, faded color, thin drifting ink-grey mist, an orderly and slightly wrong stillness.",
    2: "This is the MANYROAD version of the scene: warm generous light, several criss-crossing well-kept paths, added banners and small tokens of many communities, a plural and lived-in feeling.",
}
INTERIOR_FAMILY = [
    ("minor-rootglass", "a crystal dungeon chamber: dark teal cavestone walls threaded with glowing violet-blue rootglass veins, smooth worn stone floor, crystal clusters"),
    ("minor-lumen", "a Lumen village interior: warm fieldstone walls, timber beams, wooden floorboards, brass lanterns, homely furnishings against the walls"),
    ("minor-bracken", "a Bracken reedworks interior: woven reed walls, rope and net rigging, plank floor over water-glimpse gaps, fish-oil lamps"),
    ("minor-sable", "a Sable Quay harbor interior: tarred timber walls, cargo crates and barrels, hanging storm lanterns, salt-worn plank floor"),
    ("minor-meridian", "a Meridian civic interior: pale plaster walls with brass route-line inlay, polished stone floor, formal benches and record cabinets"),
    ("minor-mosswake", "a Mosswake burrow interior: curved earthen walls with root lattice, packed-earth floor with rugs, gourd lamps, round door frames"),
    ("minor-orrery", "an Orrery Reach interior: skystone walls with brass instrument racks, star charts, lens stands, pale light through round windows"),
    ("minor-bellweather", "a Bellweather interior: stone walls hung with small bells and rope-pulls, hearth glow, heavy rafters"),
    ("minor-emberstep", "an Emberstep kiln interior: warm brick walls, pottery shelves, a glowing kiln mouth, ash-dusted floor"),
    ("minor-orchard", "a Pale Orchard sanctuary room: white-barked living-wood walls, petal-strewn floor, soft light, low offering tables"),
    ("minor-", "a stone interior room of the region: fitted stone walls, timber details, lantern light, worn flagstone floor"),
]
NPC_LOOKS = {
    "lumen-child": "a small village child in a patched teal tunic",
    "lumen-elder": "a stooped elder with a carved cane and layered shawls",
    "lumen-trader": "a cheerful trader with a laden back-basket",
    "lumen-glassmender": "a careful artisan with a lens visor and crystal tools",
    "archive-reader": "a robed reader hugging a stack of registers",
    "archive-courier": "a swift courier with a satchel of scroll tubes",
    "bracken-ferrier": "a wiry ferrier with a long push-pole and oilskin",
    "bracken-reedworker": "a reed cutter with bundled reeds on the back",
    "sable-sailor": "a weathered sailor in a storm coat",
    "sable-chandler": "a ship chandler with rope coils and a ledger",
    "meridian-cook": "a stout public cook in an apron with a ladle",
    "meridian-petitioner": "a nervous petitioner clutching papers",
    "mosswake-farmer": "a turf farmer with a seed sling",
    "mosswake-herder": "a calm herder with a crook and burr-flecked cloak",
    "orrery-student": "a student with an armful of star charts",
    "orrery-kitewright": "a kitewright with silk panels and a tool belt",
    "orchard-gardener": "a quiet gardener with pruning shears and petals on the shoulders",
    "orchard-patient": "a convalescent in soft robes with a blanket shawl",
    "bellweather-smith": "a bell smith in a leather apron with a small hammer",
    "bellweather-ringer": "a bell ringer with rope-callused hands and ear wraps",
    "emberstep-potter": "an ash-dusted potter with clay-stained forearms",
    "emberstep-carrier": "a kiln carrier with a padded yoke and ware crates",
    "march-traveler": "a road-worn traveler with a bedroll and staff",
    "roadside-parent": "a watchful parent holding a child's kite",
    "civic-keeper": "a keeper in formal sage robes with a route sash",
    "civic-surveyor": "a surveyor with a tripod sight and slate",
    "civic-clerk": "a clerk with ink-stained cuffs and a folio",
    "civic-mayoral-aide": "an aide with a chain-badge and appointment book",
    "civic-quartermaster": "a quartermaster with keys and a tally board",
    "civic-lockkeeper": "a lockkeeper with a great winch handle",
    "civic-medic": "a medic with a green-cross satchel",
    "civic-route-witness": "a solemn witness with a sealed record tube",
    "hostile-survey-enforcer": "a stern enforcer in slate half-armor with a rule-baton",
    "hostile-controlled-surveyor": "a glazed-eyed surveyor with faint ink veins",
    "hostile-atlas-warden": "an armored warden bearing an atlas sigil",
    "hostile-blank-ink-courier": "a courier drained of color carrying a black tube",
    "hostile-route-seizer": "a seizer with grapple cords and a route-stamp gauntlet",
    "hostile-masked-reader": "a masked reader with a lens array over the eyes",
    "hostile-press-guard": "a heavy press guard with a plated tabard",
    "hostile-glass-thrall": "a thrall crusted with dull rootglass growth",
    "keeper-sen": "Keeper Sen, an alert middle-aged keeper with a short staff",
    "mallow": "Mallow, a warm shopkeeper with flour on her sleeves",
    "steel": "Steel, a laconic smith with a burn-scarred forearm",
    "surveyor-aven": "Aven, a fair-minded surveyor with a worn field coat",
    "lockkeeper-brin": "Brin, a broad lockkeeper with a winch-key necklace",
    "healer-sio": "Sio, a gentle healer with herb bundles at the belt",
    "bellkeeper-vey": "Vey, a precise bellkeeper with a tuning fork",
    "clerk-aris": "Aris, an earnest clerk with double spectacles",
    "rootspeaker-loam": "Loam, a rootspeaker draped in living moss",
    "reader-nemi": "Nemi, a sharp-eyed reader with ribbon bookmarks",
    "graftkeeper-iri": "Iri, a graftkeeper with a budding branch staff",
    "kilnmaster-hesh": "Hesh, a kilnmaster with ember-glow goggles",
}


def guide(zone: int, world: int, out: pathlib.Path) -> None:
    subprocess.run(
        [sys.executable, str(ROOT / "tools/field_layout_guide.py"),
         str(zone), str(world), "--out", str(out)],
        check=True, capture_output=True)


def plate_brief(zone: int, world: int, scene: str, workdir: pathlib.Path,
                name: str) -> None:
    guide_name = f"guide-{name}.png"
    guide(zone, world, workdir / guide_name)
    mood = VARIANT_MOOD.get(world, "")
    (workdir / f"brief-{name}.md").write_text(f"""Use case: original production environment art for Kilix Fantasy, an original terminal JRPG.

Asset type: painted field map plate, repainting an exact authored layout.

Input: the file {guide_name} in this workspace is a 1280x768 color-coded layout diagram of a 20x12 tile map (64x64 pixels per tile). Open and study it carefully before generating. IMPORTANT: the guide's colors are CATEGORY CODES ONLY, never paint colors - repaint every category in the scene's own materials and palette; no guide color may appear literally in the finished image. The category legend:
- dark slate gray = BLOCKED terrain in this scene's own materials; the outer border ring is the scene's natural frame
- medium green = open walkable ground in the scene's own ground material
- blue = water or liquid
- sandy yellow = exits: the walkable ground simply continues off-map through a gap; keep the ground material unchanged
- pink = character stand spots: the SAME plain walkable ground, completely unmarked
- purple = a small boat mooring at the liquid's edge
- orange = a notice board on a post
- brown = a stone waystone marker with a soft violet-blue crystal glow
- light gray = a standing stone sign
- pale teal = an animated feature (fountain, glowing crystal, small mechanism)
- yellow-green = a small door in a blocked face
Any other tint also means plain walkable ground; interactive objects are drawn by the game engine on top, so never paint chests, levers, or pickups.

Primary request: Generate one PNG image, exactly 1280x768 pixels, a painted overhead-three-quarter RPG field map that reproduces the guide's layout EXACTLY: every blocked, liquid, walkable, and exit tile must remain in its exact grid position and footprint. Do not move, add, or remove any obstacle. Keep walkable areas visually open and flat.

Scene: {scene} {mood}

Style: dense, modern, high-resolution painterly pixel art for a premium 16-bit-inspired fantasy RPG; rich cluster shading; crisp readable shapes; consistent top-down-three-quarter perspective where vertical faces show their south side.

Constraints: environment only; absolutely no people, animals, or creatures; no text, letters, numbers, signage glyphs, UI, borders, grid lines, or watermarks; obstacles stay fully inside their blocked tiles.

When the image is complete, save it to {workdir}/out/field-{name}.png then print ART_OK and stop.
""")


def npc_brief(label: str, look: str, workdir: pathlib.Path) -> None:
    hostile = label.startswith("hostile-")
    (workdir / f"brief-npc-{label}.md").write_text(f"""Use case: original production NPC art for Kilix Fantasy, an original terminal JRPG.

Asset type: single field NPC figure.

Primary request: Generate one PNG image, exactly 1024x1024 pixels, containing ONE character, full body, standing relaxed and facing the camera, centered, feet about 80 pixels above the bottom edge, body height about 80% of the image.

Subject: {look}{'; wary hostile posture' if hostile else '; friendly neutral posture'}. An original fantasy villager design consistent with a premium 16-bit-inspired RPG world of keepers, surveyors, and glowing rootglass crystals.

Style: dense, modern, high-resolution painterly pixel art; rich cluster shading; crisp readable silhouette; chunky chibi proportions (roughly 2.5 heads tall); expressive face.

Lighting: soft even key light from the upper left; NO cast ground shadow.

Background: every pixel outside the character must be flat, uniform, pure magenta #FF00FF. No gradients, no scenery, no props on the ground.

Avoid: text, letters, numbers, watermarks, grid lines, borders, ground shadows, weapons drawn ready (sheathed or carried tools are fine), duplicate figures.

When the image is complete, save it to {workdir}/out/npc-{label}.png then print ART_OK and stop.
""")


def main() -> None:
    W.mkdir(parents=True, exist_ok=True)
    (W / "out").mkdir(exist_ok=True)
    runner: list[str] = []
    for zone in range(6, 17):
        zid = ZONES[zone]["id"]
        plate_brief(zone, 0, MAJOR_SCENES[zid], W, f"z{zone:02d}-w0")
        runner.append(f"brief-z{zone:02d}-w0.md")
    for zone in range(1, 17):
        for world in (1, 2):
            zid = ZONES[zone]["id"]
            base = MAJOR_SCENES.get(zid)
            if base is None:
                base = {
                    "lumen-village": "Lumen Village: warm grey cobblestone plaza and lanes, fieldstone cottages with teal tiled roofs, market stall with striped awning, brass lanterns, garden beds, rootglass crystal outcrops.",
                    "rootglass-hollow": "Rootglass Hollow: dark teal cavestone maze threaded with glowing violet-blue rootglass veins, smooth cavestone floor, luminous crystal clusters, still dark pools.",
                    "sky-archive": "The Sky Archive: towering shelf-walls of bound registers, pale sandstone and warm wood, arched sky windows, polished stone floor with light shafts.",
                    "crown-crater": "Crown Crater: cracked obsidian and charcoal rock, molten crown-gold light in the fissures, jagged fused-glass columns, cooled ash-grey crust floor with faint gold veins.",
                    "lantern-cut": "Lantern Cut: dusk river gorge, dark calm water, stone quays and plank walks, sheer wet rock, strings of warm paper lanterns, low mist.",
                }[zid]
            plate_brief(zone, world, base, W, f"z{zone:02d}-w{world}")
            runner.append(f"brief-z{zone:02d}-w{world}.md")
    for zone in range(17, len(ZONES)):
        zid = ZONES[zone]["id"]
        family = next(text for prefix, text in INTERIOR_FAMILY
                      if zid.startswith(prefix))
        name = ZONES[zone]["variants"][0].get("name", zid)
        plate_brief(zone, 0,
                    f"{name}: {family}; keep the room readable and softly "
                    f"lit with one clear focal detail.", W, f"z{zone:02d}-w0")
        runner.append(f"brief-z{zone:02d}-w0.md")
    for label, look in NPC_LOOKS.items():
        npc_brief(label, look, W)
        runner.append(f"brief-npc-{label}.md")
    (W / "runner-list.txt").write_text("\n".join(runner) + "\n")
    print(f"wave2 authored: {len(runner)} briefs")


if __name__ == "__main__":
    main()
