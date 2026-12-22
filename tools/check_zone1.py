"""Checks that the Asset Processor made every asset the first zone needs. Run: python check_zone1.py <game folder>"""
import json, sqlite3, sys, uuid
from pathlib import Path

game = Path(sys.argv[1])
base = sqlite3.connect(f'file:{(game / "Cache" / "assetdb.sqlite").as_posix()}?mode=ro', uri=True)
rows = base.execute('SELECT s.SourceGuid, s.SourceName, p.SubID, p.ProductName FROM Products p JOIN Jobs j ON j.JobID = p.JobPK '
                    'JOIN Sources s ON s.SourceID = j.SourcePK').fetchall()
products = {}
for guid, source, sub_id, product in rows:
    products.setdefault(uuid.UUID(bytes=bytes(guid)), {})[sub_id & 0xFFFFFFFF] = (source, product)

bad = 0
wanted = json.loads((game / 'Zones/Zone1/references.json').read_text())
for r in wanted:
    found = products.get(uuid.UUID(r['guid']), {})
    if r['subId'] & 0xFFFFFFFF not in found:
        bad += 1
        print('MISSING', r['source'], r['subId'], 'made instead:', [(k, v[1]) for k, v in found.items()][:8])
level = [v for made in products.values() for v in made.items() if v[1][0].lower() == 'levels/steppe1/steppe1.prefab']
print('level:', level or 'MISSING')
print(len(wanted) - bad, 'of', len(wanted), 'assets are ready')
sys.exit(bool(bad or not level))
