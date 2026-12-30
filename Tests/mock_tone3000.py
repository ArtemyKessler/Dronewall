"""Local stand-in for the TONE3000 API, for tests only. Usage: mock_tone3000.py PORT MODELS_DIR"""
import base64, hashlib, io, json, struct, sys, zlib, wave
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse, parse_qs, urlencode
port, models = int(sys.argv[1]), sys.argv[2]; O = f"http://127.0.0.1:{port}"
codes, access, refresh, n = {}, set(), set(), [0]
def png():
    raw = b"".join(b"\0" + bytes([40 + y, 60, 70 + (x // 8 % 2) * 60]) * 1 if 0 else b"\0" + b"".join(bytes([60 + (x // 16 + y // 16) % 2 * 90, 60, 50]) for x in range(160)) for y in range(120) for x in [0])
    c = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    return b"\x89PNG\r\n\x1a\n" + c(b"IHDR", struct.pack(">IIBBBBB", 160, 120, 8, 2, 0, 0, 0)) + c(b"IDAT", zlib.compress(raw)) + c(b"IEND", b"")
def wav():
    b = io.BytesIO(); w = wave.open(b, "wb"); w.setnchannels(1); w.setsampwidth(2); w.setframerate(48000)
    w.writeframes(b"".join(struct.pack("<h", int(20000 * (0.98 ** i) * (1 if i % 7 < 4 else -1))) for i in range(2000))); w.close(); return b.getvalue()
def tone(i, title, gear, fmt): return dict(id=i, title=title, gear=gear, format=fmt, license="t3k", url=f"https://www.tone3000.com/tones/{i}", images=[O + "/img.png"], user=dict(id=1, username="mock", display_name="Mock Maker"), models_count=2)
def model(i, t, name, ext): return dict(id=i, tone_id=t, name=name, model_url=f"{O}/api/v1/models/{i}/download/file{ext}", size="standard", architecture_version="2")
tries = {}
T = {100: tone(100, "Mock tall amp with a rather long title", "amp", "nam"), 200: tone(200, "Mock 4x12", "cab", "ir"), 300: tone(300, "Mock full rig", "amp-cab", "nam"), 600: tone(600, "Corrupt", "amp", "nam")}
M = {100: [model(1001, 100, "gain 4.5", ".nam"), model(1002, 100, "gain 9", ".nam")], 200: [model(2001, 200, "SM57", ".wav")], 300: [model(3001, 300, "rig", ".nam")], 600: [model(6001, 600, "bad", ".nam")]}
for t, name in ((700, "gzip"), (720, "drops once"), (730, "html"), (740, "zip")):
    T[t] = tone(t, name, "amp", "nam"); M[t] = [model(t * 10 + 1, t, name, ".nam")]
class H(BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def out(self, s, b, t="application/json", h={}):
        b = json.dumps(b).encode() if isinstance(b, (dict, list)) else b
        self.send_response(s); self.send_header("Content-Type", t); self.send_header("Content-Length", str(len(b)))
        for k, v in h.items(): self.send_header(k, v)
        self.end_headers(); self.wfile.write(b)
    def issue(self):
        n[0] += 1; a, r = f"acc{n[0]}", f"refresh{n[0]}"; access.add(a); refresh.add(r)
        self.out(200, dict(access_token=a, refresh_token=r, token_type="bearer", expires_in=61 if n[0] == 1 else 3600, scope=""))
    def do_POST(self):
        body = self.rfile.read(int(self.headers["Content-Length"]))
        if body.startswith(b"\r\n"):  # JUCE 7 on Linux sends one blank line too many; Windows must not
            print("QUIRK blank line before body", self.headers["User-Agent"], flush=True); body = body[2:] + self.rfile.read(2)
        q = {k: v[0] for k, v in parse_qs(body.decode()).items()}
        if q["grant_type"] == "refresh_token":
            if q["refresh_token"] not in refresh: return self.out(400, dict(error="invalid_grant"))
            refresh.discard(q["refresh_token"]); return self.issue()
        c = codes.pop(q["code"], None); ch = base64.urlsafe_b64encode(hashlib.sha256(q["code_verifier"].encode()).digest()).decode().rstrip("=")
        if not c or c["code_challenge"] != ch or c["redirect_uri"] != q["redirect_uri"] or c["client_id"] != q["client_id"]: return self.out(400, dict(error="invalid_grant"))
        self.issue()
    def do_GET(self):
        u = urlparse(self.path); q = {k: v[0] for k, v in parse_qs(u.query).items()}; p = u.path
        if p == "/img.png": return self.out(200, png(), "image/png")
        if p.endswith("/oauth/authorize"):
            assert q["code_challenge_method"] == "S256" and q["architecture"] == "2" and q["redirect_uri"].startswith("http://127.0.0.1:"), q
            r = dict(state=q["state"]); k = f"code{len(codes)}{n[0]}"
            if q.get("mock") == "cancel": r["canceled"] = "true"
            else: codes[k] = q; r.update(code=k, tone_id=100)
            if q.get("mock") == "badstate": r["state"] = "forged"
            return self.out(302, b"", h={"Location": q["redirect_uri"] + "?" + urlencode(r)})
        if self.headers.get("Authorization", "")[7:] not in access: return self.out(401, dict(error="unauthorized"))
        s = p.split("/")
        if p.startswith("/api/v1/tones/"):
            i = int(s[4]); return self.out(500, dict(error="boom")) if i == 500 else self.out(200, T[i]) if i in T else self.out(404, dict(error="not_found"))
        if p == "/api/v1/models": d = M[int(q["tone_id"])]; return self.out(200, dict(data=d, page=1, page_size=100, total=len(d), total_pages=1))
        i = int(s[4]); nam = open(models + "/A2.nam", "rb").read()
        if i in (7001, 7201, 7301, 7401):
            import gzip; tries[i] = tries.get(i, 0) + 1
            if i == 7001: return self.out(200, gzip.compress(nam), "application/json", {"Content-Encoding": "gzip"})
            if i == 7201 and tries[i] == 1:  # connection drops once
                self.send_response(200); self.end_headers(); self.wfile.write(nam[:300000]); return
            if i == 7301: return self.out(200, b"<html>login</html>", "text/html")
            if i == 7401:
                import zipfile; z = io.BytesIO(); f = zipfile.ZipFile(z, "w", zipfile.ZIP_DEFLATED); f.writestr("a/x.nam", nam); f.close(); return self.out(200, z.getvalue(), "application/zip")
            return self.out(200, nam, "application/octet-stream")
        self.out(200, wav() if i == 2001 else b"{ not a model" if i == 6001 else open(models + "/A2.nam", "rb").read(), "application/octet-stream")
ThreadingHTTPServer(("127.0.0.1", port), H).serve_forever()
