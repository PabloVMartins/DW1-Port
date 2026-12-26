#!/usr/bin/env python3
"""Updates the SHA-1 of a species in converter/species.json. usage: species_sha1.py <number> <folder with its approved files>"""
import hashlib, json, pathlib, sys
p = pathlib.Path(__file__).resolve().parent.parent / 'converter' / 'species.json'
species = json.loads(p.read_text())
for s in species:
    if s['number'] == int(sys.argv[1]):
        s['files'] = {n: hashlib.sha1((pathlib.Path(sys.argv[2]) / n).read_bytes()).hexdigest() for n in s['files']}
p.write_text(json.dumps(species, indent=2) + '\n')
