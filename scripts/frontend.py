def independent(k, v):
    if k == "lib/arm64-v8a/libandroidfrontend.so":
        # androidfrontend.cpp updateCandidatesBulk: raise both 16-element limits to 100.
        import hashlib

        assert (
            hashlib.sha256(v).hexdigest()
            == "5c8eba97e36633c6ef1f4291da8c74964db1d26fd9f072751ec26f14c23d4b2f"
        )
        assert v[0x12860:0x12868] == bytes.fromhex("1f40007108028052")
        return v[:0x12860] + bytes.fromhex("1f900171880c8052") + v[0x12868:]
    return v
