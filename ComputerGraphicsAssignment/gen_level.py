"""Generates Level.txt for the battlefield.

Every .gem model is authored in centimetres and the engine works in metres, so a
model is placed at a scale of about 0.01 to appear at its natural size. Anything
placed at 1.0 would be a hundred times too large, which is exactly how the first
version of this level ended up with a wall the size of a city block.
"""

import math
import random

OUT = r"D:\26-27 Study\ComputerGraphicsAssignment\ComputerGraphicsAssignment\Level.txt"

random.seed(20261213)

lines = []
lines.append("# Battlefield level. One command per line, '#' starts a comment.")
lines.append("# terrain <halfSize> <amplitude> <seed> <albedo> <normal>")
lines.append("# mesh    <model> <x> <y> <z> <yaw> <scale> [collisionScale]")
lines.append("# character <model> <x> <y> <z> <yaw> <scale>")
lines.append("")
lines.append("terrain   110 2.4 7 Models/Textures/Grass_12-512x512.png -")
lines.append("light     0.32 0.82 0.47   1.0 0.95 0.85   1.05  0.28")
lines.append("player    0 0 -52 0")
lines.append("")


def mesh(model, x, z, yaw, scale, collision=1.0):
    lines.append(f"mesh      {model}  {x:.2f}  0  {z:.2f}  {yaw:.1f}  {scale:.4f}  {collision:.2f}")


def character(model, x, z, yaw, scale=0.011):
    lines.append(f"character {model}  {x:.2f}  0  {z:.2f}  {yaw:.1f}  {scale:.4f}")


# ---------------------------------------------------------------- mountain ring
lines.append("# --- mountains closing the map in ----------------------------------------")
mountains = ["Models/mountain_001.gem", "Models/mountain_002.gem",
             "Models/mountain_003.gem", "Models/mountain_004.gem"]

for i in range(16):
    angle = (i / 16.0) * math.tau + random.uniform(-0.05, 0.05)
    radius = 128.0 + random.uniform(-10.0, 22.0)
    x = math.sin(angle) * radius
    z = math.cos(angle) * radius
    mesh(random.choice(mountains), x, z, random.uniform(0, 360),
         random.uniform(0.016, 0.026), 0.30)

lines.append("")

# ---------------------------------------------------------------- forest belt
lines.append("# --- forest, thick at the edges and in clumps ------------------------------")
trees = [
    ("Models/oak.gem", 0.0132, 0.42), ("Models/beech.gem", 0.0125, 0.40),
    ("Models/maple.gem", 0.0130, 0.42), ("Models/pine2.gem", 0.0120, 0.38),
    ("Models/pine3.gem", 0.0125, 0.38), ("Models/pine4.gem", 0.0125, 0.38),
    ("Models/Fir.gem", 0.0120, 0.36), ("Models/birch.gem", 0.0130, 0.40),
    ("Models/acacia.gem", 0.0110, 0.40), ("Models/willow.gem", 0.0140, 0.45),
    ("Models/juniper.gem", 0.0130, 0.40),
]

small = [
    ("Models/bamboo.gem", 0.0110, 0.40), ("Models/banana2.gem", 0.0115, 0.42),
    ("Models/curlypalm.gem", 0.0120, 0.42), ("Models/banana1.gem", 0.0110, 0.40),
]

placed = 0

while placed < 96:
    angle = random.uniform(0, math.tau)
    radius = random.uniform(52.0, 104.0)
    x = math.sin(angle) * radius
    z = math.cos(angle) * radius
    model, scale, collision = random.choice(trees)
    mesh(model, x, z, random.uniform(0, 360), scale * random.uniform(0.85, 1.25), collision)
    placed += 1

# clumps inside the field, so the middle is not an empty plain
for clump in range(9):
    cx = random.uniform(-46, 46)
    cz = random.uniform(-40, 62)
    for _ in range(random.randint(3, 6)):
        model, scale, collision = random.choice(trees + small)
        mesh(model, cx + random.uniform(-7, 7), cz + random.uniform(-7, 7),
             random.uniform(0, 360), scale * random.uniform(0.85, 1.15), collision)

lines.append("")

# ---------------------------------------------------------------- camp
lines.append("# --- container camp, used as cover ---------------------------------------")
for x, z, yaw in [(-18.0, -10.0, 20.0), (-18.0, -4.0, 20.0), (16.0, -14.0, 0.0),
                  (16.0, -8.0, 0.0), (-6.0, 24.0, 340.0), (3.0, 26.0, 20.0)]:
    mesh("Models/Containers.gem", x, z, yaw, 0.0100, 0.80)

for x, z, yaw in [(-28.0, 20.0, 30.0), (-34.0, 24.0, 30.0), (30.0, 22.0, 330.0)]:
    mesh("Models/tent_001.gem", x, z, yaw, 0.0100, 0.80)

lines.append("# --- walls, barriers and obstacles ----------------------------------------")
wall_pieces = ["Models/Wall_001.gem", "Models/Wall_002.gem", "Models/Wall_003.gem",
               "Models/Wall_004.gem", "Models/Wall_005.gem", "Models/Wall_006.gem"]

for i in range(16):
    x = -37.5 + i * 5.0
    if 7 <= i <= 8:          # a gap to walk through
        continue
    mesh(random.choice(wall_pieces), x, -20.0 + random.uniform(-0.4, 0.4),
         random.uniform(-4, 4), 0.0060, 0.85)

for x, z, yaw in [(-10.0, -40.0, 0.0), (10.0, -40.0, 0.0), (0.0, -33.0, 90.0)]:
    mesh("Models/concrete_wall_001.gem", x, z, yaw, 0.0100, 0.85)

for x, z, yaw in [(-22.0, -30.0, 25.0), (24.0, -26.0, 320.0), (28.0, 4.0, 90.0)]:
    mesh("Models/concrete_wall_destroyed_002.gem", x, z, yaw, 0.0100, 0.85)

for x, z, yaw in [(-26.0, -14.0, 12.0), (26.0, -4.0, 350.0), (0.0, 8.0, 200.0),
                  (-16.0, 36.0, 160.0), (13.0, 40.0, 180.0)]:
    mesh("Models/obstacle_002.gem", x, z, yaw, 0.0100, 0.75)

for x, z, yaw in [(-8.0, -24.0, 15.0), (9.0, -22.0, 340.0), (19.0, 13.0, 100.0),
                  (-19.0, 13.0, 80.0), (5.0, -10.0, 0.0), (-5.0, 46.0, 0.0)]:
    mesh("Models/barrier_006.gem", x, z, yaw, 0.0100, 0.75)

for x, z, yaw in [(-32.0, -36.0, 0.0), (33.0, -34.0, 0.0)]:
    mesh("Models/protective_wall_003.gem", x, z, yaw, 0.0100, 0.60)
    mesh("Models/protective_wall_003.gem", x + 2.1, z, yaw, 0.0100, 0.60)

lines.append("# --- emplacements --------------------------------------------------------")
mesh("Models/machine_gun_004.gem", -32.0, -35.0, 180.0, 0.0100, 0.60)
mesh("Models/machine_gun_005.gem", 34.0, -33.0, 190.0, 0.0100, 0.60)
mesh("Models/mortar_001.gem", -26.0, 32.0, 20.0, 0.0100, 0.60)

mesh("Models/observation_tower_001.gem", 40.0, 32.0, 315.0, 0.0100, 0.35)
mesh("Models/observation_tower_002.gem", -42.0, 28.0, 45.0, 0.0100, 0.35)

mesh("Models/building_001.gem", -16.0, 56.0, 10.0, 0.0100, 0.85)
mesh("Models/building_001.gem", 22.0, 58.0, 350.0, 0.0090, 0.85)

# ---------------------------------------------------------------- rocks and undergrowth
lines.append("# --- rocks and undergrowth -----------------------------------------------")
rocks = ["Models/rock_003.gem", "Models/rock_004.gem", "Models/rock_005.gem",
         "Models/rock_006.gem", "Models/rock_007.gem", "Models/rock_008.gem",
         "Models/rock_009.gem", "Models/rock_010.gem"]

for _ in range(26):
    angle = random.uniform(0, math.tau)
    radius = random.uniform(8.0, 96.0)
    mesh(random.choice(rocks), math.sin(angle) * radius, math.cos(angle) * radius,
         random.uniform(0, 360), random.uniform(0.010, 0.020), 0.60)

for _ in range(12):
    angle = random.uniform(0, math.tau)
    radius = random.uniform(12.0, 88.0)
    mesh("Models/stump.gem", math.sin(angle) * radius, math.cos(angle) * radius,
         random.uniform(0, 360), 0.0110, 0.60)

for _ in range(28):
    angle = random.uniform(0, math.tau)
    radius = random.uniform(6.0, 96.0)
    plant = random.choice(["Models/flower1.gem", "Models/flower4.gem", "Models/banana3.gem"])
    scale = 0.0110 if "flower" in plant else 0.0105
    mesh(plant, math.sin(angle) * radius, math.cos(angle) * radius,
         random.uniform(0, 360), scale, 0.50)

# ---------------------------------------------------------------- enemies
lines.append("")
lines.append("# --- soldiers ------------------------------------------------------------")
soldiers = ["Models/Soldier1.gem", "Models/Soldier2.gem", "Models/Soldier3.gem"]

enemy_spots = [
    (-13.0, -2.0, 170.0), (11.0, 2.0, 190.0), (-26.0, 15.0, 160.0),
    (24.0, 19.0, 200.0), (0.0, 32.0, 180.0), (-34.0, -22.0, 150.0),
    (32.0, -20.0, 210.0), (17.0, 42.0, 175.0),
]

for i, (x, z, yaw) in enumerate(enemy_spots):
    character(soldiers[i % len(soldiers)], x, z, yaw)

lines.append("")

with open(OUT, "w", encoding="utf-8", newline="\r\n") as f:
    f.write("\n".join(lines))

print("meshes:", sum(1 for l in lines if l.startswith("mesh")))
print("characters:", sum(1 for l in lines if l.startswith("character")))

models = {}
for line in lines:
    if line.startswith("mesh"):
        parts = line.split()
        models[parts[1]] = models.get(parts[1], 0) + 1

print("model files used:", len(models))
for name, count in sorted(models.items()):
    print(f"  {count:3d}  {name}")
