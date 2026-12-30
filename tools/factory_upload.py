"""Keep Arduino's OTA initializer out of the expanded NVS partition."""
from pathlib import Path

Import("env")
images = env.get("FLASH_EXTRA_IMAGES", [])
env.Replace(FLASH_EXTRA_IMAGES=[
    (address, image) for address, image in images if Path(image).name != "boot_app0.bin"
])
flags = list(env.get("UPLOADERFLAGS", []))
for index, arg in enumerate(flags):
    if Path(str(arg)).name == "boot_app0.bin":
        if index == 0 or str(flags[index - 1]).lower() != "0xe000":
            raise RuntimeError("Unexpected Arduino OTA initializer address")
        del flags[index - 1:index + 1]
        env.Replace(UPLOADERFLAGS=flags)
        break

for address, image in env.get("FLASH_EXTRA_IMAGES", []):
    if 0x9000 <= int(str(address), 0) < 0x10000:
        raise RuntimeError(f"{image} overlaps the NVS partition")
