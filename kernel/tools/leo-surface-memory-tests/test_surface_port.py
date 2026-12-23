"""Exercise the real native IOSurface service/export/import/release methods."""
from pathlib import Path
import re
import subprocess
import tempfile
import unittest
from surface_port_fixture import PRELUDE, RPC_BOUNDARY, TAIL

ROOT = Path(__file__).resolve().parents[2]
DRIVER = ROOT / "xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform"


def function(source, signature):
    start = source.index(signature)
    opening = source.index("{", start)
    depth, end = 1, opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


class SurfacePortTests(unittest.TestCase):
    def test_actual_native_port_recipient_maps_cache_and_lifetime(self):
        source = (DRIVER / "IOS7LeoDisplay.cpp").read_text()
        surface = function(source, "struct IOS7LabOffscreenSurface") + ";"
        body = function(source, "static void ios7lab_delete_surface_reference(") + "\n" + source[source.index("class IOS7LabSurfaceClient :"):source.index("class IOS7LabFramebufferClient :")]
        # Only allocation/XML parsing are outside this fixture: seed an actual
        # existing mapped surface. Export/import dispatch and all releases stay real.
        for signature in ("static bool ios6_surface_number(",
                          "static bool ios6_surface_request(",
                          "IOReturn IOS7LabSurfaceClient::createSurface("):
            body = body.replace(function(body, signature), "")
        for name in ("createOffscreen", "createSimple"):
            signature = "IOReturn IOS7LabSurfaceClient::" + name + "("
            body = body.replace(function(body, signature),
                                signature + "IOExternalMethodArguments *){return kIOReturnUnsupported;}")
        # Expose existing methods for seeding; do not alter production behavior.
        body = body.replace("class IOS7LabSurfaceClient : public IOUserClient {",
                            "class IOS7LabSurfaceClient : public IOUserClient { public:")
        rpc_source = (ROOT / "xnu/osfmk/device/iokit_rpc.c").read_text()
        rpc = function(rpc_source, "MIGEXTERN ipc_port_t\niokit_make_connect_port(")
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp)
            (path / "test.cpp").write_text(PRELUDE + surface +
                "\nstatic IOS7LabOffscreenSurface offscreenSurfaces[64];\n" + body + RPC_BOUNDARY + rpc + TAIL)
            subprocess.run(["c++", "-std=c++14", "-pthread", "-fsanitize=address,undefined",
                            "-I", str(DRIVER), str(path / "test.cpp"), "-o", str(path / "test")],
                           check=True)
            for scenario in range(24):
                run = subprocess.run([str(path / "test"), str(scenario)],
                                     capture_output=True, text=True, timeout=15)
                self.assertEqual(run.returncode, 0, "scenario%d: " % scenario + run.stderr)
if __name__ == "__main__":
    unittest.main()
