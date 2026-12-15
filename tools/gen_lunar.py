import datetime, sxtwl
from lunardate import LunarDate

Y0, Y1 = 2026, 2030
d0 = datetime.date(Y0,1,1); d1 = datetime.date(Y1,12,31)
n = (d1-d0).days+1
months=[]; days=[]; leaps=[]
d=d0
while d<=d1:
    ld = LunarDate.fromSolarDate(d.year,d.month,d.day)
    months.append(ld.month); days.append(ld.day); leaps.append(1 if ld.isLeapMonth else 0)
    d += datetime.timedelta(days=1)

# 节气 2026..2030
allq=set()
for y in range(Y0-1, Y1+2):
    for x in sxtwl.getJieQiByYear(y):
        t = sxtwl.JD2DD(x.jd)
        allq.add((int(t.Y), int(t.M), int(t.D), int(x.jqIndex)))
rows=sorted(allq)
jq_m=[]; jq_d=[]; jq_i=[]
for y in range(Y0, Y1+1):
    ry=[r for r in rows if r[0]==y]
    assert len(ry)==24, (y,len(ry))
    for _,m,dd,i in ry:
        jq_m.append(m); jq_d.append(dd); jq_i.append(i)

with open('lunar.h','w') as f:
    f.write('#ifndef LUNAR_H\n#define LUNAR_H\n#include <stdint.h>\n')
    f.write('#define LUNAR_Y0 2026\n#define LUNAR_Y1 2030\n#define LUNAR_NDAYS %d\n' % n)
    f.write('#define JQ_NYEAR 5\n#define JQ_N 120\n')
    f.write('const uint8_t LUNAR_M[%d] = {%s};\n' % (n, ','.join(str(v) for v in months)))
    f.write('const uint8_t LUNAR_D[%d] = {%s};\n' % (n, ','.join(str(v) for v in days)))
    f.write('const uint8_t LUNAR_LEAP[%d] = {%s};\n' % (n, ','.join(str(v) for v in leaps)))
    f.write('const uint8_t JQ_M[120] = {%s};\n' % ','.join(str(v) for v in jq_m))
    f.write('const uint8_t JQ_D[120] = {%s};\n' % ','.join(str(v) for v in jq_d))
    f.write('const uint8_t JQ_I[120] = {%s};\n' % ','.join(str(v) for v in jq_i))
    f.write('#endif\n')
print('lunar days', n, 'fenji', len(jq_m))
print('2026-12-15:', months[(datetime.date(2026,12,15)-d0).days], days[(datetime.date(2026,12,15)-d0).days], leaps[(datetime.date(2026,12,15)-d0).days])
