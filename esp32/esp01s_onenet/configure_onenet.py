"""Create an ignored ESP-01S configuration from a OneNET MQTTS device key."""

import base64
import getpass
import hashlib
import hmac
import os
from pathlib import Path
import time
from urllib.parse import quote


OUTPUT = Path(__file__).with_name("local_config.h")
VERSION = "2018-10-31"


def c_string(value: str) -> str:
    return '"' + value.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n") + '"'


def make_token(product_id: str, device_name: str, device_key: str,
               expiry: int, method: str = "sha256") -> str:
    try:
        signing_key = base64.b64decode(device_key, validate=True)
    except ValueError as exc:
        raise ValueError("The device key is not valid Base64.") from exc
    if not signing_key:
        raise ValueError("The device key is empty.")
    if method not in ("sha1", "sha256"):
        raise ValueError("Unsupported signature method.")

    resource = f"products/{product_id}/devices/{device_name}"
    message = f"{expiry}\n{method}\n{resource}\n{VERSION}".encode("utf-8")
    digest = getattr(hashlib, method)
    sign = base64.b64encode(hmac.new(signing_key, message, digest).digest()).decode("ascii")
    return (
        f"version={VERSION}&res={quote(resource, safe='')}&et={expiry}"
        f"&method={method}&sign={quote(sign, safe='')}"
    )


def main() -> None:
    if OUTPUT.exists():
        raise SystemExit(f"{OUTPUT} already exists. Move it aside before regenerating the token.")

    ssid = input("2.4 GHz Wi-Fi SSID: ").strip()
    wifi_password = getpass.getpass("Wi-Fi password (hidden): ")
    product_id = input("OneNET MQTTS product ID (blank for Wi-Fi only): ").strip()
    device_name = ""
    device_key = ""
    if product_id:
        device_name = input("OneNET device name: ").strip()
        device_key = getpass.getpass("OneNET device key (hidden): ").strip()
    if not ssid or (product_id and (not device_name or not device_key)):
        raise SystemExit("Wi-Fi SSID is required; complete device name and key if product ID is set.")
    if any(c in product_id + device_name for c in "/?#&=\n\r"):
        raise SystemExit("Invalid character in product ID or device name.")

    expiry = 0
    token = ""
    if product_id:
        try:
            expiry = int(time.time()) + 30 * 24 * 60 * 60
            token = make_token(product_id, device_name, device_key, expiry)
        except ValueError as exc:
            raise SystemExit(str(exc)) from exc
    contents = (
        "#pragma once\n"
        "// Generated locally. Do not commit this file.\n"
        f"#define PILL_WIFI_SSID {c_string(ssid)}\n"
        f"#define PILL_WIFI_PASSWORD {c_string(wifi_password)}\n"
        f"#define PILL_PRODUCT_ID {c_string(product_id)}\n"
        f"#define PILL_DEVICE_NAME {c_string(device_name)}\n"
        f"#define PILL_DEVICE_TOKEN {c_string(token)}\n"
        f"#define PILL_TOKEN_EXPIRES_AT {expiry}UL\n"
    )
    flags = os.O_WRONLY | os.O_CREAT | os.O_EXCL
    fd = os.open(OUTPUT, flags, 0o600)
    with os.fdopen(fd, "w", encoding="utf-8", newline="\n") as output:
        output.write(contents)
    if product_id:
        print(f"Wrote {OUTPUT}. Token expires at Unix time {expiry}; regenerate after 30 days.")
    else:
        print(f"Wrote {OUTPUT} in Wi-Fi-only mode. MQTT remains off until OneNET is configured.")


if __name__ == "__main__":
    main()
