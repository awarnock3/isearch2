#!/usr/bin/env python3
"""Make random queries for compare.py for the numbers, dates and areas of a database.

Usage: random_values.py NUMBER SEED DB [WORD...] > QUERYFILE

Reads the fields and their values from DB.dfd and DB.NNN. The queries are
values, signs, ranges and areas, right and wrong ones, alone or together with
each other and with the WORDs.
"""
import random, shlex, struct, sys

number, seed, db, words = int(sys.argv[1]), int(sys.argv[2]), sys.argv[3], sys.argv[4:]
random.seed(seed)
SIZES = {"NUM": 1, "COMPUTED": 1, "RANGE": 2, "DATE": 2, "DATE-RANGE": 2, "GPOLY": 4}
lines = iter(open(db + ".dfd", encoding="latin-1").read().split("\n"))
fields = []
for _ in range(int(next(lines))):
    file, count = next(lines), int(next(lines))
    attributes = {}
    for _ in range(count):
        next(lines)
        kind = next(lines)
        attributes[kind.strip()] = next(lines)
    size = SIZES.get(attributes.get("8", "").upper())
    if size:
        data = open("%s.%03d" % (db, int(file)), "rb").read()
        values = [v[1:] for v in struct.iter_unpack("=Q%dd" % size, data)]
        if values:
            fields.append((attributes["1"], attributes["8"].upper(), values))
if not fields:
    sys.exit("%s has no numbers, dates or areas" % db)

def date():
    if random.random() < .2:
        return random.choice(["today", "now", "present", "1985-13", "1985-02-32", "85", "x", "1985-02-03T10:00", "1985*", ""])
    values = random.choice([f for f in fields if f[1].startswith("DATE")] or fields)[2]
    digits = "%d" % random.choice(random.choice(values))
    if len(digits) != 8:
        digits = "%d" % random.randint(1950, 2030) + "%02d%02d" % (random.randint(1, 12), random.randint(1, 31))
    digits = digits[:random.choice([4, 6, 8])]
    dash = random.choice(["-", "-", ""])
    return dash.join(x for x in (digits[:4], digits[4:6], digits[6:]) if x)

def plain(values):
    if random.random() < .1:
        return random.choice(["x", "7x", "1e3", "0x10", "inf", "nan", "+5", ".5", "-0", "7*", ""])
    value = random.choice(random.choice(values)) + random.choice([0, 0, 0, 1, -0.5, random.random()])
    return random.choice(["%.12g", "%.1f"]) % value

def area():
    values = [v for f in fields if f[1] == "GPOLY" for v in f[2]]
    if values and random.random() < .6:
        west, north, east, south = [x + random.choice([0, 0, 1, -1, random.random()]) for x in random.choice(values)]
    else:
        south, west = random.randint(-90, 85), random.randint(-200, 200)
        north, east = south + random.randint(-2, 40), west + random.randint(-20, 120)
    comma = random.choice([" ", " ", ",", ", "])
    return comma.join("%.10g" % x for x in (north, south, west, east)[:random.choice([4] * 15 + [3])])

def term():
    r = random.random()
    if words and r < .15:
        return random.choice(words)
    if r < .3:
        out = random.choice(["", "", "BOUNDING/", random.choice(fields)[0] + "/"]) + "RECT{%s}" % area()
    else:
        name, kind, values = random.choice(fields)
        name = random.choice([name, name.lower()])
        if kind == "GPOLY":
            out = name + "/" + random.choice(["RECT{%s}", "Rect{%s}", '"%s"']) % area()
        else:
            one = date if kind.startswith("DATE") else lambda: plain(values)
            r = random.random()
            if r < .6:
                out = random.choice(["", "", "<", "<=", ">", ">=", "="]) + one()
            else:
                a, b = random.choice([(one(), one()), (one(), ""), ("", one())])
                out = a + random.choice(["..", "..", ".." if kind == "NUM" else "/"]) + b
            out = name + "/" + random.choice([out, out, '"%s"' % out])
    return out + (":%d" % random.choice([-1, 0, 2, 5]) if random.random() < .1 else "")

for _ in range(number):
    r = random.random()
    if r < .4:
        print(shlex.quote(term()))
    elif r < .5:
        print("-and " + shlex.quote(term() + " " + term()))
    else:
        out = term()
        for _ in range(random.randint(1, 3)):
            other = term()
            if random.random() < .2:
                other = "(" + other + " or " + term() + ")"
            out += random.choice([" and ", " or ", " andnot ", " and ", " near/3 " if random.random() < .3 else " "]) + other
        print("-infix " + shlex.quote(out))
