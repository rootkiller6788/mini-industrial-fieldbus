import os, sys

BASE = os.path.dirname(os.path.abspath(__file__))

def w(relpath, content):
    fp = os.path.join(BASE, relpath)
    dn = os.path.dirname(fp)
    if dn and not os.path.exists(dn):
        os.makedirs(dn)
    with open(fp, 'wb') as f:
        f.write(content.encode('utf-8').replace(b'\r\n', b'\n'))
    lc = content.count('\n')
    print(f'  {relpath}: {lc} lines')
    return lc

total = 0
