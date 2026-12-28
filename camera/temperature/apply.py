"""apply.py [check | write [my-lock] | undo [my-lock] | out DIR]   battery temperature in whole degrees C, as one registry property
(BatteryTemperatureC of IOS6LeoBatteryTelemetry). One file. Uses the reading that the driver makes anyway: no bus traffic,
no thread, no timer, no boot word. write/undo refuse while out\\BUILD.lock exists; my-lock = the lock is yours."""
import os, sys
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
BAT = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform\IOS6LeoBatteryTelemetry.cpp'
A1 = '#include "IOS6LeoBatteryNativeSource.h"\n'
N1 = A1 + '''/* Battery temperature by HTC's table for this board: leo_stock_temp_600k = TEMP_MAP_600K, board-htcleo.c get_thermal_id = THERMAL_600
 * (tytung/android_kernel_htcleo-2.6.32, commit 52a4109e). Not compared with a thermometer. Unknown, never clamped:
 * outside the table; below 100, where that kernel changes to the formula of the extended battery; a battery whose id reading
 * is not like the one in this phone (135..164 seen, it drifts with the current). */
static bool leo_battery_celsius(bool valid,uint32_t adc,uint32_t id,int32_t *celsius)
{
 if(!valid||adc<100U||adc>=1079U||id<100U||id>250U)return false;
 int32_t tenths=leo_battery_temperature(adc);if(tenths==-10000)return false;
 *celsius=tenths/10;return true;
}
'''
A2 = '  leo_gauge_publish_measurements(this,valid?&reading:0);\n'
N2 = A2 + '''  int32_t celsius=0;
  if(leo_battery_celsius(valid,reading.temperatureADC,reading.idADC,&celsius))
   setProperty("BatteryTemperatureC",(unsigned long long)(int64_t)celsius,64);
  else removeProperty("BatteryTemperatureC");
'''


def build(undo):
    t = open(BAT, 'rb').read()
    eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
    for old, new in ((A1, N1), (A2, N2)):
        a, b = (x.encode().replace(b'\n', eol) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and t.count(new.encode().replace(b'\n', eol))):
            sys.exit('NOTHING WRITTEN: no single match (or already there): ' + old[:60])
        t = t.replace(a, b)
    return t


def main():
    args = sys.argv[1:] or ['check']
    if args[0] not in ('check', 'write', 'undo', 'out') or (args[0] == 'out' and len(args) != 2):
        sys.exit(__doc__)
    t = build(args[0] == 'undo')
    if args[0] == 'check':
        print('all places found; 1 file would change')
    elif args[0] == 'out':
        os.makedirs(args[1], exist_ok=True)
        open(os.path.join(args[1], os.path.basename(BAT)), 'wb').write(t)
    else:
        if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
            sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
        open(BAT, 'wb').write(t)
        print('UNDONE' if args[0] == 'undo' else 'WRITTEN')


if __name__ == '__main__':
    main()
