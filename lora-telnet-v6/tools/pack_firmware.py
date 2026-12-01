"""Merge already-built PlatformIO images; does not write to devices."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
packages = Path.home() / '.platformio/packages'
esptool = packages / 'tool-esptoolpy/esptool.py'
boot_app = packages / 'framework-arduinoespressif32/tools/partitions/boot_app0.bin'
dest = root / 'firmware'
dest.mkdir(exist_ok=True)
previous = json.loads((root / "build-record.json").read_text()) if (root / "build-record.json").exists() else {}
record = {}
for env in ('input', 'relay', 'concentrator_usb', 'concentrator', 'input_uart115200', 'input_bench', 'input_bench_loss'):
    build = root / '.pio/build' / env
    out = dest / (env + '-factory.bin')
    subprocess.run([sys.executable, str(esptool), '--chip', 'esp32s3', 'merge_bin',
                    '--flash_mode', 'dio', '--flash_freq', '80m', '--flash_size', '8MB',
                    '-o', str(out), '0x0', str(build / 'bootloader.bin'),
                    '0x8000', str(build / 'partitions.bin'), '0xe000', str(boot_app),
                    '0x10000', str(build / 'firmware.bin')], check=True)
    record[out.name] = hashlib.sha256(out.read_bytes()).hexdigest()
(dest / 'SHA256SUMS').write_text(''.join(v + '  ' + k + '\n' for k, v in record.items()))
(root / 'build-record.json').write_text(json.dumps({
    'protocol': 6,
    'factory_sha256': record,
    'app_sha256': {env: (hashlib.sha256((root / '.pio/build' / env / 'firmware.bin').read_bytes()).hexdigest() if (root / '.pio/build' / env / 'firmware.bin').exists() else previous['app_sha256'][env])
                   for env in ('input', 'input_bench', 'relay', 'concentrator', 'concentrator_usb', 'input_uart115200', 'input_bench_loss')},
}, indent=2) + '\n')
