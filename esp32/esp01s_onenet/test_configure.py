"""Checks the OneNET token against the official published example."""

from contextlib import redirect_stdout
import io
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest import TestCase, main, mock

import configure_onenet


class TokenTests(TestCase):
    def test_official_device_token_example(self):
        token = configure_onenet.make_token(
            "238322",
            "mqtts-test-device",
            "EnW4T71eIE55xOIQMN6pFMKuqel5T5HTzsGJRPiDhlM=",
            7557387130,
            method="sha1",
        )
        self.assertEqual(
            token,
            "version=2018-10-31&res=products%2F238322%2Fdevices%2Fmqtts-test-device"
            "&et=7557387130&method=sha1"
            "&sign=Rs0u%2FKnyoK5%2FMuKo5xKa0tW%2BWqY%3D",
        )

    def test_wifi_only_config_leaves_mqtt_disabled(self):
        with TemporaryDirectory() as directory:
            output = Path(directory) / "local_config.h"
            answers = iter(("TestWiFi", ""))
            with mock.patch.object(configure_onenet, "OUTPUT", output), \
                 mock.patch("builtins.input", side_effect=lambda _: next(answers)), \
                 mock.patch("getpass.getpass", return_value="test-password"), \
                 redirect_stdout(io.StringIO()):
                configure_onenet.main()
            content = output.read_text(encoding="utf-8")
            self.assertIn('#define PILL_WIFI_SSID "TestWiFi"', content)
            self.assertIn('#define PILL_PRODUCT_ID ""', content)
            self.assertIn('#define PILL_DEVICE_TOKEN ""', content)


if __name__ == "__main__":
    main()
