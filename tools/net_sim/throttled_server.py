# Range-capable server that models a throttling CDN: every TCP connection gets a fixed rate for its whole life,
# fast with probability 1-p_slow, slow otherwise; each request pays a fixed latency.
import http.server, socketserver, os, re, sys, time, random
F=sys.argv[1]; FAST=float(sys.argv[2])*1e6; SLOW=float(sys.argv[3])*1e6; PSLOW=float(sys.argv[4]); LAT=float(sys.argv[5]); SEED=int(sys.argv[6]); PORT=int(sys.argv[7])
SZ=os.path.getsize(F); R=random.Random(SEED); data=open(F,'rb').read()
class H(http.server.BaseHTTPRequestHandler):
    protocol_version="HTTP/1.1"
    def log_message(self,*a): pass
    def setup(self):
        super().setup(); self.rate = SLOW if R.random()<PSLOW else FAST
    def do_GET(self):
        time.sleep(LAT)
        rng=self.headers.get("Range"); a,b=0,SZ-1
        if rng:
            m=re.match(r"bytes=(\d+)-(\d*)",rng); a=int(m.group(1)); b=min(int(m.group(2)) if m.group(2) else SZ-1,SZ-1)
            self.send_response(206); self.send_header("Content-Range",f"bytes {a}-{b}/{SZ}")
        else: self.send_response(200)
        self.send_header("Content-Length",str(b-a+1)); self.send_header("Accept-Ranges","bytes"); self.end_headers()
        pos=a; t=time.monotonic(); BL=65536
        try:
            while pos<=b:
                n=min(BL,b-pos+1); self.wfile.write(data[pos:pos+n]); pos+=n
                t+=n/self.rate; d=t-time.monotonic()
                if d>0: time.sleep(d)
        except (BrokenPipeError,ConnectionResetError): pass
class S(socketserver.ThreadingMixIn,http.server.HTTPServer): daemon_threads=True; request_queue_size=128
S(("127.0.0.1",PORT),H).serve_forever()
