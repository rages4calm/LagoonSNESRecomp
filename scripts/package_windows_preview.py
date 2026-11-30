"""Stage the reviewed playable Windows package, with no ROM/private game data.

Explicit runtime inputs only. Never recursively copy a developer build or SDK.
Output must be fresh. Audit and clean-unpacked test before publishing a ZIP.
"""
from __future__ import annotations
import argparse,hashlib,json,os
from pathlib import Path
import shutil,subprocess
import re

ROOT=Path(__file__).resolve().parents[1]
def digest(path:Path)->str: return hashlib.sha256(path.read_bytes()).hexdigest()


TEXT_HASH_POLICY='utf8-crlf-to-lf-only-v1'


def dependency_source_matches(path:Path,raw_sha256:str,canonical_sha256:str|None,
                              policy:str|None)->bool:
    """Admit reviewed raw bytes or their explicitly pinned text checkout form.

    UTF-8 validity is checked before the only allowed transformation: CRLF to
    LF. Spaces, lone CR bytes and Unicode encodings are otherwise unchanged.
    """
    data=path.read_bytes()
    if hashlib.sha256(data).hexdigest()==raw_sha256:return True
    if policy!=TEXT_HASH_POLICY or not isinstance(canonical_sha256,str):return False
    try:data.decode('utf-8',errors='strict')
    except UnicodeDecodeError:return False
    return hashlib.sha256(data.replace(b'\r\n',b'\n')).hexdigest()==canonical_sha256


def validate_build_metadata(metadata:dict,game:Path,manifest_sha:str,patch_sha:str,
                            version:str,system:str,require_native:bool=False)->None:
    """Require the CMake identity for this binary before admitting release inputs.

    The native booleans describe the compiled default, not a launcher environment
    override. Literal booleans prevent values such as 1 or "true" qualifying.
    """
    if (not isinstance(metadata,dict) or type(metadata.get('format_version')) is not int
            or metadata['format_version']!=1 or metadata.get('playable') is not True
            or metadata.get('system')!=system or metadata.get('executable')!=game.name
            or metadata.get('generated_manifest_sha256')!=manifest_sha
            or metadata.get('framework_patch_sha256')!=patch_sha
            or metadata.get('version')!=version):
        raise ValueError('Build metadata does not qualify this as the current playable target; setup hosts cannot be packaged')
    if require_native and (metadata.get('native_cpu') is not True or
                           metadata.get('native_only_default') is not True):
        raise ValueError('Native release requires compiled native CPU execution and strict native-only defaults')


def reviewed_soundtrack_inputs(directory:Path)->list[Path]:
    """Admit exactly the complete album described by its reviewed import hashes."""
    pack_path=directory/'pack.json'
    metadata=json.loads(pack_path.read_text(encoding='utf-8'))
    rows=metadata.get('tracks',[])
    expected={f'lagoon-x68000-{n}.pcm' for n in range(1,41)}
    if not isinstance(rows,list) or len(rows)!=40 or any(not isinstance(row,dict) for row in rows):
        raise ValueError('Expected the reviewed complete 40-track X68000 album')
    recorded={row.get('pcm_file',row.get('file','')):row for row in rows}
    if set(recorded)!=expected or {p.name for p in directory.glob('lagoon-x68000-*.pcm')}!=expected:
        raise ValueError('Soundtrack import must identify exactly the 40 approved track files')
    for name in sorted(expected):
        source=directory/name;row=recorded[name]
        if not source.is_file() or source.is_symlink() or digest(source) not in (row.get('pcm_sha256'),row.get('sha256')):
            raise ValueError('Soundtrack track missing from reviewed import hashes: '+name)
    files=[directory/'lagoon-x68000.msu',pack_path,*[directory/name for name in sorted(expected)]]
    if any(not p.is_file() or p.is_symlink() for p in files):
        raise ValueError('Missing/nonregular soundtrack input')
    return files

def achievement_cameo_inputs(root:Path=ROOT)->dict[str,str]:
    """Audit the small, explicit public additions before creating a stage.

    Progress, profiles, ROMs and whole sprite sheets can never enter this list.
    The embedded artwork is separately copyrighted; preserve its provenance.
    """
    catalog=root/'assets/achievements/catalog.json'
    if catalog.stat().st_size>32768: raise ValueError('Oversized achievement catalog')
    data=json.loads(catalog.read_text(encoding='utf-8'))
    if not isinstance(data,dict) or type(data.get('schemaVersion')) is not int or data['schemaVersion']!=1 or data.get('gameId')!='lagoon' or data.get('editionId')!='native-qol' or type(data.get('catalogVersion')) is not int or data['catalogVersion']!=1:
        raise ValueError('Unsupported Lagoon achievement catalog identity/schema')
    rows=data.get('achievements');ids=set()
    if not isinstance(rows,list) or len(rows)!=26: raise ValueError('Expected the reviewed 26-entry achievement catalog')
    for row in rows:
        identifier=row.get('id') if isinstance(row,dict) else None
        if not isinstance(identifier,str) or not re.fullmatch(r'[a-z0-9._-]{1,80}',identifier) or identifier in ids:
            raise ValueError('Invalid or duplicate achievement ID')
        ids.add(identifier)
        if any(not isinstance(row.get(k),str) or not row[k] for k in ('title','description','event')) or row.get('rule') not in ('milestone','counter') or type(row.get('target')) is not int or not 0<row['target']<=0xffffffff:
            raise ValueError('Invalid achievement definition: '+identifier)
    if not {'story.finished','secret.wrong-game'}.issubset(ids): raise ValueError('Missing reviewed ending/cameo achievement')
    selected={str(catalog):'game/assets/achievements/catalog.json'}
    provenance=root/'third_party/companion_achievements/provenance.json'
    record=json.loads(provenance.read_text(encoding='utf-8'))
    for folder,key,names in [('companion_achievements','core_files',{'companion_achievements.c','companion_achievements.h','LICENSE'}),('cjson','cjson_files',{'cJSON.c','cJSON.h','LICENSE'})]:
        hashes=record.get(key)
        if not isinstance(hashes,dict) or set(hashes)!=names: raise ValueError('Incomplete achievement dependency provenance: '+folder)
        canonical=record.get('canonical_'+key,{})
        if record.get('text_hash_policy')==TEXT_HASH_POLICY and (not isinstance(canonical,dict) or set(canonical)!=names):
            raise ValueError('Incomplete canonical achievement dependency provenance: '+folder)
        for name,expected in hashes.items():
            if not dependency_source_matches(root/'third_party'/folder/name,expected,
                    canonical.get(name) if isinstance(canonical,dict) else None,record.get('text_hash_policy')):
                raise ValueError('Achievement dependency differs from provenance: '+folder+'/'+name)
    selected[str(provenance)]='licenses/CompanionAchievements-provenance.json'
    selected[str(root/'third_party/companion_achievements/LICENSE')]='licenses/CompanionAchievements-LICENSE'
    selected[str(root/'third_party/cjson/LICENSE')]='licenses/cJSON-LICENSE'
    assets=root/'assets/easter_egg';provenance=assets/'provenance.json'
    record=json.loads(provenance.read_text(encoding='utf-8'))
    names={'Crono - Left Arm (Front).gif','Crono - Right Arm (Front).gif','Crono - Arms Up (Front).gif','Crono - Status.gif'}
    sources=record.get('source_files',[])
    if not isinstance(sources,list) or len(sources)!=4 or {p.get('file') for p in sources if isinstance(p,dict)}!=names:
        raise ValueError('Only the four reviewed Crono source GIFs may be packaged')
    for source in sources:
        path=assets/source['file']
        if not 0<path.stat().st_size<=4096 or path.stat().st_size!=source.get('bytes') or digest(path)!=source.get('sha256'): raise ValueError('Cameo asset differs from provenance: '+path.name)
        selected[str(path)]='game/assets/easter_egg/'+path.name
    header=assets/'crono_dance.generated.h'
    if not 0<header.stat().st_size<=16384 or digest(header)!=record.get('generated_header_sha256'): raise ValueError('Cameo header differs from provenance')
    selected[str(header)]='game/assets/easter_egg/'+header.name
    portrait=assets/'crono_portrait.generated.h'
    if not 0<portrait.stat().st_size<=16384 or digest(portrait)!=record.get('portrait_header_sha256'): raise ValueError('Cameo portrait differs from provenance')
    selected[str(portrait)]='game/assets/easter_egg/'+portrait.name
    sound=assets/'B1.wav'; sound_record=record.get('completion_sound',{})
    if sound_record.get('file')!='B1.wav' or sound.stat().st_size!=495964 or sound_record.get('bytes')!=495964 or digest(sound)!=sound_record.get('sha256') or digest(sound)!='0dc7bc26a8547bb5c1e533afe363823bc89de74df3effa229315dce0e0901d6c': raise ValueError('Cameo sound differs from reviewed owner input')
    selected[str(sound)]='game/assets/easter_egg/B1.wav'
    selected[str(provenance)]='game/assets/easter_egg/provenance.json'
    return selected

def ui_font_inputs(root:Path=ROOT)->dict[str,str]:
    """Keep the embedded OFL glyph subset's license and reviewed source identity.

    TTF, generator and glyph C remain build inputs, not runtime payloads. Only
    the original copyright/license and small provenance record enter licenses/.
    """
    folder=root/'assets/fonts/atkinson-hyperlegible'
    provenance=folder/'provenance.json'
    record=json.loads(provenance.read_text(encoding='utf-8'))
    files=record.get('files',{})
    if (record.get('license')!='SIL Open Font License 1.1' or
            record.get('source_commit')!='95f4904fc8bcf26d3420fe315560c96417c6dec7' or
            not isinstance(files,dict) or set(files)!={'AtkinsonHyperlegibleNext.ttf','OFL.txt'}):
        raise ValueError('Incomplete or unknown UI font provenance')
    for name in ('AtkinsonHyperlegibleNext.ttf','OFL.txt'):
        path=folder/name;row=files[name]
        if not isinstance(row,dict) or not path.is_file() or path.is_symlink() or not dependency_source_matches(
                path,row.get('sha256'),row.get('canonical_sha256'),record.get('text_hash_policy')):
            raise ValueError('UI font source/license differs from provenance: '+name)
    header=root/'src/lagoon_ui_font.generated.h'
    if not header.is_file() or header.is_symlink() or not dependency_source_matches(
            header,record.get('generated_header_sha256'),
            record.get('canonical_generated_header_sha256'),record.get('text_hash_policy')):
        raise ValueError('Embedded UI font glyphs differ from provenance')
    return {str(folder/'OFL.txt'):'licenses/AtkinsonHyperlegibleNext-OFL.txt',
            str(provenance):'licenses/AtkinsonHyperlegibleNext-provenance.json'}


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--stage',type=Path,required=True)
    ap.add_argument('--launcher',type=Path,required=True,help='Self-contained win-x64 Companion publish directory')
    ap.add_argument('--game-exe',type=Path,required=True,help='Final qualified native game EXE; no ROM is embedded')
    ap.add_argument('--generated-manifest',type=Path,required=True,help='LOCAL qualification manifest; only SHA is distributed')
    ap.add_argument('--build-metadata',type=Path,help='lagoon-build.json emitted for this game executable')
    ap.add_argument('--require-native',action='store_true',help='Refuse any build without compiled strict-native release defaults')
    ap.add_argument('--package-id',required=True)
    ap.add_argument('--companion-root',type=Path,required=True)
    ap.add_argument('--framework-root',type=Path,default=ROOT/'snesrecomp',help='Qualified SDK checkout supplying the compiled framework licenses/notices')
    ap.add_argument('--toolchain',type=Path,required=True,help='Qualification toolchain for static dependency license notices only')
    ap.add_argument('--soundtrack-root',type=Path,required=True,help='Immutable complete 40-track X68000 MSU1 PCM pack; staged by hardlink')
    ap.add_argument('--hardlink-launcher',action='store_true',help='Reuse immutable qualified launcher files by hardlink on the same volume; never edit staged binaries')
    ap.add_argument('--nuget-packages',type=Path,default=Path(os.environ.get('NUGET_PACKAGES',Path.home()/'.nuget/packages')))
    a=ap.parse_args();stage=a.stage.resolve();framework=a.framework_root.resolve()
    if stage.exists(): raise SystemExit('Stage must not exist. Existing work is preserved.')
    version=(ROOT/'VERSION').read_text(encoding='utf-8').strip()
    build_metadata={}
    if a.require_native and not a.build_metadata:
        ap.error('--require-native needs --build-metadata')
    if a.build_metadata:
        build_metadata=json.loads(a.build_metadata.read_text(encoding='utf-8'))
        try:
            validate_build_metadata(build_metadata,a.game_exe,digest(a.generated_manifest),
                                    digest(ROOT/'patches/lagoon-framework.patch'),version,'Windows',a.require_native)
        except ValueError as error:
            raise SystemExit(str(error))
    native_cpu=build_metadata.get('native_cpu') is True
    native_only_default=build_metadata.get('native_only_default') is True
    if not a.game_exe.is_file() or not (a.launcher/'lagoon.Companion.exe').is_file() or not (a.launcher/'coreclr.dll').is_file(): raise SystemExit('Qualified game EXE and self-contained Companion are required.')
    selected={str(ROOT/n):n for n in ['Setup Lagoon.cmd','scripts/setup_windows.ps1','scripts/preview-default.ini','rom_identity.txt','recomplauncher.json','docs/RECOMPLAUNCHER.md','LICENSE','CREDITS.md','docs/PLAYING.md','docs/SOUNDTRACK.md']}
    selected.update(achievement_cameo_inputs())
    selected.update(ui_font_inputs())
    selected[str(a.game_exe)]='game/LagoonSNESRecomp.exe'
    audio=set()
    try:
        soundtrack=reviewed_soundtrack_inputs(a.soundtrack_root)
    except ValueError as error:
        raise SystemExit(str(error))
    for path in soundtrack:
        source=str(path);selected[source]='soundtrack/x68000/'+path.name
        if path.name!='pack.json': audio.add(source)
    for n in ['lagoon-game.ico','lagoon-companion.ico']:
        selected[str(ROOT/'assets/icons'/n)]='icons/'+n
    for n in ['lagoon-epx.glsl','lagoon-epx.glslp','lagoon-mmpx.glsl','lagoon-mmpx.glslp']:
        selected[str(ROOT/'assets/shaders'/n)]='game/assets/shaders/'+n
    selected[str(ROOT/'licenses/MMPX.txt')]='licenses/MMPX.txt'
    for package in ['lagoon.quality','lagoon.soundtrack']:
        rel=f'mods/preloaded/packages/{package}/1.0.0/manifest.toml'
        selected[str(ROOT/rel)]='game/'+rel
    # Only public redistributables from this fresh publish output; no PDBs,
    # settings, saves, downloaded content, arbitrary EXEs or developer paths.
    for p in a.launcher.iterdir():
        if p.is_file() and (p.suffix.lower()=='.dll' or p.name in {'lagoon.Companion.exe','createdump.exe','lagoon.Companion.deps.json','lagoon.Companion.runtimeconfig.json'}): selected[str(p)]=p.name
    for source,rel in [(ROOT/'launcher/LICENSE','licenses/Lagoon-Companion-LICENSE'),(a.companion_root/'LICENSE','licenses/CompanionLauncher-LICENSE'),(framework/'LICENSE','licenses/SNESRecomp-LICENSE'),(framework/'THIRD_PARTY_ATTRIBUTION.md','licenses/SNESRecomp-THIRD_PARTY_ATTRIBUTION.md'),(a.toolchain/'deps/share/licenses/SDL3/LICENSE.txt','licenses/SDL3-LICENSE.txt')]: selected[str(source)]=rel
    if (framework/'PERMISSIONS.md').is_file():
        selected[str(framework/'PERMISSIONS.md')]='licenses/SNESRecomp-PERMISSIONS.md'
    selected[str(a.toolchain/'LICENSE.TXT')]='licenses/LLVM-LICENSE.TXT'
    for p in (a.toolchain/'x86_64-w64-mingw32/share/mingw32').glob('COPYING*'):
        if p.is_file(): selected[str(p)]='licenses/MinGW/'+p.name
    sdk_files=subprocess.check_output(['git','-C',str(framework),'ls-files','--recurse-submodules','-z']).decode().split('\0')
    for name in sdk_files:
        p=Path(name)
        if p.name.upper().startswith(('LICENSE','COPYING','NOTICE')) and (framework/p).is_file(): selected[str(framework/p)]='licenses/framework/'+p.as_posix()
    runtime=json.loads((a.launcher/'lagoon.Companion.runtimeconfig.json').read_text())['runtimeOptions']['includedFrameworks']
    for framework in runtime:
        folder=a.nuget_packages/(framework['name'].lower()+'.runtime.win-x64')/framework['version']
        notices=[p for p in folder.iterdir() if p.is_file() and p.name.upper().startswith(('LICENSE','THIRD-PARTY-NOTICES'))]
        if not notices: raise SystemExit(f'Missing runtime license notices: {folder}')
        for p in notices: selected[str(p)]=f"licenses/{framework['name']}/{p.name}"
    for p in selected:
        if not Path(p).is_file(): raise SystemExit('Missing release input: '+p)
    stage.mkdir(parents=True);hashes={}
    for source,relative in sorted(selected.items(),key=lambda x:x[1]):
        target=stage/relative;target.parent.mkdir(parents=True,exist_ok=True)
        if source in audio or (a.hardlink_launcher and Path(source).parent.resolve()==a.launcher.resolve()):
            os.link(source,target) # Immutable approved audio/launcher inputs; never alter staged files.
        else: shutil.copy2(source,target)
        hashes[relative]=digest(target)
    # Retain every imported track/hash/loop field, while distinguishing current
    # runtime cue qualification from the original import's historical status.
    metadata=json.loads((a.soundtrack_root/'pack.json').read_text(encoding='utf-8'))
    metadata['original_import_metadata_sha256']=digest(a.soundtrack_root/'pack.json')
    metadata['game_mapping_status']='17 source-qualified named SNES music cues; unknown cues retain SNES audio. All 40 imported tracks are included; not all tracks have a known game cue.'
    metadata['cue_mapping_source_sha256']=digest(ROOT/'src/lagoon_soundtrack.c')
    (stage/'soundtrack/x68000/pack.json').write_text(json.dumps(metadata,indent=2)+'\n',encoding='utf-8')
    hashes['soundtrack/x68000/pack.json']=digest(stage/'soundtrack/x68000/pack.json')
    # The provider puts zlib's complete notice in its public header.
    zlib=(a.toolchain/'deps/include/zlib.h').read_text(encoding='utf-8').split('*/',1)[0]+'*/\n'
    (stage/'licenses/zlib-LICENSE.txt').write_text(zlib,encoding='utf-8');hashes['licenses/zlib-LICENSE.txt']=digest(stage/'licenses/zlib-LICENSE.txt')
    text='''LAGOON COMPANION — WINDOWS

This playable package requires Windows 10/11 x64 and your own clean,
unheadered Lagoon USA ROM (1 MiB). No ROM, extracted Lagoon graphics, saves or
ROM-derived generated C source are included. The native game and self-contained Companion
EXEs are included.

1. Extract the entire ZIP into a writable folder.
2. Open Setup Lagoon.cmd (or lagoon.Companion.exe).
3. On Game, enter your ROM's complete path and click Apply.
4. Open Game setup and Run setup, then press Play.

No compiler, Python, .NET installation, first-run compilation or download is
needed. Your ROM is checked and read in place; it is never copied into the pack.
The game EXE is game/LagoonSNESRecomp.exe. Companion supplies its ROM, settings
and save paths. Keep local/ for your settings, mod preferences, saves and map.
Extract a new release into a separate folder and keep your previous saves.

M or controller L2 opens the full-zone scenery map. Arrows/D-pad pan; +/- or A/X
zoom; Home/Y recenters on Nasir; 0/Start fits the area. Brackets or controller L/R
browse visited areas; Tab/Select pages numbered discovered exits. M/L2 or Esc/B
closes. Last mapped scenery remains browsable after room changes and restarts.
Older explored areas gain scenery on a fresh visit; unavailable scenery uses the
labeled explored layout. Full terrain does
not grant discovery, reveal unseen treasure or unlock doors. Early tablet
objectives retain their hints and markers.
R2 or Ctrl+comma opens Options. L/R or PageUp/PageDown changes the five tabs:
Sound, Journal, Items, Display and Travel. Sound retains master and X68000 music
volume; select Achievements and press A/Y or Enter, or use Ctrl+J directly.
Journal follows actual story progress. Items explains 25 recovery, equipment and
quest items, carried state and Atland/Voloh shop prices; Up/Down browses entries.
Display offers an optional sword-range cue, off by default and visible only while
attacking. Left/Right or A/Enter toggles it without changing combat.
Travel can return inside a cleared dungeon's main entrance: Gold Cave, Philips
Castle, Dwarf Cave, Siegfried Castle, Ice Cave or Lagoon Castle. Stop safely away
from threats and finish any escort. A/Enter opens confirmation; a second press
requests return. B/Esc cancels confirmation first. The game checks safety again.
The 26-entry achievement browser is also available in Companion. Progress is
offline and local to this package's saves, independent of game saves/states.
Unlocks have a compact top-right notification and original chime, following master volume.
Loading a save does not retroactively award achievements; assisted diagnostic runs
do not award progress. A hidden traveler has a spoiler-safe locked entry. His original-style typing
dialogue has a portrait and keeps the music playing; his completion sound
follows master volume.
The game pauses while these panels are open. No return to the launcher is needed
to adjust those volumes. Companion also edits keyboard/controller/system hotkeys.
Alt+Enter toggles fullscreen. F1 loads slot1; Shift+F1 saves slot1.
Quality of life has independent EXP and gold reward selectors: Original or 2x through 8x;
EXP also retains the previous 1.5x option. Multipliers do not stack and do not alter
shop prices, quest rewards or your existing saved totals.
Some widescreen/special actor paths retain the original view. Audio's Soundtrack
dropdown switches between Original SNES and the bundled X68000 music. Choose
one, Apply and restart the game. No folder selection or conversion is needed.
The owner completed a campaign and explored every map. Report room,
actions/settings and the save or state that reproduces a problem.

Source and updates: https://github.com/rages4calm/LagoonSNESRecomp
See docs/PLAYING.md for controls, CREDITS.md and licenses/ for notices.
The readable extra-menu font is Atkinson Hyperlegible Next, separately licensed
under the SIL Open Font License 1.1; its notice and provenance are in licenses/.
The tiny credited Chrono Trigger cameo artwork and selected B1 sound have separate original copyright;
it is not covered by the MIT licenses for Companion/CompanionAchievements.
'''
    if native_cpu and native_only_default:
        text+='''\nThe main 65816 game CPU runs entirely as native compiled code. Normal play
uses strict native execution with no CPU interpreter fallback. The interpreter
remains available only as a deliberate debugging/reference option. SNES graphics,
DMA, timers and SPC700/DSP audio hardware still use the runtime. This is a native
CPU port, not a complete matching source decompilation.\n'''
    else:
        text+='\nThis development package retains interpreter/reference execution.\n'
    (stage/'READ ME.txt').write_text(text,encoding='utf-8');hashes['READ ME.txt']=digest(stage/'READ ME.txt')
    contract={'format':1,'mode':'prebuilt-own-rom','package':a.package_id,'version':version,
              'playable':True,'native_cpu':native_cpu,'native_only_default':native_only_default,
              'game_sha256':digest(a.game_exe),'generated_manifest_sha256':digest(a.generated_manifest),'source_commit':subprocess.check_output(['git','-C',str(ROOT),'rev-parse','HEAD'],text=True).strip(),'framework_patch_sha256':digest(ROOT/'patches/lagoon-framework.patch'),'files':dict(sorted(hashes.items()))}
    (stage/'windows-preview.json').write_text(json.dumps(contract,indent=2)+'\n',encoding='utf-8')
    print(json.dumps({'stage':str(stage),'files':len(hashes)+1,'bytes':sum(p.stat().st_size for p in stage.rglob('*') if p.is_file()),'game_sha256':contract['game_sha256'],'generated_manifest_sha256':contract['generated_manifest_sha256']}))
if __name__=='__main__': main()
