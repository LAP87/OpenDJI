#!/usr/bin/env python3
"""Static HTTPS server for the OpenDJI field client (WebUSB needs a secure
context, so plain http on the LAN is not an option; self-signed cert = the
phone/browser shows one interstitial to accept, then WebUSB works).

Usage: python3 server.py [--port 8443] [--dir .]
Generates ./cert.pem+key.pem once (openssl needed).
"""
import argparse, os, ssl, socketserver, subprocess

def ensure_cert(cert: str, key: str):
    if os.path.exists(cert) and os.path.exists(key):
        return
    subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes",
                    "-keyout", key, "-out", cert, "-days", "3650",
                    "-subj", "/CN=opendji-field",
                    "-addext", "subjectAltName=IP:0.0.0.0,DNS:opendji-field"],
                   check=True)

class Handler:
    def translate_path(self, path):
        # no directory listing; index only
        return self._root + path.split("?", 1)[0].split("#", 1)[0]

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=8443)
    ap.add_argument("--dir", default=os.path.dirname(os.path.abspath(__file__)))
    ap.add_argument("--cert", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "cert.pem"))
    ap.add_argument("--key", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "key.pem"))
    a = ap.parse_args()
    ensure_cert(a.cert, a.key)
    import http.server
    socketserver.TCPServer.allow_reuse_address = True
    httpd = socketserver.ThreadingTCPServer(("0.0.0.0", a.port), http.server.SimpleHTTPRequestHandler)
    httpd.daemon_threads = True
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(a.cert, a.key)
    httpd.socket = ctx.wrap_socket(httpd.socket, server_side=True)
    print(f"serving {a.dir} on https://0.0.0.0:{a.port}")
    os.chdir(a.dir)
    httpd.serve_forever()

if __name__ == "__main__":
    main()
