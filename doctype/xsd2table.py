#!/usr/bin/env python3
"""Prints the table of a schema for a document type that is a SCHEMADOC.

    python3 doctype/xsd2table.py SCHEMA.xsd [OTHER.xsd ...]

This is only needed to make a new document type, or if its schema changes. Put
what it prints into the .cxx file of the type, such as doctype/taxon.cxx.

An element is INLINE if it can be in the middle of a text and has text in it
itself, EMPTY if it can have nothing in it, TEXT if it has text in it, and
otherwise GROUP. If several elements have one name, the first of INLINE, TEXT,
GROUP and EMPTY counts that is true for one of them.
"""

import sys
import xml.etree.ElementTree as ET

XS = "{http://www.w3.org/2001/XMLSchema}"
CONTENT = ("sequence", "choice", "all", "group", "complexContent",
           "simpleContent", "any")


def local(name):
    """A name without its prefix."""
    return name.split(":")[-1]


def main():
    """Reads the schemas and prints the table."""
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    types, elements, attributes, inside_text = {}, [], [], set()
    roots = [ET.parse(name).getroot() for name in sys.argv[1:]]
    for root in roots:
        for node in root:
            if node.tag in (XS + "complexType", XS + "simpleType"):
                types[node.get("name")] = node

    def own(node, tag):
        """The nodes in this element or type, but not in elements in it."""
        for child in node:
            if child.tag == XS + tag:
                yield child
            if child.tag != XS + "element":
                yield from own(child, tag)

    def bases(kind):
        """The type and those it extends."""
        seen = []
        while kind is not None and kind not in seen:
            seen.append(kind)
            kind = next((types.get(local(x.get("base", "")))
                         for x in own(kind, "extension")), None)
        return seen

    for root in roots:
        for node in root.iter(XS + "element"):
            name = node.get("name")
            if not name:
                continue
            kind = node.find(XS + "complexType")
            named = local(node.get("type", ""))
            if kind is None:
                kind = types.get(named)
            if kind is None or kind.tag == XS + "simpleType":
                elements.append((name, "TEXT"))
                continue
            chain = bases(kind)
            mixed = any(x.get("mixed") == "true" for x in chain)
            simple = any(True for x in chain for _ in own(x, "simpleContent"))
            content = any(child.tag == XS + tag for x in chain for child in x
                          for tag in CONTENT)
            elements.append((name, "TEXT" if mixed or simple else
                             "GROUP" if content else "EMPTY"))
            for x in chain:
                for attribute in own(x, "attribute"):
                    if attribute.get("use") != "prohibited":
                        attributes.append((name, local(
                            attribute.get("name") or attribute.get("ref"))))
                if mixed:
                    for child in own(x, "element"):
                        inside_text.add(local(child.get("ref") or
                                              child.get("name")))

    order = ("INLINE", "TEXT", "GROUP", "EMPTY")
    kinds = {}
    for name, kind in elements:
        if kind == "TEXT" and name in inside_text:
            kind = "INLINE"
        if name not in kinds or order.index(kind) < order.index(kinds[name]):
            kinds[name] = kind
    print("static const SCHEMADOC::SCHEMA Schema = {\n  {")
    for name in sorted(kinds):
        print('    { "%s", SCHEMADOC::%s },' % (name, kinds[name]))
    print("  },\n  {")
    for pair in sorted(set(attributes)):
        print('    { "%s", "%s" },' % pair)
    print("  }\n};")


main()
