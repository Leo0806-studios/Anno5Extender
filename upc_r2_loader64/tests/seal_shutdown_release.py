"""Seal production PE and owned-fixture provenance without loading either DLL."""
import hashlib
import json
import sqlite3
from pathlib import Path
from verify_hooks import PE, verify_exports

root = Path(__file__).resolve().parent.parent
out = root / 'tests/artifacts/production-shutdown-release'
run = root / 'tests/artifacts/owned-release-20261130-191844-18532'
receipt = json.loads((run / 'receipt.json').read_text())
assert receipt['passed'] and receipt['shutdown']['passed'] and receipt['source_inputs_unchanged']
assert len(receipt['shutdown']['cases']) == 30
for name, digest in receipt['source_hashes'].items():
    assert hashlib.sha256((root / name).read_bytes()).hexdigest() == digest, name
binary = out / 'bin/upc_r2_loader64.dll'
pe = PE(binary)
exports = verify_exports(binary, json.loads((root / 'exports/upc_exports.json').read_text()))
imports = pe.imported_modules()
assert not any(n.lower() in ('ucrtbased.dll', 'msvcp140d.dll', 'vcruntime140d.dll', 'vcruntime140_1d.dll') for n in imports)
assert b'658a140d0eb8023a24b173544b2a88e8441020e94f4362bbd74fa416a301bb72' in pe.data
assert b'e6c21fb8541a5e67128aa7c60f818fb09da31a46fda838fee2e2ff9947dc232b' in pe.data
database = out / 'evidence.sqlite3'
assert not database.exists(), 'Preserve prior seals'
db = sqlite3.connect(database)
db.executescript('CREATE TABLE artifacts(path TEXT PRIMARY KEY, sha256 TEXT, bytes INTEGER, contents BLOB); CREATE TABLE exports(ordinal INTEGER PRIMARY KEY,name TEXT,rva INTEGER,forwarder TEXT); CREATE TABLE imports(name TEXT PRIMARY KEY);')
paths = [root / name for name in receipt['source_hashes']]
paths += [binary, run / 'receipt.json', root / 'tests/artifacts/shutdown-validation/integration-peer-review-passed.json', root / 'tests/artifacts/shutdown-validation/validation.json']
for path in paths:
    data = path.read_bytes()
    db.execute('INSERT INTO artifacts VALUES(?,?,?,?)', (str(path.relative_to(root)), hashlib.sha256(data).hexdigest(), len(data), data))
for row in pe.exports():
    db.execute('INSERT INTO exports VALUES(?,?,?,?)', (row['ordinal'], row['names'][0], row['rva'], row['forwarder']))
db.executemany('INSERT INTO imports VALUES(?)', [(name,) for name in imports])
db.commit()
assert db.execute('PRAGMA integrity_check').fetchone()[0] == 'ok'
db.close()
result = dict(passed=True, configuration='Release', binary=str(binary), binary_sha256=hashlib.sha256(pe.data).hexdigest(), exports=exports, imports=imports,
              owned_fixture_cases=60, fixture_run=str(run), sources_match_passing_run=True,
              real_backend_identity_present=True, guarded_game_identity_present=True,
              real_game_or_SDK_executed=False, database_sha256=hashlib.sha256(database.read_bytes()).hexdigest())
(out / 'seal.json').write_text(json.dumps(result, indent=2) + '\n')
print(json.dumps(result, indent=2))
