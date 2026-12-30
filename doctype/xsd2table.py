#!/usr/bin/env python3
"""Prints the table of a schema for a document type that is a SCHEMADOC.

    python3 doctype/xsd2table.py [-v] SCHEMA.xsd [OTHER.xsd ...]

This is only needed to make a new document type, or if its schema changes. Put
what it prints into the .cxx file of the type, such as doctype/taxon.cxx. Name
all files of the schema; it does not look for those that they include.

An element is INLINE if it can be in the middle of a text and has text in it
itself, EMPTY if it can have nothing in it, TEXT if it has text in it, and
otherwise GROUP. If several elements have one name, the first of INLINE, TEXT,
GROUP and EMPTY counts that is true for one of them.

With -v, an element with text whose name begins with a capital is a VALUE: only
the value of the element around it. That is so in the schemas of ISO and GML,
as in <title><CharacterString>...</CharacterString></title>. Then there are also
lists of the elements that have a NUMBER or a DATE in them.
"""

import sys
import textwrap
import xml.etree.ElementTree as ET

XS = "{http://www.w3.org/2001/XMLSchema}"
CONTENT = ("sequence", "choice", "all", "group", "complexContent",
           "simpleContent", "any")


NUMBERS = {"decimal", "double", "float", "integer", "int", "long", "short",
           "nonNegativeInteger", "positiveInteger"}
DATES = {"date", "dateTime", "gYearMonth", "gYear"}


def local(name):
    """A name without its prefix."""
    return name.split(":")[-1]


def show(title, names, end):
    """Prints the names as a string in C++."""
    lines = textwrap.wrap(" ".join(sorted(names)), 74, break_long_words=False,
                          break_on_hyphens=False) or [""]
    print("  // " + title)
    print("\n".join('  "%s "' % x for x in lines[:-1]) +
          ("\n" if len(lines) > 1 else "") + '  "%s"%s' % (lines[-1], end))


def main():
    """Reads the schemas and prints the table."""
    names = [name for name in sys.argv[1:] if name != "-v"]
    values = "-v" in sys.argv
    if not names:
        sys.exit(__doc__)
    types, elements, attributes, inside_text = {}, [], set(), set()
    roots = [ET.parse(name).getroot() for name in names]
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

    def simple_class(name, seen=()):
        """NUMBER or DATE, if that is what a type of a value is."""
        name = local(name or "")
        if name in types and name not in seen:
            seen += (name,)
            node = types[name]
            parts = [x.get("base") for tag in ("restriction", "extension")
                     for x in own(node, tag)]
            for union in own(node, "union"):
                parts += union.get("memberTypes", "").split()
            found = {simple_class(x, seen) for x in parts if x}
            # A position in time can also be the name of an era.
            return ("DATE" if "DATE" in found else
                    "NUMBER" if found == {"NUMBER"} else "OTHER")
        return ("NUMBER" if name in NUMBERS else
                "DATE" if name in DATES else "OTHER")

    def value_class(node):
        """The same for an element with a value or with a type of a value in
        it, and None for one with other elements."""
        kind = node.find(XS + "complexType")
        if kind is None:
            kind = types.get(local(node.get("type", "")))
        if kind is None or kind.tag == XS + "simpleType":
            return simple_class(node.get("type"))
        chain = bases(kind)
        if any(True for x in chain for _ in own(x, "simpleContent")):
            return simple_class(node.get("type"))
        inside = [local(x.get("ref") or "") for y in chain
                  for x in own(y, "element")]
        if not inside or any(x not in tops or not x[0].isupper()
                             for x in inside):
            return None
        found = {value_class(tops[x]) for x in inside}
        if found <= {None}:
            return None
        return found.pop() if len(found) == 1 else "OTHER"

    tops = {node.get("name"): node for root in roots
            for node in root.findall(XS + "element")}
    classes = {}

    # Attributes in a group are those that many elements have.
    for root in roots:
        for group in root.findall(XS + "attributeGroup"):
            for attribute in own(group, "attribute"):
                attributes.add("*@" + local(attribute.get("name") or
                                            attribute.get("ref")))
        for node in root.iter(XS + "element"):
            name = node.get("name")
            if not name:
                continue
            classes.setdefault(name, set()).add(value_class(node))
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
                        attributes.add(name + "@" + local(
                            attribute.get("name") or attribute.get("ref")))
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
    if values:
        for name in kinds:
            if kinds[name] == "TEXT" and name[0].isupper():
                kinds[name] = "VALUE"
    shared = {x[1:] for x in attributes if x[0] == "*"}
    attributes = {x for x in attributes
                  if x[0] == "*" or x[x.index("@"):] not in shared}
    print("static const SCHEMADOC::SCHEMA Schema = {")
    for kind in ("GROUP", "TEXT", "INLINE", "VALUE", "EMPTY"):
        show(kind, [x for x in kinds if kinds[x] == kind], ",")
    show("Attributes", attributes, "," if values else "")
    if values:
        for kind in ("NUMBER", "DATE"):
            show(kind, [x for x in kinds if kinds[x] != "VALUE" and
                        classes[x] - {None} == {kind}],
                 "," if kind == "NUMBER" else "")
    print("};")


main()
