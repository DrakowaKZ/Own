#
# Copyright (c) Contributors to the Open 3D Engine Project. For complete copyright and license terms please see the LICENSE at the root of this distribution.
#
# SPDX-License-Identifier: Apache-2.0 OR MIT
#
"""Puts the character and the movements from Mixamo into the game.

The files themselves may not be shared, so everybody downloads them with their own account. The list is in README.md.

    python install_humans.py "C:/Own Game" C:/o3de-projects/o3de-multiplayersample
"""

import json
import pathlib
import shutil
import struct
import sys
import zlib

SWORD = "Pro Sword and Shield Pack/sword and shield "
AXE = "Pro Melee Axe Pack/"
MAGIC = "Pro Magic Pack/"
BOW = "Pro Longbow Pack/standing "

CHARACTER = "Kachujin G Rosales"

# Name in the game, see RecordedMotions.cpp: file from Mixamo
MOTIONS = {
    "sword_idle": SWORD + "idle (4)",
    "sword_run_forward": SWORD + "run",
    "sword_run_backward": SWORD + "run (2)",
    "sword_run_left": SWORD + "strafe (3)",
    "sword_run_right": SWORD + "strafe (4)",
    "sword_attack_1": SWORD + "slash",
    "sword_attack_2": SWORD + "slash (3)",
    "sword_attack_3": SWORD + "attack (3)",
    "staff_idle": MAGIC + "standing idle",
    "staff_run_forward": MAGIC + "Standing Run Forward",
    "staff_run_backward": MAGIC + "Standing Run Back",
    "staff_run_left": MAGIC + "Standing Run Left",
    "staff_run_right": MAGIC + "Standing Run Right",
    "staff_attack_1": MAGIC + "Standing 1H Magic Attack 01",
    "staff_attack_2": MAGIC + "Standing 1H Magic Attack 02",
    "staff_attack_3": MAGIC + "Standing 2H Magic Attack 01",
    "hammer_idle": AXE + "standing idle",
    "hammer_run_forward": MAGIC + "Standing Run Forward",
    "hammer_run_backward": MAGIC + "Standing Run Back",
    "hammer_run_left": MAGIC + "Standing Run Left",
    "hammer_run_right": MAGIC + "Standing Run Right",
    "hammer_attack_1": AXE + "standing melee attack horizontal",
    "hammer_attack_2": AXE + "standing melee attack backhand",
    "hammer_attack_3": AXE + "standing melee attack downward",
    "bow_idle": BOW + "idle 01",
    "bow_run_forward": BOW + "run forward",
    "bow_run_backward": BOW + "run back",
    "bow_run_left": BOW + "run left",
    "bow_run_right": BOW + "run right",
    "bow_draw": BOW + "draw arrow",
    "bow_release": BOW + "aim recoil",
    "cast_fireball": SWORD + "casting (2)",
    "cast_shield": SWORD + "power up",
    "cast_lightning": SWORD + "casting",
    "dash_forward": BOW + "dodge forward",
    "dash_backward": BOW + "dodge backward",
    "dash_left": BOW + "dodge left",
    "dash_right": BOW + "dodge right",
    "sprint": MAGIC + "Standing Sprint Forward",
    "jump_standing": SWORD + "jump (2)",
    "jump_running": SWORD + "jump",
    "fall": "Pro Longbow Pack/fall a loop",
}


def read_nodes(data, position, end, is_wide):
    """Reads the nodes of a binary FBX file: name, properties, children."""
    header = "<QQQB" if is_wide else "<IIIB"
    header_size = struct.calcsize(header)
    while position < end:
        node_end, _, property_size, name_size = struct.unpack_from(header, data, position)
        if node_end == 0:
            return
        name_start = position + header_size
        name = data[name_start:name_start + name_size]
        start = name_start + name_size
        yield name, data[start:start + property_size], (start + property_size, node_end)
        position = node_end


def read_blob(properties):
    """The first property as bytes, for the types S and R."""
    if properties[:1] not in (b"S", b"R"):
        return b""
    size = struct.unpack_from("<I", properties, 1)[0]
    return properties[5:5 + size]


def extract_textures(source, folder):
    data = source.read_bytes()
    if not data.startswith(b"Kaydara FBX Binary"):
        sys.exit(f"{source} is not an FBX Binary file. Download it again with the format FBX Binary.")
    is_wide = struct.unpack_from("<I", data, 23)[0] >= 7500
    names = set()
    for name, _, (start, end) in read_nodes(data, 27, len(data), is_wide):
        if name != b"Objects":
            continue
        for kind, _, (video_start, video_end) in read_nodes(data, start, end, is_wide):
            if kind != b"Video":
                continue
            fields = {field: read_blob(properties) for field, properties, _ in read_nodes(data, video_start, video_end, is_wide)}
            path = fields.get(b"RelativeFilename") or fields.get(b"Filename") or b""
            image = fields.get(b"Content") or b""
            file_name = path.decode("utf-8", "replace").replace("\\", "/").split("/")[-1].lower()
            if file_name and image:
                (folder / file_name).write_bytes(image)
                names.add(file_name)
    return names


MATERIAL = {
    "materialType": "@gemroot:Atom_Feature_Common@/Assets/Materials/Types/StandardPBR.materialtype",
    "materialTypeVersion": 5,
    "propertyValues": {
        "baseColor.textureMap": "Humans/Textures/kachujin_diffuse.png",
        "general.doubleSided": True,
        "metallic.factor": 0.0,
        "normal.textureMap": "Humans/Textures/kachujin_normal.png",
        # The fringes of the clothes are cut out by the alpha of the color
        "opacity.alphaSource": "Packed",
        "opacity.factor": 0.5,
        "opacity.mode": "Cutout",
        "roughness.factor": 0.62,
    },
}


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    downloads, project = (pathlib.Path(argument) for argument in sys.argv[1:])
    if not (project / "project.json").is_file():
        sys.exit(f"There is no game in {project}")
    character = downloads / f"{CHARACTER}.fbx"
    files = {name: downloads / f"{path}.fbx" for name, path in MOTIONS.items()}
    missing = [str(path) for path in [character, *files.values()] if not path.is_file()]
    if missing:
        sys.exit("These files are missing:\n" + "\n".join(missing))

    humans = project / "Humans"
    for folder in ("Motions", "Textures"):
        (humans / folder).mkdir(parents=True, exist_ok=True)
    textures = extract_textures(character, humans / "Textures")
    needed = {"kachujin_diffuse.png", "kachujin_normal.png"}
    if not needed <= textures:
        sys.exit(f"The character has no textures: {', '.join(sorted(needed - textures))}")
    (humans / "kachujin.material").write_text(json.dumps(MATERIAL, indent=4), encoding="utf-8")
    shutil.copyfile(character, humans / "kachujin.fbx")
    for name, path in files.items():
        shutil.copyfile(path, humans / "Motions" / f"{name}.fbx")
    print(f"OK: 1 character, {len(files)} movements, {len(textures)} textures in {humans}")


if __name__ == "__main__":
    main()
