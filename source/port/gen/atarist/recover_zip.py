"""Inspect supplied ZIP disks and recover an exact-prefix SLAM1 asset.

All archive/disk bytes stay unchanged. Bad two-disk headers are normalized in
memory only, with both FATs and all chains checked before extracting payload.
Outputs must stay under the port's ignored build directory.
"""
from pathlib import Path
import argparse
import importlib.util
import json
import struct
import zipfile
from assets import Fat12, decode_image, digest, out_dir
from spv3 import unpack


def filesystem(data):
    try:
        return Fat12(data), []
    except ValueError as original:
        bps, spc, reserved, fats, entries, sectors, media, spf = struct.unpack_from('<HBHBHHBH', data, 11)
        if (bps,spc,reserved,fats,entries,media,spf)!=(512,0,1,2,112,248,5) or len(data)!=sectors*512:
            # An oversized disk can retain extra tracks outside its filesystem.
            if bps==512 and 0<sectors*512<len(data):
                return Fat12(data[:sectors*512]), ['filesystem excludes trailing disk tracks']
            raise original
        if data[512:3072]!=data[3072:5632] or data[512:515]!=b'\0\0\0':
            raise original
        probe=bytearray(data)
        probe[13]=1
        probe[512:515]=probe[3072:3075]=b'\xf8\xff\xff'
        return Fat12(probe), ['in-memory BPB cluster size0 to1 sector',
                             'in-memory reserved FAT entries0 toF8FFFF in both copies']


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archives',type=Path)
    parser.add_argument('original_intake',type=Path)
    parser.add_argument('output',type=Path)
    args=parser.parse_args()
    output=Path(out_dir(str(args.output)))
    output.mkdir(parents=True,exist_ok=True)
    old=(args.original_intake/'slam1.lbm').read_bytes()
    spec=importlib.util.spec_from_file_location('amiga_ilbm_reference',Path(__file__).resolve().parents[1]/'amiga/assets.py')
    generic=importlib.util.module_from_spec(spec)
    spec.loader.exec_module(generic)
    report=[]
    complete=[]
    for index,archive in enumerate(sorted(args.archives.glob('*.zip'))):
        with zipfile.ZipFile(archive) as z:
            for member in z.infolist():
                if not member.filename.lower().endswith('.st'):
                    continue
                row=dict(archive=archive.name,member=member.filename,candidates=[])
                try:
                    if not 512<=member.file_size<=2*1024*1024:
                        raise ValueError('unsupported disk image extent')
                    disk=z.read(member) # zipfile checks the stored CRC.
                    row['disk_sha256']=digest(disk)
                    fs,notes=filesystem(disk)
                    row['interpretation']=notes
                    files=list(fs.files()) # verifies all chains, not only SLAM1.
                    row['files']=len(files)
                    for name,body in files:
                        if Path(name).name!='slam1.lbm':
                            continue
                        entry=dict(path=name,stored_size=len(body),stored_sha256=digest(body),packed=body[:4]==b'SPv3')
                        try:
                            decoded=unpack(body) if entry['packed'] else body
                            w,h,pixels,consumed=decode_image(decoded)
                            fw,fh,fp,_,_,_=generic.decode_ilbm(decoded)
                            if len(decoded)!=int.from_bytes(decoded[4:8],'big')+8:
                                raise ValueError('IFF extent does not equal file size')
                            exact=decoded[:len(old)]==old
                            entry.update(decoded=True,unpacked_size=len(decoded),sha256=digest(decoded),
                                         atari_dimensions=[w,h],full_ilbm_dimensions=[fw,fh],
                                         pixels_sha256=digest(pixels),full_pixels_sha256=digest(fp),
                                         consumed_visible_bytes=consumed,original_prefix_exact=exact)
                            target=output/('candidate-%02d-slam1.lbm'%index)
                            if target.exists() and target.read_bytes()!=decoded:
                                raise ValueError('different existing recovered candidate')
                            target.write_bytes(decoded)
                            entry['extracted']=str(target)
                            if exact:
                                complete.append((target,entry,archive.name,member.filename))
                        except ValueError as error:
                            entry.update(decoded=False,error=str(error))
                        row['candidates'].append(entry)
                except Exception as error:
                    row['error']=str(error)
                report.append(row)
    (output/'zip-recovery.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    print('Inspected %d ZIP disk images; %d complete exact-prefix SLAM1 candidates'%(len(report),len(complete)))
    if not complete:
        raise SystemExit(1)
    target,entry,archive,member=complete[0]
    resource=output/'data'
    resource.mkdir(exist_ok=True)
    for source in sorted(args.original_intake.iterdir()):
        if not source.is_file():
            continue
        body=target.read_bytes() if source.name=='slam1.lbm' else source.read_bytes()
        dest=resource/source.name
        if dest.exists() and dest.read_bytes()!=body:
            raise ValueError('refusing to replace a different resource')
        dest.write_bytes(body)
    record=dict(archive=archive,member=member,path='slam1.lbm',packed_size=entry['stored_size'],
                unpacked_size=entry['unpacked_size'],sha256=entry['sha256'],
                original_prefix_bytes=len(old),original_prefix_exact=True,
                recovered_suffix_bytes=entry['unpacked_size']-len(old),resource_folder=str(resource),
                full_ilbm_dimensions=entry['full_ilbm_dimensions'],atari_dimensions=entry['atari_dimensions'],
                archives_modified=False,original_intake_modified=False)
    (output/'recovery-provenance.json').write_text(json.dumps(record,indent=2)+'\n',encoding='utf-8')
    print(json.dumps(record,indent=2))


if __name__=='__main__':
    main()
