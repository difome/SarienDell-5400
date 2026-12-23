from pathlib import Path
import hashlib, zipfile, urllib.request
root=Path(__file__).resolve().parents[1]/'build'
root.mkdir(exist_ok=True)
v='10.0.26100.6584'
for key,sha in [('sdk.cpp','5D31B38205BDD9AC761B4CB39FBBC6B7209B01C11194324AFC674D7D119483A0'),
                ('wdk.x64','C393D03DFB640B5C92F546B32F6770EF68CD3AAF691956E7D66D8E2C28A1B55E')]:
    pkg='microsoft.windows.'+key
    path=root/(key+'.zip')
    if not path.exists():
        urllib.request.urlretrieve(f'https://api.nuget.org/v3-flatcontainer/{pkg}/{v}/{pkg}.{v}.nupkg',path)
    with path.open('rb') as f:
        if hashlib.file_digest(f,'sha256').hexdigest().upper()!=sha:
            raise ValueError(path)
    with zipfile.ZipFile(path) as z:
        for name in z.namelist():
            if name.lower() in {'c/bin/10.0.26100.0/x64/' + tool for tool in
                                ('mc.exe', 'rc.exe', 'rcdll.dll', 'servicingcommon.dll')}:
                z.extract(name, root)
            elif name.lower().startswith(('c/include/10.0.26100.0/shared/','c/include/10.0.26100.0/km/',
                    'c/include/wdf/kmdf/1.31/','c/lib/wdf/kmdf/x64/1.31/','c/lib/10.0.26100.0/km/x64/')):
                z.extract(name,root)
