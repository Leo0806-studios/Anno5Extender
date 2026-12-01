"""Build isolated owned fixtures; never load the real SDK or launch/install Anno."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import time

HERE = Path(__file__).resolve().parent
PROJECT = HERE.parent
HOOK_EXPORTS = {'A5Proxy_RegisterHook': 102, 'A5Proxy_UnregisterHook': 103, 'A5Proxy_GetFunctionInfo': 104}
MODES = ('metadata','invalid','startup-zero','startup-nonzero','startup-reentrant',
         'startup-concurrent','startup-failed','startup-missing','no-hooks',
         'phase-order','stable-reuse','pre-post-only','duplicate','capacity','unregister-inflight',
         'self-unregister','register-during-call','register-inside-callback',
         'recursion','callback-throws','original-throws','concurrent',
         'module-lifetime','cold-update','backend-reentry','startup-late-register',
         'bad-hash','missing-backend','no-shutdown-on-uninit','no-shutdown-on-detach')


class PE:
    def __init__(self, path):
        self.data = Path(path).read_bytes()
        assert self.data[:2] == b'MZ'
        h = self.u32(0x3c)
        assert self.data[h:h+4] == b'PE\0\0' and self.u16(h+4) == 0x8664
        self.opt = h+24
        assert self.u16(self.opt) == 0x20b
        table = self.opt+self.u16(h+20)
        self.sections = []
        for i in range(self.u16(h+6)):
            s=table+i*40
            self.sections.append((self.u32(s+12),self.u32(s+16),self.u32(s+20),self.u32(s+36)))
    def u16(self,o): return struct.unpack_from('<H',self.data,o)[0]
    def u32(self,o): return struct.unpack_from('<I',self.data,o)[0]
    def directory(self,i): return struct.unpack_from('<II',self.data,self.opt+112+8*i)
    def offset(self,rva,size=1):
        for start,length,raw,_ in self.sections:
            if start <= rva and rva+size <= start+length: return raw+rva-start
        raise AssertionError('Unbacked RVA '+hex(rva))
    def text(self,rva):
        o=self.offset(rva); end=self.data.find(b'\0',o,min(len(self.data),o+4096)); assert end>=0
        return self.data[o:end].decode('ascii')
    def exports(self):
        rva,size=self.directory(0); o=self.offset(rva,40)
        base,count,names,functions,pointers,ordinals=struct.unpack_from('<IIIIII',self.data,o+16)
        assert count<=4096 and names<=4096
        aliases={}
        for i in range(names):
            name=self.text(self.u32(self.offset(pointers+4*i,4)))
            index=self.u16(self.offset(ordinals+2*i,2)); aliases.setdefault(index,[]).append(name)
        result=[]
        for i in range(count):
            address=self.u32(self.offset(functions+4*i,4))
            if not address: continue
            forwarded=rva<=address<rva+size
            executable=any(s<=address<s+n and flags&0x20000000 for s,n,_,flags in self.sections)
            result.append(dict(names=aliases.get(i,[]),ordinal=base+i,
                               rva=address,
                               forwarder=self.text(address) if forwarded else None,
                               executable=bool(executable)))
        return result
    def imported_modules(self):
        rva,_=self.directory(1)
        if not rva:return []
        result=[]
        for i in range(512):
            row=struct.unpack_from('<IIIII',self.data,self.offset(rva+20*i,20))
            if not any(row):return result
            result.append(self.text(row[3]))
        raise AssertionError('Import descriptor limit exceeded')


def verify_exports(binary,manifest):
    pe=PE(binary); actual=pe.exports()
    expected={e['name']:e['ordinal'] for e in manifest['exports']}; assert len(expected)==101
    expected.update(HOOK_EXPORTS); observed={}
    for row in actual:
        assert len(row['names'])==1,'Unexpected alias or ordinal-only export'
        name=row['names'][0]; observed[name]=row['ordinal']
        if name in ('UPC_Init','UPC_Update') or name in HOOK_EXPORTS:
            assert row['executable'] and row['forwarder'] is None,name
        else:assert row['forwarder']==manifest['backend_module']+'.'+name,name
    assert observed==expected,'Export names/ordinals differ from allowlist'
    assert len(actual)==104
    assert not any(n.lower()=='anno5extender.dll' for n in pe.imported_modules())
    return dict(exports=104,upc_exports=101,exact_forwarders=99,
                local_upc_exports=['UPC_Init','UPC_Update'],named_hook_exports=HOOK_EXPORTS)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--msbuild',type=Path)
    parser.add_argument('--binary',type=Path,help='PE-only check; this DLL is not loaded')
    parser.add_argument('--configuration',choices=('Debug','Release'),default='Debug')
    parser.add_argument('--shutdown',action='store_true',help='Also build/run owned native shutdown and lifecycle fixtures (Release)')
    parser.add_argument('--case',action='append',choices=MODES)
    args=parser.parse_args()
    manifest=json.loads((PROJECT/'exports/upc_exports.json').read_text(encoding='utf-8'))
    if args.binary:print(json.dumps(dict(passed=True,binary=str(args.binary),**verify_exports(args.binary,manifest))))
    if not args.msbuild:return
    artifacts=HERE/'artifacts'; artifacts.mkdir(exist_ok=True)
    run=artifacts/('owned-'+args.configuration.lower()+'-'+time.strftime('%Y%m%d-%H%M%S')+'-'+str(os.getpid()));run.mkdir(exist_ok=False)
    temp=run/'temp';temp.mkdir()
    env=dict(os.environ,TEMP=str(temp),TMP=str(temp));steps=[]
    source_paths=[p for p in PROJECT.iterdir() if p.is_file() and p.suffix in ('.cpp','.h','.def','.vcxproj')]
    source_paths += [p for p in HERE.iterdir() if p.is_file() and p.suffix in ('.cpp','.hpp','.py','.vcxproj','.asm')]
    source_paths += [p for p in (PROJECT/'vendor/minhook').rglob('*') if p.is_file()]
    source_paths += [PROJECT/'exports/upc_exports.json']
    source_snapshot=run/'source-snapshot';source_snapshot.mkdir()
    source_hashes={}
    for p in source_paths:
        raw=p.read_bytes();rel=p.relative_to(PROJECT)
        target=source_snapshot/rel;target.parent.mkdir(parents=True,exist_ok=True);target.write_bytes(raw)
        source_hashes[rel.as_posix()]=hashlib.sha256(raw).hexdigest()
    (source_snapshot/'manifest.json').write_text(json.dumps(source_hashes,indent=2)+'\n',encoding='utf-8')
    def execute(label,command,timeout=180,custom_env=None):
        start=time.monotonic()
        result=subprocess.run([str(v) for v in command],cwd=run,env=custom_env or env,
                              capture_output=True,timeout=timeout,creationflags=subprocess.CREATE_NO_WINDOW)
        log=result.stdout+result.stderr;(run/(label+'.log')).write_bytes(log)
        steps.append(dict(label=label,command=[str(v) for v in command],exit_code=result.returncode,
                          seconds=time.monotonic()-start,log_sha256=hashlib.sha256(log).hexdigest()))
        return result
    def build(label,project,**props):
        command=[args.msbuild,project,'/nologo','/verbosity:quiet','/p:Configuration='+args.configuration,
                 '/p:Platform=x64','/p:BuildProjectReferences=false',
                 '/p:VcpkgEnabled=false','/p:VcpkgEnableManifest=false']
        command += ['/p:'+k+'='+str(v) for k,v in props.items()]
        r=execute(label,command)
        if r.returncode:raise RuntimeError(label+'\n'+(r.stdout+r.stderr).decode(errors='replace'))
    try:
        definition=run/'backend.def'
        def target(name):return {'UPC_Init':'FixtureUpcInit','UPC_Update':'FixtureUpcUpdate','UPC_Uninit':'FixtureUpcUninit'}.get(name,'FixtureForward')
        definition.write_text('EXPORTS\n'+'\n'.join(e['name']+'='+target(e['name'])+' @'+str(e['ordinal']) for e in manifest['exports'])+'\n',encoding='utf-8')
        for kind,name in [('backend','upc_r2_loader64_anno_original'),('extender','Anno5Extender'),
                          ('callbacks','OwnedHookCallbacks'),('hook_fixture','OwnedHookFixture')]:
            props=dict(FixtureKind=kind,OutDir=str(run)+os.sep,IntDir=str(run/(kind+'-obj'))+os.sep,TargetName=name)
            if kind=='backend':props['FixtureDef']=definition
            build('build-'+kind,HERE/'Fixture.vcxproj',**props)
        backend_hash=hashlib.sha256((run/'upc_r2_loader64_anno_original.dll').read_bytes()).hexdigest()
        build('build-proxy',PROJECT/'upc_r2_loader64.vcxproj',AnnoProxyFixtureBuild='true',
              AnnoProxyFixtureBackendHash=backend_hash,OutDir=str(run)+os.sep,
              IntDir=str(run/'proxy-obj')+os.sep,TargetName='upc_r2_loader64')
        export_receipt=verify_exports(run/'upc_r2_loader64.dll',manifest)
        for mode in args.case or MODES:
            case=run/mode;case.mkdir()
            for name in ('upc_r2_loader64.dll','upc_r2_loader64_anno_original.dll',
                         'Anno5Extender.dll','OwnedHookCallbacks.dll','OwnedHookFixture.exe'):
                if (mode=='startup-missing' and name=='Anno5Extender.dll') or (mode=='missing-backend' and name=='upc_r2_loader64_anno_original.dll'):continue
                shutil.copy2(run/name,case/name)
            if mode=='bad-hash':
                with (case/'upc_r2_loader64_anno_original.dll').open('ab') as f:f.write(b'owned bad hash')
            case_env=dict(env,ANNO_FIXTURE_MODE=mode,ANNO_FIXTURE_INIT_RESULT='3' if mode=='startup-nonzero' else '0')
            r=execute('case-'+mode,[case/'OwnedHookFixture.exe',mode],timeout=30,custom_env=case_env)
            if mode in ('bad-hash','missing-backend','backend-reentry'):
                assert r.returncode != 0,mode+' accepted invalid backend'
                text=(case/'Anno5Extender.proxy.log').read_text(errors='replace')
                code={'bad-hash':'1306','missing-backend':'2','backend-reentry':'1131'}[mode]
                assert 'fatal_backend_error status='+code in text,mode
            elif r.returncode:raise RuntimeError(mode+'\n'+(r.stdout+r.stderr).decode(errors='replace'))
            if mode=='startup-failed':assert 'extender_init_finished status=5' in (case/'Anno5Extender.proxy.log').read_text(errors='replace')
            if mode=='startup-missing':assert 'extender_load_failed' in (case/'Anno5Extender.proxy.log').read_text(errors='replace')
            print('PASS',mode,flush=True)
        shutdown_receipt=None
        if args.shutdown:
            assert args.configuration=='Release','Native shutdown integration is validated in Release only'
            from verify_shutdown import run as run_shutdown
            shutdown_receipt=run_shutdown(run,build,execute,env)
        assert all(hashlib.sha256((PROJECT/name).read_bytes()).hexdigest()==value for name,value in source_hashes.items()),'Source changed during owned build/test run'
        receipt=dict(passed=True,steps=steps,exports=export_receipt,backend_sha256=backend_hash,
                     real_SDK_loaded=False,game_launched=False,installed_files_changed=False,
                     fixture_backend_hash_override=True,normal_build_hash_modified=False,
                     source_hashes=source_hashes,source_inputs_unchanged=True,shutdown=shutdown_receipt)
    except Exception as e:
        receipt=dict(passed=False,steps=steps,error=str(e),real_SDK_loaded=False,
                     game_launched=False,installed_files_changed=False)
        raise
    finally:
        receipt['fixture_directory']=str(run)
        receipt['configuration']=args.configuration
        (run/'receipt.json').write_text(json.dumps(receipt,indent=2)+'\n',encoding='utf-8')
        print('Fixture artifacts:',run,flush=True)


if __name__=='__main__':main()
