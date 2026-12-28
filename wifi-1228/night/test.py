"""test.py   leo_wifi_night.h and the patched leo_wifi_sdio.c on the PC, by quiet\\test.py"""
import importlib.util
import os
import sys

sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location('t', os.path.dirname(H) + r'\quiet\test.py')
t = importlib.util.module_from_spec(spec)
spec.loader.exec_module(t)
sys.argv = ['apply.py']
sys.exit(t.run(H, t.load(H).build(False)))
