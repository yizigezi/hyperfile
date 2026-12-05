import http.client
import json
import os
import socket
import subprocess
import sys
import tempfile
import time
import urllib.parse


def request(port, method, path, headers=None, body=None):
    connection = http.client.HTTPConnection("127.0.0.1", port, timeout=5)
    connection.request(method, path, body=body, headers=headers or {})
    response = connection.getresponse()
    result = response.status, response.getheaders(), response.read()
    connection.close()
    return result


def main():
    if len(sys.argv) != 2:
        raise SystemExit("usage: test-http-server.py <hf-server>")

    with tempfile.TemporaryDirectory(prefix="hyperfile-http-test-") as root:
        os.makedirs(os.path.join(root, "folder"))
        with open(os.path.join(root, "folder", "hello world.txt"), "wb") as file:
            file.write(b"download payload")
        with open(os.path.join(root, "folder", 'quoted "文档".txt'), "wb") as file:
            file.write(b"safe filename")
        with open(os.path.join(root, "too-large.bin"), "wb") as file:
            file.truncate(512 * 1024 * 1024 + 1)
        outside = os.path.join(root, "outside.txt")
        with open(outside, "wb") as file:
            file.write(b"outside")
        os.symlink(outside, os.path.join(root, "link.txt"))

        sock = socket.socket()
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
        sock.close()
        process = subprocess.Popen(
            [sys.argv[1], str(port), root],
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
        )
        try:
            deadline = time.time() + 10
            while time.time() < deadline:
                if process.poll() is not None:
                    raise RuntimeError(process.stderr.read())
                try:
                    status, _, _ = request(port, "GET", "/")
                    if status == 200:
                        break
                except OSError:
                    time.sleep(0.1)
            else:
                raise RuntimeError("HTTP test server did not start")

            with open("/tmp/hyperfile-update.token", encoding="ascii") as token_file:
                token = token_file.readline().strip()
            status, headers, _ = request(
                port, "POST", "/api/auth/login",
                {"X-HyperFile-Code": token},
            )
            assert status == 200, status
            cookie = next(value for name, value in headers if name.lower() == "set-cookie")
            auth = {"Cookie": cookie.split(";", 1)[0]}

            path = "/api/download?" + urllib.parse.urlencode(
                {"path": "folder/hello world.txt"}
            )
            status, headers, body = request(port, "GET", path, auth)
            assert status == 200 and body == b"download payload", (status, body)
            assert any(name.lower() == "content-disposition" and "filename*=" in value
                       for name, value in headers)
            path = "/api/download?" + urllib.parse.urlencode(
                {"path": 'folder/quoted "文档".txt'}
            )
            status, headers, body = request(port, "GET", path, auth)
            disposition = next(value for name, value in headers
                               if name.lower() == "content-disposition")
            assert status == 200 and body == b"safe filename"
            assert "%22%E6%96%87%E6%A1%A3%22.txt" in disposition and "\r" not in disposition

            for unsafe in ("../outside.txt", "link.txt"):
                status, _, _ = request(
                    port, "GET", "/api/download?" + urllib.parse.urlencode({"path": unsafe}), auth
                )
                assert status == 400, (unsafe, status)
            for encoded in ("path=%0D%0AInjected.txt", "path=%Q0"):
                status, _, _ = request(port, "GET", "/api/download?" + encoded, auth)
                assert status == 400, (encoded, status)
            status, _, body = request(
                port, "GET", "/api/download?path=too-large.bin", auth
            )
            assert status == 413 and b"512 MiB" in body, (status, body)

            status, _, body = request(port, "GET", "/apps", auth)
            assert status == 200 and "设备应用".encode("utf-8") in body
            status, _, body = request(port, "GET", "/api/apps", auth)
            assert status in (200, 500), (status, body)
            if status == 200:
                assert isinstance(json.loads(body.decode("utf-8")).get("apps"), list)
            else:
                assert b"cannot read installed app registry" in body
            for path in (
                "/api/apps/start?appid=..%2Fescape",
                "/api/apps/uninstall?appid=..%2Fescape",
            ):
                status, _, _ = request(port, "POST", path, auth)
                assert status == 400, (path, status)
            absent_id = "hf-test-not-installed-" + str(os.getpid())
            status, _, _ = request(
                port, "POST", "/api/apps/uninstall?appid=" + absent_id, auth
            )
            assert status == 403, status
            status, _, _ = request(
                port, "POST", "/api/apps/start?appid=" + absent_id, auth
            )
            assert status == 404, status
            print("HTTP download, app-page, and registry-error route tests passed")
        finally:
            if process.poll() is None:
                process.terminate()
            process.wait(timeout=5)


if __name__ == "__main__":
    main()
