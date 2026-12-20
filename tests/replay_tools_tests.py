import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from unittest.mock import patch
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from compare_frames import compare, HEADER
from reference import load_recording, provenance
import reference

def check(condition,detail='Test check failed'):
    if not condition:raise RuntimeError(detail)

runner=Path(sys.argv[1])
reference_sha256=sys.argv[4] if len(sys.argv)>4 else '4f9168fa95b17979bababe777a42ac270f3d6399e35a6a45ef6be80528ea4511'
with tempfile.TemporaryDirectory() as folder:
    root=Path(folder);rom=root/'synthetic.sms';rom.write_bytes(bytes(512*1024))
    rec=root/'test.psrec';header='psmodern-recording 1\nrom '+hashlib.sha1(rom.read_bytes()).hexdigest()+'\ncart-ram '+hashlib.sha1(bytes([1])*8192).hexdigest()+'\n'
    rec.write_text(header+'end 2\n',encoding='ascii',newline='\n')
    check(load_recording(rec)[2]==2, 'Explicit test check failed')
    args=[str(runner),str(rom),str(rec),'--dump','all','--out',str(root/'out')]
    def rejects(arguments,diagnostic):
        result=subprocess.run(arguments,capture_output=True,text=True)
        check(result.returncode and diagnostic in result.stderr, (result.returncode,result.stderr))
    rejects([str(runner)],'Usage:')
    for selection in ('0','3','2-1','1,','x','1--2'):
        bad=args.copy();bad[4]=selection;rejects(bad,'dump')
    rejects(args,'cartridge RAM SHA-1 mismatch')
    cart=root/'cart';cart.write_bytes(b'x');rejects(args+['--cart-ram',str(cart)],'8192')
    rec.write_text(header.replace(hashlib.sha1(bytes([1])*8192).hexdigest(),hashlib.sha1(bytes(8192)).hexdigest())+'end 2\n',encoding='ascii',newline='\n')
    (root/'out').mkdir();rejects(args,'already exists')
    a=root/'a';b=root/'b';a.mkdir();b.mkdir()
    row='1 '+' '.join(['0'*40]*7)+'\n'
    for p in (a,b):(p/'manifest.txt').write_text(HEADER+'\n'+row,encoding='ascii')
    check(compare(a/'manifest.txt',b/'manifest.txt')==[], 'Explicit test check failed')
    (b/'manifest.txt').write_text(HEADER+'\n'+row.replace('0'*40,'1'*40,1),encoding='ascii')
    (a/'frame-000001.picture.bin').write_bytes(bytes(49152));(b/'frame-000001.picture.bin').write_bytes(bytes(17)+b'x'+bytes(49134))
    result=compare(a/'manifest.txt',b/'manifest.txt');check('frame 1: picture' in result[0] and any('0x0011' in line for line in result), 'Explicit test check failed')
    # A later RAM divergence must be reported even after the first picture difference.
    (a/'manifest.txt').write_text(HEADER+'\n'+row+row.replace('1 ','2 ',1),encoding='ascii')
    second='2 '+'0'*40+' '+'1'*40+' '+' '.join(['0'*40]*5)+'\n'
    (b/'manifest.txt').write_text(HEADER+'\n'+row.replace('0'*40,'1'*40,1)+second,encoding='ascii')
    (a/'frame-000002.ram.bin').write_bytes(bytes(8192));(b/'frame-000002.ram.bin').write_bytes(bytes(5)+b'x'+bytes(8186))
    result=compare(a/'manifest.txt',b/'manifest.txt',[(0xc000,0xc003)])
    check(any('ram: first differing frame 2' in line for line in result) and any('$C005' in line for line in result), 'Explicit test check failed')

    # Exact equality is required for every component, including VRAM.
    rec.write_text(header.replace(hashlib.sha1(bytes([1])*8192).hexdigest(),
                                  hashlib.sha1(bytes(8192)).hexdigest())+'end 2\n',encoding='ascii',newline='\n')
    out=root/'strict'
    subprocess.run([runner,rom,rec,'--dump','1','--out',out],check=True)
    runner_rows=(out/'manifest.txt').read_text().splitlines()
    disabled=root/'disabled'
    subprocess.run([runner,rom,rec,'--dump','1','--out',disabled,'--no-routines'],check=True)
    check((disabled/'manifest.txt').read_bytes()==(out/'manifest.txt').read_bytes(),
          'Empty registry gives byte-identical manifests with routines enabled or disabled')
    check((disabled/'psg-writes.txt').read_bytes()==(out/'psg-writes.txt').read_bytes(),
          'Routine switch preserves the full sound log')
    rejects([str(runner),str(rom),str(rec),'--dump','1','--out',str(root/'duplicate-switch'),
             '--no-routines','--no-routines'],'Invalid replay arguments')
    verified=root/'verified'
    subprocess.run([runner,rom,rec,'--dump','1','--out',verified,
                    '--lockstep','--compare-recording'],check=True)
    for artifact in ('manifest.txt','psg-writes.txt'):
        check((verified/artifact).read_bytes()==(out/artifact).read_bytes(),
              'Verification options preserve runner outputs')
    # The strict mode (every instruction boundary), the old name of --lockstep and --census.
    census=root/'transition.tsv'
    for name,extra in (('strict',['--lockstep-strict','--census',str(census)]),('alias',['--lockstep-calls'])):
        folder=root/f'lockstep-{name}'
        subprocess.run([runner,rom,rec,'--dump','1','--out',folder,*extra],check=True)
        for artifact in ('manifest.txt','psg-writes.txt'):
            check((folder/artifact).read_bytes()==(out/artifact).read_bytes(),f'--lockstep-{name} preserves runner outputs')
    check(census.read_text(encoding='ascii').splitlines()[0]=='section\tkey\tdetail\tcount','--census writes the transition census')
    for option in ('--lockstep','--compare-recording'):
        rejects([str(runner),str(rom),str(rec),'--dump','1','--out',str(root/'duplicate-verification'),
                 option,option],'Invalid replay arguments')
    rejects([str(runner),str(rom),str(rec),'--dump','1','--out',str(root/'disabled-comparison'),
             '--no-routines','--compare-recording'],'requires routines enabled')
    # The original run has no rewritten code to compare or count (review R3 L4).
    for extra in (['--lockstep'],['--lockstep-strict'],['--census',str(root/'disabled.tsv')]):
        rejects([str(runner),str(rom),str(rec),'--dump','1','--out',str(root/'disabled-refused'),
                 '--no-routines',*extra],'requires routines enabled')
        check(not (root/'disabled-refused').exists(),'A refused combination must create nothing')
    check(not (disabled/'routine-census.tsv').exists(),'The original run writes no census')
    # Option flags: usage errors happen before anything is created or run; non-default
    # values run without any comparison (the plain mode), explicit 100 equals no flags.
    def flagged(extra,name):
        return [str(runner),str(rom),str(rec),'--dump','1','--out',str(root/name),*extra]
    for extra,diagnostic in ((['--encounter-rate'],'needs a value'),(['--encounter-rate','24'],'one of 0, 25, 50, 100 or 200'),(['--encounter-rate','400'],'one of 0, 25, 50, 100 or 200'),
            (['--experience-rate','25'],'one of 100, 150, 200, 300 or 400'),(['--experience-rate','1000'],'one of 100, 150, 200, 300 or 400'),(['--experience-rate','0'],'one of 100, 150, 200, 300 or 400'),
            (['--encounter-rate','-1'],'whole number'),(['--experience-rate',''],'whole number'),
            (['--encounter-rate','50','--encounter-rate','50'],'more than once'),
            (['--experience-rate','99999999999999999999'],'percent, got'),
            (['--encounter-rate','50','--no-routines'],'cannot be combined with --no-routines'),
            (['--meseta-rate','800','--lockstep'],'cannot be combined with --lockstep'),
            (['--meseta-rate','200','--compare-recording'],'cannot be combined with --compare-recording'),
            (['--meseta-rate','400','--no-routines'],'cannot be combined with --no-routines'),
            (['--experience-rate','400','--lockstep'],'cannot be combined with --lockstep'),
            (['--encounter-rate','0','--compare-recording'],'cannot be combined with --compare-recording')):
        rejects(flagged(extra,'refused-flags'),diagnostic)
        check(not (root/'refused-flags').exists(),'A refused option flag must run nothing and create nothing')
    options_out=root/'options';changed=subprocess.run(flagged(['--encounter-rate','50','--experience-rate','400'],'options'),capture_output=True,text=True)
    check(changed.returncode==0,changed.stderr)
    check((options_out/'routine-census.tsv').is_file(),'A run with options writes the census')
    for artifact in ('manifest.txt','psg-writes.txt'):
        check((options_out/artifact).read_bytes()==(out/artifact).read_bytes(),'Options on the empty fixture registry change nothing')
    hundred=root/'hundred'
    subprocess.run(flagged(['--encounter-rate','100','--experience-rate','100'],'hundred'),check=True)
    for artifact in ('manifest.txt','psg-writes.txt','routine-census.tsv'):
        check((hundred/artifact).read_bytes()==(out/artifact).read_bytes(),'Explicit 100 equals running without the flags')
    for index,combination in enumerate((['--no-routines'],['--lockstep','--compare-recording'])):
        explicit=root/f'hundred-{index}'
        subprocess.run(flagged(['--encounter-rate','100','--experience-rate','100','--meseta-rate','100',*combination],f'hundred-{index}'),check=True)
        plain=root/f'plain-{index}'
        subprocess.run(flagged(combination,f'plain-{index}'),check=True)
        for artifact in ('manifest.txt','psg-writes.txt')+(() if index==0 else ('routine-census.tsv',)):
            check((explicit/artifact).read_bytes()==(plain/artifact).read_bytes(),'Explicit 100 is accepted with every combination')
    # Independent authored expectation: the all-NOP fixture never changes
    # memory. This fixture is not a manifest generated by our own runner.
    cram=bytes.fromhex('00 3f 3e 3f 30 30 38 3f 37 3f 00 00 00 00 00 00 00 03 30 0f 07 16 3f 02 00 0f 00 00 00 00 00 00')
    def expected_rows(cart):
        hashes=[hashlib.sha1(data).hexdigest() for data in
                (bytes(49152),b'\xab'+bytes(8191),bytes(16384),cram,cart)]
        identity={'label':'Authored data-free fixture','executable_sha256':reference_sha256,
                  'recording_sha256':hashlib.sha256(rec.read_bytes()).hexdigest()}
        def cpu(n):
            # NOPs cost four cycles and preserve all registers except PC and R.
            pairs=(0xab42,2,0xa51b,0,0,0x0200,0xc700,0xc75f,0,0,0xdff0,14934*n)
            return b''.join(v.to_bytes(2,'big') for v in pairs)+bytes((0,(29+14934*n)&127,0,0,1,0))
        return [HEADER]+provenance(identity).splitlines()+[
            str(n)+' '+' '.join(hashes+[hashlib.sha1(cpu(n)).hexdigest(),hashlib.sha1(b'').hexdigest()]) for n in (1,2)]
    rows=expected_rows(bytes(8192))
    expected=root/'expected.txt'
    def checkpoint(lines,code):
        expected.write_text('\n'.join(lines)+'\n',encoding='ascii')
        result=subprocess.run([sys.argv[2],rom,rec,expected],capture_output=True,text=True)
        check(result.returncode==code, (result.stdout,result.stderr))
    checkpoint(runner_rows,1)
    checkpoint(rows,0)
    # A playthrough link (--link) is compared at every instruction boundary even
    # with PSMODERN_LOCKSTEP_STRICT=0 (review 2026-11-25), and says so; the
    # variable still selects top-level comparison for an ordinary checkpoint.
    expected.write_text('\n'.join(rows)+'\n',encoding='ascii')
    relaxed=dict(os.environ,PSMODERN_LOCKSTEP_STRICT='0')
    link=subprocess.run([sys.argv[2],'--link',rom,rec,expected,root/'link-census'/'link.tsv'],capture_output=True,text=True,env=relaxed)
    check(link.returncode==0 and 'Lockstep (every instruction boundary)' in link.stdout and 'is ignored' in link.stdout,
          (link.stdout,link.stderr))
    ordinary=subprocess.run([sys.argv[2],rom,rec,expected],capture_output=True,text=True,env=relaxed)
    check(ordinary.returncode==0 and 'Lockstep (every top-level segment boundary)' in ordinary.stdout,(ordinary.stdout,ordinary.stderr))
    wrong=rows.copy();wrong[2]='build-sha256 '+('0'*64 if reference_sha256!='0'*64 else 'f'*64);checkpoint(wrong,1)
    for missing in range(1,5):checkpoint(rows[:missing]+rows[missing+1:],1)
    wrong=rows.copy();wrong[1]='reference psmodern 1';checkpoint(wrong,1)
    wrong=rows.copy();wrong[4]='recording-sha256 '+'f'*64;checkpoint(wrong,1)
    wrong=rows.copy();wrong[2]='build-sha256 invalid';checkpoint(wrong,1)
    wrong=rows.copy();wrong[3]='build-label ""';checkpoint(wrong,1)
    for component in range(1,8):
        changed=rows.copy(); fields=changed[5].split(); fields[component]='f'*40
        changed[5]=' '.join(fields); checkpoint(changed,1)
    checkpoint(rows[:-1],1)
    checkpoint(rows+[rows[-1]],1)

    # A nonzero initial image is loaded beside the checkpoint manifest.
    cart.write_bytes(bytes([1])*8192)
    rec.write_text(header+'end 2\n',encoding='ascii',newline='\n')
    saved=root/'saved'
    subprocess.run([runner,rom,rec,'--dump','all','--out',saved,'--cart-ram',cart],check=True)
    manifest=saved/'manifest.txt'
    manifest.write_text('\n'.join(expected_rows(cart.read_bytes()))+'\n',encoding='ascii')
    def saved_checkpoint(code,diagnostic=''):
        result=subprocess.run([sys.argv[2],rom,rec,manifest],capture_output=True,text=True)
        check(result.returncode==code, (result.stdout,result.stderr))
        check(diagnostic in result.stdout+result.stderr, (result.stdout,result.stderr))
    saved_checkpoint(77,'image missing')
    # Missing dependencies must not hide any already-invalid available file.
    valid_rom=rom.read_bytes();rom.write_bytes(bytes([7])*len(valid_rom))
    saved_checkpoint(1,'Incorrect ROM digest');rom.write_bytes(valid_rom)
    valid_manifest=manifest.read_bytes();manifest.write_text('bad header\n',encoding='ascii')
    saved_checkpoint(1,'Invalid manifest header');manifest.write_bytes(valid_manifest)
    invalid=valid_manifest.decode().splitlines();invalid[5]='1 invalid'
    manifest.write_text('\n'.join(invalid)+'\n',encoding='ascii');saved_checkpoint(1,'Invalid reference hash')
    manifest.write_bytes(valid_manifest.rsplit(b'\n',2)[0]+b'\n');saved_checkpoint(1,'reference frame')
    manifest.write_bytes(valid_manifest)
    valid_recording=rec.read_bytes();rec.write_text('invalid\n',encoding='ascii')
    saved_checkpoint(1);rec.write_bytes(valid_recording)
    # The empty session format remains valid for recorders, not checkpoints.
    rec.write_bytes(valid_recording.replace(b'end 2\n',b'end 0\n'))
    saved_checkpoint(1,'at least one frame');rec.write_bytes(valid_recording)
    image=saved/'cart-ram.bin';image.write_bytes(cart.read_bytes())
    saved_checkpoint(0)
    image.write_bytes(bytes([2])*8192)
    saved_checkpoint(1,'Incorrect ROM or initial cartridge RAM digest')
    image.write_bytes(bytes(8191));saved_checkpoint(1,'exactly 8192 bytes')
    image.write_bytes(bytes(8193));saved_checkpoint(1,'exactly 8192 bytes')
    image.write_bytes(cart.read_bytes())
    manifest.unlink();saved_checkpoint(77,'manifest missing')
    image.write_bytes(bytes(8191));saved_checkpoint(1,'exactly 8192 bytes')
    image.write_bytes(cart.read_bytes());rec.write_text('invalid\n',encoding='ascii')
    saved_checkpoint(1);rec.write_bytes(valid_recording)
    def bare_checkpoint(arguments,code,diagnostic,cwd=None):
        result=subprocess.run([sys.argv[2],*arguments],capture_output=True,text=True,cwd=cwd)
        check(result.returncode==code and diagnostic in result.stdout+result.stderr, (result.stdout,result.stderr))
    # Recordings are repository content: one missing beside a present ROM is a
    # failure. Without the ROM the checkpoint still skips.
    absent=root/'absent.psrec'
    bare_checkpoint([rom,absent,manifest],1,'recording is missing')
    bare_checkpoint([root/'absent.sms',absent,manifest],77,'ROM missing')
    # Without a manifest path there is no image location: a stray file in the
    # working directory is not read.
    image.write_bytes(bytes(8191));bare_checkpoint([rom,rec,''],77,'manifest missing',cwd=saved)
    image.write_bytes(cart.read_bytes())

    # The launcher publishes a whole directory, including on Unicode paths.
    # A failed process or incomplete capture leaves no destination or staging.
    rec.write_bytes(valid_recording.replace(hashlib.sha1(cart.read_bytes()).hexdigest().encode(),
                                          hashlib.sha1(bytes(8192)).hexdigest().encode()))
    executable=root/'Mesen.exe';executable.write_bytes(b'authored stand-in')
    destination=root/'saída 漢字'
    command=['reference.py',str(executable),str(rom),str(rec),'--dump','all','--out',str(destination)]
    def invoke(fake):
        with patch.object(sys,'argv',command),patch.object(reference.subprocess,'run',fake):reference.main()
    def fails(*args,**kwargs):raise subprocess.CalledProcessError(1,args[0])
    for fake in (fails,lambda *args,**kwargs: subprocess.CompletedProcess(args[0],0)):
        try:invoke(fake)
        except (subprocess.CalledProcessError,ValueError):pass
        else:raise RuntimeError('Failed reference process was accepted')
        check(not destination.exists() and not list(root.glob('.reference-*')),'Partial reference preparation survived failure')
    def captures(command,**kwargs):
        work=Path(kwargs['cwd']).parent
        check('out="../"' in (work/'config.lua').read_text(),'Lua output path must be relative')
        check('dofile([[../config.lua]])' in (work/'capture.lua').read_text(),'Lua config path must be relative')
        settings=json.loads((work/'home/settings.json').read_text())
        check(settings['Debug']['ScriptWindow']['ScriptTimeout']==7200,'Numeric Lua timeout must be set through configuration')
        for n in (1,2):
            for component,size in zip(reference.COMPONENTS,reference.SIZES):
                (work/f'frame-{n:06d}.{component}.bin').write_bytes(bytes(size or 0))
        (work/'complete.txt').write_text('2')
        return subprocess.CompletedProcess(command,0)
    def callback_error(command,**kwargs):
        result=captures(command,**kwargs)
        (Path(kwargs['cwd']).parent/'capture-error.txt').write_text('authored callback failure')
        return result
    try:invoke(callback_error)
    except ValueError as error:check('authored callback failure' in str(error),'Callback diagnostic was lost')
    else:raise RuntimeError('A swallowed Lua callback error was published')
    check(not destination.exists() and not list(root.glob('.reference-*')),'Failed callback left partial output')
    invoke(captures)
    check(destination.is_dir() and not list(root.glob('.reference-*')),'Reference publication failed')
    check('recording-sha256 '+hashlib.sha256(rec.read_bytes()).hexdigest() in (destination/'manifest.txt').read_text(),
          'Published reference must identify its recording')
    # This stand-in used to pass all 55 cases at frame zero. It is not VDPTest.
    if len(sys.argv)>3:
        fake=root/'vdp';fake.mkdir()
        (fake/'VDPTest.sms').write_bytes(bytes.fromhex('3e02 3214c9 00 00').ljust(32768,b'\0'))
        (fake/'VDPTest.sym').write_text('00:0005 RunTest60\n00:0006 WaitForButton\n',encoding='ascii')
        result=subprocess.run([sys.argv[3],fake],capture_output=True,text=True)
        check(result.returncode==1 and 'SHA-256' in result.stderr,'Unidentified VDPTest binary was accepted')
        (fake/'VDPTest.sym').unlink()
        result=subprocess.run([sys.argv[3],fake],capture_output=True,text=True)
        check(result.returncode==1 and 'SHA-256' in result.stderr,'Missing symbols hid an incorrect VDPTest binary')
print('Runner arguments, synthetic comparisons and strict checkpoint checks passed')
