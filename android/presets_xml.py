#!/usr/bin/env python3
"""Les noms des voitures de l'application, en ressources Android : l'anglais de presets/presets.json, le français de `frPresets` (le site).

Usage : presets_xml.py <racine du dépôt> <dossier de ressources à écrire>
Un préréglage sans nom français arrête tout : mieux vaut une construction refusée qu'une liste décalée.
"""
import json
import re
import sys
from pathlib import Path
from xml.sax.saxutils import escape


def french_names(root: Path) -> dict[str, str]:
    source = (root / "web/src/lib/locales/fr.ts").read_text(encoding="utf-8")
    table = source[source.index("export const frPresets") :]
    entry = re.compile(r"""^\s+(\w+): \{ name: (?:'((?:[^'\\]|\\.)*)'|"((?:[^"\\]|\\.)*)"),""", re.M)
    return {m[1]: re.sub(r"\\(.)", r"\1", m[2] if m[2] is not None else m[3]) for m in entry.finditer(table)}


def array(name: str, items: list[str]) -> str:
    # Une apostrophe ou un guillemet nus se perdent dans une ressource, et « @ » ou « ? » en tête y désignent autre chose.
    texts = [escape(re.sub(r"""(['"\\])""", r"\\\1", item)) for item in items]
    texts = ["\\" + t if t[:1] in "@?" else t for t in texts]
    lines = "\n".join(f"        <item>{t}</item>" for t in texts)
    return f'    <string-array name="{name}">\n{lines}\n    </string-array>\n'


def write(path: Path, body: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(f'<?xml version="1.0" encoding="utf-8"?>\n<resources>\n{body}</resources>\n', encoding="utf-8")


def main() -> None:
    root, out = Path(sys.argv[1]), Path(sys.argv[2])
    presets = json.loads((root / "presets/presets.json").read_text(encoding="utf-8"))
    french = french_names(root)
    missing = [p["id"] for p in presets if p["id"] not in french]
    if missing:
        sys.exit(f"sans nom français dans web/src/lib/locales/fr.ts : {', '.join(missing)}")
    write(out / "values/presets.xml", array("preset_ids", [p["id"] for p in presets]) + array("preset_names", [p["name"] for p in presets]))
    write(out / "values-fr/presets.xml", array("preset_names", [french[p["id"]] for p in presets]))


if __name__ == "__main__":
    main()
