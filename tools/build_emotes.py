import argparse, math, re, shutil, struct, zipfile, zlib
from pathlib import Path

def curves(source):
    section=re.search(r"(?ms)^  m_FloatCurves:\s*\n(.*?)(?=^  m_PPtrCurves:)",source)
    if not section: return {}
    result={}
    blocks=re.split(r"(?m)^  - (?:serializedVersion:.*|curve:)\s*$",section.group(1))
    for block in blocks[1:]:
        attr=re.search(r"(?m)^\s+attribute:\s*(.+)$",block)
        if not attr: continue
        name=attr.group(1).strip().strip('"')
        keys=re.findall(r"(?m)^\s+time:\s*([^\r\n]+)\n\s+value:\s*([^\r\n]+)",block)
        if keys: result[name]=sorted((float(t),float(v)) for t,v in keys)
    return result

def at(keys,t):
    if not keys: return 0.0
    if t<=keys[0][0]: return keys[0][1]
    if t>=keys[-1][0]: return keys[-1][1]
    lo,hi=0,len(keys)-1
    while lo+1<hi:
        mid=(lo+hi)//2
        if keys[mid][0]<=t: lo=mid
        else: hi=mid
    t0,v0=keys[lo]; t1,v1=keys[hi]
    return v1 if t1<=t0 else v0+(v1-v0)*(t-t0)/(t1-t0)

def vec(c,stem,t):
    return tuple(at(c.get(stem+a,[]),t) for a in "xyz")

def norm(q):
    n=math.sqrt(sum(v*v for v in q))
    return (0.,0.,0.,1.) if n<1e-8 else tuple(v/n for v in q)

def inv(q): return (-q[0],-q[1],-q[2],q[3])

def mul(a,b):
    x,y,z,w=a; X,Y,Z,W=b
    return norm((w*X+x*W+y*Z-z*Y,w*Y-x*Z+y*W+z*X,w*Z+x*Y-y*X+z*W,w*W-x*X-y*Y-z*Z))

def quat(c,stem,t):
    return norm(tuple(at(c.get(stem+a,[]),t) for a in "xyzw"))

def euler(x,y,z):
    cx,sx=math.cos(x/2),math.sin(x/2)
    cy,sy=math.cos(y/2),math.sin(y/2)
    cz,sz=math.cos(z/2),math.sin(z/2)
    return mul(mul((0.,sy,0.,cy),(sx,0.,0.,cx)),(0.,0.,sz,cz))

def build_motion(path):
    source=path.read_text(encoding="utf-8",errors="replace")
    c=curves(source)
    required=[f"RootT.{a}" for a in "xyz"]+[f"RootQ.{a}" for a in "xyzw"]+[f"{s}T.{a}" for s in ("LeftHand","RightHand") for a in "xyz"]+[f"{s}Q.{a}" for s in ("LeftHand","RightHand") for a in "xyzw"]
    if any(k not in c for k in required): return None
    get=lambda key,t: at(c.get(key,[]),t)
    name=re.search(r"(?m)^\s*m_Name:\s*(.+)$",source)
    name=name.group(1).strip().strip('"') if name else path.stem
    sm=re.search(r"(?m)^\s*m_SampleRate:\s*([0-9.]+)",source)
    rate=max(15.,min(float(sm.group(1)) if sm else 30.,60.))
    dm=re.search(r"(?m)^\s*m_StopTime:\s*([0-9.]+)",source)
    duration=float(dm.group(1)) if dm else max(k[-1][0] for k in c.values() if k)
    lm=re.search(r"(?m)^\s*m_LoopTime:\s*([01])",source)
    loop=bool(int(lm.group(1))) if lm else False
    count=max(2,min(2400,int(round(duration*rate))+1))
    root0=vec(c,"RootT.",0); body0=quat(c,"RootQ.",0)
    def headq(t):
        return euler(get("Head Nod Down-Up",t)+get("Neck Nod Down-Up",t),get("Head Turn Left-Right",t)+get("Neck Turn Left-Right",t),get("Head Tilt Left-Right",t)+get("Neck Tilt Left-Right",t))
    head0=headq(0)
    frames=[]
    for i in range(count):
        t=min(duration,i/rate); root=vec(c,"RootT.",t); body=quat(c,"RootQ.",t)
        left=vec(c,"LeftHandT.",t); right=vec(c,"RightHandT.",t)
        lq=mul(inv(body),quat(c,"LeftHandQ.",t)); rq=mul(inv(body),quat(c,"RightHandQ.",t))
        hq=mul(inv(head0),headq(t)); bq=mul(inv(body0),body)
        left0=vec(c,"LeftHandT.",0); right0=vec(c,"RightHandT.",0)
        frames.append((*[root[j]-root0[j] for j in range(3)],*hq,*[(left[j]-root[j])-(left0[j]-root0[j]) for j in range(3)],*lq,*[(right[j]-root[j])-(right0[j]-root0[j]) for j in range(3)],*rq,*bq))
    return name,loop,rate,frames

def putstr(out,value):
    data=value.encode("utf-8"); out.extend(struct.pack("<i",len(data))); out.extend(data)

def write_pack(motions,path):
    pages=[motions[i:i+8] for i in range(0,len(motions),8)]
    raw=bytearray(struct.pack("<ii",len(pages),len(motions)))
    index=0
    for pno,page in enumerate(pages,1):
        putstr(raw,f"Colossal {pno}"); raw.extend(struct.pack("<i",len(page)))
        for name,_,_,_ in page: putstr(raw,name); raw.extend(struct.pack("<i",index)); index+=1
    for _,loop,rate,frames in motions:
        count=len(frames); raw.extend(struct.pack("<iif",count,int(loop),rate))
        low=bytearray(); high=bytearray()
        for channel in range(25):
            previous=0
            scale=8000. if channel<3 or 7<=channel<10 or 14<=channel<17 else 32767.
            for frame in frames:
                value=max(-32768,min(32767,round(frame[channel]*scale)))
                delta=(value-previous)&65535; previous=value
                low.append(delta&255); high.append(delta>>8)
        raw.extend(low); raw.extend(high)
    path.write_bytes(b"SLEM"+struct.pack("<i",len(raw))+zlib.compress(raw,9))


def extract_fortnite(bundle, output):
    import UnityPy
    env=UnityPy.load(str(bundle))
    output.mkdir(parents=True,exist_ok=True)
    count=0
    for index,obj in enumerate(env.objects):
        if obj.type.name!="AnimationClip": continue
        try:
            clip=obj.read()
            curves_data=[]
            for binding in getattr(clip,"m_FloatCurves",[]) or []:
                curve=getattr(binding,"curve",None)
                keys=getattr(curve,"m_Curve",[]) if curve else []
                attr=str(getattr(binding,"attribute",""))
                path=str(getattr(binding,"path",""))
                if not keys: continue
                axis=attr.rsplit(".",1)[-1]
                if "Position" in attr and axis in "xyz":
                    prefix="RootT" if not path or path.lower()=="root" else path+"T"
                    attr=prefix+"."+axis
                elif "Rotation" in attr and axis in "xyzw":
                    prefix="RootQ" if not path or path.lower()=="root" else path+"Q"
                    attr=prefix+"."+axis
                curves_data.append((attr,[(float(k.time),float(k.value)) for k in keys]))
            if not curves_data: continue
            name=str(getattr(clip,"m_Name","") or ("Fortnite "+str(index)))
            stop=max((key[0] for _,keys in curves_data for key in keys),default=0.0)
            lines=["m_Name: "+name,"m_SampleRate: 30","m_StopTime: "+str(stop),"m_LoopTime: 0","  m_FloatCurves:"]
            for attr,keys in curves_data:
                lines.extend(["  - curve:","      m_Curve:"])
                for time,value in keys:
                    lines.extend(["      - time: "+str(time),"        value: "+str(value)])
                lines.append("    attribute: "+attr)
            lines.append("  m_PPtrCurves:")
            (output/("fortnite_"+str(index).zfill(4)+".anim")).write_text("\n".join(lines),encoding="utf-8")
            count+=1
        except Exception:
            pass
    return count

def main():
    p=argparse.ArgumentParser()
    p.add_argument("--source",type=Path,required=True)
    p.add_argument("--output",type=Path,required=True)
    p.add_argument("--sounds",type=Path,required=True)
    p.add_argument("--sound-zip",type=Path,required=True)
    p.add_argument("--fortnite",type=Path)
    a=p.parse_args()
    base=a.source/"AssetBundle/Unity/ColossalEmotes/Assets"
    anim=base/"AnimationClip"; sounds=base/"sounds"
    if not anim.is_dir() or not sounds.is_dir(): raise SystemExit("Colossal Emotes source assets were not found")
    motions=[]; skipped=[]
    for file in sorted(anim.glob("*.anim"),key=lambda x:x.name.lower()):
        motion=build_motion(file)
        if motion: motions.append(motion)
        else: skipped.append(file.stem)
    fortnite_extracted=0
    if a.fortnite:
        extracted=Path(a.output.parent/"fortnite_clips")
        fortnite_extracted=extract_fortnite(a.fortnite,extracted)
        for file in sorted(extracted.glob("*.anim")):
            motion=build_motion(file)
            if motion: motions.append(motion)
            else: skipped.append(file.stem)
    if not motions: raise SystemExit("No compatible emote animations were found")
    a.output.parent.mkdir(parents=True,exist_ok=True); write_pack(motions,a.output)
    a.sounds.mkdir(parents=True,exist_ok=True)
    for file in sounds.iterdir():
        if file.is_file() and file.suffix.lower() in {".ogg",".mp3",".wav",".m4a"}: shutil.copy2(file,a.sounds/file.name)
    a.sound_zip.parent.mkdir(parents=True,exist_ok=True)
    with zipfile.ZipFile(a.sound_zip,"w",zipfile.ZIP_DEFLATED,compresslevel=9) as archive:
        for file in sorted(a.sounds.iterdir()):
            if file.is_file() and file.suffix.lower() in {".ogg",".mp3",".wav",".m4a"}: archive.write(file,file.name)
    print(f"Built {len(motions)} emotes across {(len(motions)+7)//8} pages; extracted {fortnite_extracted} Fortnite clips")
    print(f"Skipped {len(skipped)} clips without pose tracks: {', '.join(skipped)}")
    print(f"Packed {len(list(a.sounds.iterdir()))} SoundBoard files")

if __name__=="__main__": main()
