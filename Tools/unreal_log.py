"""Read redirected Unreal logs from PowerShell 7 or Windows PowerShell 5.1."""


def read_log(path):
    raw = path.read_bytes()
    encoding = "utf-16" if raw.startswith((b"\xff\xfe", b"\xfe\xff")) else "utf-8-sig"
    return raw.decode(encoding, errors="replace")
