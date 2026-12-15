import struct

iso_path = '~/Games/Melee/melee.iso'
with open(iso_path, 'rb') as f:
    f.seek(0x424)
    fst_off, fst_size = struct.unpack('>II', f.read(8))
    f.seek(fst_off)
    fst = f.read(fst_size)

root_type, root_off, root_size = struct.unpack('>III', fst[:12])
count = root_size
name_table = count * 12
print('fst_size', fst_size, 'count', count, 'name_table', name_table)

entries = []
for i in range(count):
    type_name, offset, size = struct.unpack('>III', fst[i*12:i*12+12])
    is_dir = (type_name >> 24) & 0xFF
    name_off = type_name & 0xFFFFFF
    if name_off == 0:
        name = ''
    else:
        start = name_table + name_off
        end = fst.find(b'\0', start)
        name = fst[start:end].decode('latin1')
    entries.append((is_dir, name, offset, size, i))

print('entries', len(entries))
for e in entries[:20]:
    print(e[:4])

targets = {}
for e in entries:
    if e[0] == 0 and e[1]:
        targets.setdefault(e[1], e)

for name in ['PlCo.dat', 'PdPm.dat', 'PlMr.dat', 'PlYs.dat', 'PlFx.dat',
             'PlFc.dat', 'PlPk.dat', 'PlPp.dat', 'PlLk.dat', 'PlCl.dat',
             'PlDr.dat', 'PlFe.dat', 'PlGn.dat', 'PlKb.dat', 'PlKp.dat',
             'PlLg.dat', 'PlMs.dat', 'PlMt.dat', 'PlNs.dat', 'PlPe.dat',
             'PlPr.dat', 'PlSk.dat', 'PlSs.dat']:
    if name in targets:
        print('found', name, targets[name][2], targets[name][3])
    else:
        print('missing', name)
