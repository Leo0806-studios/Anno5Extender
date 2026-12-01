"""Owned raw-machine hook and core-shutdown fixtures; no game/real SDK execution."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct

from verify_hooks import PE

HERE=Path(__file__).resolve().parent
MODES=(
    'native-forward','native-wrong-caller','native-once','native-reentry',
    'native-close','native-close-from-notify','native-close-busy','native-unwind',
    'native-notify-failure','native-pin',
    'guard-hash','guard-bytes','guard-adjacent','guard-caller','guard-pdata',
    'guard-unwind','guard-self-modified',
    'core-before-init','core-init-in-progress','core-success','core-failed-init',
    'core-missing-export','core-failure','core-busy','core-reentry','core-sdk-scope',
    'core-drain','core-drain-busy','core-no-module','core-native-before-original')


def make_profile(binary,destination):
    pe=PE(binary)
    exports={name:row['rva'] for row in pe.exports() for name in row['names']}
    target=exports['OwnedReleaseTarget']; end=exports['OwnedReleaseTargetEnd']
    normal_return=exports['OwnedAllowedReturn']; caller=normal_return-5
    assert 5<=end-target<=4096
    code=pe.data[pe.offset(target-16,end-target+32):pe.offset(target-16,end-target+32)+end-target+32]
    assert code[16:21]==bytes.fromhex('48895c2410')
    caller_bytes=pe.data[pe.offset(caller,5):pe.offset(caller,5)+5]
    assert caller_bytes[0]==0xe8
    assert normal_return+struct.unpack_from('<i',caller_bytes,1)[0]==target,'Owned caller must reach exact target, not an ILT thunk'
    directory,size=pe.directory(3);found=[]
    for i in range(0,size,12):
        offset=pe.offset(directory+i,12); begin,finish,unwind=struct.unpack_from('<III',pe.data,offset)
        if begin<=target<finish:found.append((begin,finish,unwind,directory+i,pe.data[offset:offset+12]))
    assert len(found)==1
    begin,finish,unwind,pdata_rva,pdata=found[0]
    assert begin==target and finish==end,'Owned target range must exactly match PE exception entry'
    uo=pe.offset(unwind,4);head=pe.data[uo:uo+4];assert head[0]&7==1
    length=(4+2*head[2]+3)&~3
    flags=head[0]>>3
    if flags&4:length+=12
    elif flags&3:length+=4
    assert length<=128
    unwind_bytes=pe.data[pe.offset(unwind,length):pe.offset(unwind,length)+length]
    digest=hashlib.sha256(pe.data).hexdigest()
    header=struct.pack('<9I65s',0x53483541,target,end-target,normal_return,caller,5,pdata_rva,unwind,length,digest.encode()+b'\0')
    destination.write_bytes(header+code+caller_bytes+pdata+unwind_bytes)
    receipt=dict(executable_sha256=digest,target_rva=hex(target),body_size=end-target,
                 normal_return_rva=hex(normal_return),caller_window_rva=hex(caller),
                 pdata_rva=hex(pdata_rva),unwind_rva=hex(unwind),unwind_bytes=length,
                 first_instruction='48895c2410',profile_sha256=hashlib.sha256(destination.read_bytes()).hexdigest())
    destination.with_suffix('.json').write_text(json.dumps(receipt,indent=2)+'\n',encoding='utf-8')
    return receipt


def run(parent,build,execute,environment):
    folder=parent/'shutdown';folder.mkdir()
    definition=folder/'host.def'
    definition.write_text('EXPORTS\nOwnedReleaseTarget\nOwnedReleaseTargetEnd\nOwnedAllowedCall\nOwnedAllowedReturn\nOwnedWrongCall\n',encoding='utf-8')
    build('build-shutdown-host',HERE/'Fixture.vcxproj',FixtureKind='shutdown_host',
          FixtureExtraDefines='ANNO_PROXY_SHUTDOWN_FIXTURE',FixtureDef=definition,
          OutDir=str(folder)+os.sep,IntDir=str(folder/'host-obj')+os.sep,
          TargetName='OwnedShutdownFixture')
    build('build-shutdown-adapter',HERE/'Fixture.vcxproj',FixtureKind='shutdown_adapter',
          FixtureExtraDefines='ANNO_PROXY_SHUTDOWN_FIXTURE',
          OutDir=str(folder)+os.sep,IntDir=str(folder/'adapter-obj')+os.sep,
          TargetName='OwnedShutdownHook')
    build('build-core-without-shutdown',HERE/'Fixture.vcxproj',FixtureKind='extender',
          FixtureExtraDefines='ANNO_FIXTURE_NO_SHUTDOWN',
          OutDir=str(folder)+os.sep,IntDir=str(folder/'missing-core-obj')+os.sep,
          TargetName='OwnedCoreWithoutShutdown')
    profile=folder/'owned-native-profile.bin'
    profile_receipt=make_profile(folder/'OwnedShutdownFixture.exe',profile)
    passed=[]
    for mode in MODES:
        case=folder/mode;case.mkdir()
        for name in ('OwnedShutdownFixture.exe','OwnedShutdownHook.dll','owned-native-profile.bin'):
            shutil.copy2(folder/name,case/name)
        core=folder/'OwnedCoreWithoutShutdown.dll' if mode=='core-missing-export' else parent/'Anno5Extender.dll'
        shutil.copy2(core,case/'Anno5Extender.dll')
        env=dict(environment,ANNO_FIXTURE_MODE=mode)
        result=execute('case-'+mode,[case/'OwnedShutdownFixture.exe',mode,case/'owned-native-profile.bin'],timeout=30,custom_env=env)
        if result.returncode:
            raise RuntimeError(mode+'\n'+(result.stdout+result.stderr).decode(errors='replace'))
        passed.append(mode);print('PASS',mode,flush=True)
    artifacts={name:hashlib.sha256((folder/name).read_bytes()).hexdigest() for name in
               ('OwnedShutdownFixture.exe','OwnedShutdownHook.dll','OwnedCoreWithoutShutdown.dll','owned-native-profile.bin')}
    return dict(passed=True,cases=passed,profile=profile_receipt,artifacts=artifacts,
                real_game_or_SDK_access=False,production_fixture_exports_added=False,
                scope='Actual MinHook in owned host/DLL plus exact Loader/Registry source with owned core module')
