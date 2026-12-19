"""Log in to Spotify on this PC (PKCE) and store tokens for development tools.

The user logs in in their own browser; this tool never sees the password.
  python tools/spotify_login.py            # log in (opens the browser)
  python tools/spotify_login.py --refresh  # refresh the stored token

Client ID: .secrets/client_id.txt (32 hex digits). Tokens: .secrets/spotify_token.json.
Both live in .secrets/, which is git-ignored.
"""
import base64
import hashlib
import http.server
import json
import pathlib
import secrets
import sys
import time
import urllib.parse
import urllib.request
import webbrowser

ROOT = pathlib.Path(__file__).resolve().parent.parent
SECRETS = ROOT / ".secrets"
CLIENT_ID_FILE = SECRETS / "client_id.txt"
TOKEN_FILE = SECRETS / "spotify_token.json"
REDIRECT_URI = "http://127.0.0.1:8989/login"
AUTHORIZE_URL = "https://accounts.spotify.com/authorize"
TOKEN_URL = "https://accounts.spotify.com/api/token"
SCOPES = (
    "user-read-playback-state user-modify-playback-state user-read-currently-playing "
    "user-read-recently-played playlist-read-private playlist-read-collaborative "
    "user-library-read user-library-modify"
)


def b64url(data: bytes) -> str:
    return base64.urlsafe_b64encode(data).rstrip(b"=").decode()


def client_id() -> str:
    cid = CLIENT_ID_FILE.read_text(encoding="utf-8").strip()
    if len(cid) != 32 or any(c not in "0123456789abcdefABCDEF" for c in cid):
        raise SystemExit(f"{CLIENT_ID_FILE} must hold a 32-hex-digit Client ID")
    return cid


def post_token(form: dict) -> dict:
    data = urllib.parse.urlencode(form).encode()
    req = urllib.request.Request(TOKEN_URL, data=data, headers={"Content-Type": "application/x-www-form-urlencoded"})
    try:
        with urllib.request.urlopen(req, timeout=20) as r:
            return json.load(r)
    except urllib.error.HTTPError as e:
        body = e.read().decode("utf-8", "replace")
        raise SystemExit(f"token endpoint returned {e.code}: {body}")


def save(tok: dict, cid: str, authorized_at: float, old: dict | None = None) -> dict:
    refresh = tok.get("refresh_token") or (old or {}).get("refresh_token")  # rotation rule
    out = {
        "client_id": cid,
        "access_token": tok["access_token"],
        "refresh_token": refresh,
        "expires_at": int(time.time()) + int(tok.get("expires_in", 3600)),
        "authorized_at": int(authorized_at),
        "scope": tok.get("scope", ""),
    }
    SECRETS.mkdir(exist_ok=True)
    TOKEN_FILE.write_text(json.dumps(out, indent=2), encoding="utf-8")
    return out


def refresh() -> dict:
    old = json.loads(TOKEN_FILE.read_text(encoding="utf-8"))
    tok = post_token({"client_id": old["client_id"], "grant_type": "refresh_token", "refresh_token": old["refresh_token"]})
    return save(tok, old["client_id"], old["authorized_at"], old)


def access_token() -> str:
    """Valid access token for other tools (refreshes 90 s before expiry)."""
    if not TOKEN_FILE.exists():
        raise SystemExit("not logged in: run python tools/spotify_login.py")
    tok = json.loads(TOKEN_FILE.read_text(encoding="utf-8"))
    if time.time() >= tok["expires_at"] - 90:
        tok = refresh()
    return tok["access_token"]


def login() -> None:
    cid = client_id()
    verifier = b64url(secrets.token_bytes(32))
    challenge = b64url(hashlib.sha256(verifier.encode()).digest())
    state = b64url(secrets.token_bytes(12))
    url = AUTHORIZE_URL + "?" + urllib.parse.urlencode(
        {
            "client_id": cid,
            "response_type": "code",
            "redirect_uri": REDIRECT_URI,
            "code_challenge_method": "S256",
            "code_challenge": challenge,
            "state": state,
            "scope": SCOPES,
        },
        quote_via=urllib.parse.quote,
    )
    result: dict = {}

    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self):  # noqa: N802
            parsed = urllib.parse.urlparse(self.path)
            if parsed.path != "/login":
                self.send_response(404)
                self.end_headers()
                return
            q = urllib.parse.parse_qs(parsed.query)
            msg = "已登入，可以關掉這一頁。"
            if q.get("state", [""])[0] != state:
                msg = "state 不符，請重新執行登入工具。"
            elif "error" in q:
                msg = "Spotify 拒絕了登入：" + q["error"][0]
            else:
                result["code"] = q.get("code", [""])[0]
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.end_headers()
            self.wfile.write(f"<!doctype html><meta charset=utf-8><h2>{msg}</h2>".encode())

        def log_message(self, *args):
            pass

    server = http.server.HTTPServer(("127.0.0.1", 8989), Handler)
    server.timeout = 1
    print("瀏覽器會打開 Spotify 登入頁面，請在那裡登入並同意。")
    webbrowser.open(url)
    deadline = time.time() + 600
    while "code" not in result and time.time() < deadline:
        server.handle_request()
    server.server_close()
    if not result.get("code"):
        raise SystemExit("沒有收到登入結果（逾時或被拒絕）")
    tok = post_token(
        {
            "client_id": cid,
            "grant_type": "authorization_code",
            "code": result["code"],
            "redirect_uri": REDIRECT_URI,
            "code_verifier": verifier,
        }
    )
    saved = save(tok, cid, time.time())
    print("登入成功。scope:", saved["scope"])


if __name__ == "__main__":
    if "--refresh" in sys.argv:
        refresh()
        print("token refreshed")
    else:
        login()
