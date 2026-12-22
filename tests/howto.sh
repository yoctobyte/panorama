#!/bin/sh
# How-to (feature-help-howto-ai): "? question" in search answers from
# data/howto.txt (Enter shows the answer); panorama-ask without a model
# server gives the closest entries and the setup step (nothing is set up).
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$(dirname "${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}")
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$T/cfg"
XDG_CONFIG_HOME="$T/cfg" PANORAMA_MOD=alt PANORAMA_SIZE=1280x720 WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1 \
timeout 30 "$OUT/panorama" -s "sleep 1; wtype -M alt -k space -m alt; sleep 0.5; wtype '? how can I lock my screen'; sleep 0.8; wtype -k Return; sleep 0.5; kill \$PANORAMA_PID" > "$T/log" 2>&1
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
grep -q 'how-to: How do I lock the screen?' "$T/log" && ok "search: ? question: the right how-to first; Enter shows it" || no "how-to: $(grep -i 'how-to' "$T/log")"
PANORAMA_AI_URL=http://127.0.0.1:9 "$OUT/panorama-ask" "how do I change the theme" > "$T/ask" 2>&1
grep -q 'No local AI model answers' "$T/ask" && grep -q 'How do I change the theme?' "$T/ask" && grep -q 'ollama pull' "$T/ask" &&
	ok "panorama-ask without a model: the how-to's answer and the setup step" || no "ask: $(head -5 "$T/ask")"
# an OpenAI-style server (fake, loopback, a bearer key): the chat API, the key from a file
cat > "$T/fake.py" <<'PY'
import http.server, json, sys
class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_GET(self):
        self.send_response(200 if self.path == "/health" else 404); self.end_headers(); self.wfile.write(b"{}")
    def do_POST(self):
        body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        ok = self.path == "/v1/chat/completions" and self.headers.get("Authorization") == "Bearer s3cret" and body["messages"][1]["content"]
        self.send_response(200 if ok else 401); self.end_headers()
        self.wfile.write(json.dumps({"choices": [{"message": {"content": "Press MOD+L."}}]}).encode())
s = http.server.HTTPServer(("127.0.0.1", 0), H)
print(s.server_port, flush=True)
s.serve_forever()
PY
python3 -I "$T/fake.py" > "$T/port" & FP=$!
trap 'kill $FP 2>/dev/null; rm -rf "$T"' EXIT
i=0; while [ ! -s "$T/port" ] && [ $i -lt 30 ]; do sleep 0.1; i=$((i + 1)); done
echo s3cret > "$T/key"
PANORAMA_AI_URL=http://127.0.0.1:$(cat "$T/port") PANORAMA_AI_KEY_FILE=$T/key "$OUT/panorama-ask" "how do I lock" > "$T/ask2" 2>&1
kill $FP
grep -q 'Press MOD+L.' "$T/ask2" && ok "panorama-ask: an OpenAI-style server, the key from a file" || no "openai: $(cat "$T/ask2")"
exit $fail
