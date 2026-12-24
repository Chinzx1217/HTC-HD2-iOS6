"""build_hal.py   the plug-in from mic\\src\\leohal.c into mic\\out\\null (audio-hal\\tools\\build.py, header from mic\\out\\all)"""
import importlib.util
import sys
from pathlib import Path
M = Path(__file__).resolve().parent.parent
sys.dont_write_bytecode = True
s = importlib.util.spec_from_file_location('hal_build', M.parent / 'audio-hal' / 'tools' / 'build.py')
b = importlib.util.module_from_spec(s)
s.loader.exec_module(b)
b.HAL, b.KERNEL = M, M / 'out' / 'all'          # writes only below mic\\out
b.build('null')
