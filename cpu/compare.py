from pathlib import Path
import csv, collections
base=Path(__file__).resolve().parents[1]/"build/cpu"
groups=collections.defaultdict(list)
with (base/"all-core.csv").open() as data:
    for row in csv.DictReader(data):
        if int(row['request'])==int(row['run'][5:7]) and float(row['busy_pct'])>90:
            groups[row['run']].append(row)
for run,rows in groups.items():
    full=[r for r in rows if int(r['transition'])==0] or rows
    def peak(field):return max(int(r[field]) for r in full)
    def avg(items,field):
        return round(sum(float(r[field])*float(r['interval_ms']) for r in items)/sum(float(r['interval_ms']) for r in items),2)
    flags=[r for r in full if int(r['active_limit_bits'],16)&1024]
    assert not any(int(r['thermal_status'],16) or int(r['active_limit_bits'],16)&3 for r in full)
    print(run, 's',round(sum(float(r['interval_ms']) for r in full)/1000,3),'core/package',peak('max_core_C'),peak('pkg_C'),'MHz',avg(full,'avg_MHz'),'W',avg(full,'pkg_W'),'PL1 samples',len(flags),'first at',flags[0]['elapsed_ms'] if flags else '-')
