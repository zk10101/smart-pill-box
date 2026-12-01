"""Import credentials from an older ESP-01S sketch into ignored local_config.h."""

import argparse
import ast
import os
from pathlib import Path
import re
import time
from urllib.parse import parse_qs


OUTPUT = Path(__file__).with_name("local_config.h")
NAMES = (
    "WIFI_SSID",
    "WIFI_PASS",
    "MQTT_HOST",
    "PRODUCT_ID",
    "DEVICE_NAME",
    "AUTH_TOKEN",
)


def read_constant(source: str, name: str) -> tuple[str, str]:
    match = re.search(
        rf'^\s*const\s+char\s*\*\s*{name}\s*=\s*("(?:\\.|[^"\\])*")\s*;',
        source,
        re.MULTILINE,
    )
    if match is None:
        raise ValueError(f"Missing string constant: {name}")
    literal = match.group(1)
    value = ast.literal_eval(literal)
    if not isinstance(value, str):
        raise ValueError(f"Not a string constant: {name}")
    return literal, value


def import_config(source_path: Path, output_path: Path = OUTPUT) -> None:
    if output_path.exists():
        raise FileExistsError(f"{output_path} already exists; move it aside before importing.")

    source = source_path.read_text(encoding="utf-8")
    constants = {name: read_constant(source, name) for name in NAMES}
    values = {name: pair[1] for name, pair in constants.items()}
    if values["MQTT_HOST"] != "mqtts.heclouds.com":
        raise ValueError("The source sketch is not configured for OneNET MQTTS.")
    port = re.search(r"\bMQTT_PORT\s*=\s*(\d+)\s*;", source)
    if port is None or port.group(1) != "1883":
        raise ValueError("Expected the OneNET MQTTS plain MQTT port 1883.")
    token = parse_qs(values["AUTH_TOKEN"], strict_parsing=True)
    resource = f'products/{values["PRODUCT_ID"]}/devices/{values["DEVICE_NAME"]}'
    if token.get("res") != [resource]:
        raise ValueError("Token resource does not match product ID and device name.")
    if token.get("version") != ["2018-10-31"] or token.get("method") not in (["sha1"], ["sha256"]):
        raise ValueError("Unsupported OneNET token version or signature method.")
    try:
        expiry = int(token["et"][0])
    except (KeyError, ValueError, IndexError) as exc:
        raise ValueError("Token expiration is missing or invalid.") from exc
    if expiry <= int(time.time()) or not token.get("sign"):
        raise ValueError("The token is expired or missing its signature.")

    content = (
        "#pragma once\n"
        "// Imported locally from an older sketch. Do not commit this file.\n"
        f'#define PILL_WIFI_SSID {constants["WIFI_SSID"][0]}\n'
        f'#define PILL_WIFI_PASSWORD {constants["WIFI_PASS"][0]}\n'
        f'#define PILL_PRODUCT_ID {constants["PRODUCT_ID"][0]}\n'
        f'#define PILL_DEVICE_NAME {constants["DEVICE_NAME"][0]}\n'
        f'#define PILL_DEVICE_TOKEN {constants["AUTH_TOKEN"][0]}\n'
        f"#define PILL_TOKEN_EXPIRES_AT {expiry}UL\n"
    )
    flags = os.O_WRONLY | os.O_CREAT | os.O_EXCL
    descriptor = os.open(output_path, flags, 0o600)
    with os.fdopen(descriptor, "w", encoding="utf-8", newline="\n") as file:
        file.write(content)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sketch", type=Path, help="Path to the old ESP-01S .ino file")
    args = parser.parse_args()
    try:
        import_config(args.sketch)
    except (OSError, ValueError) as exc:
        parser.error(str(exc))
    print("Imported Wi-Fi and OneNET credentials into ignored local_config.h.")
    print("The older $dp topic and UART debug prints were deliberately not imported.")


if __name__ == "__main__":
    main()
