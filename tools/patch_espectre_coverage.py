Import("env")

from pathlib import Path


project_dir = Path(env.subst("$PROJECT_LIBDEPS_DIR")) / env.subst("$PIOENV")
sampler_header = project_dir / "ESPectre" / "src" / "core" / "temporal_csi_sampler.h"
source = sampler_header.read_text()
target = "TEMPORAL_CSI_MINIMUM_COVERAGE_NUMERATOR = 1U;"

if target in source:
    pass
else:
    for previous in ("= 7U;", "= 2U;"):
        marker = "TEMPORAL_CSI_MINIMUM_COVERAGE_NUMERATOR " + previous
        if marker in source:
            sampler_header.write_text(source.replace(marker, target, 1))
            break
    else:
        raise RuntimeError(f"Unexpected ESPectre coverage constant in {sampler_header}")
