"""Preserve this project's tested sources, owned fixtures and normal builds."""
from pathlib import Path
import hashlib
import json
import sqlite3
import zlib

ROOT = Path(__file__).resolve().parents[1]
ARTIFACTS = ROOT/'tests/artifacts'
DEBUG = ARTIFACTS/'owned-20261130-183038-7000'
RELEASE = ARTIFACTS/'owned-release-20261130-183402-46460'
OUT = ARTIFACTS/'release-seal-20261130'

def sha(raw): return hashlib.sha256(raw).hexdigest()

def main():
    OUT.mkdir(exist_ok=False)
    database = OUT/'evidence.sqlite3'
    db = sqlite3.connect(database)
    db.executescript('''
        CREATE TABLE payloads(sha256 TEXT PRIMARY KEY,bytes INTEGER,codec TEXT,raw BLOB);
        CREATE TABLE artifacts(path TEXT PRIMARY KEY,sha256 TEXT,role TEXT);
        CREATE TABLE metadata(key TEXT PRIMARY KEY,value_json TEXT);
    ''')
    def keep(p, role):
        p=p.resolve();relative=p.relative_to(ROOT).as_posix();raw=p.read_bytes();digest=sha(raw)
        db.execute('INSERT OR IGNORE INTO payloads VALUES(?,?,?,?)',
                   (digest,len(raw),'zlib',zlib.compress(raw)))
        db.execute('INSERT OR IGNORE INTO artifacts VALUES(?,?,?)',(relative,digest,role))
        return digest

    manifests=[]
    for run in (DEBUG, RELEASE):
        receipt=json.loads((run/'receipt.json').read_text(encoding='utf-8'))
        assert receipt['passed']
        cases=[r for r in receipt['steps'] if r['label'].startswith('case-')]
        assert len(cases)==28
        manifests.append(dict(configuration=receipt.get('configuration','Debug'),
                              scenario_runs=len(cases),receipt=keep(run/'receipt.json','passing owned suite')))
        for p in sorted(run.glob('*.log')):keep(p,'owned build/case log')
        for name in ('upc_r2_loader64.dll','upc_r2_loader64_anno_original.dll',
                     'Anno5Extender.dll','OwnedHookCallbacks.dll','OwnedHookFixture.exe'):
            keep(run/name,'owned fixture image; never the real SDK')
    snapshot=json.loads((RELEASE/'source-snapshot/manifest.json').read_text(encoding='utf-8'))
    for relative,expected in snapshot.items():
        assert keep(ROOT/relative,'source matching Release fixture run')==expected, relative
        keep(RELEASE/'source-snapshot'/relative,'exact compiled source snapshot')
    for name in ('README.md','upc_r2_loader64.vcxproj.filters','tests/seal_release.py'):
        keep(ROOT/name,'current project documentation/tooling')
    for name in ('dllmain.cpp','Loader.h'):
        assert (ROOT/name).read_bytes()==(ARTIFACTS/'core-before-20261130'/name).read_bytes()
        keep(ARTIFACTS/'core-before-20261130'/name,'unchanged bootstrap comparison')
    for config in ('production-debug','production-release'):
        folder=ARTIFACTS/config
        for name in ('upc_r2_loader64.dll','upc_r2_loader64.lib'):
            keep(folder/'bin'/name,'normal build; production backend identity')
        for p in folder.glob('*.log'):keep(p,'normal build log, including retained first failure')
    for p in (ARTIFACTS/'unwind-fix-01').glob('*.json'):keep(p,'unwind compiler comparison')
    for p in (ARTIFACTS/'unwind-fix-01').glob('*.txt'):keep(p,'unwind metadata comparison')
    failed=ARTIFACTS/'owned-20261130-182520-26604'
    for name in ('receipt.json','case-original-throws.log','proxy-obj/UpcUpdate.obj'):
        keep(failed/name,'retained pre-fix exception-cleanup failure')
    for name in ('README.md','validation.json','evidence.sqlite3','capture.py'):
        keep(ARTIFACTS/'shutdown-research'/name,'static shutdown seam evidence; no installed hook')
    result=dict(passed=True,owned_suites=manifests,total_scenario_runs=56,
        native_test_sources_match_release_snapshot=True,init_source_unchanged=True,
        implementation_scope='upc_r2_loader64 project only',
        production_backend_identity_changed=False,installed=False,game_launched=False,
        real_sdk_loaded=False,network_requests=False,
        runtime_configuration='Release; address-library game objects require release STL layouts',
        shutdown_hook_installed=False)
    db.executemany('INSERT INTO metadata VALUES(?,?)',((k,json.dumps(v))for k,v in result.items()))
    for digest,size,codec,payload in db.execute('SELECT * FROM payloads'):
        raw=zlib.decompress(payload);assert len(raw)==size and sha(raw)==digest
    assert db.execute('PRAGMA integrity_check').fetchone()[0]=='ok'
    result['artifact_count']=db.execute('SELECT count(*) FROM artifacts').fetchone()[0]
    db.commit();db.close();result['database_sha256']=sha(database.read_bytes())
    (OUT/'receipt.json').write_text(json.dumps(result,indent=2)+'\n',encoding='utf-8')
    print(json.dumps(result))

if __name__=='__main__':main()
