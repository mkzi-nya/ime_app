"""Share frequency evidence across spellings without changing output text."""

def variants(word):
    forms = {word}
    for old, new in (("喫","吃"), ("臺","台"), ("裏","裡"), ("説","說"), ("綫","線"), ("羣","群"), ("爲","為"), ("纔","才")):
        if old in word:
            forms.update([w.replace(old, new) for w in forms])
    return sorted(forms)
