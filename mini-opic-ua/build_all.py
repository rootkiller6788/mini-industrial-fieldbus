import os, sys
BASE = os.path.dirname(os.path.abspath(__file__))
def w(relpath, content):
    fp = os.path.join(BASE, relpath)
    os.makedirs(os.path.dirname(fp), exist_ok=True)
    with open(fp, "w", encoding="utf-8") as f:
        f.write(content)
    print(f"Created {relpath} ({len(content.splitlines())} lines)")
