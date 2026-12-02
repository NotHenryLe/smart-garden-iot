"""provision.login: plain ThingsBoard login and CoreIOT accounts with e-mail two-factor auth."""

import json
import sys
from pathlib import Path

import httpx
import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import provision  # noqa: E402


class FakeTB:
    """Records requests and answers like ThingsBoard's auth endpoints."""

    def __init__(self, two_factor: bool, good_code: str = "123456"):
        self.two_factor = two_factor
        self.good_code = good_code
        self.calls: list[tuple[str, str, dict]] = []

    def __call__(self, request: httpx.Request) -> httpx.Response:
        params = dict(request.url.params)
        auth = request.headers.get("X-Authorization", "")
        self.calls.append((request.method, request.url.path, params))
        path = request.url.path
        if path == "/api/auth/login":
            if self.two_factor:
                return httpx.Response(200, json={"token": "pre-token", "scope": "PRE_VERIFICATION_TOKEN"})
            return httpx.Response(200, json={"token": "full-token", "refreshToken": "r"})
        if path == "/api/auth/2fa/providers":
            assert auth == "Bearer pre-token"
            return httpx.Response(200, json=[{"type": "EMAIL", "default": True, "contact": "h***@gmail.com",
                                              "minVerificationCodeSendPeriod": 30}])
        if path == "/api/auth/2fa/verification/send":
            assert auth == "Bearer pre-token"
            return httpx.Response(200)
        if path == "/api/auth/2fa/verification/check":
            assert auth == "Bearer pre-token"
            if params.get("verificationCode") == self.good_code:
                return httpx.Response(200, json={"token": "full-token", "refreshToken": "r"})
            return httpx.Response(400, json={"status": 400, "message": "Verification code is incorrect"})
        if path == "/api/auth/user":
            ok = auth == "Bearer full-token"
            return httpx.Response(200 if ok else 403, json={"authority": "TENANT_ADMIN"} if ok else {})
        return httpx.Response(404)


def login(fake, prompt=None):
    return provision.login("https://tb.example", "me@example.com", "pw", code_prompt=prompt,
                           transport=httpx.MockTransport(fake))


def test_plain_login_uses_the_token_directly():
    fake = FakeTB(two_factor=False)
    tb = login(fake)
    assert tb.get("/api/auth/user").status_code == 200
    assert [c[1] for c in fake.calls] == ["/api/auth/login", "/api/auth/user"]


def test_email_two_factor_sends_a_code_and_checks_what_the_user_types():
    fake = FakeTB(two_factor=True)
    prompts = []

    def prompt(text):
        prompts.append(text)
        return " 123456 \n"

    tb = login(fake, prompt)
    assert tb.get("/api/auth/user").status_code == 200
    paths = [c[1] for c in fake.calls]
    assert paths[:4] == ["/api/auth/login", "/api/auth/2fa/providers", "/api/auth/2fa/verification/send",
                         "/api/auth/2fa/verification/check"]
    assert fake.calls[2][2] == {"providerType": "EMAIL"}
    assert fake.calls[3][2] == {"providerType": "EMAIL", "verificationCode": "123456"}
    assert len(prompts) == 1 and "h***@gmail.com" in prompts[0]


def test_wrong_code_fails_with_a_clear_message():
    fake = FakeTB(two_factor=True)
    with pytest.raises(RuntimeError, match="incorrect"):
        login(fake, lambda _text: "000000")


def test_two_factor_without_a_prompt_explains_what_to_do():
    fake = FakeTB(two_factor=True)
    with pytest.raises(RuntimeError, match="two-factor"):
        login(fake, None)
    assert "/api/auth/2fa/verification/send" not in [c[1] for c in fake.calls]


def test_environment_variables_override_the_dotenv_file(tmp_path, monkeypatch):
    dotenv = tmp_path / ".env"
    dotenv.write_text("TB_URL=https://app.coreiot.io\nTB_USER=cloud@example.com\nTB_PASSWORD=x\n", encoding="utf-8")
    monkeypatch.setenv("TB_URL", "http://localhost:9090")
    monkeypatch.delenv("TB_USER", raising=False)
    env = provision.load_env(dotenv)
    assert env["TB_URL"] == "http://localhost:9090"
    assert env["TB_USER"] == "cloud@example.com"
