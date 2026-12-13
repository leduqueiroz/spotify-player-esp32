#!/usr/bin/env python3
"""Obtém um refresh token do Spotify e grava as credenciais em ../secrets.h.

Uso (no Terminal, a partir da pasta do projeto):
    python3 tools/get_refresh_token.py

Só usa a biblioteca padrão. Nenhuma credencial é impressa na tela.
Pré-requisito: o app no developer.spotify.com precisa ter a Redirect URI
exatamente igual a http://127.0.0.1:8888/callback
"""

import base64
import getpass
import http.server
import json
import os
import re
import secrets
import shutil
import sys
import tempfile
import time
import urllib.error
import urllib.parse
import urllib.request
import webbrowser

HOST = "127.0.0.1"
PORT = 8888
REDIRECT_URI = "http://%s:%d/callback" % (HOST, PORT)
AUTH_URL = "https://accounts.spotify.com/authorize"
TOKEN_URL = "https://accounts.spotify.com/api/token"
SCOPES = " ".join([
    "user-read-playback-state",
    "user-modify-playback-state",
    "user-read-currently-playing",
    "user-read-recently-played",
    "playlist-read-private",
    "playlist-read-collaborative",
    "user-library-read",
])
TIMEOUT_S = 300

PROJECT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SECRETS_H = os.path.join(PROJECT_DIR, "secrets.h")
SECRETS_EXAMPLE_H = os.path.join(PROJECT_DIR, "secrets.example.h")


def fail(msg):
    print("Erro: " + msg, file=sys.stderr)
    sys.exit(1)


class CallbackHandler(http.server.BaseHTTPRequestHandler):
    expected_state = ""
    result = None  # ("ok", code) ou ("erro", mensagem)

    def log_message(self, fmt, *args):
        pass  # não registra as URLs, que contêm o código de autorização

    def _reply(self, status, text):
        body = ("<!doctype html><meta charset='utf-8'>"
                "<body style='font-family:sans-serif;padding:2em'>"
                "<p>%s</p></body>" % text).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        parsed = urllib.parse.urlparse(self.path)
        if parsed.path != "/callback":
            self._reply(404, "Não encontrado.")
            return
        q = urllib.parse.parse_qs(parsed.query)
        state = q.get("state", [""])[0]
        if not secrets.compare_digest(state, CallbackHandler.expected_state):
            CallbackHandler.result = ("erro", "o parâmetro state não confere; tente de novo")
            self._reply(400, "State inválido. Volte ao Terminal.")
            return
        if "error" in q:
            CallbackHandler.result = ("erro", "autorização negada (%s)" % q["error"][0])
            self._reply(400, "Autorização negada. Volte ao Terminal.")
            return
        code = q.get("code", [""])[0]
        if not code:
            CallbackHandler.result = ("erro", "o Spotify não devolveu o código")
            self._reply(400, "Código ausente. Volte ao Terminal.")
            return
        CallbackHandler.result = ("ok", code)
        self._reply(200, "Pronto! Pode fechar esta aba e voltar ao Terminal.")


def wait_for_code(state):
    CallbackHandler.expected_state = state
    try:
        server = http.server.HTTPServer((HOST, PORT), CallbackHandler)
    except OSError as e:
        fail("não consegui abrir %s:%d (%s). A porta está em uso?" % (HOST, PORT, e))
    deadline = time.monotonic() + TIMEOUT_S
    try:
        while CallbackHandler.result is None:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                fail("tempo esgotado esperando a autorização no navegador")
            server.timeout = remaining
            server.handle_request()  # volta no timeout ou após qualquer requisição
    finally:
        server.server_close()
    kind, value = CallbackHandler.result
    if kind != "ok":
        fail(value)
    return value


def exchange_code(client_id, client_secret, code):
    basic = base64.b64encode(("%s:%s" % (client_id, client_secret)).encode()).decode()
    data = urllib.parse.urlencode({
        "grant_type": "authorization_code",
        "code": code,
        "redirect_uri": REDIRECT_URI,
    }).encode()
    req = urllib.request.Request(TOKEN_URL, data=data, method="POST", headers={
        "Authorization": "Basic " + basic,
        "Content-Type": "application/x-www-form-urlencoded",
    })
    try:
        with urllib.request.urlopen(req, timeout=30) as resp:
            payload = json.load(resp)
    except urllib.error.HTTPError as e:
        try:
            err = json.load(e)
            detail = err.get("error_description") or err.get("error") or ""
        except Exception:
            detail = ""
        fail("o Spotify recusou a troca do código (HTTP %d %s). "
             "Confira o Client ID, o Client Secret e a Redirect URI." % (e.code, detail))
    except urllib.error.URLError as e:
        fail("sem conexão com o Spotify (%s)" % e.reason)
    token = payload.get("refresh_token")
    if not token:
        fail("a resposta do Spotify não trouxe refresh_token")
    return token


def c_string(value):
    return '"' + value.replace("\\", "\\\\").replace('"', '\\"') + '"'


def write_secrets(values):
    if not os.path.exists(SECRETS_H):
        if not os.path.exists(SECRETS_EXAMPLE_H):
            fail("não achei secrets.h nem secrets.example.h em " + PROJECT_DIR)
        shutil.copyfile(SECRETS_EXAMPLE_H, SECRETS_H)
    with open(SECRETS_H, "r", encoding="utf-8") as f:
        text = f.read()
    for name, value in values.items():
        pattern = re.compile(r"^([ \t]*#define[ \t]+%s[ \t]+).*$" % re.escape(name), re.M)
        replacement = c_string(value)
        text, n = pattern.subn(lambda m: m.group(1) + replacement, text)
        if n == 0:
            text = text.rstrip("\n") + "\n#define %s %s\n" % (name, replacement)
    fd, tmp = tempfile.mkstemp(dir=PROJECT_DIR, prefix=".secrets.", suffix=".tmp")
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as f:
            f.write(text)
        os.chmod(tmp, 0o600)
        os.replace(tmp, SECRETS_H)
    except Exception:
        if os.path.exists(tmp):
            os.unlink(tmp)
        raise


def read_existing(name):
    """Lê o valor de um #define "..." do secrets.h, ou "" se não houver."""
    if not os.path.exists(SECRETS_H):
        return ""
    with open(SECRETS_H, "r", encoding="utf-8") as f:
        text = f.read()
    m = re.search(r'^[ \t]*#define[ \t]+%s[ \t]+"((?:[^"\\]|\\.)*)"' % re.escape(name), text, re.M)
    if not m:
        return ""
    return re.sub(r"\\(.)", r"\1", m.group(1))


def main():
    client_id = read_existing("SPOTIFY_CLIENT_ID")
    client_secret = read_existing("SPOTIFY_CLIENT_SECRET")
    if client_id and client_secret:
        ans = input("Usar o Client ID e o Client Secret que já estão no secrets.h? [S/n] ")
        if ans.strip().lower() in ("n", "nao", "não"):
            client_id = client_secret = ""
    if not (client_id and client_secret):
        print("Credenciais do app (developer.spotify.com > seu app > Settings).")
        client_id = input("Client ID: ").strip()
        client_secret = getpass.getpass("Client Secret (não aparece ao digitar): ").strip()
    if not client_id or not client_secret:
        fail("Client ID e Client Secret são obrigatórios")

    state = secrets.token_urlsafe(24)
    url = AUTH_URL + "?" + urllib.parse.urlencode({
        "client_id": client_id,
        "response_type": "code",
        "redirect_uri": REDIRECT_URI,
        "scope": SCOPES,
        "state": state,
        "show_dialog": "true",
    })
    print("\nAbrindo o navegador para você autorizar o app...")
    print("Se ele não abrir, copie esta URL no navegador:\n" + url + "\n")
    webbrowser.open(url)
    print("Aguardando a volta em %s (até %d s)..." % (REDIRECT_URI, TIMEOUT_S))

    code = wait_for_code(state)
    token = exchange_code(client_id, client_secret, code)
    write_secrets({
        "SPOTIFY_CLIENT_ID": client_id,
        "SPOTIFY_CLIENT_SECRET": client_secret,
        "SPOTIFY_REFRESH_TOKEN": token,
    })
    print("\nPronto: Client ID, Client Secret e refresh token gravados em " + SECRETS_H)
    print("(arquivo com permissão 600; ele está no .gitignore)")


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        print("\nCancelado.")
        sys.exit(130)
