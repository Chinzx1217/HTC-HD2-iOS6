"""apply.py check|write [my-lock]|undo [my-lock]   leo_dark_panel (IOS6LeoDarkPanel.h). After B27b (needs IOS6LeoKeyGuard.h in the tree)."""
import os
import sys
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(H)) + r'\wheel')
import apply as a  # noqa: E402
a.H, a.NEW = H, ['IOS6LeoDarkPanel.h', 'leo_scan.h']
T = a.A + 'IOS7LeoHIDTouch.cpp'
a.MARK = (T, b'IOS6LeoDarkPanel.h')
G = r'pexpert\arm\pe_qsd8250_leo.c'
S3 = r'pexpert\arm\leo_show3_panel.h'
INC = '#include "../../iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/leo_scan.h"\n'
a.EDITS = [
    (G, '{ __asm__ volatile("dsb sy" ::: "memory"); }\n\n/* Diagnostic palette', '{ __asm__ volatile("dsb sy" ::: "memory"); }\n' + INC + '\n/* Diagnostic palette'),
    (G, ' if(!leo_mdp)return;\n if(leo_fatal_active){leo_late_pa=0;', ' if(!leo_mdp)return;\n leo_scan_need();\n if(leo_fatal_active){leo_late_pa=0;'),
    (G, '#include "leo_late.h"\n/* The wheel', '#include "leo_late.h"\n' + INC + '/* The wheel'),
    (G, '&&!leo_fatal_active){leo_wheel_glass_draw(', '&&!leo_fatal_active){leo_scan_need();leo_wheel_glass_draw('),
    (G, '{\n leo_panel_begin=mach_absolute_time();\n', '{\n leo_scan_need();leo_panel_begin=mach_absolute_time();\n'),
    (G, ' ++leo_obs_attempts;leo_obs_last_rows=0;\n', ' leo_scan_need();++leo_obs_attempts;leo_obs_last_rows=0;\n'),
    (S3, ' ++leo_obs_attempts;\n for(;;){\n', ' leo_scan_need();++leo_obs_attempts;\n for(;;){\n'),
    (T, 'extern "C" int ios6leo_hardware_backlight(uint32_t level)\n{return ', '#include "IOS6LeoBackgroundThread.h"\n#include "IOS6LeoDarkPanel.h"\nextern "C" int ios6leo_hardware_backlight(uint32_t level)\n{if(level)dark_wait();return '),
    (T, ' if(buttonState.candidate)ios6leo_sb_awake();', ' if(buttonState.candidate){ios6leo_sb_awake();dark_want();}'),
    (T, ' leo_sb_start(); /* leo_sb */\n', ' leo_sb_start(); /* leo_sb */\n dark_start(); /* only with leo_dark_panel */\n'),
]
if __name__ == '__main__':
    a.main()