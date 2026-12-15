from collections import Counter
from hashlib import sha256
from pathlib import Path
import subprocess, shlex
p=Path(__file__).resolve().parent
out=p/'raw-probes'; out.mkdir(exist_ok=True)
all_dumps={}
for rev in ('unfixed','candidate'):
    for scenario in ('bridges-only','bridges-deck-first','missing'):
        args=[str(p/'independent'/rev/'probe'),scenario]
        run=subprocess.run(args,capture_output=True,check=True,timeout=9)
        (out/f'{rev}-{scenario}.tsv').write_bytes(run.stdout)
        print(shlex.join(args), f'exit={run.returncode} sha256={sha256(run.stdout).hexdigest()}')
        records: dict[int, tuple[list[bytes], list[bytes], Counter[bytes]]] = {}
        on: int | None = None
        name: bytes | None = None
        for line in run.stdout.splitlines(keepends=True):
            cells=line.split(b'\t')
            if cells[0]==b'S':
                on=int(cells[2]); assert on not in records
                records[on]=([],[],Counter()); name=None
            elif cells[0] in (b'L',b'C',b'T'):
                assert on is not None
                placements,logs,counts=records[on]
                if cells[0]==b'L': logs.append(cells[1].rstrip(b'\r\n'))
                elif cells[0]==b'C':
                    name=cells[1]; placements.append(line)
                else:
                    assert name is not None
                    placements.append(line); counts[name]+=1
        assert set(records)=={0,1}
        for on,(placements,logs,counts) in records.items():
            ncomp=sum(row.startswith(b'C\t') for row in placements)
            key=(rev,scenario,on); all_dumps[key]=placements
            decks=counts[b'KeelFallbackDeck']; hull=sum(counts.values())-decks
            is_bridge=scenario.startswith('bridges-')
            target_deck=140 if on and (not is_bridge or rev=='unfixed') else 0
            assert decks==target_deck and hull==5686-target_deck and ncomp==13+bool(target_deck)
            if is_bridge and rev=='candidate':
                assert logs==([b'Keel fallback deck: 0 approach-slab top plates replaced by shell FloorPlate on 0 slabs (off: -SBKeelAlienBridgesOnly keeps the shell deck to the bridges).'] if on else [])
            digest=sha256(b''.join(placements)).hexdigest()
            print(f'{key!r} placement-only sha256={digest} hull={hull} deck={decks} components={ncomp}')
for scenario in ('bridges-only','bridges-deck-first','missing'):
    assert all_dumps['candidate',scenario,0]==all_dumps['unfixed',scenario,0]==all_dumps['candidate','missing',0]
    if scenario.startswith('bridges-'):
        assert all_dumps['candidate',scenario,1]==all_dumps['candidate',scenario,0]
        assert all_dumps['unfixed',scenario,1]!=all_dumps['unfixed',scenario,0]
    else:
        assert all_dumps['candidate',scenario,1]==all_dumps['unfixed',scenario,1]
print('placement byte parity verified; exit=0')
