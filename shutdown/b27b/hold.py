"""hold.py check|write [my-lock]|undo [my-lock]   kern.leofade: SpringBoard's library lets the kernel wait with its own light-off after a short press of
Power, so that a screen-off animation can be seen; 0 (always after a start of SpringBoard) = as before. Machine: wheel/apply.py."""
import os
import sys
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(H)) + r'\wheel')
import apply as a  # noqa: E402
a.H, a.NEW = H, []
K, B = r'bsd\kern\kern_exec.c', a.A + 'IOS7LeoBacklight.cpp'
a.MARK = (B, b'ios6leo_off_hold')
SYSCTL = '''/*
 * kern.leofade: how long (ms, 600 at most) the kernel waits with its own light-off after a short press of Power, for an animation
 * (IOS7LeoBacklight.cpp). iOS may darken earlier. Only the SpringBoard that runs our library may write; 0 when that SpringBoard ends.
 */
extern volatile uint32_t ios6leo_off_hold;
static int
sysctl_leofade(__unused struct sysctl_oid *oidp, __unused void *arg1, __unused int arg2, struct sysctl_req *req)
{
	int value = (int)ios6leo_off_hold, error;

	if (req->newptr != USER_ADDR_NULL) {
		if (!leo_search_pid || proc_selfpid() != leo_search_pid)
			return (EPERM);
		if (req->newlen != sizeof(value))
			return (EINVAL);
		error = SYSCTL_IN(req, &value, sizeof(value));
		if (error)
			return (error);
		if (value < 0 || value > 600)
			return (EINVAL);
		ios6leo_off_hold = (uint32_t)value;
	}
	return (SYSCTL_OUT(req, &value, sizeof(value)));
}
SYSCTL_PROC(_kern, OID_AUTO, leofade, CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_ANYBODY | CTLFLAG_LOCKED, NULL, 0, sysctl_leofade, "I", "");
'''
BLANK = '''    /* Native off may already have arrived between the two physical edges. */
    physicalBlank=displayOn&&requestedKnown&&requestedLevel!=0;
'''
OFF = '''    if(!appliedKnown || appliedLevel!=0){
        ++powerObservation.hardware_attempts;powerObservation.last_hardware_level=0;
        int result=ios6leo_hardware_backlight(0);
        powerObservation.last_hardware_result=result;
        if(result){++powerObservation.hardware_errors;appliedKnown=false;physicalRetries=2;}
        else{appliedLevel=0;appliedKnown=true;physicalRetries=0;}
    }
'''
a.EDITS = [
    (K, '/*\n * kern.leowinkey: the Windows key', SYSCTL + '/*\n * kern.leowinkey: the Windows key'),
    (K, '	leo_search_exit(pid, status);\n	leo_camera_exit(pid, status);\n',
        '	if (pid == leo_search_pid) {\n		extern volatile uint32_t ios6leo_off_hold;\n		ios6leo_off_hold = 0;\n	}\n	leo_search_exit(pid, status);\n	leo_camera_exit(pid, status);\n'),
    (B, 'extern "C" void ios6leo_ot_ask(unsigned power);\n', 'extern "C" {volatile uint32_t ios6leo_off_hold;} /* kern.leofade, ms; 0 = the key darkens at once */\nextern "C" void ios6leo_ot_ask(unsigned power);\n'),
    (B, '    unsigned levelRetries,levelRetryTicks,offWait;\n', '    unsigned levelRetries,levelRetryTicks,offWait;\n    uint64_t holdUntil; /* the key darkens then; 0 = nothing waits */\n    void keyBlank(void);\n'),
    (B, 'offWait=0;\n    bzero(&autoLight', 'offWait=0;holdUntil=0;\n    bzero(&autoLight'),
    (B, '    displayOn=state!=0;physicalBlank=false;\n', '    displayOn=state!=0;physicalBlank=false;holdUntil=0;\n'),
    (B, '            physicalPressOn=displayOn&&!physicalBlank&&requestedKnown&&requestedLevel!=0;}\n',
        '            physicalPressOn=displayOn&&!physicalBlank&&!holdUntil&&requestedKnown&&requestedLevel!=0;holdUntil=0;} /* a second press while it waits: iOS decides */\n'),
    (B, BLANK + OFF + '    IOLockUnlock(hardwareLock);\n}\n',
        '    const uint32_t hold=ios6leo_off_hold;\n    if(hold)holdUntil=mach_absolute_time()+(uint64_t)(hold>600U?600U:hold)*1000000ULL; /* ns in this kernel */\n    else keyBlank();\n'
        '    IOLockUnlock(hardwareLock);\n}\n/* hardwareLock held */\nvoid IOS7LeoBacklight::keyBlank(void)\n{\n' + BLANK + OFF + '}\n'),
    (B, '    if(!IOLockTryLock(hardwareLock))return;\n', '    if(!IOLockTryLock(hardwareLock))return;\n    if(holdUntil&&mach_absolute_time()>=holdUntil){holdUntil=0;keyBlank();}\n'),
]
if __name__ == '__main__':
    a.main()