#!/usr/bin/env python3
"""Make random queries for compare.py out of the words of some documents.

Usage: random_queries.py NUMBER SEED FIELDS FILE... > QUERYFILE

FIELDS is a list such as TITLE,BODY, or "" for none. Words, phrases, word
beginnings, weights, NEAR, nested parentheses, and now and then a mistake.
Put "-syn " before each line to test synonyms: sed "s/^/-syn /"
"""
import random, re, shlex, sys

number, seed, fields = int(sys.argv[1]), int(sys.argv[2]), sys.argv[3].split(",")
random.seed(seed)
fields = [f for f in fields if f]
texts = []
for name in sys.argv[4:]:
    data = open(name, "rb").read()
    try:
        text = data.decode("utf-8")
    except UnicodeDecodeError:
        text = data.decode("cp1252", "replace")
    text = re.sub(r"<[^>]*>", " ", text)
    words = re.findall(r"[^\W_][\w'’.,/-]*", text)
    if len(words) > 4:
        texts.append(words)

def word():
    w = random.choice(random.choice(texts))
    if random.random() < .8:
        w = re.split(r"['’.,/-]", w)[0]
    if random.random() < .1:
        w = w.upper()
    return w

def term(plain=False):
    r = random.random()
    if r < .2:
        t = random.choice(texts)
        at = random.randrange(len(t) - 3)
        out = '"' + " ".join(t[at:at + random.randint(1, 4)]) + ('*' if random.random() < .1 else "") + '"'
    elif r < .35:
        w = word()
        out = w[:random.randint(1, len(w))] + "*"
    else:
        out = word()
    if fields and random.random() < .2:
        out = random.choice(fields) + "/" + out
    if not plain and random.random() < .1:
        out += ":" + str(random.choice([-2, -1, 0, 2, 5]))
    return out

def infix(depth):
    out = []
    for i in range(random.randint(1, 4)):
        if i and random.random() < .8:
            out.append(random.choice(["and", "or", "andnot", "and not", "&&", "||", "&!", "OR"]))
        r = random.random()
        if depth and r < .3:
            out.append("(" + infix(depth - 1) + ")")
        elif r < .45:
            out.append("(" + term(True) + random.choice([" near ", " near/3 ", " NEAR/0 "]) + term(True) + ")")
        else:
            out.append(term())
    if random.random() < .03:
        out.insert(random.randrange(len(out) + 1), random.choice(["(", ")", "and", "!", "near", "title/"]))
    return " ".join(out)

for _ in range(number):
    r = random.random()
    if r < .25:
        print(shlex.quote(" ".join(term() for _ in range(random.randint(1, 3)))))
    elif r < .4:
        print("-and " + shlex.quote(" ".join(term() for _ in range(random.randint(2, 3)))))
    elif r < .5:
        print("-rpn " + shlex.quote(" ".join([term(), term(), random.choice(["and", "or", "andnot", "near/4", ""])])))
    else:
        print("-infix " + shlex.quote(infix(2)))
