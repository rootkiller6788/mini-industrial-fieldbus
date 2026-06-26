
import os
BASE = r"F:
ano-everything\mini-electronic-info. mini-industrial-fieldbus\mini-fieldbus-gateway"
def w(rel, content):
    full = os.path.join(BASE, rel)
    os.makedirs(os.path.dirname(full), exist_ok=True)
    with open(full, "w", encoding="utf-8") as f:
        f.write(content)
    return content.count(chr(10))
print("Builder ready")
