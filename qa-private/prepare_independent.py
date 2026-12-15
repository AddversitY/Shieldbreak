from pathlib import Path
import shutil

p=Path(__file__).resolve().parent
stub=(p.parent/'docs/playtests/keel_ramp_probe/harness/ue_stub.h').read_text()
anchor='\t// Hull material instances present'
assert stub.count(anchor)==1
stub=stub.replace(anchor,'\tinline std::string& MissingPath() { static std::string S; return S; }\n'+anchor)
anchor='StubAssets::HullPresent()'
assert stub.count(anchor)==2
stub=stub.replace(anchor,'(StubAssets::HullPresent() && StubAssets::MissingPath() != Path)')
(p/'ue_stub.h').write_text(stub)
base=p/'parent/candidate/cut'
mut=p/'mut_cached'
mut.mkdir(exist_ok=True)
shutil.copyfile(base/'surfacekind.inc',mut/'surfacekind.inc')
s=(base/'applysurface.inc').read_text()
a='PackRamps() ? TEXT("Frame") : TEXT("Hazard")'
assert s.count(a)==1
(mut/'applysurface.inc').write_text(s.replace(a,'([](auto Probe){ static const bool Cached=Probe(); return Cached; })(PackRamps) ? TEXT("Frame") : TEXT("Hazard")'))
