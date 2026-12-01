"""Validates migration from an older sketch with published sample credentials."""

from pathlib import Path
from tempfile import TemporaryDirectory
from unittest import TestCase, main

import import_bridge_config


SAMPLE = '''
const char* WIFI_SSID = "TestWiFi";
const char* WIFI_PASS = "test-pass";
const char* MQTT_HOST = "mqtts.heclouds.com";
const uint16_t MQTT_PORT = 1883;
const char* PRODUCT_ID = "238322";
const char* DEVICE_NAME = "mqtts-test-device";
const char* AUTH_TOKEN = "version=2018-10-31&res=products%2F238322%2Fdevices%2Fmqtts-test-device&et=7557387130&method=sha1&sign=Rs0u%2FKnyoK5%2FMuKo5xKa0tW%2BWqY%3D";
String TOPIC_UP = "$dp";
'''


class ImportTests(TestCase):
    def test_imports_login_but_not_legacy_topic(self):
        with TemporaryDirectory() as directory:
            source = Path(directory) / "old.ino"
            output = Path(directory) / "local_config.h"
            source.write_text(SAMPLE, encoding="utf-8")
            import_bridge_config.import_config(source, output)
            config = output.read_text(encoding="utf-8")
            self.assertIn('#define PILL_DEVICE_NAME "mqtts-test-device"', config)
            self.assertIn("PILL_DEVICE_TOKEN", config)
            self.assertNotIn("$dp", config)

    def test_rejects_token_for_another_device(self):
        with TemporaryDirectory() as directory:
            source = Path(directory) / "old.ino"
            output = Path(directory) / "local_config.h"
            source.write_text(SAMPLE.replace('DEVICE_NAME = "mqtts-test-device"',
                                             'DEVICE_NAME = "other-device"'), encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "Token resource"):
                import_bridge_config.import_config(source, output)
            self.assertFalse(output.exists())


if __name__ == "__main__":
    main()
